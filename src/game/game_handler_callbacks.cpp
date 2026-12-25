#include "game/client_request_packets.hpp"
#include "game/trajectory_cast.hpp"
#include "game/notice_packets.hpp"
#include "game/movement_packets.hpp"
#include "game/session_packets.hpp"
#include "rendering/animation_controller.hpp"
#include "game/wotlk_misc_packets.hpp"
#include "game/local_realm.hpp"
#include "game/local_social.hpp"
#include "game/local_pet_talents.hpp"
#include "game/local_hunter_pet.hpp"
#include "game/local_salvage.hpp"
#include "game/local_combat_state.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/game_handler.hpp"
#include "game/account_data_cache.hpp"
#include "core/config_paths.hpp"
#include "game/gather_spells.hpp"
#include "game/packed_time.hpp"
#include "game/inventory_slots.hpp"
#include "game/game_utils.hpp"
#include "game/chat_handler.hpp"
#include "game/movement_handler.hpp"
#include "game/combat_handler.hpp"
#include "game/spell_handler.hpp"
#include "game/inventory_handler.hpp"
#include "game/social_handler.hpp"
#include "game/quest_handler.hpp"
#include "game/warden_handler.hpp"
#include "game/warden_crypto.hpp"
#include "game/warden_memory.hpp"
#include "game/warden_module.hpp"
#include "game/packet_parsers.hpp"
#include "game/transport_manager.hpp"
#include "game/opcodes.hpp"
#include "game/update_field_table.hpp"
#include "game/expansion_profile.hpp"
#include "game/local_barber.hpp"
#include "ui/framexml_takeover.hpp"
#include "rendering/renderer.hpp"
#include "rendering/camera_controller.hpp"
#include "rendering/post_process_pipeline.hpp"
#include "rendering/spell_visual_system.hpp"
#include "audio/audio_coordinator.hpp"
#include "audio/activity_sound_manager.hpp"
#include "audio/player_voice_manager.hpp"
#include "audio/combat_sound_manager.hpp"
#include "audio/spell_sound_manager.hpp"
#include "audio/ui_sound_manager.hpp"
#include "pipeline/dbc_layout.hpp"
#include "network/world_socket.hpp"
#include "network/packet.hpp"
#include "auth/crypto.hpp"
#include "core/coordinates.hpp"
#include "core/application.hpp"
#include "pipeline/asset_manager.hpp"
#include "pipeline/dbc_loader.hpp"
#include "core/logger.hpp"
#include "rendering/animation/animation_ids.hpp"
#include <glm/gtx/quaternion.hpp>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <ctime>
#include <vector>
#include <random>
#include <zlib.h>
#include <chrono>
#include <filesystem>
#include <iterator>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <array>
#include <cstdlib>
#include <cstdio>
#include <climits>
#include <cstring>
#include <limits>
#include <openssl/sha.h>
#include <openssl/hmac.h>


namespace wowee {
namespace game {

namespace {

std::string lowerCopy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool containsAnyTerm(const std::string& haystack, const char* const* terms, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (haystack.find(terms[i]) != std::string::npos) return true;
    }
    return false;
}

// GAMEOBJECT_TYPE_FISHINGHOLE. A fishing school is not a container: retail
// gives it no interact cursor at all, and the only way to take from it is to
// fish in it. Clicking one here sent CMSG_GAMEOBJ_USE and, while its metadata
// was still pending, a CMSG_LOOT as well - which the server answers with the
// hole's loot, harvesting the school in one right-click.
constexpr uint32_t kGoTypeFishingHole = 25;

bool isLootContainerName(const std::string& name) {
    const std::string lower = lowerCopy(name);
    static constexpr const char* kContainerTerms[] = {
        "chest", "lockbox", "strongbox", "coffer", "cache", "bundle",
        "sack", "bag", "crate", "barrel", "basket", "oats"
    };
    return containsAnyTerm(lower, kContainerTerms,
                           sizeof(kContainerTerms) / sizeof(kContainerTerms[0]));
}

// How the local player should open a game object, decided from its Lock.dbc row.
enum class LockOpenMethod {
    UseDirect,  // CMSG_GAMEOBJ_USE. Opens unlocked/quest containers and, crucially,
                // key-item chests: the server credits the key (from a bag) and opens
                // it. keyItemId names the key so the caller can ensure it's in a bag.
    CastSpell,  // cast a KNOWN player OPEN_LOCK spell at the GO (rogue Pick Lock).
                // Generic Opening spells the player does not know are rejected by
                // the server (BAD_TARGETS), so we never fabricate a cast.
};

struct LockOpenPlan {
    LockOpenMethod method = LockOpenMethod::UseDirect;
    uint32_t spellId = 0;
    uint32_t keyItemId = 0;  // required key item (LOCK_KEY_ITEM), 0 if none
};

// Decide how to open a game object from its Lock.dbc row. Only a known player
// OPEN_LOCK spell yields CastSpell; every other case (including key-item locks)
// is UseDirect, with keyItemId set so the caller can move the key into a bag.
LockOpenPlan planGameObjectOpen(pipeline::AssetManager* assets,
                                const GameObjectQueryResponseData* info,
                                const std::unordered_set<uint32_t>& knownSpells) {
    LockOpenPlan plan;
    if (!assets || !info || !info->hasData || info->data[0] == 0) return plan;

    auto lockDbc = assets->loadDBC("Lock.dbc");
    auto spellDbc = assets->loadDBC("Spell.dbc");
    // Which columns hold the spell's effects and their misc values, from the
    // layout. They were 71 and 110, the WotLK positions, behind a demand that
    // Spell.dbc have 234 fields - which is the WotLK file and nothing else, so
    // on Classic (173) and TBC (216) this walked away and every locked chest
    // went to the server as a bare USE. The effect block starts at 61 on
    // vanilla and 65 on TBC because both carry an EffectBaseDice this one does
    // not; the misc values are at 106 there rather than 110.
    const auto* spellL = pipeline::getActiveDBCLayout()
        ? pipeline::getActiveDBCLayout()->getLayout("Spell") : nullptr;
    const uint32_t effect0Field = spellL ? spellL->field("Effect0") : 0xFFFFFFFF;
    const uint32_t misc0Field   = spellL ? spellL->field("EffectMiscValue0") : 0xFFFFFFFF;
    if (!lockDbc || !spellDbc || !lockDbc->isLoaded() || !spellDbc->isLoaded() ||
        lockDbc->getFieldCount() < 33 ||
        effect0Field == 0xFFFFFFFF || misc0Field == 0xFFFFFFFF ||
        effect0Field + 3 > spellDbc->getFieldCount() ||
        misc0Field + 3 > spellDbc->getFieldCount()) {
        return plan; // Can't inspect the lock - let the server adjudicate a USE.
    }

    const uint32_t lockId = info->data[0];
    for (uint32_t row = 0; row < lockDbc->getRecordCount(); ++row) {
        if (lockDbc->getUInt32(row, 0) != lockId) continue;

        for (uint32_t slot = 0; slot < 8; ++slot) {
            // Lock.dbc: Type[8] at cols 1-8, Index[8] at cols 9-16.
            constexpr uint32_t kLockKeyItem = 1;   // requires a key item
            constexpr uint32_t kLockKeySkill = 2;  // requires a skill (LockType id)
            const uint32_t keyType = lockDbc->getUInt32(row, 1 + slot);
            const uint32_t keyIndex = lockDbc->getUInt32(row, 9 + slot);
            if (keyIndex == 0) continue;

            if (keyType == kLockKeyItem) {
                plan.keyItemId = keyIndex; // remember the key so we can locate it
                continue;
            }
            if (keyType != kLockKeySkill) continue;

            // A known player spell whose OPEN_LOCK effect matches this LockType
            // lets us open it directly (Lockpicking, etc.).
            for (uint32_t spellRow = 0; spellRow < spellDbc->getRecordCount(); ++spellRow) {
                const uint32_t spellId = spellDbc->getUInt32(spellRow, 0);
                if (knownSpells.count(spellId) == 0) continue;
                for (uint32_t effect = 0; effect < 3; ++effect) {
                    constexpr uint32_t kSpellEffectOpenLock = 33;
                    if (spellDbc->getUInt32(spellRow, effect0Field + effect) == kSpellEffectOpenLock &&
                        spellDbc->getUInt32(spellRow, misc0Field + effect) == keyIndex) {
                        plan.method = LockOpenMethod::CastSpell;
                        plan.spellId = spellId;
                        return plan;
                    }
                }
            }
        }
        break;
    }
    return plan;
}


uint32_t gatherSpellForGameObject(const GameObjectQueryResponseData* info, const std::string& name) {
    if (info && info->type != 3) return 0; // GAMEOBJECT_TYPE_CHEST

    const std::string lower = lowerCopy(name);
    static constexpr const char* kMiningTerms[] = {
        "vein", "deposit", "mineral"
    };
    static constexpr const char* kHerbTerms[] = {
        "peacebloom", "silverleaf", "earthroot", "mageroyal", "briarthorn",
        "stranglekelp", "bruiseweed", "steelbloom", "grave moss", "kingsblood",
        "liferoot", "fadeleaf", "goldthorn", "khadgar", "wintersbite",
        "firebloom", "purple lotus", "arthas", "sungrass", "blindweed",
        "ghost mushroom", "gromsblood", "dreamfoil", "silversage",
        "plaguebloom", "icecap", "black lotus", "felweed", "dreaming glory",
        "terocone", "ragveil", "ancient lichen", "netherbloom",
        "nightmare vine", "mana thistle"
    };

    if (containsAnyTerm(lower, kMiningTerms, sizeof(kMiningTerms) / sizeof(kMiningTerms[0]))) return kMiningBaseSpellId;
    if (containsAnyTerm(lower, kHerbTerms, sizeof(kHerbTerms) / sizeof(kHerbTerms[0]))) return kHerbBaseSpellId;
    return 0;
}

uint32_t knownGatherRank(const SpellHandler* spellHandler, uint32_t baseSpellId) {
    if (!spellHandler) return 0;

    size_t count = 0;
    const uint32_t* ranks = gatherRanksForBase(baseSpellId, count);
    if (!ranks) return 0;

    for (size_t i = count; i > 0; --i) {
        const uint32_t spellId = ranks[i - 1];
        if (spellHandler->hasKnownSpell(spellId)) return spellId;
    }
    return 0;
}

} // end anonymous namespace

void GameHandler::handleAuthChallenge(network::Packet& packet) {
    LOG_INFO("Handling SMSG_AUTH_CHALLENGE");

    AuthChallengeData challenge;
    if (!AuthChallengeParser::parse(packet, challenge)) {
        fail("Failed to parse SMSG_AUTH_CHALLENGE");
        return;
    }

    if (!challenge.isValid()) {
        fail("Invalid auth challenge data");
        return;
    }

    // Store server seed
    serverSeed = challenge.serverSeed;
    LOG_DEBUG("Server seed: 0x", std::hex, serverSeed, std::dec);

    setState(WorldState::CHALLENGE_RECEIVED);

    // Send authentication session
    sendAuthSession();
}

void GameHandler::sendAuthSession() {
    LOG_INFO("Sending CMSG_AUTH_SESSION");

    // Build authentication packet
    auto packet = AuthSessionPacket::build(
        build,
        accountName,
        clientSeed,
        sessionKey,
        serverSeed,
        realmId_
    );

    LOG_DEBUG("CMSG_AUTH_SESSION packet size: ", packet.getSize(), " bytes");

    // Send packet (unencrypted - this is the last unencrypted packet)
    socket->send(packet);

    // Enable encryption IMMEDIATELY after sending AUTH_SESSION
    // AzerothCore enables encryption before sending AUTH_RESPONSE,
    // so we need to be ready to decrypt the response
    LOG_INFO("Enabling encryption immediately after AUTH_SESSION");
    socket->initEncryption(sessionKey, build);

    setState(WorldState::AUTH_SENT);
    LOG_INFO("CMSG_AUTH_SESSION sent, encryption enabled, waiting for AUTH_RESPONSE...");
}

void GameHandler::handleAuthResponse(network::Packet& packet) {
    LOG_DEBUG("Handling SMSG_AUTH_RESPONSE, size=", packet.getSize());

    AuthResponseData response;
    if (!AuthResponseParser::parse(packet, response)) {
        fail("Failed to parse SMSG_AUTH_RESPONSE");
        return;
    }

    // AC 4e80596 WorldSession::SendAuthWaitQueue: a full realm answers AUTH_WAIT_QUEUE with uint32 position and
    // uint8 0, keeps the session and sends a short AUTH_OK once the player is admitted (WorldSocket queue). Failing here
    // closed the connection, so a queued login never got in; the session now stays in AUTH_SENT and waits.
    if (response.result == AuthResult::WAIT_QUEUE) {
        const uint32_t position = packet.hasRemaining(4) ? packet.readUInt32() : 0;
        packet.skipAll();
        LOG_INFO("SMSG_AUTH_RESPONSE: realm full, position in queue ", position);
        return;
    }

    if (!response.isSuccess()) {
        std::string reason = std::string("Authentication failed: ") +
                           getAuthResultString(response.result);
        fail(reason);
        return;
    }

    // Encryption was already enabled after sending AUTH_SESSION
    LOG_INFO("AUTH_RESPONSE OK - world authentication successful");

    setState(WorldState::AUTHENTICATED);

    LOG_INFO("========================================");
    LOG_INFO("   WORLD AUTHENTICATION SUCCESSFUL!");
    LOG_INFO("========================================");
    LOG_INFO("Connected to world server");
    LOG_INFO("Ready for character operations");

    setState(WorldState::READY);

    // Request character list automatically
    requestCharacterList();

    // Call success callback
    if (onSuccess) {
        onSuccess();
    }
}

void GameHandler::requestCharacterList() {
    if (state == WorldState::FAILED || !socket || !socket->isConnected()) {
        return;
    }

    if (state != WorldState::READY && state != WorldState::AUTHENTICATED &&
        state != WorldState::CHAR_LIST_RECEIVED) {
        LOG_WARNING("Cannot request character list in state: ", worldStateName(state));
        return;
    }

    LOG_INFO("Requesting character list from server...");

    // Prevent the UI from showing/selecting stale characters while we wait for the new SMSG_CHAR_ENUM.
    // This matters after character create/delete where the old list can linger for a few frames.
    characters.clear();

    // the 3.3.5a client asks for the account-wide data times at the character screen:
    // CMSG_READY_FOR_ACCOUNT_DATA_TIMES (no payload; HandleReadyForAccountDataTimes answers SMSG_ACCOUNT_DATA_TIMES
    // with GLOBAL_CACHE_MASK), which 4.1490's account-data path compares against its cache. Once per connection.
    if (!accountDataTimesRequested_) {
        accountDataTimesRequested_ = true;
        network::Packet ready = request::readyForAccountDataTimes();
        socket->send(ready);
    }

    // Build CMSG_CHAR_ENUM packet (no body, just opcode)
    auto packet = CharEnumPacket::build();

    // Send packet
    socket->send(packet);

    setState(WorldState::CHAR_LIST_REQUESTED);
    LOG_INFO("CMSG_CHAR_ENUM sent, waiting for character list...");
}

void GameHandler::handleCharEnum(network::Packet& packet) {
    LOG_INFO("Handling SMSG_CHAR_ENUM");

    CharEnumResponse response;
    // IMPORTANT: Do not infer packet formats from numeric build alone.
    // Turtle WoW uses a "high" build but classic-era world packet formats.
    bool parsed = packetParsers_ ? packetParsers_->parseCharEnum(packet, response)
                                 : CharEnumParser::parse(packet, response);
    if (!parsed) {
        fail("Failed to parse SMSG_CHAR_ENUM");
        return;
    }

    // Store characters
    characters = response.characters;

    setState(WorldState::CHAR_LIST_RECEIVED);

    std::vector<uint32_t> queriedGuildIds;
    for (const auto& character : characters) {
        if (!character.hasGuild()) continue;
        if (std::find(queriedGuildIds.begin(), queriedGuildIds.end(), character.guildId) != queriedGuildIds.end())
            continue;
        queriedGuildIds.push_back(character.guildId);
        queryGuildInfo(character.guildId);
    }
    if (!queriedGuildIds.empty()) {
        LOG_INFO("Queued guild name queries for ", queriedGuildIds.size(), " guild(s) from character list");
    }

    LOG_INFO("========================================");
    LOG_INFO("   CHARACTER LIST RECEIVED");
    LOG_INFO("========================================");
    LOG_INFO("Found ", characters.size(), " character(s)");

    if (characters.empty()) {
        LOG_INFO("No characters on this account");
    } else {
        LOG_INFO("Characters:");
        for (size_t i = 0; i < characters.size(); ++i) {
            const auto& character = characters[i];
            LOG_INFO("  [", i + 1, "] ", character.name);
            LOG_INFO("      GUID: 0x", std::hex, character.guid, std::dec);
            LOG_INFO("      ", getRaceName(character.race), " ",
                     getClassName(character.characterClass));
            LOG_INFO("      Level ", static_cast<int>(character.level));
        }
    }

    LOG_INFO("Ready to select character");
}

void GameHandler::createCharacter(const CharCreateData& data) {

    // Online mode: send packet to server
    if (!socket) {
        LOG_WARNING("Cannot create character: not connected");
        if (charCreateCallback_) {
            charCreateCallback_(false, "Not connected to server");
        }
        return;
    }

    if (state != WorldState::CHAR_LIST_RECEIVED) {
        std::string msg = "Character list not ready yet. Wait for SMSG_CHAR_ENUM.";
        LOG_WARNING("Blocking CMSG_CHAR_CREATE in state=", worldStateName(state),
                    " (awaiting CHAR_LIST_RECEIVED)");
        if (charCreateCallback_) {
            charCreateCallback_(false, msg);
        }
        return;
    }

    auto packet = CharCreatePacket::build(data, isClassicLikeExpansion());   // 4.1878: WotLK sends no trailer
    socket->send(packet);
    LOG_INFO("CMSG_CHAR_CREATE sent for: ", data.name);
}

void GameHandler::handleCharCreateResponse(network::Packet& packet) {
    CharCreateResponseData data;
    if (!CharCreateResponseParser::parse(packet, data)) {
        LOG_ERROR("Failed to parse SMSG_CHAR_CREATE");
        return;
    }

    if (data.result == CharCreateResult::SUCCESS || data.result == CharCreateResult::IN_PROGRESS) {
        LOG_INFO("Character created successfully (code=", static_cast<int>(data.result), ")");
        requestCharacterList();
        if (charCreateCallback_) {
            charCreateCallback_(true, "Character created!");
        }
    } else {
        std::string msg;
        switch (data.result) {
            case CharCreateResult::CHAR_ERROR: msg = "Server error"; break;
            case CharCreateResult::FAILED: msg = "Creation failed"; break;
            case CharCreateResult::NAME_IN_USE: msg = "Name already in use"; break;
            case CharCreateResult::DISABLED: msg = "Character creation disabled"; break;
            case CharCreateResult::PVP_TEAMS_VIOLATION: msg = "PvP faction violation"; break;
            case CharCreateResult::SERVER_LIMIT: msg = "Server character limit reached"; break;
            case CharCreateResult::ACCOUNT_LIMIT: msg = "Account character limit reached"; break;
            case CharCreateResult::SERVER_QUEUE: msg = "Server is queued"; break;
            case CharCreateResult::ONLY_EXISTING: msg = "Only existing characters allowed"; break;
            case CharCreateResult::EXPANSION: msg = "Expansion required"; break;
            case CharCreateResult::EXPANSION_CLASS: msg = "Expansion required for this class"; break;
            case CharCreateResult::LEVEL_REQUIREMENT: msg = "Level requirement not met"; break;
            case CharCreateResult::UNIQUE_CLASS_LIMIT: msg = "Unique class limit reached"; break;
            case CharCreateResult::RESTRICTED_RACECLASS: msg = "Race/class combination not allowed"; break;
            case CharCreateResult::IN_PROGRESS: msg = "Character creation in progress..."; break;
            case CharCreateResult::CHARACTER_CHOOSE_RACE: msg = "Please choose a different race"; break;
            case CharCreateResult::CHARACTER_ARENA_LEADER: msg = "Arena team leader restriction"; break;
            case CharCreateResult::CHARACTER_DELETE_MAIL: msg = "Character has mail"; break;
            case CharCreateResult::CHARACTER_SWAP_FACTION: msg = "Faction swap restriction"; break;
            case CharCreateResult::CHARACTER_RACE_ONLY: msg = "Race-only restriction"; break;
            case CharCreateResult::CHARACTER_GOLD_LIMIT: msg = "Gold limit reached"; break;
            case CharCreateResult::FORCE_LOGIN: msg = "Force login required"; break;
            case CharCreateResult::CHARACTER_IN_GUILD: msg = "Character is in a guild"; break;
            // Name validation errors
            case CharCreateResult::NAME_FAILURE: msg = "Invalid name"; break;
            case CharCreateResult::NAME_NO_NAME: msg = "Please enter a name"; break;
            case CharCreateResult::NAME_TOO_SHORT: msg = "Name is too short"; break;
            case CharCreateResult::NAME_TOO_LONG: msg = "Name is too long"; break;
            case CharCreateResult::NAME_INVALID_CHARACTER: msg = "Name contains invalid characters"; break;
            case CharCreateResult::NAME_MIXED_LANGUAGES: msg = "Name mixes languages"; break;
            case CharCreateResult::NAME_PROFANE: msg = "Name contains profanity"; break;
            case CharCreateResult::NAME_RESERVED: msg = "Name is reserved"; break;
            case CharCreateResult::NAME_INVALID_APOSTROPHE: msg = "Invalid apostrophe in name"; break;
            case CharCreateResult::NAME_MULTIPLE_APOSTROPHES: msg = "Name has multiple apostrophes"; break;
            case CharCreateResult::NAME_THREE_CONSECUTIVE: msg = "Name has 3+ consecutive same letters"; break;
            case CharCreateResult::NAME_INVALID_SPACE: msg = "Invalid space in name"; break;
            case CharCreateResult::NAME_CONSECUTIVE_SPACES: msg = "Name has consecutive spaces"; break;
            default: msg = "Unknown error (code " + std::to_string(static_cast<int>(data.result)) + ")"; break;
        }
        LOG_WARNING("Character creation failed: ", msg, " (code=", static_cast<int>(data.result), ")");
        if (charCreateCallback_) {
            charCreateCallback_(false, msg);
        }
    }
}

void GameHandler::deleteCharacter(uint64_t characterGuid) {
    if (!socket) {
        if (charDeleteCallback_) charDeleteCallback_(false, "Delete failed: not connected to server.");
        return;
    }

    network::Packet packet = request::charDelete(characterGuid);
    socket->send(packet);
    pendingCharDeleteResponse_ = true;
    pendingDeleteGuid_ = characterGuid;
    pendingDeleteTimer_ = 0.0f;
    LOG_INFO("CMSG_CHAR_DELETE sent for GUID: 0x", std::hex, characterGuid, std::dec);
}

// AzerothCore CharacterHandler.cpp HandleCharRenameOpcode (Guid >> Name), for a character whose enum flags
// carry CHARACTER_FLAG_RENAME. The answer is SMSG_CHAR_RENAME (uint8 result; guid and name on success).
void GameHandler::renameCharacter(uint64_t characterGuid, const std::string& newName) {
    if (!socket || state != WorldState::CHAR_LIST_RECEIVED) {
        if (charRenameCallback_) charRenameCallback_(false, "Rename failed: not connected to server.");
        return;
    }
    socket->send(CharRenamePacket::build(characterGuid, newName));
    LOG_INFO("CMSG_CHAR_RENAME sent for GUID: 0x", std::hex, characterGuid, std::dec, " name=", newName);
}

// AzerothCore CharacterHandler.cpp HandleCharCustomize, for a character whose enum customize flags carry
// CHAR_CUSTOMIZE_FLAG_CUSTOMIZE. The answer is SMSG_CHAR_CUSTOMIZE (uint8 result, then the new look on success).
void GameHandler::customizeCharacter(uint64_t characterGuid, const CharCustomizeData& data) {
    if (!socket || state != WorldState::CHAR_LIST_RECEIVED) {
        if (charRenameCallback_) charRenameCallback_(false, "Customization failed: not connected to server.");
        return;
    }
    socket->send(CharCustomizePacket::build(characterGuid, data));
    LOG_INFO("CMSG_CHAR_CUSTOMIZE sent for GUID: 0x", std::hex, characterGuid, std::dec, " name=", data.name);
}

// AzerothCore CharacterHandler.cpp HandleCharFactionOrRaceChange, for a character whose enum customize flags carry
// CHAR_CUSTOMIZE_FLAG_FACTION / _RACE. The answer is SMSG_CHAR_FACTION_CHANGE.
void GameHandler::changeCharacterFactionOrRace(uint64_t characterGuid, const CharCustomizeData& data, uint8_t race, bool factionChange) {
    if (!socket || state != WorldState::CHAR_LIST_RECEIVED) {
        if (charRenameCallback_) charRenameCallback_(false, "Faction change failed: not connected to server.");
        return;
    }
    socket->send(CharFactionChangePacket::build(characterGuid, data, race, factionChange));
    LOG_INFO(factionChange ? "CMSG_CHAR_FACTION_CHANGE" : "CMSG_CHAR_RACE_CHANGE", " sent for GUID: 0x", std::hex,
             characterGuid, std::dec, " race=", unsigned(race));
}

const Character* GameHandler::getActiveCharacter() const {
    if (activeCharacterGuid_ == 0) return nullptr;
    for (const auto& ch : characters) {
        if (ch.guid == activeCharacterGuid_) return &ch;
    }
    return nullptr;
}
void GameHandler::playErrorSpeech(audio::PlayerErrorSpeech type) {
    auto* ac = services_.audioCoordinator;
    if (!ac) return;
    auto* voice = ac->getPlayerVoiceManager();
    if (!voice) return;
    const Character* ch = getActiveCharacter();
    if (!ch) return;
    // a death knight speaks through the SoundFilter of its race and gender.
    const uint32_t filter = ch->characterClass == Class::DEATH_KNIGHT
        ? ac->deathKnightVoiceFilter(static_cast<uint8_t>(ch->race), ch->gender == Gender::FEMALE) : 0;
    voice->playError(type, static_cast<uint8_t>(ch->race),
                     static_cast<uint8_t>(toServerGender(ch->gender)), filter);
}

void GameHandler::handleCharLoginFailed(network::Packet& packet) {
    uint8_t reason = 0;   // 4.1892 parseUInt8Notice (AzerothCore 4e80596 WorldSession::SendCharLoginFailed)
    parseUInt8Notice(packet, reason);

    static const char* reasonNames[] = {
        "Login failed",          // 0
        "World server is down",  // 1
        "Duplicate character",   // 2 (session still active)
        "No instance servers",   // 3
        "Login disabled",        // 4
        "Character not found",   // 5
        "Locked for transfer",   // 6
        "Locked by billing",     // 7
        "Using remote",          // 8
    };
    const char* msg = (reason < 9) ? reasonNames[reason] : "Unknown reason";

    LOG_ERROR("SMSG_CHARACTER_LOGIN_FAILED: reason=", static_cast<int>(reason), " (", msg, ")");

    // Allow the player to re-select a character
    setState(WorldState::CHAR_LIST_RECEIVED);

    if (charLoginFailCallback_) {
        charLoginFailCallback_(msg);
    }
}

void GameHandler::selectCharacter(uint64_t characterGuid) {
    if (state != WorldState::CHAR_LIST_RECEIVED) {
        LOG_WARNING("Cannot select character in state: ", static_cast<int>(state));
        return;
    }

    // Make the selected character authoritative in GameHandler.
    // This avoids relying on UI/Application ordering for appearance-dependent logic.
    activeCharacterGuid_ = characterGuid;

    LOG_INFO("========================================");
    LOG_INFO("   ENTERING WORLD");
    LOG_INFO("========================================");
    LOG_INFO("Character GUID: 0x", std::hex, characterGuid, std::dec);

    // Find character name for logging
    for (const auto& character : characters) {
        if (character.guid == characterGuid) {
            LOG_INFO("Character: ", character.name);
            LOG_INFO("Level ", static_cast<int>(character.level), " ",
                     getRaceName(character.race), " ",
                     getClassName(character.characterClass));
            playerRace_ = character.race;
            break;
        }
    }

    // Store player GUID
    playerGuid = characterGuid;

    // Reset per-character state so previous character data doesn't bleed through
    inventory = Inventory();
    onlineItems_.clear();
    itemInfoCache_.clear();
    pendingItemQueries_.clear();
    equipSlotGuids_ = {};
    backpackSlotGuids_ = {};
    keyringSlotGuids_ = {};
    invSlotBase_ = -1;
    packSlotBase_ = -1;
    lastPlayerFields_.clear();
    onlineEquipDirty_ = false;
    playerMoneyCopper_ = 0;
    playerArmorRating_ = 0;
    std::fill(std::begin(playerResistances_), std::end(playerResistances_), 0);
    std::fill(std::begin(playerStats_), std::end(playerStats_), -1);
    playerMeleeAP_ = -1;
    playerRangedAP_ = -1;
    std::fill(std::begin(playerSpellDmgBonus_), std::end(playerSpellDmgBonus_), -1);
    playerHealBonus_ = -1;
    playerDodgePct_ = -1.0f;
    playerParryPct_ = -1.0f;
    playerBlockPct_ = -1.0f;
    playerExpertise_ = 0;
    playerOffhandExpertise_ = 0;
    playerCritPct_  = -1.0f;
    playerRangedCritPct_ = -1.0f;
    std::fill(std::begin(playerSpellCritPct_), std::end(playerSpellCritPct_), -1.0f);
    std::fill(std::begin(playerCombatRatings_), std::end(playerCombatRatings_), -1);
    if (spellHandler_) spellHandler_->resetAllState();
    if (auto* renderer = services_.renderer) {
        if (auto* camera = renderer->getCameraController()) camera->setIntoxication(0.0f);
        if (auto* post = renderer->getPostProcessPipeline()) post->setIntoxication(0.0f);
    }
    spellFlatMods_.clear();
    spellPctMods_.clear();
    actionBar = {};
    petGuid_ = 0;
    stableWindowOpen_  = false;
    stableMasterGuid_  = 0;
    stableNumSlots_    = 0;
    stabledPets_.clear();
    playerXp_ = 0;
    playerNextLevelXp_ = 0;
    serverPlayerLevel_ = 1;
    std::fill(playerExploredZones_.begin(), playerExploredZones_.end(), 0u);
    hasPlayerExploredZones_ = false;
    playerSkills_.clear();
    // The handler's, not this class's same-named members - every reader
    // forwards there, so clearing the copies here cleared nothing anyone
    // looks at and the previous character's quests stayed in the log.
    if (questHandler_) questHandler_->clearQuestStateForCharacterSwitch();
    pendingLoginQuestResync_ = false;
    pendingLoginQuestResyncTimeout_ = 0.0f;
    if (questHandler_) {
        questHandler_->pendingQuestAcceptTimeoutsRef().clear();
        questHandler_->pendingQuestAcceptNpcGuidsRef().clear();
    }
    if (combatHandler_) combatHandler_->resetAllCombatState();
    // resetCastState() already called inside resetAllState() above
    pendingGameObjectInteractGuid_ = 0;
    lastInteractedGoGuid_ = 0;
    playerDead_ = false;
    releasedSpirit_ = false;
    corpseGuid_ = 0;
    corpsePositionValid_ = false;
    corpseReclaimAvailableMs_ = 0;
    targetGuid = 0;
    focusGuid = 0;
    lastTargetGuid = 0;
    tabCycleStale = true;
    entityController_->clearAll();

    // Build CMSG_PLAYER_LOGIN packet
    auto packet = PlayerLoginPacket::build(characterGuid);

    // Send packet
    socket->send(packet);

    setState(WorldState::ENTERING_WORLD);
    LOG_INFO("CMSG_PLAYER_LOGIN sent, entering world...");
}

void GameHandler::handleLoginSetTimeSpeed(network::Packet& packet) {
    // SMSG_LOGIN_SETTIMESPEED (0x042)
    // Structure: PackedTime gameTime, float timeScale
    //
    // gameTime is a packed bitfield, not a count of seconds - Player.cpp writes
    // it with AppendPackedTime. It was being stored raw and then divided by
    // 86400 to get a time of day, which made the sky's clock a number with no
    // relation to the hour the server sent.
    //
    // timeScale: time speed multiplier (typically 0.0166 for 1 day = 1 hour)

    // parsed by parseLoginSetTimeSpeed (session_packets.cpp), which also takes the uint32 0
    // AzerothCore writes after the speed ("added in 3.1.2").
    LoginTimeSpeedData ts;
    if (!parseLoginSetTimeSpeed(packet, ts)) {
        LOG_WARNING("SMSG_LOGIN_SETTIMESPEED: packet too small (", packet.getSize(), " bytes)");
        return;
    }

    const WowDate now = unpackWowPackedTime(ts.packedTime);
    float timeScale = ts.speed;

    // Hours since midnight, which is what GetGameTime already assumed and what
    // the sky wants. One meaning for this field, written down here.
    gameTime_ = static_cast<float>(now.hour) + static_cast<float>(now.minute) / 60.0f;
    timeSpeed_ = timeScale;

    LOG_INFO("Server time: ", now.hour, ":", now.minute, " (gameTime=", gameTime_,
             "h), timeSpeed=", timeSpeed_);
    LOG_INFO("  (1 game day = ", (1.0f / timeSpeed_) / 60.0f, " real minutes)");
}

void GameHandler::handleLoginVerifyWorld(network::Packet& packet) {
    LOG_INFO("Handling SMSG_LOGIN_VERIFY_WORLD");
    const bool initialWorldEntry = (state == WorldState::ENTERING_WORLD);

    LoginVerifyWorldData data;
    if (!LoginVerifyWorldParser::parse(packet, data)) {
        fail("Failed to parse SMSG_LOGIN_VERIFY_WORLD");
        return;
    }

    if (!data.isValid()) {
        fail("Invalid world entry data");
        return;
    }

    glm::vec3 canonical = core::coords::serverToCanonical(glm::vec3(data.x, data.y, data.z));
    const bool alreadyInWorld = (state == WorldState::IN_WORLD);
    const bool sameMap = alreadyInWorld && (currentMapId_ == data.mapId);
    const float dxCurrent = movementInfo.x - canonical.x;
    const float dyCurrent = movementInfo.y - canonical.y;
    const float dzCurrent = movementInfo.z - canonical.z;
    const float distSqCurrent = dxCurrent * dxCurrent + dyCurrent * dyCurrent + dzCurrent * dzCurrent;

    // Some realms emit a late duplicate LOGIN_VERIFY_WORLD after the client is already
    // in-world. Re-running full world-entry handling here can trigger an expensive
    // same-map reload/reset path and starve networking for tens of seconds.
    // The distance test alone is not enough while flying. A taxi carries the
    // player a long way from where the packet's position points, so a late
    // duplicate stops looking like a duplicate and is taken for a teleport -
    // and world entry puts the player back at the position it carries, which
    // is where they logged in. Any of these arriving mid-flight is a duplicate
    // whatever the distance says: the server moves a passenger along the
    // spline, not by sending them into the world again.
    const bool flying = isOnTaxiFlight();
    if (!initialWorldEntry && sameMap &&
        (flying || distSqCurrent <= (5.0f * 5.0f))) {
        LOG_INFO("Ignoring duplicate SMSG_LOGIN_VERIFY_WORLD while already in world: mapId=",
                 data.mapId, " dist=", std::sqrt(distSqCurrent),
                 flying ? " (on a taxi flight)" : "");
        return;
    }

    // Said at warning level when it happens in-world, because from here the
    // player is moved to the position this packet carries. A duplicate that
    // slips past the test above is indistinguishable, after the fact, from a
    // teleport nobody asked for - and one arriving in-world is what puts a
    // player back where they logged in.
    if (!initialWorldEntry) {
        LOG_WARNING("SMSG_LOGIN_VERIFY_WORLD in-world is being treated as a "
                    "teleport: mapId=", data.mapId, " sameMap=", sameMap,
                    " dist=", std::sqrt(distSqCurrent),
                    " onTaxi=", flying,
                    " - the player is about to be placed at (", data.x, ", ",
                    data.y, ", ", data.z, ")");
    }

    // Successfully entered the world (or teleported)
    currentMapId_ = data.mapId;
    setState(WorldState::IN_WORLD);
    if (socket) {
        socket->tracePacketsFor(std::chrono::seconds(12), "login_verify_world");
    }

    LOG_INFO("========================================");
    LOG_INFO("   SUCCESSFULLY ENTERED WORLD!");
    LOG_INFO("========================================");
    LOG_INFO("Map ID: ", data.mapId);
    LOG_INFO("Position: (", data.x, ", ", data.y, ", ", data.z, ")");
    LOG_INFO("Orientation: ", data.orientation, " radians");
    LOG_INFO("Player is now in the game world");

    // Initialize movement info with world entry position (server → canonical)
    LOG_DEBUG("LOGIN_VERIFY_WORLD: server=(", data.x, ", ", data.y, ", ", data.z,
             ") canonical=(", canonical.x, ", ", canonical.y, ", ", canonical.z, ") mapId=", data.mapId);
    movementInfo.x = canonical.x;
    movementInfo.y = canonical.y;
    movementInfo.z = canonical.z;
    movementInfo.orientation = core::coords::serverToCanonicalYaw(data.orientation);
    movementInfo.flags = 0;
    movementInfo.flags2 = 0;
    if (movementHandler_) {
        movementHandler_->resetMovementClock();
    }
    movementInfo.time = nextMovementTimestampMs();
    if (movementHandler_) {
        movementHandler_->setFalling(false);
        movementHandler_->setFallStartMs(0);
    }
    movementInfo.fallTime = 0;
    movementInfo.jumpVelocity = 0.0f;
    movementInfo.jumpSinAngle = 0.0f;
    movementInfo.jumpCosAngle = 0.0f;
    movementInfo.jumpXYSpeed = 0.0f;
    resurrectPending_ = false;
    resurrectRequestPending_ = false;
    selfResAvailable_ = false;
    onTaxiFlight_ = false;
    taxiMountActive_ = false;
    taxiActivatePending_ = false;
    taxiClientActive_ = false;
    taxiClientPath_.clear();
    // taxiRecoverPending_ is NOT cleared here - it must survive the general
    // state reset so the recovery check below can detect a mid-flight reconnect.
    taxiStartGrace_ = 0.0f;
    currentMountDisplayId_ = 0;
    vehicleId_ = 0;
    playerVehicleIds_.clear(); // 4.1512
    if (mountCallback_) {
        mountCallback_(0);
    }

    // Clear boss encounter unit slots and raid marks on world transfer
    if (socialHandler_) socialHandler_->resetTransferState();

    // Suppress area triggers on initial login - prevents exit portals from
    // immediately firing when spawning inside a dungeon/instance. Deeprun Tram
    // (map 369) needs a shorter window because exits are close to the spawn.
    const bool deeprunTram = data.mapId == 369;
    activeAreaTriggers_.clear();
    areaTriggerCheckTimer_ = deeprunTram ? -1.0f : -5.0f;
    areaTriggerSuppressFirst_ = true;
    areaTriggerCooldown_ = deeprunTram ? 1.5f : 10.0f;

    // Notify application to load terrain for this map/position (online mode)
    if (worldEntryCallback_) {
        worldEntryCallback_(data.mapId, data.x, data.y, data.z, initialWorldEntry);
    }

    // Send CMSG_SET_ACTIVE_MOVER on initial world entry and world transfers.
    if (playerGuid != 0 && socket) {
        auto activeMoverPacket = SetActiveMoverPacket::build(playerGuid);
        socket->send(activeMoverPacket);
        LOG_INFO("Sent CMSG_SET_ACTIVE_MOVER for player 0x", std::hex, playerGuid, std::dec);
    }
    // AC WorldSession::HandleBattlefieldStatusOpcode ("requested at login and on map change", reads nothing):
    // the status of the battleground the player stands in and of each queue slot, answered by the
    // SMSG_BATTLEFIELD_STATUS this client parses - so a queue or a running battleground survives a relog or a
    // loading screen on the external realm.
    if (socket && wireOpcode(Opcode::CMSG_BATTLEFIELD_STATUS) != 0xFFFF) {
        auto statusPacket = request::battlefieldStatus();
        socket->send(statusPacket);
    }

    // Immediately sync our position so the server doesn't keep stale coordinates
    // from a previous session or character. Without this, the server can think
    // the player is elsewhere and issue a corrective teleport.
    if (socket) {
        sendMovement(game::Opcode::MSG_MOVE_STOP);
        sendMovement(game::Opcode::MSG_MOVE_HEARTBEAT);
    }

    // Kick the first keepalive immediately on world entry. Classic-like realms
    // can close the session before our default 30s ping cadence fires.
    timeSinceLastPing = 0.0f;
    if (socket) {
        LOG_DEBUG("World entry keepalive: sending immediate ping after LOGIN_VERIFY_WORLD");
        sendPing();
    }

    // If we disconnected mid-taxi, attempt to recover to destination after login.
    if (taxiRecoverPending_ && taxiRecoverMapId_ == data.mapId) {
        float dx = movementInfo.x - taxiRecoverPos_.x;
        float dy = movementInfo.y - taxiRecoverPos_.y;
        float dz = movementInfo.z - taxiRecoverPos_.z;
        float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (dist > 5.0f) {
            // Keep pending until player entity exists; update() will apply.
            LOG_INFO("Taxi recovery pending: dist=", dist);
        } else {
            taxiRecoverPending_ = false;
        }
    }

    if (initialWorldEntry) {
        // Clear inspect caches on world entry to avoid showing stale data.
        inspectedPlayerAchievements_.clear();

        // Buyback mirror persists across vendor windows within a session but
        // must not leak into another character's session.
        if (inventoryHandler_) inventoryHandler_->clearBuybackState();

        // Reset talent initialization so the first SMSG_TALENTS_INFO after login
        // correctly sets the active spec (static locals don't reset across logins).
        if (spellHandler_) spellHandler_->resetTalentState();

        // Auto-join default chat channels only on first world entry.
        autoJoinDefaultChannels();

        // the Dungeon Finder's state at login: AC WorldSession::HandleLfgGetStatus (no payload) answers
        // SMSG_LFG_UPDATE_PLAYER / SMSG_LFG_UPDATE_PARTY with the queue the player (or party) is in. And the pet bar:
        // HandleRequestPetInfo (RequestPetInfo::Read, empty) resends SMSG_PET_SPELLS for the pet, possessed unit or
        // vehicle - the bar the interface draws once the pet is known.
        if (socket && wireOpcode(Opcode::CMSG_LFG_GET_STATUS) != 0xFFFF) {
            auto lfgPacket = request::lfgGetStatus();
            socket->send(lfgPacket);
        }
        if (socket && wireOpcode(Opcode::CMSG_REQUEST_PET_INFO) != 0xFFFF) {
            auto petPacket = request::requestPetInfo();
            socket->send(petPacket);
        }

        // whether mail is waiting: AzerothCore answers MSG_QUERY_NEXT_MAIL_TIME (MailHandler.cpp
        // HandleQueryNextMailTime, no payload read) with the unread count and senders the mailbox icon shows.
        if (socket) {
            const uint32_t wire = wireOpcode(Opcode::MSG_QUERY_NEXT_MAIL_TIME);
            if (wire != 0xFFFF) socket->send(wotlk_misc::buildEmpty(static_cast<uint16_t>(wire)));
        }

        // Auto-query guild info on login.
        const Character* activeChar = getActiveCharacter();
        if (activeChar && activeChar->hasGuild() && socket) {
            auto gqPacket = GuildQueryPacket::build(activeChar->guildId);
            socket->send(gqPacket);
            auto grPacket = GuildRosterPacket::build();
            socket->send(grPacket);
            LOG_INFO("Auto-queried guild info (guildId=", activeChar->guildId, ")");
        }
        // the questgiver marks of everything in view at world entry: CMSG_QUESTGIVER_STATUS_MULTIPLE_QUERY
        // (no payload; HandleQuestgiverStatusMultipleQuery -> Player::SendQuestGiverStatusMultiple, answered by the
        // SMSG_QUESTGIVER_STATUS_MULTIPLE this client already reads).
        if (socket && !localExploration_) {
            network::Packet marks = request::questgiverStatusMultipleQuery();
            socket->send(marks);
        }

        if (questHandler_) {
            questHandler_->pendingQuestAcceptTimeoutsRef().clear();
            questHandler_->pendingQuestAcceptNpcGuidsRef().clear();
        }
        pendingQuestQueryIds_.clear();
        pendingLoginQuestResync_ = true;
        pendingLoginQuestResyncTimeout_ = 10.0f;
        completedQuests_.clear();
        LOG_INFO("Queued quest log resync for login (from server quest slots)");

        // Request completed quest IDs when the expansion supports it. Classic-like
        // opcode tables do not define this packet, and sending 0xFFFF during world
        // entry can desync the early session handshake.
        if (socket) {
            const uint16_t queryCompletedWire = wireOpcode(Opcode::CMSG_QUERY_QUESTS_COMPLETED);
            if (queryCompletedWire != 0xFFFF) {
                network::Packet cqcPkt = request::queryQuestsCompleted();
                socket->send(cqcPkt);
                LOG_INFO("Sent CMSG_QUERY_QUESTS_COMPLETED");
            } else {
                LOG_INFO("Skipping CMSG_QUERY_QUESTS_COMPLETED: opcode not mapped for current expansion");
            }
        }

        // Auto-request played time on login so the character Stats tab is
        // populated immediately without requiring /played.
        if (socket) {
            auto ptPkt = RequestPlayedTimePacket::build(false);  // false = don't show in chat
            socket->send(ptPkt);
            LOG_INFO("Auto-requested played time on login");
        }
    }

    // Pre-load DBC name caches during world entry so the first packet that
    // needs spell/title/achievement data doesn't stall mid-gameplay (the
    // Spell.dbc cache alone is ~170ms on a cold load).
    if (initialWorldEntry) {
        preloadDBCCaches();
        // Asked once, read all session: the reply carries how long until the
        // daily quests reset, which is the only place that figure comes from.
        // Silently - the announcement belongs to /time.
        queryServerTime(false);
    }

    // Fire PLAYER_ENTERING_WORLD - THE most important event for addon initialization.
    // Fires on initial login, teleports, instance transitions, and zone changes.
    if (addonEventCallback_) {
        fireAddonEvent("PLAYER_ENTERING_WORLD", {initialWorldEntry ? "1" : "0"});
        // FrameXML arranges itself from this event, so the interface diagnostics
        // wait for it rather than describing a layout nobody ever sees.
        ui::frameXmlNoteWorldEntry();
        // Also fire ZONE_CHANGED_NEW_AREA and UPDATE_WORLD_STATES so map/BG addons refresh
        fireAddonEvent("ZONE_CHANGED_NEW_AREA", {});
        fireAddonEvent("UPDATE_WORLD_STATES", {});
        // Entering a battleground, told apart by the map itself rather than by
        // anything the server says about it - BattlemasterList.dbc names the
        // maps and this client already reads it for the queue list.
        //
        // The battleground frame answers this by filtering chat: a battleground
        // announces every player joining and leaving, and the filter collapses
        // that into one line that counts them. Without the event the filter is
        // never installed and all of it goes to the chat window one at a time.
        if (isBattlegroundMap(getCurrentMapId())) {
            fireAddonEvent("PLAYER_ENTERING_BATTLEGROUND", {});
        }
        // The currencies are known now - CurrencyTypes.dbc is read on demand
        // and the amounts are item stacks that have just arrived with the
        // inventory. The main bar builds its token frame on this and had no
        // reason to, so the frame stayed empty however much was held.
        //
        // One event, not two: KNOWN_CURRENCY_TYPES_UPDATE and
        // CURRENCY_DISPLAY_UPDATE share a branch there, and the branch rebuilds
        // the whole row either way.
        fireAddonEvent("KNOWN_CURRENCY_TYPES_UPDATE", {});
        // PLAYER_LOGIN fires only on initial login (not teleports)
        if (initialWorldEntry) {
            fireAddonEvent("PLAYER_LOGIN", {});
        }

        // The player's own values, said again now.
        //
        // Every UNIT_ event this client sends is a change notice: it fires when
        // an update block carries a different number. That is right for keeping
        // a frame current and useless for filling one in, because a frame built
        // before the player existed has missed every one of them and nothing
        // will change health or level just because someone is looking. The
        // original interface fills its unit frames on PLAYER_ENTERING_WORLD for
        // exactly this reason, and it reads the current values rather than the
        // event's - so the event alone is enough, and this is where it belongs.
        for (const char* what : {"UNIT_HEALTH", "UNIT_MAXHEALTH", "UNIT_LEVEL",
                                 "UNIT_DISPLAYPOWER", "UNIT_MANA", "UNIT_MAXMANA",
                                 "UNIT_RAGE", "UNIT_MAXRAGE", "UNIT_ENERGY",
                                 "UNIT_MAXENERGY", "UNIT_FOCUS", "UNIT_MAXFOCUS",
                                 "UNIT_NAME_UPDATE", "UNIT_FACTION"}) {
            fireAddonEvent(what, {"player"});
        }
        fireAddonEvent("PLAYER_XP_UPDATE", {"player"});
        // Dead on arrival, said now.
        //
        // Logging in as a corpse is the one time death is not a transition the
        // client watches happen - it is the state the player already has when
        // the world loads, so no health-drop and no flag-flip fires PLAYER_DEAD
        // and the interface never puts up the release-spirit popup. The player
        // sits dead, unable to act, until the server tires of waiting and
        // pulls them to the graveyard. Same reason every UNIT_ value above is
        // re-sent here: a frame built after the fact has missed the event that
        // would have filled it in.
        if (isPlayerDead()) {
            fireAddonEvent("PLAYER_DEAD", {});
        }
        // The durability warnings hide themselves when nothing is damaged, and
        // this is the event that asks them to look. Without it the frame keeps
        // the state its XML was written with, which is shown.
        fireAddonEvent("UPDATE_INVENTORY_ALERTS", {});
        fireAddonEvent("UPDATE_INVENTORY_DURABILITY", {});
    }
}

void GameHandler::handleClientCacheVersion(network::Packet& packet) {
    uint32_t version = 0;   // 4.1892 parseUInt32Notice (AzerothCore 4e80596 WorldSession::SendClientCacheVersion)
    if (!parseUInt32Notice(packet, version)) {
        LOG_WARNING("SMSG_CLIENTCACHE_VERSION too short: ", packet.getSize(), " bytes");
        return;
    }

    LOG_INFO("SMSG_CLIENTCACHE_VERSION: ", version);
}

void GameHandler::handleTutorialFlags(network::Packet& packet) {
    // AC WorldSession::SendTutorialsData: eight uint32 words (parseTutorialFlags).
    std::array<uint32_t, 8> flags{};
    if (!parseTutorialFlags(packet, flags)) {
        LOG_WARNING("SMSG_TUTORIAL_FLAGS too short: ", packet.getSize(), " bytes");
        return;
    }

    LOG_INFO("SMSG_TUTORIAL_FLAGS: [",
             flags[0], ", ", flags[1], ", ", flags[2], ", ", flags[3], ", ",
             flags[4], ", ", flags[5], ", ", flags[6], ", ", flags[7], "]");
    // applied to the client's tutorial store: IsTutorialFlagged and the browse buttons read these bits on the
    // external realm (Player::SendTutorialsData's eight words, bit id % 32 of word id / 32).
    serverTutorialFlags_ = flags;
    hasServerTutorialFlags_ = true;
}

void GameHandler::handleAccountDataTimes(network::Packet& packet) {
    LOG_DEBUG("Handling SMSG_ACCOUNT_DATA_TIMES");

    AccountDataTimesData data;
    if (!AccountDataTimesParser::parse(packet, data)) {
        LOG_WARNING("Failed to parse SMSG_ACCOUNT_DATA_TIMES");
        return;
    }

    LOG_DEBUG("Account data times received (server time: ", data.serverTime, ")");
    // the reference client compares each announced slot with its own copy and asks for the newer ones
    // (CMSG_REQUEST_ACCOUNT_DATA, WorldSession::HandleRequestAccountData answers SMSG_UPDATE_ACCOUNT_DATA).
    // A slot the server never wrote (time 0) has nothing to send.
    for (uint32_t slot = 0; slot < kAccountDataSlots; ++slot) {
        if ((data.mask & (1u << slot)) == 0) continue;
        loadAccountDataCache(slot); // 4.1497 the WTF cache's copy and time, so only a newer server copy is fetched
        serverAccountDataTimes_[slot] = data.accountDataTimes[slot];
        if (!data.accountDataTimes[slot] || data.accountDataTimes[slot] <= accountData_[slot].time) continue;
        if (!socket) continue;
        network::Packet request(wireOpcode(Opcode::CMSG_REQUEST_ACCOUNT_DATA));
        request.writeUInt32(slot);
        socket->send(request);
        LOG_DEBUG("CMSG_REQUEST_ACCOUNT_DATA slot ", slot, " (server ", data.accountDataTimes[slot],
                  ", local ", accountData_[slot].time, ")");
    }
}

// uint64 player guid, uint32 type, uint32 unix time, uint32 decompressed size, zlib bytes
// (WorldSession::HandleRequestAccountData). Size 0 is an empty slot.
void GameHandler::handleUpdateAccountData(network::Packet& packet) {
    if (!packet.hasRemaining(8 + 4 + 4 + 4)) { packet.skipAll(); return; }
    packet.readUInt64();
    const uint32_t type = packet.readUInt32();
    const uint32_t time = packet.readUInt32();
    const uint32_t size = packet.readUInt32();
    if (type >= kAccountDataSlots || size > 0xFFFF) { packet.skipAll(); return; } // the server's own limits
    std::string text;
    if (size) {
        const auto& bytes = packet.getData();
        const size_t at = packet.getReadPos();
        if (at >= bytes.size()) { packet.skipAll(); return; }
        text.resize(size);
        uLongf realSize = size;
        if (uncompress(reinterpret_cast<Bytef*>(text.data()), &realSize, bytes.data() + at,
                       static_cast<uLong>(bytes.size() - at)) != Z_OK || realSize != size) {
            LOG_WARNING("SMSG_UPDATE_ACCOUNT_DATA: slot ", type, " did not decompress; keeping the previous copy");
            packet.skipAll();
            return;
        }
    }
    packet.skipAll();
    auto& slot = accountData_[type];
    slot.time = time; slot.data = std::move(text); slot.loaded = true; slot.uploadPending = false;
    LOG_INFO("SMSG_UPDATE_ACCOUNT_DATA: slot ", type, " (", size, " bytes, time ", time, ")");
    // what the reference client does with a newer copy: written to its WTF cache, then applied - macros
    // here, the bindings and CVar slots by the Lua layer on the revision change (UPDATE_BINDINGS redraws the
    // keys printed on the buttons, which is also what makes the Lua layer re-read the bindings).
    // A slot this client queued an upload for keeps the local text: ours is the newer one.
    if (accountDataQueuedMask_ & (1u << type)) return;
    writeAccountDataCache(type);
    ++accountDataRevision_[type];
    if (type == account_data::GlobalMacros || type == account_data::CharacterMacros) applyAccountMacros(type);
    else if (type == account_data::GlobalBindings || type == account_data::CharacterBindings) fireAddonEvent("UPDATE_BINDINGS", {});
    else if (type == account_data::GlobalConfig || type == account_data::CharacterConfig) fireAddonEvent("CVAR_UPDATE", {});
}

bool GameHandler::uploadAccountData(uint32_t type, const std::string& text, uint32_t unixTime) {
    if (type >= kAccountDataSlots || text.size() > 0xFFFF || !socket) return false;
    // WorldSession::HandleUpdateAccountData: uint32 type, uint32 time, uint32 decompressed size, then the zlib
    // stream; size 0 erases the slot and carries no stream.
    network::Packet packet(wireOpcode(Opcode::CMSG_UPDATE_ACCOUNT_DATA));
    packet.writeUInt32(type);
    packet.writeUInt32(unixTime);
    packet.writeUInt32(static_cast<uint32_t>(text.size()));
    if (!text.empty()) {
        uLongf bound = compressBound(static_cast<uLong>(text.size()));
        std::vector<uint8_t> out(bound);
        if (compress(out.data(), &bound, reinterpret_cast<const Bytef*>(text.data()),
                     static_cast<uLong>(text.size())) != Z_OK) return false;
        out.resize(bound);
        packet.writeBytes(out.data(), out.size());
    }
    socket->send(packet);
    auto& slot = accountData_[type];
    slot.time = unixTime; slot.data = text; slot.loaded = true; slot.uploadPending = true;
    writeAccountDataCache(type); // 4.1497
    return true;
}

// WTF/Account/<ACCOUNT>/<file> for the account-wide slots, WTF/Account/<ACCOUNT>/<character>/<file> for the
// per-character ones (the reference client puts the realm name between the two; this client keys characters by
// name alone, as its character config does). The slot's time rides in a ".time" file beside it.
std::string GameHandler::accountDataCachePath(uint32_t type) const {
    std::string account = accountName.empty() ? std::string("DEFAULT") : accountName;
    for (char& c : account) if (c == '/' || c == '\\' || c == '.') c = '_';
    std::string dir = core::getConfigRoot() + "/WTF/Account/" + account;
    if (account_data::perCharacter(type)) {
        const Character* ch = getActiveCharacter();
        if (!ch || ch->name.empty()) return {};
        dir += "/" + ch->name;
    }
    return dir + "/" + account_data::cacheFileName(type);
}

void GameHandler::loadAccountDataCache(uint32_t type) {
    if (type >= kAccountDataSlots || accountData_[type].loaded) return;
    const std::string path = accountDataCachePath(type);
    if (path.empty()) return;
    std::ifstream in(path, std::ios::binary);
    if (!in) return;
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    uint32_t time = 0;
    if (std::ifstream t(path + ".time"); t) t >> time;
    accountData_[type].data = std::move(text);
    accountData_[type].time = time;
}

void GameHandler::writeAccountDataCache(uint32_t type) const {
    if (type >= kAccountDataSlots) return;
    const std::string path = accountDataCachePath(type);
    if (path.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    if (std::ofstream out(path, std::ios::binary | std::ios::trunc); out) out << accountData_[type].data;
    if (std::ofstream t(path + ".time", std::ios::trunc); t) t << accountData_[type].time << "\n";
}

// macros-cache.txt into the macro store: the half the slot owns (1-36 account wide, 37-54 per character,
// GetNumMacros' split) is replaced by the cache's macros in their order.
void GameHandler::applyAccountMacros(uint32_t type) {
    const bool perChar = type == account_data::CharacterMacros;
    const uint32_t first = perChar ? 37u : 1u, last = perChar ? 54u : 36u;
    const auto parsed = account_data::parseMacros(accountData_[type].data);
    for (uint32_t id = first; id <= last; ++id) { macros_.erase(id); macroNames_.erase(id); macroIcons_.erase(id); }
    uint32_t id = first;
    for (const auto& m : parsed) {
        if (id > last) break;
        if (m.body.empty()) continue;
        macros_[id] = m.body;
        if (!m.name.empty()) macroNames_[id] = m.name;
        const std::string icon = account_data::iconPathOf(m.icon);
        if (!icon.empty()) macroIcons_[id] = icon;
        ++id;
    }
    saveCharacterConfig();
    fireAddonEvent("UPDATE_MACROS", {});
}

std::string GameHandler::serializeMacroSlot(uint32_t type) const {
    const bool perChar = type == account_data::CharacterMacros;
    const uint32_t first = perChar ? 37u : 1u, last = perChar ? 54u : 36u;
    std::vector<account_data::Macro> out;
    for (uint32_t id : getMacroIds()) {
        if (id < first || id > last) continue;
        account_data::Macro m;
        m.id = id; m.name = getMacroName(id); m.body = getMacroText(id);
        m.icon = account_data::iconFileOf(getMacroIcon(id));
        if (m.icon.empty()) m.icon = "INV_Misc_QuestionMark";
        out.push_back(std::move(m));
    }
    return account_data::writeMacros(out);
}

void GameHandler::queueAccountDataUpload(uint32_t type, std::string text) {
    if (type >= kAccountDataSlots || !externalAccountDataSync()) return;
    if (accountData_[type].loaded && accountData_[type].data == text && !(accountDataQueuedMask_ & (1u << type))) return;
    accountDataQueued_[type] = std::move(text);
    accountDataQueuedAge_[type] = 0.0f;
    accountDataQueuedMask_ |= 1u << type;
}

void GameHandler::flushAccountDataUploads(float deltaTime) {
    if (!accountDataQueuedMask_) return;
    if (!externalAccountDataSync()) { accountDataQueuedMask_ = 0; return; }
    for (uint32_t type = 0; type < kAccountDataSlots; ++type) {
        if (!(accountDataQueuedMask_ & (1u << type))) continue;
        accountDataQueuedAge_[type] += deltaTime;
        if (accountDataQueuedAge_[type] < 2.0f) continue;
        accountDataQueuedMask_ &= ~(1u << type);
        uploadAccountData(type, accountDataQueued_[type], static_cast<uint32_t>(std::time(nullptr)));
        accountDataQueued_[type].clear();
    }
}

void GameHandler::registerExternalSyncHandlers() {
    dispatchTable_[Opcode::SMSG_UPDATE_ACCOUNT_DATA] = [this](network::Packet& packet) { handleUpdateAccountData(packet); };
    // uint32 type, uint32 0 (HandleUpdateAccountData): the upload is stored.
    dispatchTable_[Opcode::SMSG_UPDATE_ACCOUNT_DATA_COMPLETE] = [this](network::Packet& packet) {
        if (packet.hasRemaining(4)) {
            const uint32_t type = packet.readUInt32();
            if (type < kAccountDataSlots) accountData_[type].uploadPending = false;
        }
        packet.skipAll();
    };
    // uint32 hasBeenSaved, then one SMSG_UPDATE_LAST_INSTANCE (uint32 map) per permanent bind
    // (Player::SendSavedInstances). The raid info panel reads them on UPDATE_INSTANCE_INFO.
    dispatchTable_[Opcode::SMSG_UPDATE_INSTANCE_OWNERSHIP] = [this](network::Packet& packet) {
        if (packet.hasRemaining(4)) {
            instanceOwnershipSaved_ = packet.readUInt32() != 0;
            savedInstanceMaps_.clear();
            fireAddonEvent("UPDATE_INSTANCE_INFO", {});
        }
        packet.skipAll();
    };
    dispatchTable_[Opcode::SMSG_UPDATE_LAST_INSTANCE] = [this](network::Packet& packet) {
        if (packet.hasRemaining(4)) {
            const uint32_t map = packet.readUInt32();
            if (std::find(savedInstanceMaps_.begin(), savedInstanceMaps_.end(), map) == savedInstanceMaps_.end())
                savedInstanceMaps_.push_back(map);
            fireAddonEvent("UPDATE_INSTANCE_INFO", {});
        }
        packet.skipAll();
    };
    // packed now, uint32 map, uint32 difficulty, uint32 seconds left before (unused here), uint32 seconds left
    // (AC WorldSession::SendCalendarRaidLockoutUpdated, read by parseCalendarRaidLockoutUpdated): one lockout of
    // the calendar changed.
    dispatchTable_[Opcode::SMSG_CALENDAR_RAID_LOCKOUT_UPDATED] = [this](network::Packet& packet) {
        CalendarLockoutUpdate u;
        if (!parseCalendarRaidLockoutUpdated(packet, u)) { packet.skipAll(); return; }
        const uint32_t map = u.mapId;
        const uint32_t difficulty = u.difficulty;
        const uint32_t remaining = u.newSeconds;
        auto& locks = calendarData_.lockouts;
        auto it = std::find_if(locks.begin(), locks.end(), [&](const CalendarRaidLockout& l) {
            return l.mapId == map && l.difficulty == difficulty; });
        if (it == locks.end()) { CalendarRaidLockout lock; lock.mapId = map; lock.difficulty = difficulty; locks.push_back(lock); it = std::prev(locks.end()); }
        it->secondsRemaining = remaining;
        fireAddonEvent("CALENDAR_UPDATE_EVENT_LIST", {});
        packet.skipAll();
    };
    // Group::SendLooter: uint64 corpse, packed master looter (or uint8 0), packed round-robin looter (or uint8 0);
    // Unit::Kill sends uint64 corpse, uint8 0, uint8 0 when there is no group looter.
    dispatchTable_[Opcode::SMSG_LOOT_LIST] = [this](network::Packet& packet) {
        if (!packet.hasRemaining(8 + 1)) { packet.skipAll(); return; }
        const uint64_t corpse = packet.readUInt64();
        CorpseLooters looters;
        if (packet.hasFullPackedGuid()) looters.masterLooter = packet.readPackedGuid();
        if (packet.hasFullPackedGuid()) looters.roundRobinLooter = packet.readPackedGuid();
        if (looters.masterLooter || looters.roundRobinLooter) corpseLooters_[corpse] = looters;
        else corpseLooters_.erase(corpse);
        if (corpseLooters_.size() > 512) corpseLooters_.clear(); // corpses come and go; never grows without bound
        packet.skipAll();
    };
    // packed vehicle/pet guid, packed target guid, uint8 points (Unit::AddComboPoints for a unit moved by a player).
    dispatchTable_[Opcode::SMSG_PET_UPDATE_COMBO_POINTS] = [this](network::Packet& packet) {
        if (!packet.hasFullPackedGuid()) { packet.skipAll(); return; }
        packet.readPackedGuid();
        if (!packet.hasFullPackedGuid()) { packet.skipAll(); return; }
        const uint64_t target = packet.readPackedGuid();
        if (!packet.hasRemaining(1)) { packet.skipAll(); return; }
        vehicleComboPoints_ = packet.readUInt8();
        vehicleComboTarget_ = target;
        fireAddonEvent("UNIT_COMBO_POINTS", {"vehicle"});
        packet.skipAll();
    };
    // uint8 2 (complaint system), uint8 voice chat enabled (CharacterHandler on login).
    dispatchTable_[Opcode::SMSG_FEATURE_SYSTEM_STATUS] = [this](network::Packet& packet) {
        if (packet.hasRemaining(2)) {
            complaintSystemStatus_ = packet.readUInt8();
            voiceChatEnabledByServer_ = packet.readUInt8() != 0;
        }
        packet.skipAll();
        // the client's answer to the feature status: its voice and microphone state
        // (AC HandleVoiceSessionEnableOpcode reads two uint8). This client has no voice chat, so both are off.
        if (socket) {
            network::Packet voice = request::voiceSessionEnable(false, false);
            socket->send(voice);
        }
    };
    // four floats (QueryHandler HandleCorpseMapPositionQuery: AC always answers zeros).
    dispatchTable_[Opcode::SMSG_CORPSE_MAP_POSITION_QUERY_RESPONSE] = [this](network::Packet& packet) {
        if (packet.hasRemaining(16)) {
            for (float& v : corpseMapPosition_) v = packet.readFloat();
            corpseMapPositionKnown_ = corpseMapPosition_[0] != 0.f || corpseMapPosition_[1] != 0.f || corpseMapPosition_[2] != 0.f;
        }
        packet.skipAll();
    };
    // uint32 count (AuctionHouseHandler HandleAuctionListPendingSales; AC sends no rows).
    dispatchTable_[Opcode::SMSG_AUCTION_LIST_PENDING_SALES] = [this](network::Packet& packet) {
        if (packet.hasRemaining(4)) auctionPendingSales_ = packet.readUInt32();
        packet.skipAll();
    };
    // uint64 guid (Object::DestroyForPlayer for an arena opponent). The external path has no arena opponent
    // frames yet (no arenaN unit tokens), so this is read and logged only; SMSG_DESTROY_OBJECT that follows it
    // removes the unit itself.
    dispatchTable_[Opcode::SMSG_ARENA_UNIT_DESTROYED] = [this](network::Packet& packet) {
        if (packet.hasRemaining(8)) {
            const uint64_t guid = packet.readUInt64();
            LOG_DEBUG("SMSG_ARENA_UNIT_DESTROYED: 0x", std::hex, guid, std::dec);
            arenaUnitDestroyed(guid);   // 4.1895 ARENA_OPPONENT_UPDATE(arenaN, "destroyed")
        }
        packet.skipAll();
    };
}

void GameHandler::handleMotd(network::Packet& packet) {
    if (chatHandler_) chatHandler_->handleMotd(packet);
}

void GameHandler::handleNotification(network::Packet& packet) {
    // SMSG_NOTIFICATION: one cstring (AC AutobroadcastMgr / cs_message: data << message), parseStringNotice.
    std::string message;
    (void)parseStringNotice(packet, message);
    if (!message.empty()) {
        LOG_INFO("Server notification: ", message);
        addSystemChatMessage(message);
        // AzerothCore sends it as an "on-screen notification" (cs_message.cpp:99/115, ChatHandler::SendNotification
        // one packet a line, the autobroadcasts). On screen is UIErrorsFrame, and of its three events SYSMSG is the one
        // that carries the text with its colour and no other client source: UIErrorsFrame.lua:10
        // AddMessage(arg1, arg2, arg3, arg4). Yellow, the colour of the frame's UI_INFO_MESSAGE line.
        fireAddonEvent("SYSMSG", {message, "1.0", "1.0", "0.0"});
    }
}

void GameHandler::sendPing() {
    if (state != WorldState::IN_WORLD) {
        return;
    }

    // Increment sequence number
    pingSequence++;

    LOG_DEBUG("Sending CMSG_PING: sequence=", pingSequence,
              " latencyHintMs=", lastLatency);

    // Record send time for RTT measurement
    pingTimestamp_ = std::chrono::steady_clock::now();

    // Build and send ping packet
    auto packet = PingPacket::build(pingSequence, lastLatency);
    socket->send(packet);
}

void GameHandler::sendRequestVehicleExit() {
    if(localExploration_) {
        if(auto* realm=localServiceRealm())realm->exitVehicle();
        return;
    }
    if (state != WorldState::IN_WORLD || vehicleId_ == 0) return;
    // a vehicle the player controls (the server handed it control: SMSG_CLIENT_CONTROL_UPDATE for the
    // vehicle) is left with CMSG_DISMISS_CONTROLLED_VEHICLE - PackedGuid of the vehicle mover + its movement info;
    // AzerothCore's HandleDismissControlledVehicle processes that movement and calls ExitVehicle. A passenger seat
    // keeps CMSG_REQUEST_VEHICLE_EXIT. Deviation: the vehicle's movement info is the player's own movement state.
    if (movementHandler_ && movementHandler_->activeMoverGuid() != 0 &&
        wireOpcode(Opcode::CMSG_DISMISS_CONTROLLED_VEHICLE) != 0xFFFF) {
        movementHandler_->sendMovementFor(Opcode::CMSG_DISMISS_CONTROLLED_VEHICLE, movementHandler_->activeMoverGuid());
        vehicleId_ = 0;
        return;
    }
    // CMSG_REQUEST_VEHICLE_EXIT has no payload - opcode only
    network::Packet pkt(wireOpcode(Opcode::CMSG_REQUEST_VEHICLE_EXIT));
    socket->send(pkt);
    vehicleId_ = 0;  // Optimistically clear; server will confirm via SMSG_PLAYER_VEHICLE_DATA(0)
}

const std::vector<GameHandler::EquipmentSetInfo>& GameHandler::getEquipmentSets() const {
    if (inventoryHandler_) return inventoryHandler_->getEquipmentSets();
    static const std::vector<EquipmentSetInfo> empty;
    return empty;
}

const std::array<uint64_t, 19>* GameHandler::getEquipmentSetItems(uint32_t setId) const {
    return inventoryHandler_ ? inventoryHandler_->getEquipmentSetItems(setId) : nullptr;
}

uint32_t GameHandler::getEquipmentSetIgnoreMask(uint32_t setId) const {
    return inventoryHandler_ ? inventoryHandler_->getEquipmentSetIgnoreMask(setId) : 0u;
}

// Trade state delegation to InventoryHandler (which owns the canonical trade state)
GameHandler::TradeStatus GameHandler::getTradeStatus() const {
    if(localExploration_){auto* r=localAuctionRealm_?localAuctionRealm_():nullptr;
        if(!r || !r->ready() || !r->localPlayer())return TradeStatus::None;
        const auto& t=r->tradeView();const auto side=t.side(r->localPlayer()->guid);
        if(side<0)return TradeStatus::None;
        if(t.state==1 && side==1)return TradeStatus::PendingIncoming;
        if(t.state==2)return t.accepted[side]?TradeStatus::Accepted:TradeStatus::Open;
        return t.state==3?TradeStatus::Complete:TradeStatus::None;
    }
    if (inventoryHandler_) return static_cast<TradeStatus>(inventoryHandler_->getTradeStatus());
    return tradeStatus_;
}
bool GameHandler::hasPendingTradeRequest() const {
    if(localExploration_)return getTradeStatus()==TradeStatus::PendingIncoming;
    return inventoryHandler_ ? inventoryHandler_->hasPendingTradeRequest() : false;
}
bool GameHandler::isTradeOpen() const {
    if(localExploration_){const auto status=getTradeStatus();return status==TradeStatus::Open || status==TradeStatus::Accepted;}
    return inventoryHandler_ ? inventoryHandler_->isTradeOpen() : false;
}
const std::string& GameHandler::getTradePeerName() const {
    if(localExploration_){auto* r=localAuctionRealm_?localAuctionRealm_():nullptr;static const std::string empty;
        if(!r || !r->ready() || !r->localPlayer())return empty;
        const auto& t=r->tradeView();const auto side=t.side(r->localPlayer()->guid);return side<0?empty:t.names[1-side];}
    if (inventoryHandler_) return inventoryHandler_->getTradePeerName();
    return tradePeerName_;
}
const std::array<GameHandler::TradeSlot, GameHandler::TRADE_SLOT_COUNT>& GameHandler::getMyTradeSlots() const {
    if(localExploration_){static std::array<TradeSlot,TRADE_SLOT_COUNT> slots;slots={};
        auto* r=localAuctionRealm_?localAuctionRealm_():nullptr;if(!r || !r->ready() || !r->localPlayer())return slots;
        const auto& t=r->tradeView();const auto own=t.side(r->localPlayer()->guid);if(own<0 || t.state!=2)return slots;
        for(unsigned i=0;i<6;++i){const auto& item=t.items[own][i];auto& slot=slots[i];
            slot.itemId=item.item;slot.stackCount=item.count;slot.occupied=item.item!=0;slot.bag=0;slot.bagSlot=item.bag;
            if(const auto* def=r->content().item(item.item))slot.displayId=def->displayId;
        }return slots;
    }
    if (inventoryHandler_) {
        // Convert InventoryHandler::TradeSlot → GameHandler::TradeSlot (different struct layouts)
        static std::array<TradeSlot, TRADE_SLOT_COUNT> converted{};
        const auto& src = inventoryHandler_->getMyTradeSlots();
        for (size_t i = 0; i < TRADE_SLOT_COUNT; i++) {
            converted[i].itemId = src[i].itemId;
            converted[i].displayId = src[i].displayId;
            converted[i].stackCount = src[i].stackCount;
            converted[i].itemGuid = src[i].itemGuid;
            converted[i].occupied = (src[i].itemId != 0);
        }
        return converted;
    }
    return myTradeSlots_;
}
const std::array<GameHandler::TradeSlot, GameHandler::TRADE_SLOT_COUNT>& GameHandler::getPeerTradeSlots() const {
    if(localExploration_){static std::array<TradeSlot,TRADE_SLOT_COUNT> slots;slots={};
        auto* r=localAuctionRealm_?localAuctionRealm_():nullptr;if(!r || !r->ready() || !r->localPlayer())return slots;
        const auto& t=r->tradeView();const auto own=t.side(r->localPlayer()->guid);if(own<0 || t.state!=2)return slots;
        for(unsigned i=0;i<6;++i){const auto& item=t.items[1-own][i];auto& slot=slots[i];
            slot.itemId=item.item;slot.stackCount=item.count;slot.occupied=item.item!=0;slot.bag=0;slot.bagSlot=item.bag;
            if(const auto* def=r->content().item(item.item))slot.displayId=def->displayId;
        }return slots;
    }
    if (inventoryHandler_) {
        static std::array<TradeSlot, TRADE_SLOT_COUNT> converted{};
        const auto& src = inventoryHandler_->getPeerTradeSlots();
        for (size_t i = 0; i < TRADE_SLOT_COUNT; i++) {
            converted[i].itemId = src[i].itemId;
            converted[i].displayId = src[i].displayId;
            converted[i].stackCount = src[i].stackCount;
            converted[i].itemGuid = src[i].itemGuid;
            converted[i].occupied = (src[i].itemId != 0);
        }
        return converted;
    }
    return peerTradeSlots_;
}
uint64_t GameHandler::getMyTradeGold() const {
    if(localExploration_){auto* r=localAuctionRealm_?localAuctionRealm_():nullptr;if(!r || !r->ready() || !r->localPlayer())return 0;
        const auto& t=r->tradeView();const auto own=t.side(r->localPlayer()->guid);return own<0 || t.state!=2?0:t.money[own];}
    return inventoryHandler_ ? inventoryHandler_->getMyTradeGold() : myTradeGold_;
}
uint64_t GameHandler::getPeerTradeGold() const {
    if(localExploration_){auto* r=localAuctionRealm_?localAuctionRealm_():nullptr;if(!r || !r->ready() || !r->localPlayer())return 0;
        const auto& t=r->tradeView();const auto own=t.side(r->localPlayer()->guid);return own<0 || t.state!=2?0:t.money[1-own];}
    return inventoryHandler_ ? inventoryHandler_->getPeerTradeGold() : peerTradeGold_;
}

bool GameHandler::supportsEquipmentSets() const {
    return inventoryHandler_ && inventoryHandler_->supportsEquipmentSets();
}

void GameHandler::useEquipmentSet(uint32_t setId) {
    if (inventoryHandler_) inventoryHandler_->useEquipmentSet(setId);
}

void GameHandler::saveEquipmentSet(const std::string& name, const std::string& iconName,
                                    uint64_t existingGuid, uint32_t setIndex) {
    if (inventoryHandler_) inventoryHandler_->saveEquipmentSet(name, iconName, existingGuid, setIndex);
}

void GameHandler::deleteEquipmentSet(uint64_t setGuid) {
    if (inventoryHandler_) inventoryHandler_->deleteEquipmentSet(setGuid);
}

// --- Inventory state delegation (canonical state lives in InventoryHandler) ---

// Item text
bool GameHandler::isItemTextOpen() const {
    return inventoryHandler_ ? inventoryHandler_->isItemTextOpen() : itemTextOpen_;
}
const std::string& GameHandler::getItemText() const {
    if (inventoryHandler_) return inventoryHandler_->getItemText();
    return itemText_;
}
void GameHandler::closeItemText() {
    if (inventoryHandler_) inventoryHandler_->closeItemText();
    else itemTextOpen_ = false;
}

// Loot
bool GameHandler::isLootWindowOpen() const {
    return inventoryHandler_ ? inventoryHandler_->isLootWindowOpen() : lootWindowOpen;
}
const LootResponseData& GameHandler::getCurrentLoot() const {
    if (inventoryHandler_) return inventoryHandler_->getCurrentLoot();
    return currentLoot;
}
const LootResponseData& GameHandler::getLootLayout() const {
    return inventoryHandler_ ? inventoryHandler_->getLootLayout() : currentLoot;
}
void GameHandler::setAutoLoot(bool enabled) {
    if (inventoryHandler_) inventoryHandler_->setAutoLoot(enabled);
    else autoLoot_ = enabled;
}
bool GameHandler::isAutoLoot() const {
    return inventoryHandler_ ? inventoryHandler_->isAutoLoot() : autoLoot_;
}
void GameHandler::setAutoSellGrey(bool enabled) {
    if (inventoryHandler_) inventoryHandler_->setAutoSellGrey(enabled);
    else autoSellGrey_ = enabled;
}
bool GameHandler::isAutoSellGrey() const {
    return inventoryHandler_ ? inventoryHandler_->isAutoSellGrey() : autoSellGrey_;
}
void GameHandler::setAutoRepair(bool enabled) {
    if (inventoryHandler_) inventoryHandler_->setAutoRepair(enabled);
    else autoRepair_ = enabled;
}
bool GameHandler::isAutoRepair() const {
    return inventoryHandler_ ? inventoryHandler_->isAutoRepair() : autoRepair_;
}
const std::vector<uint64_t>& GameHandler::getMasterLootCandidates() const {
    if (inventoryHandler_) return inventoryHandler_->getMasterLootCandidates();
    return masterLootCandidates_;
}
bool GameHandler::hasMasterLootCandidates() const {
    return inventoryHandler_ ? inventoryHandler_->hasMasterLootCandidates() : !masterLootCandidates_.empty();
}
const LootRollEntry* GameHandler::getLootRoll(int rollId) const {
    return inventoryHandler_ ? inventoryHandler_->getLootRoll(rollId) : nullptr;
}

// Vendor
bool GameHandler::isVendorWindowOpen() const {
    return inventoryHandler_ ? inventoryHandler_->isVendorWindowOpen() : vendorWindowOpen;
}
const ListInventoryData& GameHandler::getVendorItems() const {
    if (inventoryHandler_) return inventoryHandler_->getVendorItems();
    return currentVendorItems;
}
void GameHandler::setVendorCanRepair(bool v) {
    if (inventoryHandler_) inventoryHandler_->setVendorCanRepair(v);
    else currentVendorItems.canRepair = v;
}
const std::deque<GameHandler::BuybackItem>& GameHandler::getBuybackItems() const {
    if (inventoryHandler_) {
        // Layout-identical structs (InventoryHandler::BuybackItem == GameHandler::BuybackItem)
        return reinterpret_cast<const std::deque<BuybackItem>&>(inventoryHandler_->getBuybackItems());
    }
    return buybackItems_;
}
uint64_t GameHandler::getVendorGuid() const {
    if (inventoryHandler_) return inventoryHandler_->getVendorGuid();
    return currentVendorItems.vendorGuid;
}

// Mail
bool GameHandler::isSocketingOpen() const {
    return inventoryHandler_ && inventoryHandler_->getSocketSession().open;
}

uint64_t GameHandler::getSocketItemGuid() const {
    return inventoryHandler_ ? inventoryHandler_->getSocketSession().itemGuid : 0;
}

uint32_t GameHandler::getSocketItemId() const {
    return inventoryHandler_ ? inventoryHandler_->getSocketSession().itemId : 0;
}
uint32_t GameHandler::getSocketPendingGemItemId(int index) const {
    if (!inventoryHandler_ || index < 0 || index > 2) return 0;
    return inventoryHandler_->getSocketSession().newGemItemId[index];
}

void GameHandler::openSocketing(uint64_t itemGuid) {
    if (inventoryHandler_) inventoryHandler_->openSocketing(itemGuid);
}

void GameHandler::closeSocketing() {
    if (inventoryHandler_) inventoryHandler_->closeSocketing();
}

bool GameHandler::setSocketGem(int index, uint64_t gemGuid, uint32_t gemItemId) {
    return inventoryHandler_ && inventoryHandler_->setSocketGem(index, gemGuid, gemItemId);
}

void GameHandler::acceptSockets() {
    if (inventoryHandler_) inventoryHandler_->acceptSockets();
}

bool GameHandler::isMailboxOpen() const {
    return inventoryHandler_ ? inventoryHandler_->isMailboxOpen() : mailboxOpen_;
}
const std::vector<MailMessage>& GameHandler::getMailInbox() const {
    if (inventoryHandler_) return inventoryHandler_->getMailInbox();
    return mailInbox_;
}
std::vector<MailMessage>& GameHandler::mailInboxRef() {
    if (inventoryHandler_) return inventoryHandler_->mailInboxRef();
    return mailInbox_;
}
std::string GameHandler::getMailDisplaySubject(const MailMessage& mail) {
    if (mail.messageType != 2) return mail.subject;

    AuctionMailSubject auction;
    if (!parseAuctionMailSubject(mail.subject, auction)) return mail.subject;

    ensureItemInfo(auction.itemEntry);
    const auto* info = getItemInfo(auction.itemEntry);
    const std::string itemName = info && !info->name.empty()
        ? info->name
        : "Item #" + std::to_string(auction.itemEntry);
    return formatAuctionMailSubject(auction, itemName);
}
int GameHandler::getSelectedMailIndex() const {
    return inventoryHandler_ ? inventoryHandler_->getSelectedMailIndex() : selectedMailIndex_;
}
void GameHandler::setSelectedMailIndex(int idx) {
    if (inventoryHandler_) inventoryHandler_->setSelectedMailIndex(idx);
    else selectedMailIndex_ = idx;
}
bool GameHandler::isMailComposeOpen() const {
    return inventoryHandler_ ? inventoryHandler_->isMailComposeOpen() : showMailCompose_;
}
void GameHandler::openMailCompose() {
    if (inventoryHandler_) inventoryHandler_->openMailCompose();
    else { showMailCompose_ = true; clearMailAttachments(); }
}
void GameHandler::closeMailCompose() {
    if (inventoryHandler_) inventoryHandler_->closeMailCompose();
    else { showMailCompose_ = false; clearMailAttachments(); }
}
void GameHandler::setMailComposeShowing(bool showing) {
    if (inventoryHandler_) inventoryHandler_->setMailComposeShowing(showing);
    else showMailCompose_ = showing;
}
bool GameHandler::hasNewMail() const {
    return inventoryHandler_ ? inventoryHandler_->hasNewMail() : hasNewMail_;
}
const std::array<GameHandler::MailAttachSlot, 12>& GameHandler::getMailAttachments() const {
    if (inventoryHandler_) {
        // Layout-identical structs (InventoryHandler::MailAttachSlot == GameHandler::MailAttachSlot)
        return reinterpret_cast<const std::array<MailAttachSlot, 12>&>(inventoryHandler_->getMailAttachments());
    }
    return mailAttachments_;
}


// Bank
bool GameHandler::isBankOpen() const {
    return inventoryHandler_ ? inventoryHandler_->isBankOpen() : bankOpen_;
}
uint64_t GameHandler::getBankerGuid() const {
    return inventoryHandler_ ? inventoryHandler_->getBankerGuid() : bankerGuid_;
}
int GameHandler::getEffectiveBankSlots() const {
    return inventoryHandler_ ? inventoryHandler_->getEffectiveBankSlots() : effectiveBankSlots_;
}
int GameHandler::getEffectiveBankBagSlots() const {
    return inventoryHandler_ ? inventoryHandler_->getEffectiveBankBagSlots() : effectiveBankBagSlots_;
}

// Guild Bank
bool GameHandler::isGuildBankOpen() const {
    return inventoryHandler_ ? inventoryHandler_->isGuildBankOpen() : guildBankOpen_;
}
const GuildBankData& GameHandler::getGuildBankData() const {
    if (inventoryHandler_) return inventoryHandler_->getGuildBankData();
    return guildBankData_;
}
int32_t GameHandler::getGuildBankRemainingMoney() const {
    return inventoryHandler_ ? inventoryHandler_->getGuildBankRemainingMoney() : INT32_MIN;
}
uint8_t GameHandler::getGuildBankActiveTab() const {
    return inventoryHandler_ ? inventoryHandler_->getGuildBankActiveTab() : guildBankActiveTab_;
}
void GameHandler::setGuildBankActiveTab(uint8_t tab) {
    if (inventoryHandler_) inventoryHandler_->setGuildBankActiveTab(tab);
    else guildBankActiveTab_ = tab;
}

// Auction House
bool GameHandler::isAuctionHouseOpen() const {
    return !localExploration_ && inventoryHandler_ ? inventoryHandler_->isAuctionHouseOpen() : auctionOpen_;
}
uint64_t GameHandler::getAuctioneerGuid() const {
    return !localExploration_ && inventoryHandler_ ? inventoryHandler_->getAuctioneerGuid() : auctioneerGuid_;
}
const AuctionListResult& GameHandler::getAuctionBrowseResults() const {
    if (!localExploration_ && inventoryHandler_) return inventoryHandler_->getAuctionBrowseResults();
    return auctionBrowseResults_;
}
AuctionListResult& GameHandler::auctionBrowseResultsRef() {
    if (!localExploration_ && inventoryHandler_) return inventoryHandler_->auctionBrowseResultsRef();
    return auctionBrowseResults_;
}
const AuctionListResult& GameHandler::getAuctionOwnerResults() const {
    if (!localExploration_ && inventoryHandler_) return inventoryHandler_->getAuctionOwnerResults();
    return auctionOwnerResults_;
}
AuctionListResult& GameHandler::auctionOwnerResultsRef() {
    if (!localExploration_ && inventoryHandler_) return inventoryHandler_->auctionOwnerResultsRef();
    return auctionOwnerResults_;
}
const AuctionListResult& GameHandler::getAuctionBidderResults() const {
    if (!localExploration_ && inventoryHandler_) return inventoryHandler_->getAuctionBidderResults();
    return auctionBidderResults_;
}
AuctionListResult& GameHandler::auctionBidderResultsRef() {
    if (!localExploration_ && inventoryHandler_) return inventoryHandler_->auctionBidderResultsRef();
    return auctionBidderResults_;
}
int GameHandler::getAuctionActiveTab() const {
    return !localExploration_ && inventoryHandler_ ? inventoryHandler_->getAuctionActiveTab() : auctionActiveTab_;
}
void GameHandler::setAuctionActiveTab(int tab) {
    if (!localExploration_ && inventoryHandler_) inventoryHandler_->setAuctionActiveTab(tab);
    else auctionActiveTab_ = tab;
}
float GameHandler::getAuctionSearchDelay() const {
    return !localExploration_ && inventoryHandler_ ? inventoryHandler_->getAuctionSearchDelay() : 0.0f;
}

// Trainer
bool GameHandler::isTrainerWindowOpen() const {
    return inventoryHandler_ ? inventoryHandler_->isTrainerWindowOpen() : trainerWindowOpen_;
}
const TrainerListData& GameHandler::getTrainerSpells() const {
    if (inventoryHandler_) return inventoryHandler_->getTrainerSpells();
    // inventoryHandler_ is always constructed; this is the empty answer for the
    // theoretical null case, replacing a GameHandler-owned copy nothing wrote.
    static const TrainerListData kEmpty;
    return kEmpty;
}
const std::vector<GameHandler::TrainerTab>& GameHandler::getTrainerTabs() const {
    if (inventoryHandler_) {
        // Layout-identical structs (InventoryHandler::TrainerTab == GameHandler::TrainerTab)
        return reinterpret_cast<const std::vector<TrainerTab>&>(inventoryHandler_->getTrainerTabs());
    }
    static const std::vector<TrainerTab> kEmpty;
    return kEmpty;
}

void GameHandler::sendMinimapPing(float wowX, float wowY) {
    if (socialHandler_) socialHandler_->sendMinimapPing(wowX, wowY);
}

void GameHandler::handlePong(network::Packet& packet) {
    LOG_DEBUG("Handling SMSG_PONG");

    PongData data;
    if (!PongParser::parse(packet, data)) {
        LOG_WARNING("Failed to parse SMSG_PONG");
        return;
    }

    // Verify sequence matches
    if (data.sequence != pingSequence) {
        LOG_WARNING("SMSG_PONG sequence mismatch: expected ", pingSequence,
                    ", got ", data.sequence);
        return;
    }

    // Measure round-trip time
    auto rtt = std::chrono::steady_clock::now() - pingTimestamp_;
    lastLatency = static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(rtt).count());

    LOG_DEBUG("SMSG_PONG acknowledged: sequence=", data.sequence,
              " latencyMs=", lastLatency);
}

bool GameHandler::isServerMovementAllowed() const {
    return movementHandler_ ? movementHandler_->isServerMovementAllowed() : true;
}

uint32_t GameHandler::nextMovementTimestampMs() {
    if (movementHandler_) return movementHandler_->nextMovementTimestampMs();
    return 0;
}

void GameHandler::sendMovement(Opcode opcode) {
    if (movementHandler_) movementHandler_->sendMovement(opcode);
}

void GameHandler::syncPlayerFlying(bool airborne) {
    if (movementHandler_ && !localExploration_) movementHandler_->syncPlayerFlying(airborne);
}

void GameHandler::sanitizeMovementForTaxi() {
    if (movementHandler_) movementHandler_->sanitizeMovementForTaxi();
}

void GameHandler::forceClearTaxiAndMovementState() {
    if (movementHandler_) movementHandler_->forceClearTaxiAndMovementState();
    // This wrapper denotes an explicit movement/session boundary (unstuck,
    // logout/character switch, local-world reset).  Unlike disconnect(), which
    // deliberately preserves travel state for a transient reconnect, such a
    // boundary must never leave an old cross-map passenger restore armed.
    clearPendingPlayerTransportWorldTransfer();
}

void GameHandler::setPosition(float x, float y, float z) {
    if (movementHandler_) movementHandler_->setPosition(x, y, z);
}

void GameHandler::setOrientation(float orientation) {
    if (movementHandler_) movementHandler_->setOrientation(orientation);
}

// Entity lifecycle methods (handleUpdateObject, processOutOfRangeObjects,
// applyUpdateObjectBlock, finalizeUpdateObjectBatch, handleCompressedUpdateObject,
// handleDestroyObject) moved to EntityController - see entity_controller.cpp

void GameHandler::sendChatMessage(ChatType type, const std::string& message, const std::string& target) {
    if(localExploration_) {
        auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;
        if(!realm || !realm->ready()){addSystemChatMessage("The local chat session is not connected");return;}
        if(message==".bot"||message.rfind(".bot ",0)==0)realm->setChatSelection(targetGuid); // `.bot invite / attack / role` act on it
        realm->sendChat(static_cast<LocalChatChannel>(type),message,target);
        return;
    }
    if (chatHandler_) chatHandler_->sendChatMessage(type, message, target);
}

void GameHandler::sendAddonMessage(ChatType type, const std::string& message, const std::string& target) {
    if(localExploration_)return; // Local chat does not implement addon transport.

    if (chatHandler_) chatHandler_->sendAddonMessage(type, message, target);
}

void GameHandler::sendTextEmote(uint32_t textEmoteId, uint64_t targetGuid) {
    if(localExploration_) {
        // 2.40: the emote reaches the local authority for the targeted
        // creature's SmartAI (RECEIVE_EMOTE); the chat line is the client's own.
        auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;
        if(realm && realm->ready()) {
            // P20 LAN267 every text emote reaches the authority (CMSG_TEXT_EMOTE): the animation the characters around see
            // (PlayerEmotes) as well as the targeted creature's RECEIVE_EMOTE.
            realm->textEmote(textEmoteId,targetGuid);
            // 2.41: the narrated line reaches the LAN peers within say range
            // (WorldSession::HandleTextEmoteOpcode's SendMessageToSetInRange).
            const std::string& ownName=lookupName(playerGuid);
            const std::string& targetName=targetGuid?lookupName(targetGuid):std::string();
            const std::string* targetPtr=targetName.empty()?nullptr:&targetName;
            const std::string line=ownName.empty()?std::string():rendering::AnimationController::getEmoteTextByDbcId(textEmoteId,ownName,targetPtr);
            if(!line.empty()) realm->sendChat(LocalChatChannel::TextEmote,line,"");
        }
        return;
    }
    if (chatHandler_) chatHandler_->sendTextEmote(textEmoteId, targetGuid);
}

void GameHandler::joinChannel(const std::string& channelName, const std::string& password) {
    if (chatHandler_) chatHandler_->joinChannel(channelName, password);
}

void GameHandler::leaveChannel(const std::string& channelName) {
    if (chatHandler_) chatHandler_->leaveChannel(channelName);
}

std::string GameHandler::getChannelByIndex(int index) const {
    return chatHandler_ ? chatHandler_->getChannelByIndex(index) : "";
}

int GameHandler::getChannelIndex(const std::string& channelName) const {
    return chatHandler_ ? chatHandler_->getChannelIndex(channelName) : 0;
}

void GameHandler::autoJoinDefaultChannels() {
    if (chatHandler_) {
        chatHandler_->chatAutoJoin.general = chatAutoJoin.general;
        chatHandler_->chatAutoJoin.trade = chatAutoJoin.trade;
        chatHandler_->chatAutoJoin.localDefense = chatAutoJoin.localDefense;
        chatHandler_->chatAutoJoin.lfg = chatAutoJoin.lfg;
        chatHandler_->chatAutoJoin.local = chatAutoJoin.local;
        chatHandler_->autoJoinDefaultChannels();
    }
}

void GameHandler::setTarget(uint64_t guid) {
    if (combatHandler_) combatHandler_->setTarget(guid);
}

void GameHandler::clearTarget() {
    if (combatHandler_) combatHandler_->clearTarget();
}

std::shared_ptr<Entity> GameHandler::getTarget() const {
    return combatHandler_ ? combatHandler_->getTarget() : nullptr;
}

void GameHandler::setFocus(uint64_t guid) {
    if (combatHandler_) combatHandler_->setFocus(guid);
}

void GameHandler::clearFocus() {
    if (combatHandler_) combatHandler_->clearFocus();
}

void GameHandler::setMouseoverGuid(uint64_t guid) {
    if (combatHandler_) combatHandler_->setMouseoverGuid(guid);
}

std::shared_ptr<Entity> GameHandler::getFocus() const {
    return combatHandler_ ? combatHandler_->getFocus() : nullptr;
}

void GameHandler::targetLastTarget() {
    if (combatHandler_) combatHandler_->targetLastTarget();
}

void GameHandler::targetEnemy(bool reverse) {
    if (combatHandler_) combatHandler_->targetEnemy(reverse);
}

void GameHandler::targetFriend(bool reverse) {
    if (combatHandler_) combatHandler_->targetFriend(reverse);
}
void GameHandler::targetNearestEnemyPlayer(bool reverse) {
    if (combatHandler_) combatHandler_->targetNearestEnemyPlayer(reverse);
}
void GameHandler::targetNearestFriendPlayer(bool reverse) {
    if (combatHandler_) combatHandler_->targetNearestFriendPlayer(reverse);
}
void GameHandler::targetNearestPartyMember(bool reverse) {
    if (combatHandler_) combatHandler_->targetNearestPartyMember(reverse);
}
void GameHandler::targetNearestRaidMember(bool reverse) {
    if (combatHandler_) combatHandler_->targetNearestRaidMember(reverse);
}
void GameHandler::targetLastEnemy() {
    if (combatHandler_) combatHandler_->targetLastEnemy();
}
void GameHandler::targetLastFriend() {
    if (combatHandler_) combatHandler_->targetLastFriend();
}

void GameHandler::inspectTarget() {
    if (socialHandler_) socialHandler_->inspectTarget();
}

void GameHandler::inspectUnit(uint64_t guid) {
    // a local player's worn items from the realm's player state (CMSG_INSPECT, within 28 yd as InspectPacket's reach).
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm&&realm->ready()&&socialHandler_) {
        if(!guid){raiseUiError("You must target a player to inspect.");return;}
        const auto* self=realm->localPlayer();const LocalRealmPlayer* who=nullptr;
        if(self&&self->guid==guid)who=self;
        for(const auto& p:realm->players())if(p.guid==guid)who=&p;
        if(!who){addSystemChatMessage("You can only inspect players.");return;}
        if(self&&who!=self){const float dx=who->x-self->x,dy=who->y-self->y,dz=who->z-self->z;
            if(who->mapId!=self->mapId||who->instanceId!=self->instanceId||dx*dx+dy*dy+dz*dz>28.f*28.f){addSystemChatMessage("Out of range.");return;}}
        std::array<uint32_t,19> items{};for(size_t i=0;i<items.size()&&i<who->equipment.size();++i)items[i]=who->equipment[i];
        // P20 LAN267 CMSG_INSPECT to the realm for SMSG_INSPECT_TALENT's talents: the host answers at once, a guest's answer
        // arrives later (updateLocalInspect); the worn items show meanwhile from the public roster.
        const bool asked=realm->requestInspect(guid);const auto view=realm->inspectView(guid);
        localInspectPending_=asked&&!view?guid:0;localInspectRevisionSeen_=realm->inspectRevision();
        // CMSG_QUERY_INSPECT_ACHIEVEMENTS beside the inspect, as the Wrath client sends it (updateLocalInspect stores the answer).
        if(who!=self){localInspectAchievementsPending_=guid;realm->requestInspectAchievements(guid);}
        socialHandler_->applyLocalInspect(guid,who->name,who->classId,items,view?&*view:nullptr);}return;}
    if (socialHandler_) socialHandler_->inspectUnit(guid);
}

void GameHandler::requestInspectHonorData(uint64_t guid) {
    // P20 LAN267 MSG_INSPECT_HONOR_STATS / MSG_INSPECT_ARENA_TEAMS of a local character: the realm's inspect answer carries
    // both, so the honour tab's request asks the realm afresh (the reference answers each request with current figures).
    if (localExploration_) {
        auto* realm = localAuctionRealm_ ? localAuctionRealm_() : nullptr;
        if (!realm || !realm->ready() || !guid || !socialHandler_) return;
        const bool asked = realm->requestInspect(guid); const auto view = realm->inspectView(guid);
        if (asked && !view) { localInspectPending_ = guid; localInspectRevisionSeen_ = realm->inspectRevision(); return; }
        const LocalRealmPlayer* who = realm->localPlayer() && realm->localPlayer()->guid == guid ? realm->localPlayer() : nullptr;
        for (const auto& p : realm->players()) if (p.guid == guid) who = &p;
        if (!who || !view) return;
        std::array<uint32_t,19> items{}; for (size_t i = 0; i < items.size() && i < who->equipment.size(); ++i) items[i] = who->equipment[i];
        socialHandler_->applyLocalInspect(guid, who->name, who->classId, items, &*view);
        return;
    }
    if (socialHandler_) socialHandler_->requestInspectHonorData(guid);
}

const GameHandler::InspectResult* GameHandler::getInspectResult() const {
    return socialHandler_ ? socialHandler_->getInspectResult() : nullptr;
}

void GameHandler::queryServerTime(bool announce) {
    // the local realm's clock is this machine's: SMSG_QUERY_TIME_RESPONSE's answer as /time prints it.
    if(localExploration_){if(announce){const std::time_t t=std::time(nullptr);std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm,&t);
#else
        localtime_r(&t,&tm);
#endif
        char text[64];std::strftime(text,sizeof(text),"Server time: %H:%M",&tm);addSystemChatMessage(text);}return;}
    if (socialHandler_) socialHandler_->queryServerTime(announce);
}

uint64_t GameHandler::getTalentWipeNpcGuid() const {
    return spellHandler_ ? spellHandler_->getTalentWipeNpcGuid() : 0u;
}

uint32_t GameHandler::getSecondsUntilDailyReset() const {
    return socialHandler_ ? socialHandler_->getSecondsUntilDailyReset() : 0u;
}

void GameHandler::requestPlayedTime() {
    // CMSG_PLAYED_TIME in the local realm: Player::m_Played_time from this character's record.
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm&&socialHandler_&&realm->localPlayer()){
        const auto& self=*realm->localPlayer();PlayedTimeData data;data.totalTimePlayed=self.playedTotal;data.levelTimePlayed=self.playedLevel;data.triggerMessage=true;
        socialHandler_->applyPlayedTime(data);}return;}
    if (socialHandler_) socialHandler_->requestPlayedTime();
}

void GameHandler::queryWho(const std::string& playerName) {
    // WorldSession::HandleWhoOpcode over the local realm's connected players: the asker's own team (both
    // in a GM-free realm), a name part, at most 50 rows.
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm&&realm->ready()&&realm->localPlayer()&&socialHandler_){
        const auto& self=*realm->localPlayer();std::string wanted=playerName;for(auto& ch:wanted)ch=char(std::tolower(uint8_t(ch)));
        std::vector<WhoEntry> rows;
        auto consider=[&](const LocalRealmPlayer& p){
            if(rows.size()>=50||localChatTeam(p.race)!=localChatTeam(self.race))return;
            std::string lower=p.name;for(auto& ch:lower)ch=char(std::tolower(uint8_t(ch)));
            if(!wanted.empty()&&lower.find(wanted)==std::string::npos)return;
            WhoEntry e;e.name=p.name;e.level=p.level;e.classId=p.classId;e.raceId=p.race;e.zoneId=p.zoneId;rows.push_back(std::move(e));
        };
        consider(self);for(const auto& p:realm->players())if(p.guid!=self.guid)consider(p);
        socialHandler_->setLocalWhoResults(std::move(rows));}return;}
    if (socialHandler_) socialHandler_->queryWho(playerName);
}

void GameHandler::addFriend(const std::string& playerName, const std::string& note) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr){if(realm->changeFriend(playerName,true,note))addSystemChatMessage(playerName+" added to friends.");else addSystemChatMessage(realm->actionStatus());}return;} // 4.851
    if (socialHandler_) socialHandler_->addFriend(playerName, note);
}

void GameHandler::removeFriend(const std::string& playerName) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr){if(realm->changeFriend(playerName,false))addSystemChatMessage(playerName+" removed from friends.");else addSystemChatMessage(realm->actionStatus());}return;}
    if (socialHandler_) socialHandler_->removeFriend(playerName);
}

void GameHandler::setFriendNote(const std::string& playerName, const std::string& note) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->setFriendNote(playerName,note);return;}
    if (socialHandler_) socialHandler_->setFriendNote(playerName, note);
}

void GameHandler::randomRoll(uint32_t minRoll, uint32_t maxRoll) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->randomRoll(minRoll,maxRoll);return;} // 4.854
    if (socialHandler_) socialHandler_->randomRoll(minRoll, maxRoll);
}

void GameHandler::addIgnore(const std::string& playerName) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->changeIgnore(playerName,true);return;}
    if (socialHandler_) socialHandler_->addIgnore(playerName);
}

void GameHandler::removeIgnore(const std::string& playerName) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->changeIgnore(playerName,false);return;}
    if (socialHandler_) socialHandler_->removeIgnore(playerName);
}

void GameHandler::faceCanonicalYaw(float canonicalYaw) {
    movementInfo.orientation = canonicalYaw;

    // One-shot check that the renderer's facing round-trips to the same
    // canonical yaw we just computed from positions. If it does not, the
    // per-frame resync replaces this with a different heading and the server
    // re-checks the arc against that instead.
    if (auto* r = services_.renderer) {
        const float fromRender = core::coords::characterYawDegToCanonical(r->getCharacterYaw());
        const float delta = core::coords::normalizeAngleRad(fromRender - canonicalYaw);
        if (std::abs(delta) > 0.2f) {
            LOG_WARNING("Facing mismatch: computed canonical=", canonicalYaw,
                        " but the character's ", r->getCharacterYaw(),
                        " deg maps to ", fromRender, " (off by ",
                        delta * 57.2957795f, " deg) - the resync will undo this");
        }
    }

    // The renderer owns facing; the game side is downstream of it every frame.
    if (auto* renderer = services_.renderer) {
        const float facingDeg = core::coords::canonicalToCharacterYawDeg(canonicalYaw);
        renderer->setCharacterYaw(facingDeg);
        if (auto* cc = renderer->getCameraController()) {
            cc->setFacingYaw(facingDeg);
        }
    }

    sendMovement(Opcode::MSG_MOVE_SET_FACING);
}

void GameHandler::requestLogout(bool exitAfterLogout) {
    if (socialHandler_) socialHandler_->requestLogout(exitAfterLogout);
}

void GameHandler::cancelLogout() {
    if (socialHandler_) socialHandler_->cancelLogout();
}

void GameHandler::sendSetDifficulty(uint32_t difficulty, bool raid) {
    if (socialHandler_) socialHandler_->sendSetDifficulty(difficulty, raid);
}

void GameHandler::setStandState(uint8_t standState) {
    // CMSG_STANDSTATECHANGE to the local realm's authority.
    if(auto* realm=localServiceRealm()){realm->setStandState(standState);return;}
    if (socialHandler_) socialHandler_->setStandState(standState);
}

void GameHandler::toggleHelm() {
    if (socialHandler_) socialHandler_->toggleHelm();
}

void GameHandler::toggleCloak() {
    if (socialHandler_) socialHandler_->toggleCloak();
}

void GameHandler::followTarget() {
    if (movementHandler_) movementHandler_->followTarget();
}

void GameHandler::cancelFollow() {
    if (movementHandler_) movementHandler_->cancelFollow();
}

void GameHandler::assistTarget() {
    if (combatHandler_) combatHandler_->assistTarget();
}

void GameHandler::togglePvp() {
    // the local realm: CMSG_TOGGLE_PVP without a byte toggles PLAYER_FLAGS_IN_PVP at the authority.
    if (auto* realm = localServiceRealm()) {
        const auto* self = realm->localPlayer();
        const bool wanted = self && self->pvpDesired;
        if (realm->togglePvp(0)) addSystemChatMessage(wanted ? "PvP flag disabled." : "PvP flag enabled.");
        return;
    }
    if (combatHandler_) combatHandler_->togglePvp();
}

void GameHandler::requestGuildInfo() {
    if (socialHandler_) socialHandler_->requestGuildInfo();
}

void GameHandler::requestGuildRoster() {
    if (socialHandler_) socialHandler_->requestGuildRoster();
}

void GameHandler::setGuildMotd(const std::string& motd) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildMotd,motd);return;} // 4.852
    if (socialHandler_) socialHandler_->setGuildMotd(motd);
}

void GameHandler::promoteGuildMember(const std::string& playerName) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildPromote,playerName);return;} // 4.852
    if (socialHandler_) socialHandler_->promoteGuildMember(playerName);
}

void GameHandler::demoteGuildMember(const std::string& playerName) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildDemote,playerName);return;} // 4.852
    if (socialHandler_) socialHandler_->demoteGuildMember(playerName);
}

void GameHandler::leaveGuild() {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildLeave);return;} // 4.852
    if (socialHandler_) socialHandler_->leaveGuild();
}

void GameHandler::inviteToGuild(const std::string& playerName) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildInvite,playerName);return;} // 4.852
    if (socialHandler_) socialHandler_->inviteToGuild(playerName);
}

void GameHandler::initiateReadyCheck() {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->startReadyCheck();return;}
    if (socialHandler_) socialHandler_->initiateReadyCheck();
}

void GameHandler::respondToReadyCheck(bool ready) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->answerReadyCheck(realm->readyCheck().id,ready);return;}
    if (socialHandler_) socialHandler_->respondToReadyCheck(ready);
}

void GameHandler::acceptDuel() {
    // the local realm's duel: CMSG_DUEL_ACCEPTED / CMSG_DUEL_CANCELLED as authority commands.
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr){const auto& d=realm->duelView();
        if(d.state==1&&realm->localPlayer()&&d.side(realm->localPlayer()->guid)==1){realm->duelAction(LocalAction::DuelAccept,d.id);if(socialHandler_)socialHandler_->clearLocalDuelRequest();}}return;}
    if (socialHandler_) socialHandler_->acceptDuel();
}

void GameHandler::forfeitDuel() {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr){const auto& d=realm->duelView();
        if(d.live())realm->duelAction(LocalAction::DuelCancel,d.id);if(socialHandler_)socialHandler_->clearLocalDuelRequest();}return;}
    if (socialHandler_) socialHandler_->forfeitDuel();
}

void GameHandler::toggleAfk(const std::string& message) {
    if (chatHandler_) chatHandler_->toggleAfk(message);
}

void GameHandler::toggleDnd(const std::string& message) {
    if (chatHandler_) chatHandler_->toggleDnd(message);
}

void GameHandler::replyToLastWhisper(const std::string& message) {
    if (chatHandler_) chatHandler_->replyToLastWhisper(message);
}

void GameHandler::setGuildBankTabText(uint8_t tab, const std::string& text) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)if(tab<kLocalGuildBankMaxTabs)
        realm->guildCommand(LocalAction::GuildBankTabText,std::to_string(tab)+"\n"+text.substr(0,kLocalGuildTextBytes-2));return;} // 4.999
    if (socialHandler_) socialHandler_->setGuildBankTabText(tab, text);
}

void GameHandler::channelModeration(Opcode op, const std::string& channelName,
                                    const std::string& targetName,
                                    bool allowEmptyTarget) {
    if (socialHandler_) socialHandler_->channelModeration(op, channelName, targetName,
                                                         allowEmptyTarget);
}

void GameHandler::promoteToLeader(uint64_t guid) {
    if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm && realm->ready()) {
        realm->partyCommand(LocalPartyAction::Promote,guid);return;
    }
    if (socialHandler_) socialHandler_->promoteToLeader(guid);
}

void GameHandler::uninvitePlayer(const std::string& playerName) {
    if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm && realm->ready()) {
        realm->partyCommand(LocalPartyAction::Remove,realm->partyPlayerByName(playerName));return;
    }
    if (socialHandler_) socialHandler_->uninvitePlayer(playerName);
}

void GameHandler::leaveParty() {
    if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm && realm->ready()) {
        realm->partyCommand(LocalPartyAction::Leave);return;
    }
    if (socialHandler_) socialHandler_->leaveParty();
}

void GameHandler::setMainTank(uint64_t targetGuid) {
    if(localExploration_)if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr){realm->partyCommand(LocalPartyAction::Assistant,targetGuid,2u);return;} // 4.987
    if (socialHandler_) socialHandler_->setMainTank(targetGuid);
}

void GameHandler::setMainAssist(uint64_t targetGuid) {
    if(localExploration_)if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr){realm->partyCommand(LocalPartyAction::Assistant,targetGuid,4u);return;} // 4.987
    if (socialHandler_) socialHandler_->setMainAssist(targetGuid);
}

void GameHandler::clearMainTank() {
    if(localExploration_)if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr){for(const auto& m:realm->partyView().members)if(m.flags&(3u==3u?2u:4u))realm->partyCommand(LocalPartyAction::Assistant,m.guid,3u);return;} // 4.987
    if (socialHandler_) socialHandler_->clearMainTank();
}

void GameHandler::clearMainAssist() {
    if(localExploration_)if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr){for(const auto& m:realm->partyView().members)if(m.flags&(5u==3u?2u:4u))realm->partyCommand(LocalPartyAction::Assistant,m.guid,5u);return;} // 4.987
    if (socialHandler_) socialHandler_->clearMainAssist();
}

void GameHandler::setRaidMark(uint64_t guid, uint8_t icon) {
    // the local group's marks at the host; alone, the marks are this client's own (a solo player's MSG_RAID_TARGET_UPDATE).
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm&&realm->ready()) {
        if(!realm->partyView().members.empty()){realm->raidMark(guid,icon>=8?8:icon);return;}
        if(socialHandler_){for(uint8_t i=0;i<8;++i)if(socialHandler_->getRaidMarkGuid(i)==guid)socialHandler_->setRaidTargetGuid(i,0);
            if(icon<8)socialHandler_->setRaidTargetGuid(icon,guid);fireAddonEvent("RAID_TARGET_UPDATE",{});}}return;}
    if (socialHandler_) socialHandler_->setRaidMark(guid, icon);
}

// The marks live in SocialHandler - MSG_RAID_TARGET_UPDATE writes them there.
// GameHandler kept a second, identical array that nothing ever wrote, so every
// caller of these (target frame, nameplates, minimap, social panel) read an
// array of zeros and no marker icon was ever drawn.
uint64_t GameHandler::getRaidMarkGuid(uint32_t icon) const {
    return socialHandler_ ? socialHandler_->getRaidMarkGuid(icon) : 0;
}

uint8_t GameHandler::getEntityRaidMark(uint64_t guid) const {
    return socialHandler_ ? socialHandler_->getEntityRaidMark(guid) : 0xFF;
}

void GameHandler::requestRaidInfo() {
    if (socialHandler_) socialHandler_->requestRaidInfo();
}

void GameHandler::setSavedInstanceExtend(uint32_t mapId, uint32_t difficulty, bool extend) {
    if (socialHandler_) socialHandler_->setSavedInstanceExtend(mapId, difficulty, extend);
}

void GameHandler::proposeDuel(uint64_t targetGuid) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr){
        if(!targetGuid){raiseUiError("You must target a player to challenge to a duel.");return;}
        realm->duelAction(LocalAction::DuelRequest,0,targetGuid);}return;}
    if (socialHandler_) socialHandler_->proposeDuel(targetGuid);
}

void GameHandler::initiateTrade(uint64_t targetGuid) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->tradeAction(LocalAction::TradeRequest,0,0,targetGuid);return;}
    if (inventoryHandler_) inventoryHandler_->initiateTrade(targetGuid);
}

void GameHandler::reportPlayer(uint64_t targetGuid, const std::string& reason) {
    if (socialHandler_) socialHandler_->reportPlayer(targetGuid, reason);
}

void GameHandler::stopCasting() {
    if (spellHandler_) spellHandler_->stopCasting();
}

void GameHandler::resetCastState() {
    if (spellHandler_) spellHandler_->resetCastState();
}

void GameHandler::clearUnitCaches() {
    if (spellHandler_) spellHandler_->clearUnitCaches();
}

void GameHandler::releaseSpirit() {
    if (auto* realm = localServiceRealm()) { if (isInWorld()) realm->respawn(); return; }
    if (combatHandler_) combatHandler_->releaseSpirit();
}

// WorldSession::HandleHearthAndResurrect takes an empty packet.
void GameHandler::hearthAndResurrect() {
    if (auto* realm = localServiceRealm()) { if (isInWorld()) realm->hearthAndResurrect(); return; }
    if (!socket) return;
    network::Packet pkt = request::hearthAndResurrect();
    socket->send(pkt);
}

bool GameHandler::canReclaimCorpse() const {
    if (const auto* realm = localServiceRealm()) return realm->canReclaimCorpse();
    return combatHandler_ ? combatHandler_->canReclaimCorpse() : false;
}

float GameHandler::getCorpseReclaimDelaySec() const {
    if (const auto* realm = localServiceRealm()) {
        const auto* p = realm->localPlayer();
        if (!p || !p->ghost || !p->ghostTime) return 0.f;
        const uint32_t now = uint32_t(std::time(nullptr));
        const uint32_t step = p->deathExpireTime > now + 1
            ? std::min(2u, (p->deathExpireTime - 1 - now) / 300u) : 0u;
        const uint64_t end = uint64_t(p->ghostTime) + (30u << step);
        return end > now ? float(end - now) : 0.f;
    }
    return combatHandler_ ? combatHandler_->getCorpseReclaimDelaySec() : 0.0f;
}

void GameHandler::reclaimCorpse() {
    if (auto* realm = localServiceRealm()) { if (isInWorld()) realm->reclaimCorpse(); return; }
    if (combatHandler_) combatHandler_->reclaimCorpse();
}

void GameHandler::useSelfRes() {
    if (auto* realm = localServiceRealm()) { if (isInWorld()) realm->selfRes(); return; }
    if (combatHandler_) combatHandler_->useSelfRes();
}

void GameHandler::activateSpiritHealer(uint64_t npcGuid) {
    if (auto* realm = localServiceRealm()) { if (isInWorld()) realm->spiritResurrect(npcGuid); return; } // 4.872
    if (combatHandler_) combatHandler_->activateSpiritHealer(npcGuid);
}

void GameHandler::acceptResurrect() {
    if (combatHandler_) combatHandler_->acceptResurrect();
}

void GameHandler::declineResurrect() {
    if (combatHandler_) combatHandler_->declineResurrect();
}

void GameHandler::tabTarget(float playerX, float playerY, float playerZ) {
    if (combatHandler_) combatHandler_->tabTarget(playerX, playerY, playerZ);
}

void GameHandler::addLocalChatMessage(const MessageChatData& msg) {
    if (chatHandler_) chatHandler_->addLocalChatMessage(msg);
}

const std::deque<MessageChatData>& GameHandler::getChatHistory() const {
    if (chatHandler_) return chatHandler_->getChatHistory();
    static const std::deque<MessageChatData> kEmpty;
    return kEmpty;
}

void GameHandler::clearChatHistory() {
    if (chatHandler_) chatHandler_->getChatHistory().clear();
}

bool GameHandler::ownsChatChannel(const std::string& name) const {
    return chatHandler_ && chatHandler_->ownsChannel(name);
}

uint64_t GameHandler::chatLineSender(uint32_t lineId) const {
    return chatHandler_ ? chatHandler_->chatLineSender(lineId) : 0;
}

const std::vector<std::string>& GameHandler::getJoinedChannels() const {
    if (chatHandler_) return chatHandler_->getJoinedChannels();
    static const std::vector<std::string> kEmpty;
    return kEmpty;
}

// ============================================================
// Name Queries (delegated to EntityController)
// ============================================================

// Who a piece of mail is from. The wire gives a player GUID for player mail and
// an entry for everything else, and nothing resolved either - the inbox showed
// an empty From line for every message.
//
// Resolved on demand rather than stored, so a name that arrives after the inbox
// was parsed shows up on the next frame instead of staying blank.
std::string GameHandler::getMailSenderName(const MailMessage& mail) const {
    switch (mail.messageType) {
        case 0: {  // from another player
            // The name-query response backfills senderName, and Reply uses that
            // field, so prefer it and fall back to the cache for the window
            // between the inbox arriving and the query returning.
            if (!mail.senderName.empty()) return mail.senderName;
            if (mail.senderGuid == 0) break;
            const std::string& name = lookupName(mail.senderGuid);
            if (!name.empty()) return name;
            return "Unknown";
        }
        case 2:    // the auction house, which has no creature behind it
            return "Auction House";
        case 3: {  // a creature
            std::string name = getCachedCreatureName(mail.senderEntry);
            if (!name.empty()) return name;
            break;
        }
        case 4: {  // a game object
            if (const auto* info = getCachedGameObjectInfo(mail.senderEntry);
                info && !info->name.empty()) {
                return info->name;
            }
            break;
        }
        default:
            break;
    }
    return "Unknown";
}

void GameHandler::queryPlayerName(uint64_t guid) {
    if (entityController_) entityController_->queryPlayerName(guid);
}

void GameHandler::queryCreatureInfo(uint32_t entry, uint64_t guid) {
    if (entityController_) entityController_->queryCreatureInfo(entry, guid);
}

uint32_t GameHandler::getCreatureDisplayIdForEntry(uint32_t entry) {
    if (entry == 0) return 0;
    const auto& cache = getCreatureInfoCache();
    if (auto it = cache.find(entry); it != cache.end()) {
        // The first non-zero of the four. A template may carry several models
        // and the server picks between them per spawn; for a preview any of
        // them is the creature, and the first is what it looks like by default.
        for (uint32_t id : it->second.displayId)
            if (id != 0) return id;
        return 0;
    }
    // Guid zero: this is not about any one spawn. queryCreatureInfo drops a
    // repeat while one is in flight, so calling every frame sends one query.
    queryCreatureInfo(entry, 0);
    return 0;
}

void GameHandler::queryGameObjectInfo(uint32_t entry, uint64_t guid) {
    if (entityController_) entityController_->queryGameObjectInfo(entry, guid);
}

std::string GameHandler::getCachedPlayerName(uint64_t guid) const {
    return entityController_ ? entityController_->getCachedPlayerName(guid) : "";
}

std::string GameHandler::getCachedCreatureName(uint32_t entry) const {
    return entityController_ ? entityController_->getCachedCreatureName(entry) : "";
}

// ============================================================
// Item Query (forwarded to InventoryHandler)
// ============================================================

void GameHandler::queryItemInfo(uint32_t entry, uint64_t guid) {
    if (inventoryHandler_) inventoryHandler_->queryItemInfo(entry, guid);
}

uint64_t GameHandler::resolveOnlineItemGuid(uint32_t itemId) const {
    return inventoryHandler_ ? inventoryHandler_->resolveOnlineItemGuid(itemId) : 0;
}

void GameHandler::detectInventorySlotBases(const FlatFieldMap& fields) {
    if (inventoryHandler_) inventoryHandler_->detectInventorySlotBases(fields);
}

bool GameHandler::applyInventoryFields(const FlatFieldMap& fields) {
    return inventoryHandler_ ? inventoryHandler_->applyInventoryFields(fields) : false;
}

uint64_t GameHandler::getInteractNpcGuid() const {
    if (inventoryHandler_) {
        if (const uint64_t peer = inventoryHandler_->getTradePeerGuid()) return peer;
        if (const uint64_t vendor = getVendorGuid()) return vendor;
    }
    // The trainer, which the list above this function has always named and
    // this function never asked.
    //
    // Nothing else answers for it either: SMSG_TRAINER_LIST closes the gossip
    // that led to the trainer, so by the time the panel is up the gossip row
    // below returns 0 as well. With no unit to render, the portrait kept the
    // stand-in SetPortraitTexture stamps when it cannot get a face - which is
    // a class circle, and a tailoring trainer was drawn as a warrior's sword.
    //
    // Above the gossip for the same reason the vendor is: a trainer is a window
    // opened from a gossip and covering it.
    if (isTrainerWindowOpen()) {
        if (const uint64_t trainer = getTrainerSpells().trainerGuid) return trainer;
    }
    // From the movement handler, which owns both. GameHandler kept members of
    // the same two names that the decomposition left behind unwritten, so this
    // read false forever and the flight master had no portrait in the taxi
    // frame.
    if (movementHandler_ && movementHandler_->isTaxiWindowOpen()) {
        if (const uint64_t taxiNpc = movementHandler_->getTaxiNpcGuid()) return taxiNpc;
    }
    if (questHandler_) {
        if (const uint64_t gossip = questHandler_->getCurrentGossip().npcGuid) return gossip;
    }
    return 0;
}

bool GameHandler::getOtherPlayerEquipment(uint64_t guid,
                                          std::array<uint32_t, 19>& displayIds,
                                          std::array<uint8_t, 19>& invTypes) const {
    return inventoryHandler_
        ? inventoryHandler_->resolveOtherPlayerEquipment(guid, displayIds, invTypes)
        : false;
}

void GameHandler::extractContainerFields(uint64_t containerGuid, const FlatFieldMap& fields) {
    if (inventoryHandler_) inventoryHandler_->extractContainerFields(containerGuid, fields);
}

void GameHandler::rebuildOnlineInventory() {
    if (inventoryHandler_) inventoryHandler_->rebuildOnlineInventory();
}

void GameHandler::maybeDetectVisibleItemLayout() {
    if (inventoryHandler_) inventoryHandler_->maybeDetectVisibleItemLayout();
}

void GameHandler::updateOtherPlayerVisibleItems(uint64_t guid, const FlatFieldMap& fields) {
    if (inventoryHandler_) inventoryHandler_->updateOtherPlayerVisibleItems(guid, fields);
}

void GameHandler::cacheInspectedPlayerEquipment(uint64_t guid, const std::array<uint32_t, 19>& itemEntries) {
    if (inventoryHandler_) inventoryHandler_->cacheInspectedPlayerEquipment(guid, itemEntries);
}

void GameHandler::emitOtherPlayerEquipment(uint64_t guid) {
    if (inventoryHandler_) inventoryHandler_->emitOtherPlayerEquipment(guid);
}

void GameHandler::emitAllOtherPlayerEquipment() {
    if (inventoryHandler_) inventoryHandler_->emitAllOtherPlayerEquipment();
}

// ============================================================
// Combat (delegated to CombatHandler)
// ============================================================

void GameHandler::startAutoAttack(uint64_t targetGuid) {
    if (combatHandler_) combatHandler_->startAutoAttack(targetGuid);
}

void GameHandler::stopAutoAttack() {
    if (combatHandler_) combatHandler_->stopAutoAttack();
}

void GameHandler::addCombatText(CombatTextEntry::Type type, int32_t amount, uint32_t spellId, bool isPlayerSource, uint8_t powerType,
                                uint64_t srcGuid, uint64_t dstGuid) {
    if (combatHandler_) combatHandler_->addCombatText(type, amount, spellId, isPlayerSource, powerType, srcGuid, dstGuid);
}

bool GameHandler::shouldLogSpellstealAura(uint64_t casterGuid, uint64_t victimGuid, uint32_t spellId) {
    return combatHandler_ ? combatHandler_->shouldLogSpellstealAura(casterGuid, victimGuid, spellId) : false;
}

void GameHandler::updateCombatText(float deltaTime) {
    if (combatHandler_) combatHandler_->updateCombatText(deltaTime);
}

bool GameHandler::isAutoAttacking() const {
    return combatHandler_ ? combatHandler_->isAutoAttacking() : false;
}

bool GameHandler::hasAutoAttackIntent() const {
    return combatHandler_ ? combatHandler_->hasAutoAttackIntent() : false;
}

bool GameHandler::isInCombat() const {
    if(const auto* realm=localServiceRealm()){const auto* p=realm->localPlayer();return p&&realm->combatActive(*p);}
    return combatHandler_ ? combatHandler_->isInCombat() : false;
}

bool GameHandler::isInCombatWith(uint64_t guid) const {
    if(const auto* realm=localServiceRealm()){const auto* p=realm->localPlayer();if(p)for(const auto& n:realm->npcs())if(n.guid==guid)return localCombatWithNpc(*p,n);return false;}
    return combatHandler_ ? combatHandler_->isInCombatWith(guid) : false;
}

uint64_t GameHandler::getAutoAttackTargetGuid() const {
    return combatHandler_ ? combatHandler_->getAutoAttackTargetGuid() : 0;
}

bool GameHandler::isAggressiveTowardPlayer(uint64_t guid) const {
    return combatHandler_ ? combatHandler_->isAggressiveTowardPlayer(guid) : false;
}

uint64_t GameHandler::getLastMeleeSwingMs() const {
    return combatHandler_ ? combatHandler_->getLastMeleeSwingMs() : 0;
}

const std::vector<CombatTextEntry>& GameHandler::getCombatText() const {
    static const std::vector<CombatTextEntry> empty;
    return combatHandler_ ? combatHandler_->getCombatText() : empty;
}

const std::deque<CombatLogEntry>& GameHandler::getCombatLog() const {
    static const std::deque<CombatLogEntry> empty;
    return combatHandler_ ? combatHandler_->getCombatLog() : empty;
}

void GameHandler::clearCombatLog() {
    if (combatHandler_) combatHandler_->clearCombatLog();
}

void GameHandler::clearCombatText() {
    if (combatHandler_) combatHandler_->clearCombatText();
}

void GameHandler::clearHostileAttackers() {
    if (combatHandler_) combatHandler_->clearHostileAttackers();
}

const std::vector<GameHandler::ThreatEntry>* GameHandler::getThreatList(uint64_t unitGuid) const {
    return combatHandler_ ? combatHandler_->getThreatList(unitGuid) : nullptr;
}

const std::vector<GameHandler::ThreatEntry>* GameHandler::getTargetThreatList() const {
    return targetGuid ? getThreatList(targetGuid) : nullptr;
}

bool GameHandler::isHostileAttacker(uint64_t guid) const {
    return combatHandler_ ? combatHandler_->isHostileAttacker(guid) : false;
}

void GameHandler::confirmBinder() {
    if (!isInWorld() || !socket || binderGuid_ == 0) return;
    auto pkt = BinderActivatePacket::build(binderGuid_);
    socket->send(pkt);
    LOG_INFO("Sent CMSG_BINDER_ACTIVATE (confirmed) for npc=0x",
             std::hex, binderGuid_, std::dec);
}

void GameHandler::dismount() {
    if(localExploration_ && localAuctionRealm_) {
        if(auto* realm=localAuctionRealm_())realm->dismount();
        return;
    }
    if (movementHandler_) movementHandler_->dismount();
}

// ============================================================
// Arena / Battleground Handlers
// ============================================================

void GameHandler::declineBattlefield(uint32_t queueSlot) {
    if (auto* realm = localServiceRealm()) {
        getBgQueues();
        const auto& view = realm->battlegroundView();
        for (const auto& q : view.slots) if ((queueSlot == UINT32_MAX && q.phase == 2) ||
            (queueSlot < 3 && localBgUiTickets_[queueSlot] == q.ticket)) {
            if (q.phase == 2) realm->answerBattleground(q.match, false);
            else if (q.phase == 1) realm->leaveBattlegroundQueue(q.ticket);
            return;
        }
        return;
    }
    if (socialHandler_) socialHandler_->declineBattlefield(queueSlot);
}

bool GameHandler::hasPendingBgInvite() const {
    if (const auto* realm = localServiceRealm()) {
        for (const auto& q : realm->battlegroundView().slots) if (q.phase == 2 && q.remainingMs) return true;
        return false;
    }
    return socialHandler_ && socialHandler_->hasPendingBgInvite();
}

// Seeds the staging copy from the rank as it stands, so a field the panel never
// touches goes back to the server unchanged instead of as a zero.
void GameHandler::setSelectedGuildRank(int index) {
    selectedGuildRank_ = index;
    pendingGuildRank_ = PendingGuildRank{};
    const auto& roster = getGuildRoster();
    if (index < 1 || index > static_cast<int>(roster.ranks.size())) return;
    const auto& r = roster.ranks[static_cast<size_t>(index) - 1];
    pendingGuildRank_.rights    = r.rights;
    pendingGuildRank_.goldLimit = r.goldLimit;
    pendingGuildRank_.tabRights = r.bankTabRights;
    pendingGuildRank_.tabSlots  = r.bankTabSlotsPerDay;
}

void GameHandler::saveGuildRank(const std::string& rankName) {
    if (selectedGuildRank_ < 1) return;
    const auto& p = pendingGuildRank_;
    // the local realm's CMSG_GUILD_RANK; the panel's gold a day in copper.
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr){
        const uint32_t gold=p.goldLimit>=0xFFFFFFFFu/10000u?0xFFFFFFFFu:p.goldLimit*10000u;
        std::string text=std::to_string(selectedGuildRank_-1)+"\n"+rankName+"\n"+std::to_string(p.rights)+"\n"+std::to_string(gold)+"\n";
        for(size_t t=0;t<6;++t)text+=(t?" ":"")+std::to_string(p.tabRights[t]&0xFFu)+" "+std::to_string(p.tabSlots[t]);
        realm->guildCommand(LocalAction::GuildSetRank,text);}return;}
    if (!socialHandler_) return;
    // Ranks are zero-based on the wire and one-based in the panel.
    socialHandler_->saveGuildRank(static_cast<uint32_t>(selectedGuildRank_ - 1),
                                  p.rights, rankName, p.goldLimit,
                                  p.tabRights.data(), p.tabSlots.data());
}

void GameHandler::setGuildInfoText(const std::string& text) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildInfoText,text.substr(0,kLocalGuildTextBytes));return;} // 4.999
    if (socialHandler_) socialHandler_->setGuildInfoText(text);
}

void GameHandler::takeInboxTextItem(uint32_t mailId) {
    if (socialHandler_) socialHandler_->takeInboxTextItem(mailId);
}

uint32_t GameHandler::getPlayerGuildRankRights() const {
    return socialHandler_ ? socialHandler_->getPlayerGuildRankRights() : 0u;
}

void GameHandler::delGuildRank() {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildDelRank);return;} // 4.996
    if (socialHandler_) socialHandler_->delGuildRank();
}

void GameHandler::setLootMethod(uint8_t method, uint64_t masterGuid, uint8_t threshold) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->setLootMethod(method,threshold,method==2?masterGuid:0);return;} // 4.862, 4.1492 the master looter
    if (socialHandler_) socialHandler_->setLootMethod(method, masterGuid, threshold);
}

void GameHandler::setPartyAssignment(uint8_t assignment, uint64_t guid, bool apply) {
    if (socialHandler_) socialHandler_->setPartyAssignment(assignment, guid, apply);
}

void GameHandler::setRaidSubgroup(const std::string& playerName, uint8_t group) {
    if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm && realm->ready()) { // 4.866 the UI counts groups from one
        if(group>=1&&group<=8)realm->partyCommand(LocalPartyAction::ChangeSubGroup,realm->partyPlayerByName(playerName),group-1);return;
    }
    if (socialHandler_) socialHandler_->setRaidSubgroup(playerName, group);
}

void GameHandler::swapRaidSubgroup(const std::string& a, const std::string& b) {
    if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm && realm->ready()) { // 4.866
        realm->partyCommand(LocalPartyAction::SwapSubGroup,realm->partyPlayerByName(a),0,realm->partyPlayerByName(b));return;
    }
    if (socialHandler_) socialHandler_->swapRaidSubgroup(a, b);
}

void GameHandler::joinBattlefield(uint64_t battlemasterGuid, uint32_t bgTypeId,
                                  uint32_t instanceId, bool asGroup, uint8_t arenaSize, bool rated) {
    if (auto* realm = localServiceRealm()) {
        // Specific-instance admission is implemented with the reserved-world
        // instance layer, not silently redirected to an unrelated new match.
        if (instanceId) { LOG_WARNING("[LOCAL_BG] specific-instance join not yet integrated"); return; }
        const auto service=battlemasterGuid ? battlemasterGuid : getLocalBattlemasterGuid();
        const auto offered=realm->battlegroundProfilesForNpc(service);
        const auto& profiles=realm->battlegroundProfiles();
        const auto profile=std::find_if(profiles.begin(),profiles.end(),[&](const auto& p){return p.id==bgTypeId;});
        if(!service || std::find(offered.begin(),offered.end(),bgTypeId)==offered.end() || profile==profiles.end() ||
           (profile->arena ? (arenaSize!=2 && arenaSize!=3 && arenaSize!=5) : (arenaSize || rated))) {
            LOG_WARNING("[LOCAL_BG] invalid offer/size or unavailable rated authority");return;
        }
        localBgRequestedProfile_ = bgTypeId; getBattlemasterInfo(bgTypeId);
        realm->joinBattleground(service, bgTypeId, asGroup, arenaSize, rated); return;
    }
    if(arenaSize || rated) { LOG_WARNING("[BG] arena join transport is not implemented for external realms");return; }
    if (socialHandler_) socialHandler_->joinBattlefield(battlemasterGuid, bgTypeId, instanceId, asGroup);
}

void GameHandler::leaveBattlefield() {
    if(auto* realm=localServiceRealm()) {
        const auto& view=realm->battlegroundView();
        if(std::any_of(view.slots.begin(),view.slots.end(),[](const auto& q){return q.match&&q.phase>=3;}))
            realm->leaveInstance(); // Host routes current PvP through checked departure, not dungeon return.
        return;
    }
    if (socialHandler_) socialHandler_->leaveBattlefield();
}

void GameHandler::requestBattlefieldList(uint32_t bgTypeId) {
    if (localServiceRealm()) { localBgRequestedProfile_ = bgTypeId; getBattlemasterInfo(bgTypeId); getAvailableBgs(); return; }
    if (socialHandler_) socialHandler_->requestBattlefieldList(bgTypeId);
}

void GameHandler::reportPvpAfk(uint64_t playerGuid) {
    if (auto* realm = localServiceRealm()) { if (playerGuid) realm->reportPvpAfk(playerGuid); return; } // 4.1028
    if (socialHandler_) socialHandler_->reportPvpAfk(playerGuid);
}

void GameHandler::acceptBattlefield(uint32_t queueSlot) {
    if (auto* realm = localServiceRealm()) {
        getBgQueues();
        for (const auto& q : realm->battlegroundView().slots) if (q.phase == 2 &&
            (queueSlot == UINT32_MAX || (queueSlot < 3 && localBgUiTickets_[queueSlot] == q.ticket))) {
            realm->answerBattleground(q.match, true); return;
        }
        return;
    }
    if (socialHandler_) socialHandler_->acceptBattlefield(queueSlot);
}

// ---------------------------------------------------------------------------
// LFG / Dungeon Finder handlers (WotLK 3.3.5a)
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// LFG outgoing packets
// ---------------------------------------------------------------------------

void GameHandler::lfgJoin(const std::vector<uint32_t>& dungeonIds, uint8_t roles) {
    // the local realm's Dungeon Finder: CMSG_LFG_JOIN as an authority command.
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr){std::string list;
        for(const auto id:dungeonIds){if(list.size()>140)break;if(!list.empty())list+=',';list+=std::to_string(id&0x00FFFFFFu);}
        const bool accepted=realm->lfgAction(LocalAction::LfgJoin,0,roles&0xF,list);
        LOG_INFO("[LOCAL_LFG] dungeons=",list," roles=",unsigned(roles)," accepted=",accepted," result=",realm->actionStatus());
        if (!accepted) addUIError(realm->actionStatus());
    }return;}
    if (socialHandler_) socialHandler_->lfgJoin(dungeonIds, roles);
}

void GameHandler::lfgLeave() {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->lfgAction(LocalAction::LfgLeave,0,0);return;}
    if (socialHandler_) socialHandler_->lfgLeave();
}

void GameHandler::requestLfgPlayerLockInfo() {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->lfgAction(LocalAction::LfgLockInfo,0,0);return;}
    if (state != WorldState::IN_WORLD || !socket) return;
    // Payload-free requests. The dungeon finder's ready popup asks for both in
    // its OnShow, so the rewards it is about to draw are the current ones.
    network::Packet pkt = request::lfdPlayerLockInfoRequest();
    socket->send(pkt);
}

void GameHandler::requestLfgPartyLockInfo() {
    // P20 LAN268 CMSG_LFD_PARTY_LOCK_INFO_REQUEST: the realm answers SMSG_LFG_PARTY_INFO.
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->lfgAction(LocalAction::LfgPartyLockInfo,0,0);return;}
    if (state != WorldState::IN_WORLD || !socket) return;
    network::Packet pkt = request::lfdPartyLockInfoRequest();
    socket->send(pkt);
}

void GameHandler::lfgSetRoles(uint8_t roles) {
    // Role checkboxes are client state even before the player queues.
    if (socialHandler_) socialHandler_->lfgSetRoles(roles);
    if (localExploration_ && getLfgState()==LfgState::RoleCheck)
        if (auto* realm=localServiceRealm()) realm->lfgAction(LocalAction::LfgSetRoles,0,roles&0xF);
}

void GameHandler::lfgAcceptProposal(uint32_t proposalId, bool accept) {
    if (localExploration_) {
        if (auto* realm=localServiceRealm()) {
            if (!realm->lfgAction(LocalAction::LfgProposalResult,proposalId,accept?1u:0u)) {
                addUIError(realm->actionStatus());
                LOG_WARNING("[LOCAL_LFG] answer rejected id=",proposalId," reason=",realm->actionStatus());
                if (addonEventCallback_) addonEventCallback_("LFG_PROPOSAL_UPDATE",{});
            }
        }
        return;
    }
    if (socialHandler_) socialHandler_->lfgAcceptProposal(proposalId, accept);
}

void GameHandler::lfgTeleport(bool toLfgDungeon) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->lfgAction(LocalAction::LfgTeleport,0,toLfgDungeon?0u:1u);return;}
    if (socialHandler_) socialHandler_->lfgTeleport(toLfgDungeon);
}

void GameHandler::lfgSetBootVote(bool vote) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->lfgAction(LocalAction::LfgBootVote,0,vote?1u:0u);return;}
    if (socialHandler_) socialHandler_->lfgSetBootVote(vote);
}

void GameHandler::loadAreaTriggerDbc() {
    if (movementHandler_) movementHandler_->loadAreaTriggerDbc();
}

void GameHandler::checkAreaTriggers() {
    if (movementHandler_) movementHandler_->checkAreaTriggers();
}

void GameHandler::requestArenaTeamRoster(uint32_t teamId) {
    if(auto* realm=localServiceRealm();realm&&realm->ready()) {
        if(!realm->requestArenaTeamRoster(teamId))raiseUiError(realm->actionStatus());
        return;
    }
    if (socialHandler_) socialHandler_->requestArenaTeamRoster(teamId);
}

void GameHandler::closeArenaTeamRoster() {
    if(auto* realm=localServiceRealm();realm&&realm->ready()) {
        if(!realm->requestArenaTeamRoster(0))raiseUiError(realm->actionStatus());
    }
}

void GameHandler::requestPvpLog() {
    if(localExploration_) {
        (void)getBgScoreboard();
        if(addonEventCallback_)addonEventCallback_("UPDATE_BATTLEFIELD_SCORE",{});
        return; // Native authority pushes bounded snapshots; no external request.
    }
    if (socialHandler_) socialHandler_->requestPvpLog();
}

// ============================================================
// Spells
// ============================================================

void GameHandler::castSpell(uint32_t spellId, uint64_t targetGuid) {
    if(auto* realm=localServiceRealm()) {
        const auto* player=realm->localPlayer();if(!player)return;
        if(!targetGuid)targetGuid=getTargetGuid();
        if(spellId==SPELL_ID_ATTACK){realm->attack(targetGuid);return;}
        if(spellId==SPELL_ID_HEARTHSTONE){realm->returnHome();return;}
        if(spellId==7266){realm->duelAction(LocalAction::DuelRequest,0,targetGuid);return;} // 4.850 Duel: Spell::EffectDuel
        if(localFishingSpell(spellId)){localFishingRequest_=spellId;return;} // 4.869 TARGET_DEST_CASTER_FISHING: the application finds the water
        // Disenchant, Prospecting, Milling: TARGET_FLAG_ITEM - the item cursor picks what the realm takes apart.
        if(spellId==kLocalDisenchantSpell||spellId==kLocalProspectingSpell||spellId==kLocalMillingSpell){
            if(!isAwaitingItemTarget())beginSpellItemTargeting(spellId,spellId==kLocalDisenchantSpell?"Disenchant":spellId==kLocalProspectingSpell?"Prospecting":"Milling");
            return;
        }
        pushMultiCastSpells(); // 4.366 the totem bar a SPELL_EFFECT_CAST_BUTTON cast reads
#ifndef WOWEE_PS4
        // a destination spell waits for the ground point the cursor picks
        // (SpellIsTargeting); the next left click on the terrain casts it.
        if(const auto* spell=realm->content().spell(spellId);spell&&
           (spell->groundAtTarget||spell->areaAtTarget||spell->channelProfile==4||spell->channelProfile==19||spell->groundAura)) {
            pendingGroundSpell_=spellId;pendingGroundVehicleSlot_=0;pendingGroundPetSpell_=false;
            fireAddonEvent("CURRENT_SPELL_CAST_CHANGED",{});
            return;
        }
#endif
        if(const auto* spell=realm->content().spell(spellId))realm->castSpell(spellId,localSpellCommandTarget(*spell,*player,targetGuid,realm->players()));
        return;
    }
    if (spellHandler_) spellHandler_->castSpell(spellId, targetGuid);
}

void GameHandler::cancelCast() {
    if(auto* realm=localServiceRealm()){realm->cancelCast();return;}
    if (spellHandler_) spellHandler_->cancelCast();
}

void GameHandler::startCraftQueue(uint32_t spellId, int count) {
    if (spellHandler_) spellHandler_->startCraftQueue(spellId, count);
}

void GameHandler::cancelCraftQueue() {
    if (spellHandler_) spellHandler_->cancelCraftQueue();
}

void GameHandler::cancelAura(uint32_t spellId) {
    if(auto* r=localServiceRealm()){const auto* p=r->localPlayer();if(p&&p->formSpellId==spellId)r->cancelForm(spellId);else r->cancelStatAura(spellId);return;}
    if (spellHandler_) spellHandler_->cancelAura(spellId);
}

uint32_t GameHandler::getTempEnchantRemainingMs(uint32_t slot) const {
    return inventoryHandler_ ? inventoryHandler_->getTempEnchantRemainingMs(slot) : 0u;
}

void GameHandler::handlePetSpells(network::Packet& packet) {
    if (spellHandler_) spellHandler_->handlePetSpells(packet);
}

void GameHandler::sendPetAction(uint32_t action, uint64_t targetGuid) {
    if (auto* realm = localServiceRealm()) {
        if (!hasPet()) return;
        realm->sendPetAction(getPetGuid(), action, targetGuid);
        return;
    }
    if (spellHandler_) spellHandler_->sendPetAction(action, targetGuid);
}

void GameHandler::dismissCritter() {
    if (activeCritterGuid_ == 0 || !getSocket() || getState() != WorldState::IN_WORLD) return;
    const uint16_t wire = wireOpcode(Opcode::CMSG_DISMISS_CRITTER);
    if (wire == 0xFFFF) return;   // expansion has no such opcode
    auto pkt = DismissCritterPacket::build(activeCritterGuid_);
    getSocket()->send(pkt);
    LOG_INFO("Dismissing companion: guid=0x", std::hex, activeCritterGuid_, std::dec,
             " summonedBy=", activeCritterSpellId_);
    // The server confirms by clearing the critter field; leave the local state
    // alone so a refused dismiss does not leave the client thinking it worked.
}

void GameHandler::dismissPet() {
    if (auto* realm = localServiceRealm()) {
        if (hasPet()) realm->dismissPet(getPetGuid());
        return;
    }
    if (spellHandler_) spellHandler_->dismissPet();
}

void GameHandler::togglePetSpellAutocast(uint32_t spellId) {
    if (auto* realm = localServiceRealm()) {
        if (!hasPet() || !spellId) return;
        realm->setPetSpellAutocast(getPetGuid(), spellId, !isPetSpellAutocast(spellId));
        // The authority snapshot redraws the ring after acceptance. A refused
        // request must never leave an optimistic client-only toggle behind.
        return;
    }
    if (spellHandler_) spellHandler_->togglePetSpellAutocast(spellId);
}

void GameHandler::renamePet(const std::string& newName) {
    if (spellHandler_) spellHandler_->renamePet(newName);
}

void GameHandler::requestStabledPetList() {
    if (spellHandler_) spellHandler_->requestStabledPetList();
}

void GameHandler::stablePet(uint8_t slot) {
    if (auto* realm = localServiceRealm()) { // 4.1037 the authority picks the first free slot
        (void)slot;
        if (stableMasterGuid_) realm->stablePet(stableMasterGuid_);
        return;
    }
    if (spellHandler_) spellHandler_->stablePet(slot);
}

void GameHandler::buyStableSlot() {
    if (spellHandler_) spellHandler_->buyStableSlot();
}

void GameHandler::abandonPet() {
    if (auto* realm = localServiceRealm()) { // 4.1037
        if (hasPet()) realm->abandonPet(getPetGuid());
        return;
    }
    if (spellHandler_) spellHandler_->abandonPet();
}

// CMSG_UNLEARN_SKILL carries the skill line and nothing else.
// HandleUnlearnSkillOpcode drops anything that is not a primary profession, so
// a mistaken call costs nothing, but the confirmation dialog in front of it is
// there because forgetting one is expensive to undo.
void GameHandler::unlearnSkill(uint32_t skillId) {
    if (skillId == 0 || getState() != WorldState::IN_WORLD || !getSocket()) return;
    network::Packet pkt = request::unlearnSkill(skillId);
    getSocket()->send(pkt);
    LOG_INFO("Sent CMSG_UNLEARN_SKILL: skill=", skillId);
}

// An empty message. The server resets everything the player is saved to, or
// everything the group is if they lead one, and reads no body at all.
void GameHandler::resetInstances() {
    if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm && realm->ready()) {
        realm->resetInstances();return; // 2.96 the local realm's Player::ResetInstances
    }
    if (getState() != WorldState::IN_WORLD || !getSocket()) return;
    network::Packet pkt = request::resetInstances();
    getSocket()->send(pkt);
    LOG_INFO("Sent CMSG_RESET_INSTANCES");
}

void GameHandler::unstablePet(uint32_t petNumber) {
    if (auto* realm = localServiceRealm()) { // 4.1037
        if (stableMasterGuid_ && petNumber) realm->unstablePet(stableMasterGuid_, petNumber);
        return;
    }
    if (spellHandler_) spellHandler_->unstablePet(petNumber);
}

void GameHandler::handleListStabledPets(network::Packet& packet) {
    if (spellHandler_) spellHandler_->handleListStabledPets(packet);
}

void GameHandler::setActionBarSlot(int slot, ActionBarSlot::Type type, uint32_t id) {
    if (slot < 0 || slot >= ACTION_BAR_SLOTS) return;
    actionBar[slot].type = type;
    actionBar[slot].id = id;
    if (slot >= 132) pushMultiCastSpells(); // 4.366 the totem bar
    // Pre-query item information so action bar displays item name instead of "Item" placeholder
    if (type == ActionBarSlot::ITEM && id != 0) {
        queryItemInfo(id, 0);
    }
    saveCharacterConfig();
    // Notify Lua addons that the action bar changed
        fireAddonEvent("ACTIONBAR_SLOT_CHANGED", {std::to_string(slot + 1)});
        fireAddonEvent("ACTIONBAR_UPDATE_STATE", {});
    // Notify the server so the action bar persists across relogs.
    if (isInWorld() && !localExploration_ && socket) {
        const bool classic = isClassicLikeExpansion();
        auto pkt = SetActionButtonPacket::build(
            static_cast<uint8_t>(slot),
            static_cast<uint8_t>(type),
            id,
            classic);
        socket->send(pkt);
    }
}

void GameHandler::setGroupAssistant(uint64_t guid, bool apply) {
    if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm && realm->ready()) { // 4.866
        realm->partyCommand(LocalPartyAction::Assistant,guid,apply?1u:0u);return;
    }
    if (socialHandler_) socialHandler_->setGroupAssistant(guid, apply);
}

void GameHandler::requestBattlefieldPositions() {
    // HandleBattlegroundPlayerPositionsOpcode on the local realm: no player positions, then the flag
    // carriers (the Alliance flag's, then the Horde flag's) at their x/y.
    if (auto* realm = localServiceRealm()) {
        if (!socialHandler_) return;
        std::vector<BgPlayerPosition> rows;
        const auto view = realm->battlegroundObjectiveView();
        for (const auto carrier : view.carriers) {
            if (!carrier) continue;
            for (const auto& other : realm->players()) if (other.guid == carrier) {
                BgPlayerPosition pos; pos.guid = carrier; pos.wowX = other.x; pos.wowY = other.y; pos.group = 1;
                rows.push_back(pos); break;
            }
        }
        socialHandler_->setBgPlayerPositions(std::move(rows));
        return;
    }
    if (socialHandler_) socialHandler_->requestBattlefieldPositions();
}

void GameHandler::requestContactList() {
    if (socialHandler_) socialHandler_->requestContactList();
}

uint32_t GameHandler::getPlayerGuildRankIndex() const {
    return socialHandler_ ? socialHandler_->getPlayerGuildRankIndex() : 0xFFFFFFFFu;
}

float GameHandler::getSpellCooldown(uint32_t spellId) const {
    if (spellHandler_) return spellHandler_->getSpellCooldown(spellId);
    return 0;
}

float GameHandler::getSpellCooldownTotal(uint32_t spellId) const {
    if (spellHandler_) return spellHandler_->getSpellCooldownTotal(spellId);
    return 0;
}

// ============================================================
// Talents
// ============================================================

void GameHandler::learnTalent(uint32_t talentId, uint32_t requestedRank) {
    if (spellHandler_) spellHandler_->learnTalent(talentId, requestedRank);
}

uint8_t GameHandler::localPetTalentTree() const {
    if (localExploration_ || localPetTalentTree_ < kLocalPetTalentTrees || !petGuid_) return localPetTalentTree_;
    if (auto pet = std::dynamic_pointer_cast<Unit>(entityController_->getEntityManager().getEntity(petGuid_))) {
        if (const auto* family = localCreatureFamily(getCreatureFamily(pet->getEntry())))
            if (family->talentType < kLocalPetTalentTrees) return static_cast<uint8_t>(family->talentType);
    }
    for (uint32_t spell : localPetTalentSpells_)
        for (uint8_t tree = 0; tree < kLocalPetTalentTrees; ++tree)
            if (localPetTalentBySpell(spell, tree)) return tree;
    return localPetTalentTree_;
}

void GameHandler::applyOnlinePetTalents(uint32_t unspent, const std::vector<std::pair<uint32_t, uint8_t>>& talents) {
    // Held as the local realm holds it: the rank spell of each learned talent (what Pet::HasSpell answers for), and the
    // pet's whole allowance - free plus spent, one point a rank - so the readers' "max - spent" is the free count.
    std::vector<uint32_t> spells;
    uint32_t spent = 0;
    for (const auto& [talentId, rank0] : talents) {
        const auto* row = localPetTalent(talentId);
        if (!row || rank0 >= row->rankCount) continue;
        spells.push_back(row->ranks[rank0]);
        spent += rank0 + 1u;
    }
    std::sort(spells.begin(), spells.end());
    localPetTalentSpells_ = std::move(spells);
    localPetTalentPointsMax_ = static_cast<uint8_t>(std::min<uint32_t>(unspent + spent, 255));
    localPetTalentTree_ = kLocalNoPetTalentTree;   // resolved from the pet's family when asked (localPetTalentTree)
    fireAddonEvent("PET_TALENT_UPDATE", {});        // as the local realm's projection does
}

void GameHandler::learnPetTalent(uint32_t talentId, uint32_t rank0) {
    auto* realm = localServiceRealm();
    if (!realm && petGuid_ && !localExploration_ && isInWorld()) {
        // HandlePetLearnTalent: uint64 pet + uint32 talent + uint32 requested rank (0-based).
        network::Packet pkt = request::petLearnTalent(petGuid_, talentId, rank0);
        socket->send(pkt);
        return;
    }
    if (!realm || !petGuid_) return;
    if (!realm->learnPetTalent(petGuid_, talentId, rank0)) raiseUiError(realm->actionStatus());
}

void GameHandler::switchTalentSpec(uint8_t newSpec) {
    if (spellHandler_) spellHandler_->switchTalentSpec(newSpec);
}

void GameHandler::confirmPetUnlearn() {
    if (spellHandler_) spellHandler_->confirmPetUnlearn();
}

void GameHandler::confirmTalentWipe() {
    if (spellHandler_) spellHandler_->confirmTalentWipe();
}

void GameHandler::sendAlterAppearance(uint32_t hairStyleEntry, uint32_t hairColor,
                                      uint32_t facialHairEntry, uint32_t skinColorEntry) {
    // the local realm's HandleAlterAppearance; its refusal is the realm's action status.
    if (auto* realm = localServiceRealm()) {
        if (realm->alterAppearance(hairStyleEntry, hairColor, facialHairEntry, skinColorEntry)) {
            addSystemChatMessage("Hairstyle changed.");
            barberShopOpen_ = false;
            fireAddonEvent("BARBER_SHOP_CLOSE", {});
        }
        return;
    }
    if (socialHandler_) {
        socialHandler_->sendAlterAppearance(hairStyleEntry, hairColor,
                                            facialHairEntry, skinColorEntry);
    }
}

// ============================================================
// Group/Party
// ============================================================

void GameHandler::inviteToGroup(const std::string& playerName) {
    if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm && realm->ready()) {
        realm->partyCommand(LocalPartyAction::Invite,realm->partyPlayerByName(playerName));return;
    }
    if (socialHandler_) socialHandler_->inviteToGroup(playerName);
}

void GameHandler::acceptGroupInvite() {
    if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm && realm->ready()) {
        realm->partyCommand(LocalPartyAction::Accept,0,realm->partyView().inviteId);return;
    }
    if (socialHandler_) socialHandler_->acceptGroupInvite();
}

void GameHandler::declineGroupInvite() {
    if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm && realm->ready()) {
        realm->partyCommand(LocalPartyAction::Decline,0,realm->partyView().inviteId);return;
    }
    if (socialHandler_) socialHandler_->declineGroupInvite();
}

void GameHandler::leaveGroup() {
    if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm && realm->ready()) {
        realm->partyCommand(LocalPartyAction::Leave);return;
    }
    if (socialHandler_) socialHandler_->leaveGroup();
}

void GameHandler::convertToRaid() {
    if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr;realm && realm->ready()) { // 4.866
        realm->partyCommand(LocalPartyAction::ConvertToRaid);return;
    }
    if (socialHandler_) socialHandler_->convertToRaid();
}

void GameHandler::sendSetLootMethod(uint32_t method, uint32_t threshold, uint64_t masterLooterGuid) {
    if (socialHandler_) socialHandler_->sendSetLootMethod(method, threshold, masterLooterGuid);
}

// ============================================================
// Guild Handlers
// ============================================================

void GameHandler::kickGuildMember(const std::string& playerName) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildRemove,playerName);return;} // 4.852
    if (socialHandler_) socialHandler_->kickGuildMember(playerName);
}

void GameHandler::disbandGuild() {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildDisband);return;} // 4.852
    if (socialHandler_) socialHandler_->disbandGuild();
}

void GameHandler::setGuildLeader(const std::string& name) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildLeader,name);return;} // 4.852
    if (socialHandler_) socialHandler_->setGuildLeader(name);
}

void GameHandler::setGuildPublicNote(const std::string& name, const std::string& note) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildPublicNote,name+"\n"+note);return;} // 4.858
    if (socialHandler_) socialHandler_->setGuildPublicNote(name, note);
}

void GameHandler::setGuildOfficerNote(const std::string& name, const std::string& note) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildOfficerNote,name+"\n"+note);return;} // 4.858
    if (socialHandler_) socialHandler_->setGuildOfficerNote(name, note);
}

void GameHandler::acceptGuildInvite() {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildAccept);return;} // 4.852
    if (socialHandler_) socialHandler_->acceptGuildInvite();
}

void GameHandler::declineGuildInvite() {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildDecline);return;} // 4.852
    if (socialHandler_) socialHandler_->declineGuildInvite();
}

void GameHandler::submitGmTicket(const std::string& text) {
    if (chatHandler_) chatHandler_->submitGmTicket(text);
}

void GameHandler::reportGmLag(uint32_t lagType) {
    if (chatHandler_) chatHandler_->reportGmLag(lagType);
}

void GameHandler::updateGmTicket(const std::string& text) {
    if (chatHandler_) chatHandler_->updateGmTicket(text);
}

void GameHandler::destroyTotem(int slot) {
    // CMSG_TOTEM_DESTROYED carries the slot and nothing else on these
    // expansions; the guid form arrived a expansion later than any of them.
    // the local realm's own CMSG_TOTEM_DESTROYED: the summon slot 1-4.
    if (auto* realm = localServiceRealm()) {
        if (slot >= 0 && slot <= 3) realm->destroyTotem(static_cast<uint8_t>(slot + 1));
        return;
    }
    if (slot < 0 || slot > 3 || !isInWorld() || !getSocket()) return;
    network::Packet pkt(wireOpcode(Opcode::CMSG_TOTEM_DESTROYED));
    pkt.writeUInt8(static_cast<uint8_t>(slot));
    getSocket()->send(pkt);
}

void GameHandler::deleteGmTicket() {
    if (socialHandler_) socialHandler_->deleteGmTicket();
}

void GameHandler::requestGmTicket() {
    if (socialHandler_) socialHandler_->requestGmTicket();
}

void GameHandler::requestGmSystemStatus() {
    if (socialHandler_) socialHandler_->requestGmSystemStatus();
}

void GameHandler::requestGuildEventLog() {
    if (socialHandler_) socialHandler_->requestGuildEventLog();
}

const std::vector<GuildEventLogEntry>& GameHandler::getGuildEventLog() const {
    static const std::vector<GuildEventLogEntry> empty;
    return socialHandler_ ? socialHandler_->getGuildEventLog() : empty;
}

void GameHandler::queryGuildInfo(uint32_t guildId) {
    if (socialHandler_) socialHandler_->queryGuildInfo(guildId);
}

const std::string& GameHandler::lookupGuildName(uint32_t guildId) {
    static const std::string kEmpty;
    if (socialHandler_) return socialHandler_->lookupGuildName(guildId);
    return kEmpty;
}

uint32_t GameHandler::getEntityGuildId(uint64_t guid) const {
    if (socialHandler_) return socialHandler_->getEntityGuildId(guid);
    return 0;
}

void GameHandler::createGuild(const std::string& guildName) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildCreate,guildName);return;} // 4.852
    if (socialHandler_) socialHandler_->createGuild(guildName);
}

void GameHandler::addGuildRank(const std::string& rankName) {
    if(localExploration_){if(auto* realm=localAuctionRealm_?localAuctionRealm_():nullptr)realm->guildCommand(LocalAction::GuildAddRank,rankName);return;} // 4.996
    if (socialHandler_) socialHandler_->addGuildRank(rankName);
}

void GameHandler::deleteGuildRank() {
    if (socialHandler_) socialHandler_->deleteGuildRank();
}

// GOSSIP_OPTION_TABARDDESIGNER: SendTabardVendorActivate - the client's OPEN_TABARD_FRAME, the design starting from
// the guild's emblem (TabardModel::InitializeTabardColors).
void GameHandler::openTabardDesigner(uint64_t npcGuid) {
    tabardDesigner_ = npcGuid;
    std::array<uint8_t,5> emblem{};
    tabardDesign_ = localGuildEmblem(emblem) ? emblem : std::array<uint8_t,5>{};
    fireAddonEvent("OPEN_TABARD_FRAME", {});
}
bool GameHandler::localGuildEmblem(std::array<uint8_t,5>& emblem) const {
    const auto* realm = localServiceRealm();
    if (!realm || !realm->guildView().id) return false;
    emblem = realm->guildView().emblem;
    return true;
}
bool GameHandler::guildEmblemOf(uint64_t guid, std::array<uint8_t,5>& emblem) const {
    const auto* realm = localServiceRealm();
    if (!realm || !realm->guildView().id) return false;
    const auto& members = realm->guildView().members;
    if (std::none_of(members.begin(), members.end(), [&](const auto& m) { return m.guid == guid; })) return false;
    emblem = realm->guildView().emblem;
    return true;
}
bool GameHandler::saveTabardDesign() {
    auto* realm = localServiceRealm();
    if (!realm && tabardDesigner_ && getState() == WorldState::IN_WORLD && getSocket()) {
        // an external realm: MSG_SAVE_GUILD_EMBLEM, AzerothCore GuildPackets.cpp SaveGuildEmblem::Read -
        // Vendor guid, EStyle, EColor, BStyle, BColor, Bg - the order tabardDesign_ keeps. The answer is
        // PlayerSaveGuildEmblem's int32 Error, read by the MSG_SAVE_GUILD_EMBLEM handler.
        const uint32_t wire = wireOpcode(Opcode::MSG_SAVE_GUILD_EMBLEM);
        if (wire == 0xFFFF) return false;
        getSocket()->send(wotlk_misc::buildSaveGuildEmblem(static_cast<uint16_t>(wire), tabardDesigner_,
            tabardDesign_[0], tabardDesign_[1], tabardDesign_[2], tabardDesign_[3], tabardDesign_[4]));
        tabardSavePending_ = true;                   // 4.1940 until MSG_SAVE_GUILD_EMBLEM answers
        fireAddonEvent("TABARD_SAVE_PENDING", {});
        return true;
    }
    if (!realm || !tabardDesigner_) return false;
    const bool ok = realm->saveGuildEmblem(tabardDesigner_, tabardDesign_);
    if (!ok) raiseUiError(realm->actionStatus());
    return ok;
}

bool GameHandler::canSaveTabardNow() const {
    if (!tabardDesigner_ || tabardSavePending_) return false;
    if (const auto* realm = localServiceRealm()) {
        const auto* self = realm->localPlayer();
        return self && realm->guildView().id && realm->guildView().rank == 0 && self->money >= kLocalGuildEmblemPrice;
    }
    return isInGuild() && getPlayerGuildRankIndex() == 0 && getMoneyCopper() >= kLocalGuildEmblemPrice;
}

void GameHandler::requestPetitionShowlist(uint64_t npcGuid) {
    // WorldSession::SendPetitionShowList at a petitioner of the local realm: a tabard designer lists the guild
    // charter, every other petitioner the three arena charters (index, item, display 16161, cost, signatures).
    if (auto* realm = localServiceRealm()) {
        if (!socialHandler_) return;
        bool tabard = false, petitioner = false;
        for (const auto& n : realm->npcs()) if (n.guid == npcGuid) { tabard = n.tabardDesigner; petitioner = n.petitioner; }
        if (!petitioner) return;
        PetitionShowlistData data; data.npcGuid = npcGuid;
        const auto add = [&](uint32_t index, uint8_t type) {
            PetitionShowlistData::Charter c; c.index = index; c.itemId = localCharterItem(type); c.displayId = 16161;
            c.cost = localCharterCost(type); c.unknown = type == kLocalGuildCharterType ? 0 : type; c.requiredSigs = localPetitionRequiredSigns(type);
            data.charters.push_back(c);
        };
        if (tabard) add(1, kLocalGuildCharterType); else { add(1, 2); add(2, 3); add(3, 5); }
        const auto& first = data.charters.front();
        data.itemId = first.itemId; data.displayId = first.displayId; data.cost = first.cost; data.charterType = first.unknown; data.requiredSigs = first.requiredSigs;
        socialHandler_->applyPetitionShowlist(data);
        return;
    }
    if (socialHandler_) socialHandler_->requestPetitionShowlist(npcGuid);
}

void GameHandler::buyPetition(uint64_t npcGuid, const std::string& guildName,
                              uint32_t clientIndex) {
    if (auto* realm = localServiceRealm()) { // 4.962
        if (!realm->petitionCommand(LocalAction::PetitionBuy, npcGuid, clientIndex, guildName)) raiseUiError(realm->actionStatus());
        return;
    }
    if (socialHandler_) socialHandler_->buyPetition(npcGuid, guildName, clientIndex);
}

// the charter a signer was shown closes once signed (AzerothCore's "close at signer side", PetitionsHandler.cpp:532)
// or declined - the local realm already cleared it - and the
// stock PetitionFrame hides on PETITION_CLOSED (PetitionFrame.xml:380); its own close button only calls ClosePetition.
void GameHandler::closeShownPetition() {
    if (socialHandler_) socialHandler_->clearPetitionSignaturesUI();
    fireAddonEvent("PETITION_CLOSED", {});
}

void GameHandler::signPetition(uint64_t petitionGuid) {
    if (auto* realm = localServiceRealm()) { realm->petitionCommand(LocalAction::PetitionSign, 0, uint32_t(petitionGuid)); closeShownPetition(); return; } // 4.962
    if (socialHandler_) socialHandler_->signPetition(petitionGuid);   // closed on its SMSG_PETITION_SIGN_RESULTS
}

void GameHandler::declinePetition(uint64_t petitionGuid) {
    if (auto* realm = localServiceRealm()) { realm->petitionCommand(LocalAction::PetitionDecline, 0, uint32_t(petitionGuid)); closeShownPetition(); return; } // 4.962
    // an external realm hears the refusal: MSG_PETITION_DECLINE with the petition guid
    // (AzerothCore PetitionsHandler.cpp HandlePetitionDeclineOpcode: `recvData >> petitionguid`).
    if (petitionGuid != 0 && getState() == WorldState::IN_WORLD && getSocket()) {
        const uint32_t wire = wireOpcode(Opcode::MSG_PETITION_DECLINE);
        if (wire != 0xFFFF) getSocket()->send(wotlk_misc::buildGuid(static_cast<uint16_t>(wire), petitionGuid));
    }
    closeShownPetition();
}

void GameHandler::turnInPetition(uint64_t petitionGuid) {
    if (auto* realm = localServiceRealm()) { realm->petitionCommand(LocalAction::PetitionTurnIn, 0, uint32_t(petitionGuid)); return; } // 4.962
    if (socialHandler_) socialHandler_->turnInPetition(petitionGuid);
}

void GameHandler::offerPetition(uint64_t petitionGuid, uint64_t targetGuid) {
    if (auto* realm = localServiceRealm()) { realm->petitionCommand(LocalAction::PetitionOffer, targetGuid, uint32_t(petitionGuid)); return; } // 4.962
    if (socialHandler_) socialHandler_->offerPetition(petitionGuid, targetGuid);
}

// ============================================================
// Loot, Gossip, Vendor
// ============================================================

void GameHandler::lootTarget(uint64_t guid) {
    if (inventoryHandler_) inventoryHandler_->lootTarget(guid);
}

void GameHandler::lootItem(uint8_t slotIndex, bool confirmed) {
    if (inventoryHandler_) inventoryHandler_->lootItem(slotIndex, confirmed);
}

void GameHandler::confirmPendingLoot() {
    if (inventoryHandler_) inventoryHandler_->confirmPendingLoot();
}

void GameHandler::confirmBindOnUse() {
    if (inventoryHandler_) inventoryHandler_->confirmBindOnUse();
}

void GameHandler::lootMoney() {
    if (inventoryHandler_) inventoryHandler_->lootMoney();
}

void GameHandler::cancelTempEnchantment(uint8_t handIndex) {
    if (inventoryHandler_) inventoryHandler_->cancelTempEnchantment(handIndex);
}

void GameHandler::closeLoot() {
    if (inventoryHandler_) inventoryHandler_->closeLoot();
}

void GameHandler::scheduleGameObjectLootOpen(uint64_t guid, float delaySeconds, uint8_t attempts) {
    if (guid == 0) return;
    clearPendingGameObjectLootOpen(guid);
    PendingLootOpen pending;
    pending.guid = guid;
    pending.timer = std::max(0.0f, delaySeconds);
    pending.remainingAttempts = std::max<uint8_t>(attempts, 1);
    pendingGameObjectLootOpens_.push_back(pending);
}

bool GameHandler::isFishingHoleGameObject(uint64_t guid) const {
    if (guid == 0 || !entityController_) return false;
    auto entity = entityController_->getEntityManager().getEntity(guid);
    if (!entity || entity->getType() != ObjectType::GAMEOBJECT) return false;
    const auto* info = getCachedGameObjectInfo(
        std::static_pointer_cast<GameObject>(entity)->getEntry());
    return info && info->type == kGoTypeFishingHole;
}

void GameHandler::clearPendingGameObjectLootOpen(uint64_t guid) {
    pendingGameObjectLootOpens_.erase(
        std::remove_if(pendingGameObjectLootOpens_.begin(), pendingGameObjectLootOpens_.end(),
                       [guid](const PendingLootOpen& pending) {
                           return guid == 0 || pending.guid == guid;
                       }),
        pendingGameObjectLootOpens_.end());
}

bool GameHandler::hasPendingGameObjectLootOpen(uint64_t guid) const {
    if (guid == 0) return false;
    return std::any_of(pendingGameObjectLootOpens_.begin(), pendingGameObjectLootOpens_.end(),
                       [guid](const PendingLootOpen& pending) {
                           return pending.guid == guid;
                       });
}

bool GameHandler::isGatherGameObject(uint64_t guid) const {
    if (guid == 0 || !entityController_) return false;
    auto entity = entityController_->getEntityManager().getEntity(guid);
    if (!entity || entity->getType() != ObjectType::GAMEOBJECT) return false;

    auto go = std::static_pointer_cast<GameObject>(entity);
    const GameObjectQueryResponseData* goInfo = getCachedGameObjectInfo(go->getEntry());
    return gatherSpellForGameObject(goInfo, go->getName()) != 0;
}

void GameHandler::despawnCreatureLocally(uint64_t guid) {
    if (guid == 0 || !entityController_) return;

    auto& entityManager = entityController_->getEntityManager();
    auto entity = entityManager.getEntity(guid);
    if (!entity || entity->getType() != ObjectType::UNIT) return;

    if (creatureDespawnCallback_) creatureDespawnCallback_(guid);
    entityManager.removeEntity(guid);

    if (combatHandler_ && guid == combatHandler_->getAutoAttackTargetGuid()) stopAutoAttack();
    if (getTargetGuid() == guid) setTargetGuidRaw(0);
    tabCycleStale = true;

    LOG_INFO("Locally despawned looted corpse: 0x", std::hex, guid, std::dec);
}

void GameHandler::despawnGameObjectLocally(uint64_t guid) {
    if (guid == 0 || !entityController_) return;

    auto& entityManager = entityController_->getEntityManager();
    auto entity = entityManager.getEntity(guid);
    if (!entity || entity->getType() != ObjectType::GAMEOBJECT) return;

    if (gameObjectDespawnCallback_) gameObjectDespawnCallback_(guid);
    entityManager.removeEntity(guid);

    clearPendingGameObjectLootOpen(guid);
    if (lastInteractedGoGuid_ == guid) lastInteractedGoGuid_ = 0;
    if (pendingGameObjectInteractGuid_ == guid) pendingGameObjectInteractGuid_ = 0;
    if (getTargetGuid() == guid) setTargetGuidRaw(0);
    tabCycleStale = true;

    LOG_INFO("Locally despawned game object: 0x", std::hex, guid, std::dec);
}

void GameHandler::lootMasterGive(uint8_t lootSlot, uint64_t targetGuid) {
    if (inventoryHandler_) inventoryHandler_->lootMasterGive(lootSlot, targetGuid);
}

bool GameHandler::interactWithAreaSpiritHealer(uint64_t guid) {
    if(!isInWorld()||(!isPlayerDead()&&!isPlayerGhost()))return false;
    const auto entity=getEntityManager().getEntity(guid);
    const auto* unit=dynamic_cast<Unit*>(entity.get());
    if(!unit||!(unit->getNpcFlags()&(NPC_FLAG_SPIRIT_GUIDE|NPC_FLAG_SPIRIT_HEALER)))return false;
    if(localServiceRealm()&&!(unit->getNpcFlags()&NPC_FLAG_SPIRIT_GUIDE))return false;
    queryAreaSpiritHealer(guid);
    return localServiceRealm()!=nullptr; // External path retains existing gossip continuation.
}
void GameHandler::interactWithNpc(uint64_t guid) {
    if (!isInWorld()) return;
    if (localServiceRealm() && openLocalBattlemaster(guid)) return;
    // A dead player at an area spirit healer is a different conversation. The
    // battleground ones do not answer a gossip hello at all - they answer
    // CMSG_AREA_SPIRIT_HEALER_QUERY with the seconds to the next mass
    // resurrection, and the client has to ask. Nothing here ever asked, so the
    // reply never came, the countdown never appeared, and the queue that
    // actually resurrects anyone was never joined.
    if(interactWithAreaSpiritHealer(guid))return;
    // Only to a unit the server says has something to say. UNIT_NPC_FLAGS is
    // zero for a creature that is not a questgiver, vendor, trainer, healer or
    // any of the rest, and a hello sent to one of those is answered with the
    // default gossip text - which is how a dog came to greet the player by
    // name through a full conversation window with nothing in it but Goodbye.
    //
    // Zero is a real answer rather than a missing one: an update block carries
    // only the fields that are set, so a creature with no NPC flags and one
    // whose flags have not arrived are the same case and both mean there is
    // nothing here to talk to.
    if (auto entity = getEntityManager().getEntity(guid)) {
        if (auto* unit = dynamic_cast<Unit*>(entity.get())) {
            if (!unit->isInteractable()) {
                LOG_DEBUG("interactWithNpc: 0x", std::hex, guid, std::dec,
                          " has no NPC flags; no gossip hello sent");
                return;
            }
        }
    }

    if (auto* realm = localServiceRealm()) {
        // a ghost at a spirit healer: SMSG_SPIRIT_HEALER_CONFIRM's prompt (CONFIRM_XP_LOSS), as the reference's
        // GOSSIP_OPTION_SPIRITHEALER sends it; AcceptXPLoss answers with activateSpiritHealer.
        if (isPlayerGhost()) if (const auto entity = getEntityManager().getEntity(guid))
            if (const auto* unit = dynamic_cast<Unit*>(entity.get()); unit && (unit->getNpcFlags() & NPC_FLAG_SPIRIT_HEALER)) {
                resurrectCasterGuid_ = guid; resurrectCasterName_.clear(); resurrectIsSpiritHealer_ = true; resurrectRequestPending_ = true;
                fireAddonEvent("CONFIRM_XP_LOSS", {});
                return;
            }
        if (realm->interact(guid) && localNpcDialogueCallback_) localNpcDialogueCallback_(guid);
        return;
    }
    if (!socket) return;
    // a unit with UNIT_NPC_FLAG_SPELLCLICK (0x01000000) is clicked, not greeted: the 3.3.5a client sends
    // CMSG_SPELLCLICK (uint64; WorldSession::HandleSpellClick -> Unit::HandleSpellClick, npc_spellclick_spells - the
    // vehicles and quest mounts), and a gossip hello only for a unit that also offers gossip.
    constexpr uint32_t kNpcFlagSpellClick = 0x01000000u, kNpcFlagGossip = 0x00000001u;
    // a raid or party member who is a vehicle (a multi-passenger mount, SMSG_PLAYER_VEHICLE_DATA) is entered
    // with CMSG_PLAYER_VEHICLE_ENTER, as the 3.3.5a client does on a right click (HandleEnterPlayerVehicle checks the
    // group, the free seat and the interaction distance itself).
    if (playerVehicleIds_.count(guid) && vehicleId_ == 0) {
        for (const auto& member : getPartyData().members)
            if (member.guid == guid) { sendEnterPlayerVehicle(guid); return; }
    }
    if (auto entity = getEntityManager().getEntity(guid)) {
        if (auto* unit = dynamic_cast<Unit*>(entity.get());
            unit && (unit->getNpcFlags() & kNpcFlagSpellClick) && !(unit->getNpcFlags() & kNpcFlagGossip)) {
            network::Packet click(wireOpcode(Opcode::CMSG_SPELLCLICK));
            click.writeUInt64(guid);
            socket->send(click);
            return;
        }
        // a battlemaster without gossip (UNIT_NPC_FLAG_BATTLEMASTER 0x00100000) is greeted with
        // CMSG_BATTLEMASTER_HELLO, which the server answers with the battleground list; one with gossip keeps the
        // gossip hello (its GOSSIP_OPTION_BATTLEFIELD sends the same list).
        constexpr uint32_t kNpcFlagBattlemaster = 0x00100000u;
        if (auto* unit = dynamic_cast<Unit*>(entity.get());
            unit && (unit->getNpcFlags() & kNpcFlagBattlemaster) && !(unit->getNpcFlags() & kNpcFlagGossip)) {
            sendBattlemasterHello(guid);
            return;
        }
        // a flight master without gossip is asked for its routes directly: CMSG_TAXIQUERYAVAILABLENODES
        // (AzerothCore TaxiHandler.cpp HandleTaxiQueryAvailableNodes: guid), answered with SMSG_SHOWTAXINODES, or
        // with SMSG_NEW_TAXI_PATH when this is the first visit. One with gossip keeps the hello (its
        // GOSSIP_OPTION_TAXIVENDOR sends the same map).
        if (auto* unit = dynamic_cast<Unit*>(entity.get());
            unit && (unit->getNpcFlags() & NPC_FLAG_FLIGHT_MASTER) &&
            !(unit->getNpcFlags() & (kNpcFlagGossip | NPC_FLAG_QUESTGIVER))) {
            // P20 a node SMSG_TAXINODE_STATUS called unknown (TaxiHandler.cpp SendTaxiStatus: uint8 0 when
            // !m_taxi.IsTaximaskNodeKnown) is asked with CMSG_ENABLETAXI, which Opcodes.cpp routes to the same
            // HandleTaxiQueryAvailableNodes (guid): SendLearnNewTaxiNode learns it, else SendTaxiMenu.
            if (auto st = taxiNpcHasRoutes_.find(guid); st != taxiNpcHasRoutes_.end() && !st->second) {
                socket->send(request::enableTaxi(guid));
                return;
            }
            socket->send(TaxiQueryAvailableNodesPacket::build(guid));
            return;
        }
        // the same for a trainer (CMSG_TRAINER_LIST, AzerothCore HandleTrainerListOpcode -> SMSG_TRAINER_LIST)
        // and a tabard designer (MSG_TABARDVENDOR_ACTIVATE, HandleTabardVendorActivateOpcode answers with the
        // designer's guid) that offer neither gossip nor quests.
        constexpr uint32_t kNpcFlagTabardDesigner = 0x00040000u;
        if (auto* unit = dynamic_cast<Unit*>(entity.get());
            unit && !(unit->getNpcFlags() & (kNpcFlagGossip | NPC_FLAG_QUESTGIVER))) {
            if (unit->getNpcFlags() & NPC_FLAG_TRAINER) { socket->send(TrainerListPacket::build(guid)); return; }
            if (unit->getNpcFlags() & kNpcFlagTabardDesigner) { socket->send(TabardVendorActivatePacket::build(guid)); return; }
        }
    }
    auto packet = GossipHelloPacket::build(guid);
    socket->send(packet);
}

void GameHandler::queryAreaSpiritHealer(uint64_t guid) {
    if(auto* realm=localServiceRealm()) {
        if(!isInWorld()||!realm->queryBattlegroundSpiritHealer(guid))return;
        areaSpiritHealerGuid_=0;areaSpiritHealerSeconds_=0;
        localBgSpiritEventGuid_=0;localBgSpiritEventPosition_=0;
        updateLocalBattlegroundClientEvents();return;
    }
    if (!isInWorld() || !socket) return;
    areaSpiritHealerGuid_ = guid;
    network::Packet packet(wireOpcode(Opcode::CMSG_AREA_SPIRIT_HEALER_QUERY));
    packet.writeUInt64(guid);
    socket->send(packet);
    LOG_INFO("CMSG_AREA_SPIRIT_HEALER_QUERY: 0x", std::hex, guid, std::dec);
}

void GameHandler::queueAreaSpiritHeal() {
    if(auto* realm=localServiceRealm()) {
        if(isInWorld()&&areaSpiritHealerGuid_)realm->queueBattlegroundSpiritHeal(areaSpiritHealerGuid_);
        return;
    }
    // Joining the queue is what resurrects; the query only asks when the next
    // one is. AzerothCore has no way to be told to leave it again, which is
    // why CancelAreaSpiritHeal answers with nothing.
    if (!isInWorld() || !socket || !areaSpiritHealerGuid_) return;
    network::Packet packet(wireOpcode(Opcode::CMSG_AREA_SPIRIT_HEALER_QUEUE));
    packet.writeUInt64(areaSpiritHealerGuid_);
    socket->send(packet);
    LOG_INFO("CMSG_AREA_SPIRIT_HEALER_QUEUE: 0x", std::hex, areaSpiritHealerGuid_, std::dec);
}

void GameHandler::interactWithGameObject(uint64_t guid) {
    LOG_DEBUG("[GO-DIAG] interactWithGameObject called: guid=0x", std::hex, guid, std::dec);
    if (guid == 0) { LOG_DEBUG("[GO-DIAG] BLOCKED: guid==0"); return; }
    if (!isInWorld()) { LOG_DEBUG("[GO-DIAG] BLOCKED: not in world"); return; }
    // a barber chair of the local realm: seated on it, the shop opens (SMSG_ENABLE_BARBER_SHOP).
    if ((guid & 0xFFFF000000000000ULL) == kLocalBarberChairGuidBase) {
        if (auto* realm = localServiceRealm(); realm && realm->barberChair(guid)) { barberShopOpen_ = true; fireAddonEvent("BARBER_SHOP_OPEN", {}); }
        return;
    }
    // Do not overlap an actual spell cast. Reeling an owned fishing bobber is
    // the deliberate exception: the fishing spell remains channelled while the
    // bobber is in the water, and using the hooked bobber is what ends it.
    const bool reelingHookedFishingBobber = guid == hookedFishingBobberGuid_;
    if (!reelingHookedFishingBobber && spellHandler_ && spellHandler_->isCasting() &&
        spellHandler_->getCurrentCastSpellId() != 0) {
        LOG_DEBUG("[GO-DIAG] BLOCKED: already casting spellId=", spellHandler_->getCurrentCastSpellId());
        return;
    }
    // Always clear melee intent before GO interactions.
    stopAutoAttack();
    // And get off the mount. Opening a chest, gathering a node or using very
    // nearly anything else puts a player on foot in WoW, and staying mounted
    // through it both looks wrong and leaves the server refusing the actions
    // that check for it.
    //
    // Not on a taxi: the flight's mount is not the player's to dismiss, and
    // there is nothing to interact with mid-flight anyway.
    if (isMounted() && !isTaxiMountActive()) {
        LOG_DEBUG("[GO-DIAG] dismounting before interacting");
        dismount();
    }
    // Set the pending GO guid so that:
    // 1. cancelCast() won't send CMSG_CANCEL_CAST for GO-triggered casts
    //    (e.g., "Opening" on a quest chest) - without this, any movement
    //    during the cast cancels it server-side and quest credit is lost.
    // 2. The cast-completion fallback in update() can call
    //    performGameObjectInteractionNow after the cast timer expires.
    // 3. isGameObjectInteractionCasting() returns true during GO casts.
    pendingGameObjectInteractGuid_ = guid;
    performGameObjectInteractionNow(guid);
}

void GameHandler::performGameObjectInteractionNow(uint64_t guid) {
    if (guid == 0) return;
    if (!isInWorld()) return;
    // Rate-limit to prevent spamming the server
    static uint64_t lastInteractGuid = 0;
    static std::chrono::steady_clock::time_point lastInteractTime{};
    auto now = std::chrono::steady_clock::now();
    // Keep duplicate suppression, but allow quick retry clicks.
    constexpr int64_t minRepeatMs = 150;
    if (guid == lastInteractGuid &&
        std::chrono::duration_cast<std::chrono::milliseconds>(now - lastInteractTime).count() < minRepeatMs) {
        return;
    }
    lastInteractGuid = guid;
    lastInteractTime = now;

    // Ensure GO interaction isn't blocked by stale or active melee state.
    stopAutoAttack();
    auto entity = entityController_->getEntityManager().getEntity(guid);
    uint32_t goEntry = 0;
    uint32_t goType = 0;
    std::string goName;
    const GameObjectQueryResponseData* goInfo = nullptr;
    float interactionDistance = -1.0f;

    if (entity) {
        if (entity->getType() == ObjectType::GAMEOBJECT) {
            auto go = std::static_pointer_cast<GameObject>(entity);
            goEntry = go->getEntry();
            goName = go->getName();
            goInfo = getCachedGameObjectInfo(goEntry);
            if (goInfo) goType = goInfo->type;
            if (goType == kGoTypeFishingHole) {
                // Nothing sent, and nothing scheduled: the school is fished, not
                // opened. Silent, because retail does not respond to the click
                // either.
                LOG_INFO("GO fishing hole click ignored: guid=0x", std::hex, guid,
                         std::dec, " entry=", goEntry, " name='", goName, "'");
                return;
            }
            if (goType == 5 && !goName.empty()) {
                std::string lower = lowerCopy(goName);
                if (lower.rfind("doodad_", 0) != 0) {
                    addSystemChatMessage(goName);
                }
            }
        }
        // Face object and send heartbeat before use so strict servers don't require
        // a nudge movement to accept interaction.
        float dx = entity->getX() - movementInfo.x;
        float dy = entity->getY() - movementInfo.y;
        float dz = entity->getZ() - movementInfo.z;
        float dist3d = std::sqrt(dx * dx + dy * dy + dz * dz);
        interactionDistance = dist3d;
        // Fishing bobbers are intentionally cast beyond normal GO-use range.
        // Only the owned bobber whose bite we observed gets the extended range.
        const float maxInteractDistance = (guid == hookedFishingBobberGuid_) ? 30.0f : 10.0f;
        if (dist3d > maxInteractDistance) {
            raiseUiError("Too far away.");
            return;
        }
        // Stop movement before interacting - servers may reject GO use or
        // immediately cancel the resulting spell cast if the player is moving.
        const uint32_t moveFlags = movementInfo.flags;
        const bool isMoving = (moveFlags & 0x00000001u) || // FORWARD
                              (moveFlags & 0x00000002u) || // BACKWARD
                              (moveFlags & 0x00000004u) || // STRAFE_LEFT
                              (moveFlags & 0x00000008u);   // STRAFE_RIGHT
        if (isMoving) {
            movementInfo.flags &= ~0x0000000Fu; // clear directional movement flags
            sendMovement(Opcode::MSG_MOVE_STOP);
        }
        if (std::abs(dx) > 0.01f || std::abs(dy) > 0.01f) {
            faceCanonicalYaw(std::atan2(-dy, dx));
        }
        sendMovement(Opcode::MSG_MOVE_HEARTBEAT);
    }

    // Determine GO type for interaction strategy
    bool isMailbox = false;
    bool isGuildBank = false;
    bool chestLike = false;
    bool metadataPending = false;
    if (entity && entity->getType() == ObjectType::GAMEOBJECT) {
        auto go = std::static_pointer_cast<GameObject>(entity);
        if (!goInfo) goInfo = getCachedGameObjectInfo(go->getEntry());
        metadataPending = (goInfo == nullptr);
        if (goInfo && goInfo->type == 19) {
            isMailbox = true;
        } else if (goInfo && goInfo->type == 34) { // GAMEOBJECT_TYPE_GUILD_BANK
            isGuildBank = true;
        } else if (goInfo && goInfo->type == 3) {
            chestLike = true;
        }
    }
    if (!chestLike && !goName.empty()) {
        // Query metadata can arrive after the player clicks. Recognize common
        // quest-loot containers by name so objects such as Sack of Oats still
        // receive the delayed CMSG_LOOT sequence used by type-3 chests.
        chestLike = isLootContainerName(goName);
    }

    LOG_INFO("GO interaction: guid=0x", std::hex, guid, std::dec,
             " entry=", goEntry, " type=", goType,
             " name='", goName, "' chestLike=", chestLike,
             " metadataPending=", metadataPending, " isMailbox=", isMailbox,
             " lockId=", (goInfo && goInfo->hasData ? goInfo->data[0] : 0));

    const uint32_t gatherBaseSpellId = gatherSpellForGameObject(goInfo, goName);
    if (gatherBaseSpellId != 0) {
        const uint32_t gatherSpellId = knownGatherRank(spellHandler_.get(), gatherBaseSpellId);
        if (gatherSpellId == 0) {
            addSystemChatMessage(gatherBaseSpellId == kMiningBaseSpellId ? "Requires Mining."
                                                    : "Requires Herbalism.");
            LOG_INFO("GO gather skipped: no known rank for base spell=", gatherBaseSpellId,
                     " guid=0x", std::hex, guid, std::dec, " name='", goName, "'");
            return;
        }
        auto castPacket = getPacketParsers()
            ? getPacketParsers()->buildCastGameObjectSpell(gatherSpellId, guid, 0)
            : CastSpellPacket::buildGameObjectTarget(gatherSpellId, guid, 0);
        socket->send(castPacket);
        lastInteractedGoGuid_ = guid;
        scheduleGameObjectLootOpen(guid, 0.50f, 8);
        LOG_INFO("GO gather cast: spell=", gatherSpellId, " guid=0x",
                 std::hex, guid, std::dec, " name='", goName, "'");
        return;
    }

    if (chestLike && isActiveExpansion("wotlk")) {
        // A locked type-3 chest is opened by casting an OPEN_LOCK spell at it (a
        // known Pick Lock, or the generic Opening); the server then validates the
        // lock. A plain CMSG_GAMEOBJ_USE only opens unlocked / server-gated quest
        // containers (e.g. the Legend of Stalvan Sealed Crate).
        const LockOpenPlan plan = planGameObjectOpen(
            services_.assetManager, goInfo, spellHandler_->getKnownSpells());
        if (plan.method == LockOpenMethod::CastSpell) {
            auto castPacket = getPacketParsers()->buildCastGameObjectSpell(
                plan.spellId, guid, 0);
            socket->send(castPacket);
            lastInteractedGoGuid_ = guid;
            scheduleGameObjectLootOpen(guid, 0.60f, 8);
            LOG_INFO("GO chest open-lock cast: spell=", plan.spellId,
                     " guid=0x", std::hex, guid, std::dec,
                     " entry=", goEntry, " name='", goName, "'");
            return;
        }
        // Key-item lock: a warrior knows no open-lock spell. Open it by USING the
        // key item on the chest (CMSG_USE_ITEM targeting the GO) - the server casts
        // the key's on-use OPEN_LOCK spell because the player holds the key. A plain
        // USE does not open a locked type-3 chest, and casting the item's spell via
        // CMSG_CAST_SPELL is rejected (the player doesn't "know" it).
        if (plan.keyItemId != 0) {
            const ItemQueryResponseData* keyInfo = getItemInfo(plan.keyItemId);
            uint32_t keyUseSpell = 0;
            if (keyInfo) {
                for (const auto& sp : keyInfo->spells)
                    if (sp.spellTrigger == 0 && sp.spellId != 0 && keyUseSpell == 0)
                        keyUseSpell = sp.spellId;
            } else {
                ensureItemInfo(plan.keyItemId); // not cached yet - request for next click
            }

            // Locate the key: wire (bag, slot) + item GUID. Keyring wire slots
            // start at 86; backpack at 23 in bag 0xFF; equipped bags are 19..22.
            const Inventory& inv = getInventory();
            uint8_t keyBag = 0xFF, keySlot = 0; uint64_t keyGuid = 0; bool keyFound = false;
            for (int i = 0; i < inv.getBackpackSize() && !keyFound; ++i)
                if (inv.getBackpackSlot(i).item.itemId == plan.keyItemId) {
                    keyBag = 0xFF; keySlot = static_cast<uint8_t>(game::slots::backpackWireSlot(i));
                    keyGuid = inv.getBackpackSlot(i).item.guid; keyFound = true;
                }
            for (int b = 0; b < Inventory::NUM_BAG_SLOTS && !keyFound; ++b)
                for (int s = 0; s < inv.getBagSize(b) && !keyFound; ++s)
                    if (inv.getBagSlot(b, s).item.itemId == plan.keyItemId) {
                        keyBag = static_cast<uint8_t>(game::slots::wornBagContainer(b)); keySlot = static_cast<uint8_t>(s);
                        keyGuid = inv.getBagSlot(b, s).item.guid; keyFound = true;
                    }
            for (int i = 0; i < inv.getKeyringSize() && !keyFound; ++i)
                if (inv.getKeyringSlot(i).item.itemId == plan.keyItemId) {
                    keyBag = 0xFF; keySlot = static_cast<uint8_t>(game::slots::keyringWireSlot(i));
                    keyGuid = inv.getKeyringSlot(i).item.guid; keyFound = true;
                }

            if (keyFound && keyUseSpell != 0) {
                auto usePacket = UseItemPacket::build(keyBag, keySlot, keyGuid,
                                                      keyUseSpell, 0, 0, guid);
                socket->send(usePacket);
                lastInteractedGoGuid_ = guid;
                scheduleGameObjectLootOpen(guid, 0.60f, 8);
                LOG_INFO("GO chest key-item use: keyItem=", plan.keyItemId,
                         " spell=", keyUseSpell, " keySlot(bag=", (int)keyBag,
                         " slot=", (int)keySlot, ") guid=0x", std::hex, guid, std::dec,
                         " entry=", goEntry, " name='", goName, "'");
                return;
            }
        }
        // LockOpenMethod::UseDirect - fall through to CMSG_GAMEOBJ_USE.
        LOG_INFO("GO chest opens via direct USE: lockId=",
                 goInfo && goInfo->hasData ? goInfo->data[0] : 0,
                 " keyItem=", plan.keyItemId,
                 " guid=0x", std::hex, guid, std::dec,
                 " entry=", goEntry, " name='", goName, "'");
    }

    // Every expansion activates game objects through CMSG_GAMEOBJ_USE.
    auto usePacket = GameObjectUsePacket::build(guid);
    socket->send(usePacket);
    lastInteractedGoGuid_ = guid;
    if (guid == hookedFishingBobberGuid_) {
        LOG_WARNING("Fishing bobber reel sent: guid=0x", std::hex, guid, std::dec,
                    " distance=", interactionDistance);
        hookedFishingBobberGuid_ = 0;
    }

    if (chestLike || metadataPending) {
        // Don't send CMSG_LOOT immediately - the server may start a timed cast
        // (e.g., "Opening") and the GO isn't lootable until the cast finishes.
        // Sending LOOT prematurely gets an empty response or is silently dropped,
        // which can interfere with the server's loot state machine.
        // Queue a delayed open: if a server-side gather cast starts, update()
        // defers this until the cast is over; if no cast packet arrives, retry
        // a few times so resource nodes do not fail after one early CMSG_LOOT.
        // Unknown metadata is common immediately after a GO spawn. A delayed
        // loot probe is harmless for non-loot objects and prevents the first
        // click on quest containers from being lost while their query is pending.
        scheduleGameObjectLootOpen(guid, 0.35f, 8);
    } else if (isMailbox) {
        openMailbox(guid);
    } else if (isGuildBank) {
        // Guild vault: CMSG_GAMEOBJ_USE above is a no-op on the server; the bank
        // opens via CMSG_GUILD_BANKER_ACTIVATE, which openGuildBank() sends.
        openGuildBank(guid);
    }

    // CMSG_GAMEOBJ_REPORT_USE triggers GO AI scripts (SmartAI, ScriptAI) which
    // is where many quest objectives grant credit. Previously this was only sent
    // for non-chest GOs, so chest-type quest objectives (Bundle of Wood, etc.)
    // never triggered the server-side quest credit script.
    if (!isMailbox && !isGuildBank) {
        const auto* table = getActiveOpcodeTable();
        if (table && table->hasOpcode(Opcode::CMSG_GAMEOBJ_REPORT_USE)) {
            network::Packet reportUse = request::gameobjReportUse(guid);
            socket->send(reportUse);
        }
    }
}

void GameHandler::selectGossipOption(uint32_t optionId, const std::string& code) {
    if (questHandler_) questHandler_->selectGossipOption(optionId, code);
}

void GameHandler::selectGossipQuest(uint32_t questId) {
    if (questHandler_) questHandler_->selectGossipQuest(questId);
}

bool GameHandler::requestQuestQuery(uint32_t questId, bool force) {
    return questHandler_ && questHandler_->requestQuestQuery(questId, force);
}

bool GameHandler::hasQuestInLog(uint32_t questId) const {
    return questHandler_ && questHandler_->hasQuestInLog(questId);
}

Unit* GameHandler::getUnitByGuid(uint64_t guid) {
    auto entity = entityController_->getEntityManager().getEntity(guid);
    // Use the type tag to skip RTTI - both UNIT and PLAYER object types derive from Unit.
    if (!entity || !entity->isUnit()) return nullptr;
    return static_cast<Unit*>(entity.get());
}

std::string GameHandler::guidToUnitId(uint64_t guid) const {
    if (guid == playerGuid)      return "player";
    if (guid == targetGuid)      return "target";
    if (guid == focusGuid)       return "focus";
    if (guid == petGuid_)        return "pet";
    return {};
}
int GameHandler::findQuestLogSlotIndexFromServer(uint32_t questId) const {
    if (questHandler_) return questHandler_->findQuestLogSlotIndexFromServer(questId);
    return 0;
}

void GameHandler::addQuestToLocalLogIfMissing(uint32_t questId, const std::string& title, const std::string& objectives) {
    if (questHandler_) questHandler_->addQuestToLocalLogIfMissing(questId, title, objectives);
}

bool GameHandler::resyncQuestLogFromServerSlots(bool forceQueryMetadata) {
    return questHandler_ && questHandler_->resyncQuestLogFromServerSlots(forceQueryMetadata);
}

// Apply quest completion state from player update fields to already-tracked local quests.
// Called from VALUES update handler so quests that complete mid-session (or that were
// complete on login) get quest.complete=true without waiting for SMSG_QUESTUPDATE_COMPLETE.
void GameHandler::applyQuestStateFromFields(const FlatFieldMap& fields) {
    if (questHandler_) questHandler_->applyQuestStateFromFields(fields);
}

// Extract expansion-specific kill/objective counters from quest-log update fields
// and populate quest.killCounts using the structured objectives obtained from a prior
// SMSG_QUEST_QUERY_RESPONSE. Silently does nothing if objectives are absent.
void GameHandler::applyPackedKillCountsFromFields(QuestLogEntry& quest) {
    if (questHandler_) questHandler_->applyPackedKillCountsFromFields(quest);
}

void GameHandler::clearPendingQuestAccept(uint32_t questId) {
    if (questHandler_) questHandler_->clearPendingQuestAccept(questId);
}

void GameHandler::triggerQuestAcceptResync(uint32_t questId, uint64_t npcGuid, const char* reason) {
    if (questHandler_) questHandler_->triggerQuestAcceptResync(questId, npcGuid, reason);
}

// a quest offered by a party member (QuestDetailsData's giver is a player guid: high part 0) is answered to
// the sharer as well: MSG_QUEST_PUSH_RESULT with QUEST_PARTY_MSG_ACCEPT_QUEST (2) or _DECLINE_QUEST (3), which
// HandleQuestPushResult relays to the sharer's chat. External realm only.
namespace {
uint64_t sharedQuestSender(GameHandler& gh) {
    if (gh.isLocalExploration() || !gh.isQuestDetailsOpen()) return 0;
    const uint64_t giver = gh.getQuestDetails().npcGuid;
    return (giver != 0 && (giver >> 48) == 0 && giver != gh.getPlayerGuid()) ? giver : 0;
}
}

void GameHandler::acceptQuest() {
    const uint64_t sharer = sharedQuestSender(*this);
    const uint32_t questId = sharer ? getQuestDetails().questId : 0;
    if (questHandler_) questHandler_->acceptQuest();
    if (sharer) sendQuestPushResult(sharer, questId, 2);
}

void GameHandler::declineQuest(bool announce) {
    const uint64_t sharer = sharedQuestSender(*this);
    const uint32_t questId = sharer ? getQuestDetails().questId : 0;
    if (questHandler_) questHandler_->declineQuest(announce);
    if (sharer) sendQuestPushResult(sharer, questId, 3);
}

void GameHandler::abandonQuest(uint32_t questId) {
    if (questHandler_) questHandler_->abandonQuest(questId);
    setQuestTracked(questId, false);
    setQuestShownOnMap(questId, false);
}

void GameHandler::shareQuestWithParty(uint32_t questId) {
    if (questHandler_) questHandler_->shareQuestWithParty(questId);
}

void GameHandler::completeQuest() {
    if (questHandler_) questHandler_->completeQuest();
}

void GameHandler::closeQuestRequestItems(bool announce) {
    if (questHandler_) questHandler_->closeQuestRequestItems(announce);
}

void GameHandler::chooseQuestReward(uint32_t rewardIndex) {
    if (questHandler_) questHandler_->chooseQuestReward(rewardIndex);
}

void GameHandler::closeQuestOfferReward(bool announce) {
    if (questHandler_) questHandler_->closeQuestOfferReward(announce);
}

void GameHandler::closeGossip() {
    if (questHandler_) questHandler_->closeGossip();
}

void GameHandler::offerQuestFromItem(uint64_t itemGuid, uint32_t questId) {
    if (questHandler_) questHandler_->offerQuestFromItem(itemGuid, questId);
}

uint64_t GameHandler::getBagItemGuid(int bagIndex, int slotIndex) const {
    if (bagIndex < 0 || bagIndex >= inventory.NUM_BAG_SLOTS) return 0;
    if (slotIndex < 0) return 0;
    uint64_t bagGuid = equipSlotGuids_[Inventory::FIRST_BAG_EQUIP_SLOT + bagIndex];
    if (bagGuid == 0) return 0;
    auto it = containerContents_.find(bagGuid);
    if (it == containerContents_.end()) return 0;
    if (slotIndex >= static_cast<int>(it->second.numSlots)) return 0;
    return it->second.slotGuids[slotIndex];
}

void GameHandler::openVendor(uint64_t npcGuid) {
    if (inventoryHandler_) inventoryHandler_->openVendor(npcGuid);
}

void GameHandler::closeVendor() {
    if (inventoryHandler_) inventoryHandler_->closeVendor();
}

void GameHandler::buyItem(uint64_t vendorGuid, uint32_t itemId, uint32_t slot, uint32_t count) {
    if (inventoryHandler_) inventoryHandler_->buyItem(vendorGuid, itemId, slot, count);
}

void GameHandler::buyBackItem(uint32_t buybackSlot) {
    if (inventoryHandler_) inventoryHandler_->buyBackItem(buybackSlot);
}

void GameHandler::repairItem(uint64_t vendorGuid, uint64_t itemGuid) {
    if (inventoryHandler_) inventoryHandler_->repairItem(vendorGuid, itemGuid);
}

void GameHandler::repairAll(uint64_t vendorGuid, bool useGuildBank) {
    if (inventoryHandler_) inventoryHandler_->repairAll(vendorGuid, useGuildBank);
}

uint32_t GameHandler::estimateRepairAllCost() const {
    if (inventoryHandler_) return inventoryHandler_->estimateRepairAllCost();
    return 0;
}

void GameHandler::sellItem(uint64_t vendorGuid, uint64_t itemGuid, uint32_t count) {
    if (inventoryHandler_) inventoryHandler_->sellItem(vendorGuid, itemGuid, count);
}

void GameHandler::sellItemBySlot(int backpackIndex) {
    if (inventoryHandler_) inventoryHandler_->sellItemBySlot(backpackIndex);
}

void GameHandler::equipItemToSlot(uint64_t itemGuid, uint8_t equipSlot) {
    if (inventoryHandler_) inventoryHandler_->equipItemToSlot(itemGuid, equipSlot);
}

void GameHandler::autoEquipItemBySlot(int backpackIndex, bool confirmed) {
    if (inventoryHandler_) inventoryHandler_->autoEquipItemBySlot(backpackIndex, confirmed);
}

bool GameHandler::equipWouldBindFromBackpack(int backpackIndex) const {
    return inventoryHandler_ && inventoryHandler_->equipWouldBindFromBackpack(backpackIndex);
}

bool GameHandler::equipWouldBindFromBag(int bagIndex, int slotIndex) const {
    return inventoryHandler_ && inventoryHandler_->equipWouldBindFromBag(bagIndex, slotIndex);
}

void GameHandler::equipPendingItem() {
    if (inventoryHandler_) inventoryHandler_->equipPendingItem();
}

void GameHandler::cancelPendingEquip() {
    if (inventoryHandler_) inventoryHandler_->cancelPendingEquip();
}

void GameHandler::setPendingEquipSwap(uint8_t srcBag, uint8_t srcSlot, uint8_t dstSlot) {
    if (inventoryHandler_) inventoryHandler_->setPendingEquipSwap(srcBag, srcSlot, dstSlot);
}

void GameHandler::autoEquipItemInBag(int bagIndex, int slotIndex, bool confirmed) {
    if (inventoryHandler_) inventoryHandler_->autoEquipItemInBag(bagIndex, slotIndex, confirmed);
}

void GameHandler::sellItemInBag(int bagIndex, int slotIndex) {
    if (inventoryHandler_) inventoryHandler_->sellItemInBag(bagIndex, slotIndex);
}

void GameHandler::unequipToBackpack(EquipSlot equipSlot) {
    if (inventoryHandler_) inventoryHandler_->unequipToBackpack(equipSlot);
}

void GameHandler::swapContainerItems(uint8_t srcBag, uint8_t srcSlot, uint8_t dstBag,
                                     uint8_t dstSlot, bool applyLocally) {
    if (inventoryHandler_) {
        inventoryHandler_->swapContainerItems(srcBag, srcSlot, dstBag, dstSlot, applyLocally);
    }
}

void GameHandler::notifyBagsChanged() {
    if (inventoryHandler_) inventoryHandler_->fireBagUpdates();
}

void GameHandler::swapBagSlots(int srcBagIndex, int dstBagIndex) {
    if (inventoryHandler_) inventoryHandler_->swapBagSlots(srcBagIndex, dstBagIndex);
}

void GameHandler::destroyItem(uint8_t bag, uint8_t slot, uint8_t count) {
    if (inventoryHandler_) inventoryHandler_->destroyItem(bag, slot, count);
}

void GameHandler::splitItem(uint8_t srcBag, uint8_t srcSlot, uint8_t count) {
    if (inventoryHandler_) inventoryHandler_->splitItem(srcBag, srcSlot, count);
}
void GameHandler::splitItemTo(uint8_t srcBag, uint8_t srcSlot,
                              uint8_t dstBag, uint8_t dstSlot, uint8_t count) {
    if (inventoryHandler_) inventoryHandler_->splitItemTo(srcBag, srcSlot, dstBag, dstSlot, count);
}

void GameHandler::useItemBySlot(int backpackIndex, bool confirmed, uint64_t unitTarget) {
    if (inventoryHandler_) inventoryHandler_->useItemBySlot(backpackIndex, confirmed, unitTarget);
}

void GameHandler::useKeyringItem(int index, bool confirmed) {
    if (inventoryHandler_) inventoryHandler_->useKeyringItem(index, confirmed);
}

void GameHandler::placeGlyphFromBag(uint8_t wireBag, uint8_t wireSlot, uint32_t socketIndex) {
    if (inventoryHandler_) inventoryHandler_->placeGlyphFromBag(wireBag, wireSlot, socketIndex);
}

void GameHandler::useItemInBag(int bagIndex, int slotIndex, bool confirmed,
                               uint64_t unitTarget) {
    if (inventoryHandler_) inventoryHandler_->useItemInBag(bagIndex, slotIndex, confirmed,
                                                           unitTarget);
}

bool GameHandler::isAwaitingItemTarget() const {
    return inventoryHandler_ && inventoryHandler_->isAwaitingItemTarget();
}

bool GameHandler::isAwaitingUnitTarget() const {
    return inventoryHandler_ && inventoryHandler_->isAwaitingUnitTarget();
}

uint32_t GameHandler::getPendingUnitTargetSourceItemId() const {
    return inventoryHandler_ ? inventoryHandler_->getPendingUnitTargetSourceItemId() : 0;
}

void GameHandler::cancelUnitTargeting() {
    if (inventoryHandler_) inventoryHandler_->cancelUnitTargeting();
}

void GameHandler::completeItemUseOnUnit(uint64_t targetUnitGuid) {
    if (inventoryHandler_) inventoryHandler_->completeItemUseOnUnit(targetUnitGuid);
}

void GameHandler::beginSpellItemTargeting(uint32_t spellId, const std::string& spellName) {
    if (inventoryHandler_) inventoryHandler_->beginSpellItemTargeting(spellId, spellName);
}

uint32_t GameHandler::getPendingItemTargetSourceItemId() const {
    return inventoryHandler_ ? inventoryHandler_->getPendingItemTargetSourceItemId() : 0;
}

void GameHandler::beginWrapItemTargeting(uint32_t paperId, const std::string& paperName) {
    if (inventoryHandler_) inventoryHandler_->beginWrapItemTargeting(paperId, paperName);
}

void GameHandler::cancelItemTargeting() {
    if (inventoryHandler_) inventoryHandler_->cancelItemTargeting();
}

void GameHandler::completeItemUseOnItem(uint64_t targetItemGuid, bool confirmed) {
    if (inventoryHandler_) inventoryHandler_->completeItemUseOnItem(targetItemGuid, confirmed);
}

int GameHandler::getInstanceBootTimeRemaining() const {
    if (!instanceBootDeadline_) return 0;
    const auto left = *instanceBootDeadline_ - std::chrono::steady_clock::now();
    const auto secs = std::chrono::duration_cast<std::chrono::seconds>(left).count();
    return secs > 0 ? static_cast<int>(secs) : 0;
}

void GameHandler::replaceEnchant() {
    if (inventoryHandler_) inventoryHandler_->replaceEnchant();
}

bool GameHandler::castOnTradeTargetItem() {   // 4.1945
    return inventoryHandler_ && inventoryHandler_->castOnTradeTargetItem();
}
void GameHandler::replaceTradeEnchant() {
    if (inventoryHandler_) inventoryHandler_->replaceTradeEnchant();
}
uint32_t GameHandler::getTradeSpellOnPeerItem() const {
    return inventoryHandler_ ? inventoryHandler_->getTradeSpellOnPeerItem() : 0;
}
uint32_t GameHandler::getTradeSpellOnMyItem() const {
    return inventoryHandler_ ? inventoryHandler_->getTradeSpellOnMyItem() : 0;
}

void GameHandler::openItemBySlot(int backpackIndex) {
    if (inventoryHandler_) inventoryHandler_->openItemBySlot(backpackIndex);
}

void GameHandler::openItemInBag(int bagIndex, int slotIndex) {
    if (inventoryHandler_) inventoryHandler_->openItemInBag(bagIndex, slotIndex);
}

void GameHandler::readItemBySlot(int backpackIndex) {
    if (inventoryHandler_) inventoryHandler_->readItemBySlot(backpackIndex);
}

bool GameHandler::readLocalItem(uint32_t itemId) { return inventoryHandler_ && inventoryHandler_->readLocalItem(itemId); } // 4.1027
void GameHandler::readItemInBag(int bagIndex, int slotIndex) {
    if (inventoryHandler_) inventoryHandler_->readItemInBag(bagIndex, slotIndex);
}

void GameHandler::useItemById(uint32_t itemId, uint64_t unitTarget) {
    if(auto* realm=localServiceRealm()){
        // 2.89: using a glyph arms it (USE_GLYPH opens the glyph frame); the
        // socket the player then picks is where it is inscribed.
        if(const auto* glyph=realm->content().glyphItem(itemId)) {
            if(!glyph->unsupportedReason.empty()){raiseUiError("Glyph unavailable: "+glyph->unsupportedReason);return;}
            pendingGlyphItem_=itemId;fireAddonEvent("USE_GLYPH",{std::to_string(glyph->spellId)});return;
        }
        // a rogue poison goes on a worn weapon, not at the target: the main
        // hand, or the off hand once the main hand carries it.
        // an item enchant: the first worn item it fits.
        if(realm->itemEnchantsGear(itemId)){const auto slots=realm->itemEnchantSlots(itemId);uint8_t slot=0;while(slot<31&&slots&&!(slots&(1u<<slot)))++slot;
            if(!realm->useItemOnEquipment(itemId,slots?slot:uint8_t(255)))raiseUiError(realm->actionStatus());return;}
        // a skeleton key: the first locked bag item it opens.
        // P13 a wrapping paper (ITEM_FLAG_IS_WRAPPER): the cursor waits for the item it wraps; the click sends the realm's wrap
        // (CMSG_WRAP_ITEM, WorldSession::HandleWrapItemOpcode) - its Wrapping Paper - Dummy Spell does nothing on its own.
        if(const auto* paper=realm->content().item(itemId);paper&&(paper->sourceItemFlags&0x200u)){beginWrapItemTargeting(itemId,paper->name);return;}
        if(realm->itemOpensLocks(itemId)){if(!realm->useItemOnItem(itemId,realm->itemKeyTarget(itemId)))raiseUiError(realm->actionStatus());return;}
        if(realm->itemTargetsWeapon(itemId)){if(!realm->useItemOnWeapon(itemId,realm->itemPrefersOffHand(itemId)))raiseUiError(realm->actionStatus());return;}
        if(itemId==6948)realm->returnHome();else realm->useItem(itemId,unitTarget?unitTarget:targetGuid);return;
    }
    if (inventoryHandler_) inventoryHandler_->useItemById(itemId, unitTarget);
}

uint32_t GameHandler::getItemIdForSpell(uint32_t spellId) const {
    if (spellId == 0) return 0;
    // Search backpack and bags for an item whose on-use spell matches
    for (int i = 0; i < inventory.getBackpackSize(); i++) {
        const auto& slot = inventory.getBackpackSlot(i);
        if (slot.empty()) continue;
        auto* info = getItemInfo(slot.item.itemId);
        if (!info || !info->valid) continue;
        for (const auto& sp : info->spells) {
            if (sp.spellId == spellId && (sp.spellTrigger == 0 || sp.spellTrigger == 5))
                return slot.item.itemId;
        }
    }
    for (int bag = 0; bag < inventory.NUM_BAG_SLOTS; bag++) {
        for (int s = 0; s < inventory.getBagSize(bag); s++) {
            const auto& slot = inventory.getBagSlot(bag, s);
            if (slot.empty()) continue;
            auto* info = getItemInfo(slot.item.itemId);
            if (!info || !info->valid) continue;
            for (const auto& sp : info->spells) {
                if (sp.spellId == spellId && (sp.spellTrigger == 0 || sp.spellTrigger == 5))
                    return slot.item.itemId;
            }
        }
    }
    return 0;
}

void GameHandler::unstuck() {
    if (unstuckCallback_) {
        unstuckCallback_();
        addSystemChatMessage("Unstuck: snapped upward. Use /unstuckgy for full teleport.");
    }
}

void GameHandler::unstuckGy() {
    if (unstuckGyCallback_) {
        unstuckGyCallback_();
        addSystemChatMessage("Unstuck: teleported to safe location.");
    }
}

void GameHandler::unstuckHearth() {
    if (unstuckHearthCallback_) {
        unstuckHearthCallback_();
        addSystemChatMessage("Unstuck: teleported to hearthstone location.");
    } else {
        addSystemChatMessage("No hearthstone bind point set.");
    }
}

// ============================================================
// Trainer
// ============================================================

void GameHandler::trainSpell(uint32_t spellId) {
    if (inventoryHandler_) inventoryHandler_->trainSpell(spellId);
}

void GameHandler::closeTrainer() {
    if (inventoryHandler_) inventoryHandler_->closeTrainer();
}

void GameHandler::preloadDBCCaches() const {
    LOG_INFO("Pre-loading DBC caches during world entry...");
    auto t0 = std::chrono::steady_clock::now();

    loadSpellNameCache();   // Spell.dbc - largest, ~170ms cold
    loadTitleNameCache();   // CharTitles.dbc
    loadFactionNameCache(); // Faction.dbc
    loadAreaNameCache();    // WorldMapArea.dbc
    loadMapNameCache();     // Map.dbc
    loadLfgDungeonDbc();    // LFGDungeons.dbc

    // Validate animation constants against AnimationData.dbc
    if (auto* am = services_.assetManager) {
        auto animDbc = am->loadDBC("AnimationData.dbc");
        rendering::anim::validateAgainstDBC(animDbc);
    }

    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    LOG_INFO("DBC cache pre-load complete in ", elapsed, " ms");
}

void GameHandler::loadSpellNameCache() const {
    if (spellHandler_) spellHandler_->loadSpellNameCache();
}

void GameHandler::loadSkillLineAbilityDbc() {
    if (spellHandler_) spellHandler_->loadSkillLineAbilityDbc();
}

const std::vector<GameHandler::SpellBookTab>& GameHandler::getSpellBookTabs() {
    static const std::vector<SpellBookTab> kEmpty;
    if (spellHandler_) return spellHandler_->getSpellBookTabs();
    return kEmpty;
}


void GameHandler::loadTalentDbc() {
    if (spellHandler_) spellHandler_->loadTalentDbc();
}

static const std::string EMPTY_STRING;

const int32_t* GameHandler::getSpellEffectBasePoints(uint32_t spellId) const {
    if (spellHandler_) return spellHandler_->getSpellEffectBasePoints(spellId);
    return nullptr;
}

float GameHandler::getSpellDuration(uint32_t spellId) const {
    if (spellHandler_) return spellHandler_->getSpellDuration(spellId);
    return 0.0f;
}

const std::string& GameHandler::getSpellName(uint32_t spellId) const {
    if (spellHandler_) return spellHandler_->getSpellName(spellId);
    return EMPTY_STRING;
}

uint32_t GameHandler::getSpellTargetFlags(uint32_t spellId) const {
    return spellHandler_ ? spellHandler_->getSpellTargetFlags(spellId) : 0;
}

uint32_t GameHandler::getSpellImplicitTargetA(uint32_t spellId) const {
    return spellHandler_ ? spellHandler_->getSpellImplicitTargetA(spellId) : 0;
}

bool GameHandler::isSpellKnownToClient(uint32_t spellId) const {
    return spellHandler_ && spellHandler_->isSpellKnownToClient(spellId);
}

uint32_t GameHandler::getSpellTargetAuraState(uint32_t spellId) const {
    return spellHandler_ ? spellHandler_->getSpellTargetAuraState(spellId) : 0;
}

const std::string& GameHandler::getSpellRank(uint32_t spellId) const {
    if (spellHandler_) return spellHandler_->getSpellRank(spellId);
    return EMPTY_STRING;
}

const std::string& GameHandler::getSpellDescription(uint32_t spellId) const {
    if (spellHandler_) return spellHandler_->getSpellDescription(spellId);
    return EMPTY_STRING;
}

namespace {
// Format a duration in seconds the way WoW tooltips do: "12 sec", "5 min", "1 hour".
std::string formatSpellDurationSec(float sec) {
    if (sec <= 0.0f) return {};
    auto trim = [](float v) {
        char buf[32];
        if (v == static_cast<float>(static_cast<long>(v)))
            snprintf(buf, sizeof(buf), "%ld", static_cast<long>(v));
        else
            snprintf(buf, sizeof(buf), "%.1f", v);
        return std::string(buf);
    };
    if (sec >= 3600.0f && std::fmod(sec, 3600.0f) == 0.0f) {
        float h = sec / 3600.0f;
        return trim(h) + (h == 1.0f ? " hour" : " hours");
    }
    if (sec >= 60.0f) return trim(sec / 60.0f) + " min";
    return trim(sec) + " sec";
}
} // namespace

std::string GameHandler::formatSpellDescription(uint32_t selfSpellId,
                                                const std::string& raw) const {
    if (raw.empty()) return raw;

    std::string out;
    out.reserve(raw.size());
    const size_t n = raw.size();
    long lastValue = -1;  // drives $l plural selection

    // Resolve a base-point magnitude ($s/$o/$m/$M) for a spell + effect index.
    auto basePoints = [&](uint32_t sid, int idx) -> long {
        const int32_t* bp = getSpellEffectBasePoints(sid);
        if (!bp || idx < 0 || idx > 2) return LONG_MIN;
        return std::labs(static_cast<long>(bp[idx]) + 1);  // stored as value-1
    };

    for (size_t i = 0; i < n; ) {
        char c = raw[i];
        if (c != '$') { out += c; ++i; continue; }
        if (i + 1 >= n) { out += c; ++i; continue; }

        char next = raw[i + 1];

        // Plural "$lsingular:plural;" / gender "$gmale:female;" - emit one branch.
        if (next == 'l' || next == 'L' || next == 'g' || next == 'G') {
            size_t semi = raw.find(';', i + 2);
            if (semi != std::string::npos) {
                std::string body = raw.substr(i + 2, semi - (i + 2));
                size_t colon = body.find(':');
                std::string a = (colon == std::string::npos) ? body : body.substr(0, colon);
                std::string b = (colon == std::string::npos) ? body : body.substr(colon + 1);
                bool plural = (next == 'l' || next == 'L') ? (lastValue != 1) : false;
                out += plural ? b : a;
                i = semi + 1;
                continue;
            }
        }

        // Bracketed math expression "${...}" - can't evaluate; strip it (and a trailing %).
        if (next == '{') {
            size_t close = raw.find('}', i + 2);
            if (close != std::string::npos) {
                i = close + 1;
                if (i < n && raw[i] == '%') ++i;
                continue;
            }
        }

        // Division token "$/N;<valueToken>" - e.g. "$/5;s1" is "s1 divided by 5"
        // (food eat spells: "Restores $/5;s1 health per second").
        if (next == '/') {
            size_t k = i + 2;
            long divisor = 0;
            while (k < n && raw[k] >= '0' && raw[k] <= '9') { divisor = divisor * 10 + (raw[k] - '0'); ++k; }
            if (k < n && raw[k] == ';' && divisor != 0) {
                ++k;  // past ';'
                uint32_t rid = 0; bool hr = false;
                while (k < n && raw[k] >= '0' && raw[k] <= '9') { rid = rid * 10 + (raw[k] - '0'); hr = true; ++k; }
                if (k < n) {
                    char cd = raw[k++];
                    int ix = 0;
                    if (k < n && raw[k] >= '1' && raw[k] <= '3') { ix = raw[k] - '1'; ++k; }
                    if (cd == 's' || cd == 'S' || cd == 'o' || cd == 'O' || cd == 'm' || cd == 'M') {
                        long v = basePoints(hr ? rid : selfSpellId, ix);
                        if (v != LONG_MIN) {
                            long dv = v / divisor;
                            out += std::to_string(dv);
                            lastValue = dv;
                            i = k;
                            continue;
                        }
                    }
                }
            }
            // Unparseable division token - strip through the terminating ';' if present.
            size_t semi = raw.find(';', i + 2);
            i = (semi != std::string::npos) ? semi + 1 : i + 2;
            if (i < n && raw[i] == '%') ++i;
            continue;
        }

        // General token: $ [spellId] letter [effectIndex]
        size_t j = i + 1;
        uint32_t refId = 0;
        bool hasRef = false;
        while (j < n && raw[j] >= '0' && raw[j] <= '9') {
            refId = refId * 10 + static_cast<uint32_t>(raw[j] - '0');
            hasRef = true;
            ++j;
        }
        if (j >= n) { out += c; ++i; continue; }
        char code = raw[j++];
        int idx = 0;
        if (j < n && raw[j] >= '1' && raw[j] <= '3') { idx = raw[j] - '1'; ++j; }
        uint32_t target = hasRef ? refId : selfSpellId;

        bool resolved = false;
        switch (code) {
            case 's': case 'S': case 'o': case 'O':
            case 'm': case 'M': {
                long v = basePoints(target, idx);
                if (v != LONG_MIN) { out += std::to_string(v); lastValue = v; resolved = true; }
                break;
            }
            case 'd': {
                std::string dur = formatSpellDurationSec(getSpellDuration(target));
                if (!dur.empty()) { out += dur; resolved = true; }
                break;
            }
            default: break;  // $h proc chance, $t period, $a radius, ... - not resolvable here
        }

        if (resolved) {
            i = j;
        } else {
            // Drop the whole token; a value slot immediately followed by '%' drops that too,
            // so we don't leave a dangling "%".
            i = j;
            if (i < n && raw[i] == '%') ++i;
        }
    }

    // Collapse whitespace left behind by stripped tokens ("a  chance" -> "a chance").
    std::string cleaned;
    cleaned.reserve(out.size());
    bool prevSpace = false;
    for (char c : out) {
        bool isSpace = (c == ' ');
        if (isSpace && prevSpace) continue;
        cleaned += c;
        prevSpace = isSpace;
    }
    return cleaned;
}

const std::string& GameHandler::getSpellFocusName(uint32_t focusId) const {
    if (spellHandler_) return spellHandler_->getSpellFocusName(focusId);
    return EMPTY_STRING;
}

const std::string& GameHandler::getTotemCategoryName(uint32_t categoryId) const {
    if (spellHandler_) return spellHandler_->getTotemCategoryName(categoryId);
    return EMPTY_STRING;
}

std::string GameHandler::getEnchantName(uint32_t enchantId) const {
    if (spellHandler_) return spellHandler_->getEnchantName(enchantId);
    return {};
}

uint32_t GameHandler::getEnchantGemItem(uint32_t enchantId) const {
    if (spellHandler_) return spellHandler_->getEnchantGemItem(enchantId);
    return 0;
}

uint8_t GameHandler::getSpellDispelType(uint32_t spellId) const {
    if (spellHandler_) return spellHandler_->getSpellDispelType(spellId);
    return 0;
}

bool GameHandler::isSpellInterruptible(uint32_t spellId) const {
    if (spellHandler_) return spellHandler_->isSpellInterruptible(spellId);
    return true;
}

bool GameHandler::isSpellPassive(uint32_t spellId) const {
    if (spellHandler_) return spellHandler_->isSpellPassive(spellId);
    return false;
}

uint32_t GameHandler::getSpellSchoolMask(uint32_t spellId) const {
    if (spellHandler_) return spellHandler_->getSpellSchoolMask(spellId);
    return 0;
}

const std::string& GameHandler::getSkillLineName(uint32_t skillLineId) const {
    if (spellHandler_) return spellHandler_->getSkillLineName(skillLineId);
    return EMPTY_STRING;
}


// the pending destination spell at the ground point the cursor picked.
void GameHandler::castPendingGroundSpell(float x, float y, float z) {
    const uint32_t spell = pendingGroundSpell_;
    const uint8_t vehicleSlot = pendingGroundVehicleSlot_;
    const bool petSpell = pendingGroundPetSpell_;
    pendingGroundSpell_ = 0;
    pendingGroundVehicleSlot_ = 0;
    pendingGroundPetSpell_ = false;
    // a pet destination spell on an external realm: CMSG_PET_CAST_SPELL with TARGET_FLAG_DEST_LOCATION
    // (AzerothCore PetHandler.cpp HandlePetCastSpellOpcode -> SpellCastTargets::Read).
    if (petSpell && !localServiceRealm()) {
        if (spell && socket && state == WorldState::IN_WORLD && petGuid_ != 0)
            socket->send(PetCastSpellPacket::buildAtLocation(petGuid_, spell, x, y, z));
        return;
    }
    auto* realm = localServiceRealm();
    if (!realm || !spell) return;
    if (vehicleSlot) realm->useVehicleAbilityAt(uint8_t(vehicleSlot - 1), x, y, z); // 4.1543
    else realm->castSpellAt(spell, x, y, z);
}
void GameHandler::cancelGroundTargeting() { pendingGroundSpell_ = 0; pendingGroundVehicleSlot_ = 0; pendingGroundPetSpell_ = false; }
void GameHandler::beginPetGroundTargeting(uint32_t spellId) {
    if (!spellId || localServiceRealm() || petGuid_ == 0) return;
    pendingGroundSpell_ = spellId;
    pendingGroundVehicleSlot_ = 0;
    pendingGroundPetSpell_ = true;
    fireAddonEvent("CURRENT_SPELL_CAST_CHANGED", {});
}
// AzerothCore PetHandler.cpp HandlePetSetAction with count 2 (a 24-byte packet): each position takes the
// other's packed button (UNIT_ACTION_BUTTON_ACTION | type << 24), the same move the server then applies.
bool GameHandler::swapPetActionSlots(int slotA, int slotB) {
    if (slotA == slotB || slotA < 0 || slotB < 0 || slotA >= PET_ACTION_BAR_SLOTS || slotB >= PET_ACTION_BAR_SLOTS)
        return false;
    if (localServiceRealm() || !socket || state != WorldState::IN_WORLD || petGuid_ == 0) return false;
    const uint32_t a = petActionSlots_[slotA], b = petActionSlots_[slotB];
    socket->send(PetSetActionPacket::buildSwap(petGuid_, uint32_t(slotA), b, uint32_t(slotB), a));
    petActionSlots_[slotA] = b;
    petActionSlots_[slotB] = a;
    fireAddonEvent("PET_BAR_UPDATE", {});
    return true;
}
// the vehicle destination ability's targeting circle (SpellIsTargeting while the vehicle spell waits).
void GameHandler::beginVehicleGroundTargeting(uint8_t slot, uint32_t spellId) {
    if (!spellId) return;
    pendingGroundSpell_ = spellId;
    pendingGroundPetSpell_ = false;
    pendingGroundVehicleSlot_ = uint8_t(slot + 1);
    fireAddonEvent("CURRENT_SPELL_CAST_CHANGED", {});
}

// the totem bar (action buttons 132-143) the local realm sends with a
// Call of the Elements cast.
void GameHandler::pushMultiCastSpells() {
    auto* realm = localServiceRealm();
    if (!realm) return;
    std::array<uint32_t, 12> spells{};
    for (int k = 0; k < 12 && 132 + k < ACTION_BAR_SLOTS; ++k)
        if (actionBar[132 + k].type == ActionBarSlot::SPELL) spells[k] = actionBar[132 + k].id;
    realm->setMultiCastSpells(spells);
}

} // namespace game
} // namespace wowee

namespace wowee::game {
bool GameHandler::placePendingGlyph(uint32_t socket) {
    auto* realm=localServiceRealm();
    const uint32_t itemId=pendingGlyphItem_;pendingGlyphItem_=0;
    if(!realm||!itemId||socket>=MAX_GLYPH_SLOTS)return false;
    if(!realm->applyGlyph(itemId,static_cast<uint8_t>(socket))){raiseUiError(realm->actionStatus());return false;}
    return true;
}

// ---------------------------------------------------------------- 4.1502 external client requests
// The requests a 3.3.5a client sends that this client never built. Each is the external realm's only (the local realm
// answers through its own authority or has nothing to answer); layouts follow AzerothCore 4e80596's WorldSession
// handlers named at each one. The guard is the usual one: in world, connected, not local.
namespace {
bool externalRequestReady(const GameHandler& gh, bool local) { return !local && gh.isInWorld(); }
}

void GameHandler::sendVehicleCycleSeat(bool next) {
    // AC WorldSession::HandleChangeSeatsOnControlledVehicle: CMSG_REQUEST_VEHICLE_NEXT_SEAT / _PREV_SEAT carry no payload
    // (Player::ChangeSeat(-1, next)).
    if (!externalRequestReady(*this, localExploration_) || vehicleId_ == 0) return;
    // from a controlled vehicle the 3.3.5a client sends CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE: PackedGuid
    // vehicle + its movement info + PackedGuid accessory (0: the same vehicle) + int8 seat (> 0 next, else previous);
    // HandleChangeSeatsOnControlledVehicle calls ChangeSeat(-1, seat > 0). Deviation: the vehicle's movement info is
    // the player's own movement state.
    if (const uint64_t mover = movementHandler_ ? movementHandler_->activeMoverGuid() : 0;
        mover != 0 && wireOpcode(Opcode::CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE) != 0xFFFF) {
        movementHandler_->sendMovementFor(Opcode::CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE, mover,
            [next](network::Packet& p) { writeChangeSeatsTrailer(p, 0, static_cast<int8_t>(next ? 1 : -1)); });
        return;
    }
    network::Packet pkt(wireOpcode(next ? Opcode::CMSG_REQUEST_VEHICLE_NEXT_SEAT : Opcode::CMSG_REQUEST_VEHICLE_PREV_SEAT));
    socket->send(pkt);
}

void GameHandler::sendVehicleSwitchSeat(int8_t seat) {
    // CMSG_REQUEST_VEHICLE_SWITCH_SEAT: PackedGuid vehicle + int8 seat. The vehicle is the base the player rides,
    // which the server names as the player's transport (MOVEMENTFLAG_ONTRANSPORT with the vehicle's guid).
    if (!externalRequestReady(*this, localExploration_) || vehicleId_ == 0) return;
    const uint64_t vehicle = movementInfo.transportGuid;
    // from a controlled vehicle: CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE with the vehicle as the accessory,
    // which the handler seats through HandleSpellClick(player, seat) when that seat is empty.
    if (const uint64_t mover = movementHandler_ ? movementHandler_->activeMoverGuid() : 0;
        mover != 0 && wireOpcode(Opcode::CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE) != 0xFFFF) {
        movementHandler_->sendMovementFor(Opcode::CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE, mover,
            [mover, seat](network::Packet& p) { writeChangeSeatsTrailer(p, mover, seat); });
        return;
    }
    if (vehicle == 0) return;
    auto pkt = buildRequestVehicleSwitchSeat(vehicle, seat);  // 4.1890 AC HandleChangeSeatsOnControlledVehicle
    socket->send(pkt);
}

void GameHandler::sendEjectPassenger(uint64_t passengerGuid) {
    // HandleEjectPassenger: uint64 passenger (the player's own vehicle kit).
    if (!externalRequestReady(*this, localExploration_) || passengerGuid == 0) return;
    auto pkt = buildControllerEjectPassenger(passengerGuid);  // 4.1890 AC WorldSession::HandleEjectPassenger
    socket->send(pkt);
}

void GameHandler::sendEnterPlayerVehicle(uint64_t playerGuid) {
    // HandleEnterPlayerVehicle: uint64 of a raid member who is a vehicle, within interaction distance.
    if (!externalRequestReady(*this, localExploration_) || playerGuid == 0) return;
    network::Packet pkt(wireOpcode(Opcode::CMSG_PLAYER_VEHICLE_ENTER));
    pkt.writeUInt64(playerGuid);
    socket->send(pkt);
}

void GameHandler::sendPetStopAttack() {
    // HandlePetStopAttack (WorldPackets::Pet::PetStopAttack): uint64 pet.
    if (!externalRequestReady(*this, localExploration_) || petGuid_ == 0) return;
    network::Packet pkt = request::petStopAttack(petGuid_);
    socket->send(pkt);
}

void GameHandler::sendPetCancelAura(uint32_t spellId) {
    // HandlePetCancelAuraOpcode: uint64 pet + uint32 spell.
    if (!externalRequestReady(*this, localExploration_) || petGuid_ == 0 || spellId == 0) return;
    network::Packet pkt(wireOpcode(Opcode::CMSG_PET_CANCEL_AURA));
    pkt.writeUInt64(petGuid_);
    pkt.writeUInt32(spellId);
    socket->send(pkt);
}

bool GameHandler::sendLearnPreviewTalents(const std::vector<std::pair<uint32_t,uint32_t>>& talentRanks) {
    if (!externalRequestReady(*this, localExploration_) || talentRanks.empty()) return false;
    network::Packet pkt = request::learnPreviewTalents(talentRanks);
    socket->send(pkt);
    return true;
}

void GameHandler::requestMirrorImageData(uint64_t imageGuid) {
    if (imageGuid == 0 || !externalRequestReady(*this, localExploration_)) return;
    if (!mirrorImageRequested_.insert(imageGuid).second) return;
    network::Packet pkt = request::getMirrorImageData(imageGuid);
    socket->send(pkt);
}

void GameHandler::sendLearnPreviewPetTalents(const std::vector<std::pair<uint32_t,uint32_t>>& talentRanks) {
    // HandleLearnPreviewTalentsPet: uint64 pet + uint32 count + (uint32 talent, uint32 rank0) per row.
    if (!externalRequestReady(*this, localExploration_) || petGuid_ == 0 || talentRanks.empty()) return;
    network::Packet pkt = request::learnPreviewTalentsPet(petGuid_, talentRanks);
    socket->send(pkt);
}

void GameHandler::toggleSheath() {
    // ToggleSheath: SHEATH_STATE_UNARMED (0) <-> SHEATH_STATE_MELEE (1); HandleSetSheathedOpcode (uint32 state).
    // Deviation: the client does not read UNIT_FIELD_BYTES_2's sheath byte back, so the toggle follows the state it
    // last asked for (unarmed at login); a sheath change the server makes on its own (an attack) is not seen.
    if (!externalRequestReady(*this, localExploration_)) return;
    sheathState_ = sheathState_ == 0 ? 1u : 0u;
    network::Packet pkt = request::setSheathed(sheathState_);
    socket->send(pkt);
}

void GameHandler::sendTutorialFlag(uint32_t flag) {
    // HandleTutorialFlag: uint32 flag index (Player::SetTutorialInt over the eight words).
    if (!externalRequestReady(*this, localExploration_) || flag >= 256) return;
    if (hasServerTutorialFlags_) serverTutorialFlags_[flag / 32] |= 1u << (flag % 32); // 4.1508 the server's own update
    network::Packet pkt = request::tutorialFlag(flag);
    socket->send(pkt);
}

void GameHandler::sendChannelNameRequest(Opcode op, const std::string& channelName) {
    // HandleChannelModerateOpcode / Announcements / Owner / DisplayListQuery / GetChannelMemberCount /
    // Set/ClearChannelWatch / ChannelDeclineInvite: the channel name string alone.
    // the local realm's channels answer Channel::Announce and SendWhoOwner through its chat queue.
    if (localExploration_ && !channelName.empty() &&
        (op == Opcode::CMSG_CHANNEL_ANNOUNCEMENTS || op == Opcode::CMSG_CHANNEL_OWNER)) {
        const bool announce = op == Opcode::CMSG_CHANNEL_ANNOUNCEMENTS;
        sendChatMessage(ChatType(uint8_t(announce ? LocalChatChannel::ChannelAnnounce : LocalChatChannel::ChannelOwnerQuery)),
                        announce ? "announce" : "owner", channelName);
        return;
    }
    if (!externalRequestReady(*this, localExploration_)) return;
    if (op == Opcode::CMSG_DECLINE_CHANNEL_INVITE) {   // 4.1894 AC reads no body for the decline
        network::Packet pkt = request::declineChannelInvite();
        socket->send(pkt);
        return;
    }
    if (channelName.empty()) return;
    network::Packet pkt = request::channelNameRequest(op, channelName);
    socket->send(pkt);
}

void GameHandler::sendActionBarToggles(uint8_t mask) {
    // HandleSetActionBarToggles: uint8 (PLAYER_FIELD_BYTES byte 2; the server keeps it for the next login).
    if (!externalRequestReady(*this, localExploration_)) return;
    network::Packet pkt = request::setActionBarToggles(mask);
    socket->send(pkt);
}

void GameHandler::sendLfgComment(const std::string& comment) {
    // HandleLfgSetCommentOpcode: the comment string (LFGMgr::SetComment).
    if (!externalRequestReady(*this, localExploration_)) return;
    network::Packet pkt = request::setLfgComment(comment);
    socket->send(pkt);
}

void GameHandler::sendGrantLevel(uint64_t targetGuid) {
    // HandleGrantLevel (Recruit-A-Friend): PackedGuid of the recruit.
    if (!externalRequestReady(*this, localExploration_) || targetGuid == 0) return;
    network::Packet pkt = request::grantLevel(targetGuid);
    socket->send(pkt);
}

void GameHandler::acceptLevelGrant() {
    // HandleAcceptGrantLevel: PackedGuid of the mentor that proposed it (SMSG_PROPOSE_LEVEL_GRANT).
    const uint64_t mentor = levelGrantMentorGuid_;
    levelGrantMentorGuid_ = 0;
    if (!externalRequestReady(*this, localExploration_) || mentor == 0) return;
    network::Packet pkt = request::acceptLevelGrant(mentor);
    socket->send(pkt);
}

void GameHandler::sendUninviteGuid(uint64_t memberGuid, const std::string& reason) {
    // HandleGroupUninviteGuidOpcode: uint64 member + reason string.
    if (!externalRequestReady(*this, localExploration_) || memberGuid == 0) return;
    network::Packet pkt = request::groupUninviteGuid(memberGuid, reason);
    socket->send(pkt);
}

void GameHandler::sendQuestLogSwap(uint8_t slot1, uint8_t slot2) {
    // HandleQuestLogSwapQuest: uint8 slot1 + uint8 slot2 (both below MAX_QUEST_LOG_SIZE).
    if (!externalRequestReady(*this, localExploration_) || slot1 == slot2 || slot1 >= 25 || slot2 >= 25) return;
    network::Packet pkt = request::questLogSwapQuest(slot1, slot2);
    socket->send(pkt);
}

void GameHandler::sendQuestPushResult(uint64_t senderGuid, uint32_t questId, uint8_t message) {
    // HandleQuestPushResult (QuestPushResultClient): uint64 sharer + uint32 quest + uint8 QuestShareMessages.
    if (!externalRequestReady(*this, localExploration_) || senderGuid == 0) return;
    network::Packet pkt(wireOpcode(Opcode::MSG_QUEST_PUSH_RESULT));
    pkt.writeUInt64(senderGuid);
    pkt.writeUInt32(questId);
    pkt.writeUInt8(message);
    socket->send(pkt);
}

void GameHandler::sendStableSwapPet(uint64_t npcGuid, uint32_t petNumber) {
    // HandleStableSwapPet: uint64 stable master + uint32 the stabled pet's number.
    if (!externalRequestReady(*this, localExploration_) || npcGuid == 0 || petNumber == 0) return;
    network::Packet pkt = request::stableSwapPet(npcGuid, petNumber);
    socket->send(pkt);
}

void GameHandler::sendCalendarEventSignup(uint64_t eventId, bool tentative) {
    // HandleCalendarEventSignup: uint64 event + bool tentative (a guild event's sign-up, CALENDAR_STATUS_SIGNED_UP).
    if (!externalRequestReady(*this, localExploration_) || eventId == 0) return;
    // reviewed: AC WorldSession::HandleCalendarEventSignup (uint64 eventId, bool tentative).
    network::Packet pkt(wireOpcode(Opcode::CMSG_CALENDAR_EVENT_SIGNUP));
    pkt.writeUInt64(eventId);
    pkt.writeUInt8(tentative ? 1 : 0);
    socket->send(pkt);
}

void GameHandler::sendCalendarRemoveInvite(uint64_t invitee, uint64_t inviteId, uint64_t ownerInviteId, uint64_t eventId) {
    // HandleCalendarEventRemoveInvite: PackedGuid invitee + uint64 invite + uint64 owner's invite + uint64 event.
    if (!externalRequestReady(*this, localExploration_) || eventId == 0) return;
    // reviewed: AC WorldSession::HandleCalendarEventRemoveInvite read order.
    network::Packet pkt(wireOpcode(Opcode::CMSG_CALENDAR_EVENT_REMOVE_INVITE));
    pkt.writePackedGuid(invitee);
    pkt.writeUInt64(inviteId);
    pkt.writeUInt64(ownerInviteId);
    pkt.writeUInt64(eventId);
    socket->send(pkt);
}

void GameHandler::sendCalendarCopyEvent(uint64_t eventId, uint64_t inviteId, uint32_t packedTime) {
    // HandleCalendarCopyEvent: uint64 event + uint64 invite + packed time (ByteBuffer::ReadPackedTime).
    if (!externalRequestReady(*this, localExploration_) || eventId == 0) return;
    // reviewed: AC WorldSession::HandleCalendarCopyEvent read order.
    network::Packet pkt(wireOpcode(Opcode::CMSG_CALENDAR_COPY_EVENT));
    pkt.writeUInt64(eventId);
    pkt.writeUInt64(inviteId);
    pkt.writeUInt32(packedTime);
    socket->send(pkt);
}

void GameHandler::sendMountSpecialAnim() {
    // AC WorldSession::HandleMountSpecialAnimOpcode: no payload; the server broadcasts SMSG_MOUNTSPECIAL_ANIM with the player's guid.
    if (!externalRequestReady(*this, localExploration_)) return;
    network::Packet pkt(wireOpcode(Opcode::CMSG_MOUNTSPECIAL_ANIM));
    socket->send(pkt);
}

void GameHandler::sendRequestPartyMemberStats(uint64_t memberGuid) {
    // HandleRequestPartyMemberStatsOpcode: uint64 member (answered by SMSG_PARTY_MEMBER_STATS_FULL).
    if (!externalRequestReady(*this, localExploration_) || memberGuid == 0) return;
    network::Packet pkt(wireOpcode(Opcode::CMSG_REQUEST_PARTY_MEMBER_STATS));
    pkt.writeUInt64(memberGuid);
    socket->send(pkt);
}

void GameHandler::sendSetAmmo(uint32_t itemId) {
    // HandleSetAmmoOpcode: uint32 item (0 clears the ammo slot).
    if (!externalRequestReady(*this, localExploration_)) return;
    network::Packet pkt(wireOpcode(Opcode::CMSG_SET_AMMO));
    pkt.writeUInt32(itemId);
    socket->send(pkt);
}

void GameHandler::sendAutoStoreBagItem(uint8_t srcBag, uint8_t srcSlot, uint8_t dstBag) {
    // HandleAutoStoreBagItemOpcode (AutoStoreBagItem): uint8 source bag + uint8 source slot + uint8 destination bag.
    if (!externalRequestReady(*this, localExploration_)) return;
    network::Packet pkt(wireOpcode(Opcode::CMSG_AUTOSTORE_BAG_ITEM));
    pkt.writeUInt8(srcBag);
    pkt.writeUInt8(srcSlot);
    pkt.writeUInt8(dstBag);
    socket->send(pkt);
}

void GameHandler::sendWrapItem(uint8_t giftBag, uint8_t giftSlot, uint8_t itemBag, uint8_t itemSlot) {
    // HandleWrapItemOpcode (WrapItem): uint8 gift bag/slot + uint8 item bag/slot.
    if (!externalRequestReady(*this, localExploration_)) return;
    network::Packet pkt = request::wrapItem(giftBag, giftSlot, itemBag, itemSlot);
    socket->send(pkt);
}

void GameHandler::sendFarSight(bool apply) {
    // HandleFarSightOpcode: uint8 apply (0 sets the view back to the player).
    if (!externalRequestReady(*this, localExploration_)) return;
    network::Packet pkt = request::farSight(apply);
    socket->send(pkt);
}

void GameHandler::sendWorldStateUiTimerRequest() {
    // HandleWorldStateUITimerUpdate: no payload; answered by SMSG_WORLD_STATE_UI_TIMER_UPDATE (the server time).
    if (!externalRequestReady(*this, localExploration_)) return;
    network::Packet pkt = request::worldStateUiTimerUpdate();
    socket->send(pkt);
}

void GameHandler::sendZoneUpdate(uint32_t zoneId) {
    // HandleZoneUpdateOpcode: uint32 zone. The server takes the zone from its own map data (GetZoneAndAreaId) and
    // calls Player::UpdateZone at once instead of on its next zone-update timer; once per change.
    if (!externalRequestReady(*this, localExploration_) || zoneId == 0 || zoneId == lastSentZoneId_) return;
    lastSentZoneId_ = zoneId;
    network::Packet pkt = request::zoneUpdate(zoneId);
    socket->send(pkt);
}

// ---------------------------------------------------------------- 4.1508 the remaining external client requests

void GameHandler::sendBattlemasterHello(uint64_t npcGuid) {
    // HandleBattlemasterHelloOpcode: uint64 battlemaster; answered by SMSG_BATTLEFIELD_LIST (SendBattleGroundList).
    if (!externalRequestReady(*this, localExploration_) || npcGuid == 0) return;
    network::Packet pkt(wireOpcode(Opcode::CMSG_BATTLEMASTER_HELLO));
    pkt.writeUInt64(npcGuid);
    socket->send(pkt);
}

void GameHandler::sendBattlemasterJoinArena(uint64_t npcGuid, uint8_t arenaSlot, bool asGroup, bool rated) {
    // HandleBattlemasterJoinArena: uint64 battlemaster + uint8 slot (0 2v2, 1 3v3, 2 5v5) + uint8 asGroup + uint8 rated
    // (rated needs asGroup: the handler refuses rated alone).
    if (!externalRequestReady(*this, localExploration_) || npcGuid == 0 || arenaSlot > 2 || (rated && !asGroup)) return;
    network::Packet pkt = request::battlemasterJoinArena(npcGuid, arenaSlot, asGroup, rated);
    socket->send(pkt);
}

void GameHandler::sendBusyTrade() {
    // HandleBusyTradeOpcode: no payload; the server cancels the proposed trade with TRADE_STATUS_BUSY for the proposer.
    if (!externalRequestReady(*this, localExploration_)) return;
    network::Packet pkt(wireOpcode(Opcode::CMSG_BUSY_TRADE));
    socket->send(pkt);
}

void GameHandler::sendIgnoreTrade() {
    // HandleIgnoreTradeOpcode: no payload; TRADE_STATUS_IGNORE_YOU for the proposer.
    if (!externalRequestReady(*this, localExploration_)) return;
    network::Packet pkt(wireOpcode(Opcode::CMSG_IGNORE_TRADE));
    socket->send(pkt);
}

void GameHandler::sendChatIgnored(uint64_t senderGuid) {
    // HandleChatIgnoredOpcode: uint64 the ignored sender + uint8 (unused); the server tells the sender with
    // CHAT_MSG_IGNORED that the whisper was not read.
    if (!externalRequestReady(*this, localExploration_) || senderGuid == 0) return;
    network::Packet pkt = request::chatIgnored(senderGuid, 1);
    socket->send(pkt);
}

void GameHandler::sendBuyItemInSlot(uint64_t vendorGuid, uint32_t itemId, uint32_t vendorSlot, uint64_t bagGuid,
                                    uint8_t bagSlot, uint32_t count) {
    // HandleBuyItemInSlotOpcode (BuyItemInSlot): uint64 vendor + uint32 item + uint32 vendor slot (1-based) + uint64 bag
    // (the player's guid for the backpack) + uint8 slot in that bag + uint32 count.
    if (!externalRequestReady(*this, localExploration_) || vendorGuid == 0 || vendorSlot == 0 || bagGuid == 0) return;
    network::Packet pkt = request::buyItemInSlot(vendorGuid, itemId, vendorSlot, bagGuid, bagSlot, count);
    socket->send(pkt);
}

void GameHandler::sendCalendarComplain(uint64_t eventId, uint64_t complainGuid) {
    // HandleCalendarComplain (CalendarComplain): uint64 event + uint64 the reported player (logged as a spam report).
    if (!externalRequestReady(*this, localExploration_) || eventId == 0 || complainGuid == 0) return;
    // reviewed: AC WorldPackets::Calendar::CalendarComplain::Read (uint64 EventId, ObjectGuid).
    network::Packet pkt(wireOpcode(Opcode::CMSG_CALENDAR_COMPLAIN));
    pkt.writeUInt64(eventId);
    pkt.writeUInt64(complainGuid);
    socket->send(pkt);
}

void GameHandler::sendCalendarArenaTeam(uint32_t arenaTeamId) {
    // HandleCalendarArenaTeam (Calendar::ArenaTeam): uint32 team; ArenaTeam::MassInviteToEvent answers with
    // SMSG_CALENDAR_ARENA_TEAM (the members for the event being edited).
    if (!externalRequestReady(*this, localExploration_) || arenaTeamId == 0) return;
    // reviewed: AC WorldPackets::Calendar::ArenaTeam::Read (uint32 ArenaTeamId).
    network::Packet pkt(wireOpcode(Opcode::CMSG_CALENDAR_ARENA_TEAM));
    pkt.writeUInt32(arenaTeamId);
    socket->send(pkt);
}

GameHandler::ExternalVehicleAim GameHandler::externalVehicleAim() const {
    ExternalVehicleAim aim;
    if (localExploration_ || vehicleId_ == 0 || !movementHandler_ || movementHandler_->activeMoverGuid() == 0) return aim;
    const auto limits = vehicleAimLimits(services().assetManager, vehicleId_);
    if (!limits.available) return aim;
    aim.available = true;
    aim.pitchMin = limits.pitchMin;
    aim.pitchMax = limits.pitchMax;
    aim.pitch = std::clamp(externalVehiclePitch_, limits.pitchMin, limits.pitchMax);
    return aim;
}

void GameHandler::requestExternalVehiclePitch(float pitch) {
    const auto aim = externalVehicleAim();
    if (!aim.available || !std::isfinite(pitch) || !socket) return;
    const float next = std::clamp(pitch, aim.pitchMin, aim.pitchMax);
    if (std::abs(next - externalVehiclePitch_) < 1e-4f) return;
    externalVehiclePitch_ = next;
    // Vehicle::InitMovementInfoForBase gives a pitching vehicle MOVEMENTFLAG2_ALWAYS_ALLOW_PITCHING, so its movement
    // info carries the pitch; the controlled base reports it on MSG_MOVE_SET_PITCH (HandleMovementOpcodes).
    movementInfo.flags2 |= 0x0020;
    movementInfo.pitch = next;
    if (wireOpcode(Opcode::MSG_MOVE_SET_PITCH) != 0xFFFF)
        movementHandler_->sendMovementFor(Opcode::MSG_MOVE_SET_PITCH, movementHandler_->activeMoverGuid());
    if (spellHandler_) spellHandler_->onTrajectoryAimChanged();
}

void GameHandler::setExternalVehicleAimDirection(int direction) {
    const int next = externalVehicleAim().available ? std::clamp(direction, -1, 1) : 0;
    if (next == 0 && externalAimDirection_ != 0) {
        externalAimDirection_ = 0;
        requestExternalVehiclePitch(externalAimPending_);
        return;
    }
    if (next != 0 && externalAimDirection_ == 0) { externalAimPending_ = externalVehiclePitch_; externalAimSendTimer_ = 0.0f; }
    externalAimDirection_ = next;
}

void GameHandler::tickExternalVehicleAim(float deltaTime) {
    if (externalAimDirection_ == 0) return;
    const auto aim = externalVehicleAim();
    if (!aim.available) { externalAimDirection_ = 0; return; }
    const auto limits = vehicleAimLimits(services().assetManager, vehicleId_);
    const float speed = limits.pitchSpeed > 0.0f ? limits.pitchSpeed : 1.0f;
    externalAimPending_ = std::clamp(externalAimPending_ + externalAimDirection_ * speed * deltaTime, aim.pitchMin, aim.pitchMax);
    externalAimSendTimer_ += deltaTime;
    if (externalAimSendTimer_ >= 0.25f) { externalAimSendTimer_ = 0.0f; requestExternalVehiclePitch(externalAimPending_); }
}

std::string GameHandler::itemSetPieceName(uint32_t itemId) {
    if (itemId == 0) return {};
    if (const auto* info = getItemInfo(itemId); info && !info->name.empty()) return info->name;
    if (localExploration_) {
        cacheLocalAuctionItem(itemId);
        const auto* info = getItemInfo(itemId);
        return info ? info->name : std::string();
    }
    // The 3.3.5a client names the pieces of a set from item_set_names: AC HandleItemNameQueryOpcode answers
    // SMSG_ITEM_NAME_QUERY_RESPONSE, whose handler files the name in the item cache this reads.
    if (socket && isInWorld() && itemNameQueried_.insert(itemId).second) {
        network::Packet pkt = request::itemNameQuery(itemId, 0);
        socket->send(pkt);
    }
    return {};
}

void GameHandler::sendTutorialClear() {
    // HandleTutorialClear: no payload; every tutorial word set to 0xFFFFFFFF (all seen). The 3.3.5a client sends
    // it when the Help panel's "Show Tutorials" (CVar showTutorials) is turned off.
    if (!externalRequestReady(*this, localExploration_)) return;
    if (hasServerTutorialFlags_) serverTutorialFlags_.fill(0xFFFFFFFFu);
    network::Packet pkt = request::tutorialClear();
    socket->send(pkt);
}

void GameHandler::sendTaxiBenchmarkMode(bool on) {
    // the "/timetest" command: HandleSetTaxiBenchmarkOpcode reads a uint8 and sets or clears
    // PLAYER_FLAGS_TAXI_BENCHMARK (the taxi flight timer the client reports).
    if (!externalRequestReady(*this, localExploration_)) return;
    network::Packet pkt = request::setTaxiBenchmarkMode(on);
    socket->send(pkt);
}

void GameHandler::sendTutorialReset() {
    // HandleTutorialReset: no payload; every tutorial word set back to 0 (shown again).
    if (!externalRequestReady(*this, localExploration_)) return;
    if (hasServerTutorialFlags_) serverTutorialFlags_.fill(0);
    network::Packet pkt = request::tutorialReset();
    socket->send(pkt);
}
}
