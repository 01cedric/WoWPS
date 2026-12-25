#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace wowee {
namespace network { class Packet; }
namespace game {

/**
 * 4.1894 server notices that used to be read inline in their handlers, pulled
 * out so tools/tests/wotlk_server_packets_ac_test.cpp can build each one in
 * AzerothCore 4e80596's write order and check the read field by field and that
 * it ends at the packet's end. Each parser names the AzerothCore function that
 * writes the packet; the handlers call these and keep what they did with the
 * fields. A parser returns false when the fixed head is not on the wire.
 */

// ---- Combat, runes, threat, spells, pets ----

/// SMSG_ADD_RUNE_POWER, Player::AddRunePower: uint32 mask (bit i: rune i is ready).
bool parseAddRunePower(network::Packet& packet, uint32_t& mask);
/// SMSG_CLEAR_TARGET, Spell::EffectForceDeselect: ObjectGuid caster (full uint64).
bool parseClearTarget(network::Packet& packet, uint64_t& casterGuid);

/// SMSG_CONVERT_RUNE, Player::ConvertRune: uint8 index, uint8 newType.
struct ConvertRuneData { uint8_t index = 0; uint8_t type = 0; };
bool parseConvertRune(network::Packet& packet, ConvertRuneData& out);

/// SMSG_RESYNC_RUNES, Player::ResyncRunes: uint32 count, count x { uint8 type, uint8 255 - cooldown*51 }.
/// More than six runes (MAX_RUNES) is refused.
struct ResyncRune { uint8_t type = 0; uint8_t elapsed = 0; };
struct ResyncRunesData { std::vector<ResyncRune> runes; };
bool parseResyncRunes(network::Packet& packet, ResyncRunesData& out);

/// SMSG_DESTRUCTIBLE_BUILDING_DAMAGE, GameObject::ModifyHealth: packed building, packed attacker,
/// packed owning player, uint32 -change (negative heals), uint32 spellId.
struct DestructibleDamageData {
    uint64_t building = 0, attacker = 0, owner = 0;
    int32_t change = 0;
    uint32_t spellId = 0;
};
bool parseDestructibleBuildingDamage(network::Packet& packet, DestructibleDamageData& out);

/// SMSG_THREAT_UPDATE / SMSG_HIGHEST_THREAT_UPDATE, ThreatManager::SendThreatListToClients(newHighest):
/// packed owner, the new victim's packed guid only when newHighest, uint32 count,
/// count x { packed victim, uint32 threat*100 }.
struct ThreatRow { uint64_t victimGuid = 0; uint32_t threat = 0; };
struct ThreatUpdateData {
    uint64_t unitGuid = 0;
    uint64_t highestGuid = 0;   // HIGHEST_THREAT_UPDATE only
    std::vector<ThreatRow> rows;
};
bool parseThreatUpdate(network::Packet& packet, bool highest, ThreatUpdateData& out);

/// SMSG_THREAT_REMOVE, ThreatManager::SendRemoveToClients: packed unit, packed victim.
bool parseThreatRemove(network::Packet& packet, uint64_t& unitGuid, uint64_t& victimGuid);

/// SMSG_ZONE_UNDER_ATTACK, Creature::SendZoneUnderAttackMessage: uint32 areaId.
bool parseZoneUnderAttack(network::Packet& packet, uint32_t& areaId);

/// SMSG_PLAY_SPELL_IMPACT, Unit::SendPlaySpellImpact: ObjectGuid target, uint32 visual id.
bool parsePlaySpellImpact(network::Packet& packet, uint64_t& guid, uint32_t& visualId);

/// SMSG_POWER_UPDATE, Unit::SetPower (withPowerUpdate): packed guid, uint8 power, uint32 value.
struct PowerUpdateData { uint64_t guid = 0; uint8_t power = 0; uint32_t value = 0; };
bool parsePowerUpdate(network::Packet& packet, PowerUpdateData& out);

/// SMSG_PROCRESIST, Unit::SendSpellDamageResist; SMSG_SPELLORDAMAGE_IMMUNE, Unit::SendSpellDamageImmune:
/// ObjectGuid caster, ObjectGuid target (full uint64), uint32 spellId, uint8 0.
struct SpellTargetNoticeData { uint64_t caster = 0; uint64_t target = 0; uint32_t spellId = 0; uint8_t flag = 0; };
bool parseSpellTargetNotice(network::Packet& packet, SpellTargetNoticeData& out);

/// SMSG_SPELLDAMAGESHIELD, Unit::DealDamageShieldDamage: ObjectGuid victim, ObjectGuid caster,
/// uint32 spellId, uint32 damage, uint32 overkill, uint32 schoolMask.
struct DamageShieldData {
    uint64_t victim = 0, caster = 0;
    uint32_t spellId = 0, damage = 0, overkill = 0, schoolMask = 0;
};
bool parseDamageShield(network::Packet& packet, DamageShieldData& out);

/// SMSG_RESURRECT_REQUEST, Spell::SendResurrectRequest: ObjectGuid caster, uint32 name length (with
/// terminator), cstring name, uint8 0, uint8 sickness (non-player caster), uint32 0 only when the spell
/// waives the reclaim delay.
struct ResurrectRequestData {
    uint64_t caster = 0;
    std::string name;
    bool sickness = false;
    bool noTimer = false;   // the trailing uint32 was there
};
bool parseResurrectRequest(network::Packet& packet, ResurrectRequestData& out);

/// SMSG_SUMMON_REQUEST, Spell::EffectSummonPlayer: ObjectGuid summoner, uint32 zone, uint32 ms to accept.
struct SummonRequestData { uint64_t summoner = 0; uint32_t zoneId = 0; uint32_t timeoutMs = 0; };
bool parseSummonRequest(network::Packet& packet, SummonRequestData& out);

/// SMSG_MIRRORIMAGE_DATA, WorldSession::HandleMirrorImageDataRequest: ObjectGuid image, uint32 displayId,
/// uint8 race, gender, class; a player creator then has skin, face, hair, haircolor, facialhair (uint8),
/// uint32 guildId and eleven uint32 item displays; a creature has uint8 0 and thirteen uint32 0 - the same
/// 53 bytes, read here the player's way.
struct MirrorImageData {
    uint64_t guid = 0;
    uint32_t displayId = 0;
    uint8_t race = 0, gender = 0, cls = 0;
    std::array<uint8_t, 5> appearance{};
    uint32_t guildId = 0;
    std::array<uint32_t, 11> itemDisplay{};
};
bool parseMirrorImageData(network::Packet& packet, MirrorImageData& out);

/// One uint8, one uint32: SMSG_PET_ACTION_FEEDBACK (Unit::SendPetActionFeedback, uint8 msg),
/// SMSG_PET_TAME_FAILURE (Unit::SendTameFailure, uint8 result), SMSG_PET_LEARNED_SPELL /
/// SMSG_PET_UNLEARNED_SPELL (WorldPackets::Pet::PetLearnedSpell / PetUnlearnedSpell::Write, uint32 SpellID).
bool parseU8Notice(network::Packet& packet, uint8_t& value);
/// 4.1922 SMSG_PET_ACTION_SOUND - WorldPackets::Pet::PetActionSound::Write: ObjectGuid unit, int32 action
/// (PetDefines.h PetAction: 0 special spell, 1 attack).
bool parsePetActionSound(network::Packet& packet, uint64_t& unit, int32_t& action);
/// 4.1922 SMSG_PET_DISMISS_SOUND - WorldPackets::Pet::PetDismissSound::Write: int32 model id, float x, y, z.
bool parsePetDismissSound(network::Packet& packet, int32_t& modelId, float& x, float& y, float& z);
/// 4.1920 SMSG_ADDON_INFO - WorldSession::SendAddonsInfo: per addon the client listed in CMSG_AUTH_SESSION, uint8
/// state, uint8 usePublicKeyOrCRC [uint8 usePublicKey [256-byte key], uint32 0], uint8 0 (no URL); then uint32 banned
/// count and per banned addon uint32 id, 16-byte name MD5, 16-byte version MD5, uint32 timestamp, uint32 isBanned.
struct AddonInfoData {
    struct Addon { uint8_t state = 0; bool crcChecked = false, publicKeySent = false; };
    struct Banned { uint32_t id = 0, timestamp = 0, banned = 0; };
    std::vector<Addon> addons;
    std::vector<Banned> banned;
};
bool parseAddonInfo(network::Packet& packet, size_t addonsListed, AddonInfoData& out);
/// 4.1918 SMSG_TRANSFER_PENDING - Player::TeleportTo: uint32 map, and on a transport its entry and the map it leaves.
struct TransferPendingData { uint32_t mapId = 0; bool onTransport = false; uint32_t transportEntry = 0, transportMapId = 0; };
bool parseTransferPending(network::Packet& packet, TransferPendingData& out);
/// 4.1918 SMSG_TRANSFER_ABORTED - Player::SendTransferAborted: uint32 map, uint8 reason, and a uint8 argument for
/// exactly TRANSFER_ABORT_INSUF_EXPAN_LVL (7), _DIFFICULTY (8) and _UNIQUE_MESSAGE (9).
struct TransferAbortedData { uint32_t mapId = 0; uint8_t reason = 0, arg = 0; bool hasArg = false; };
bool parseTransferAborted(network::Packet& packet, TransferAbortedData& out);
bool parseU32Notice(network::Packet& packet, uint32_t& value);

// ---- Groups, loot rolls, instances, dungeon finder ----

/// Two uint32s: SMSG_RAID_GROUP_ONLY (Player::UpdateHomebindTime: uint32 timer ms, uint32 reason).
bool parseU32PairNotice(network::Packet& packet, uint32_t& first, uint32_t& second);
/// 4.1909 SMSG_RAID_INSTANCE_MESSAGE - Player::SendRaidReset: type, map, difficulty, seconds, and for
/// RAID_INSTANCE_WELCOME (4) the locked and extended bytes.
struct RaidInstanceMessageData { uint32_t type = 0, mapId = 0, difficulty = 0, seconds = 0; uint8_t locked = 0, extended = 0; };
bool parseRaidInstanceMessage(network::Packet& packet, RaidInstanceMessageData& out);
/// One cstring: SMSG_GROUP_SET_LEADER (Group::ChangeLeader: data << slot->name).
bool parseStringNotice(network::Packet& packet, std::string& value);
/// ObjectGuid + uint8: MSG_RAID_READY_CHECK_CONFIRM (WorldSession::HandleRaidReadyCheckOpcode and
/// Group::OfflineReadyCheck: GetGUID, uint8 state).
bool parseGuidByteNotice(network::Packet& packet, uint64_t& guid, uint8_t& value);

/// SMSG_INSTANCE_LOCK_WARNING_QUERY, InstanceMap::AddPlayerToMap: uint32 60000, uint32 completed
/// encounter mask, uint8 0.
struct InstanceLockWarningData { uint32_t timerMs = 0; uint32_t completedMask = 0; uint8_t extending = 0; };
bool parseInstanceLockWarning(network::Packet& packet, InstanceLockWarningData& out);

/// SMSG_LFG_ROLE_CHOSEN, WorldSession::SendLfgRoleChosen: ObjectGuid, uint8 ready (roles > 0), uint32 roles.
struct LfgRoleChosenData { uint64_t guid = 0; bool ready = false; uint32_t roles = 0; };
bool parseLfgRoleChosen(network::Packet& packet, LfgRoleChosenData& out);

/// SMSG_RAID_INSTANCE_INFO, Player::SendRaidInfo (WotLK): uint32 count, count x { uint32 map, uint32
/// difficulty, ObjectGuid instance, uint8 1, uint8 extended, uint32 seconds to reset }.
struct RaidInstanceInfoRow { uint32_t mapId = 0, difficulty = 0; uint64_t instanceGuid = 0; bool locked = false, extended = false; uint32_t secondsLeft = 0; };
bool parseRaidInstanceInfo(network::Packet& packet, std::vector<RaidInstanceInfoRow>& out);

/// SMSG_LOOT_START_ROLL, Group::SendLootStartRoll / SendLootStartRollToPlayer: ObjectGuid item, uint32 map,
/// uint32 slot, uint32 itemId, uint32 randomSuffix, uint32 randomPropertyId, uint32 count, uint32 countdown,
/// uint8 vote mask.
struct LootStartRollData {
    uint64_t guid = 0;
    uint32_t mapId = 0, slot = 0, itemId = 0, randomSuffix = 0, randomPropertyId = 0, count = 0, countdownMs = 0;
    uint8_t voteMask = 0;
};
bool parseLootStartRoll(network::Packet& packet, LootStartRollData& out);

/// SMSG_LOOT_ROLL, Group::SendLootRoll: ObjectGuid item, uint32 slot, ObjectGuid player, uint32 itemId,
/// uint32 randomSuffix, uint32 randomPropertyId, uint8 rollNumber, uint8 rollType, uint8 autoPass.
struct LootRollData {
    uint64_t guid = 0, player = 0;
    uint32_t slot = 0, itemId = 0, randomSuffix = 0, randomPropertyId = 0;
    uint8_t rollNumber = 0, rollType = 0, autoPass = 0;
};
bool parseLootRoll(network::Packet& packet, LootRollData& out);

/// SMSG_LOOT_ROLL_WON, Group::SendLootRollWon: ObjectGuid item, uint32 slot, uint32 itemId, uint32 randomSuffix,
/// uint32 randomPropertyId, ObjectGuid winner, uint8 rollNumber, uint8 rollType.
struct LootRollWonData {
    uint64_t guid = 0, winner = 0;
    uint32_t slot = 0, itemId = 0, randomSuffix = 0, randomPropertyId = 0;
    uint8_t rollNumber = 0, rollType = 0;
};
bool parseLootRollWon(network::Packet& packet, LootRollWonData& out);

/// SMSG_LOOT_ALL_PASSED, Group::SendLootAllPassed: ObjectGuid item, uint32 slot, uint32 itemId,
/// uint32 randomPropertyId, uint32 randomSuffix (property before suffix, unlike the roll packets).
struct LootAllPassedData { uint64_t guid = 0; uint32_t slot = 0, itemId = 0, randomPropertyId = 0, randomSuffix = 0; };
bool parseLootAllPassed(network::Packet& packet, LootAllPassedData& out);

/// SMSG_LOOT_MASTER_LIST, Group::MasterLoot: uint8 count, count x ObjectGuid.
bool parseLootMasterList(network::Packet& packet, std::vector<uint64_t>& out);

// ---- Items, vendors, bank, loot money ----

/// ObjectGuid + uint32: SMSG_ITEM_TIME_UPDATE (Item::SendTimeUpdate: GetGUID, uint32 duration).
bool parseGuidU32Notice(network::Packet& packet, uint64_t& guid, uint32_t& value);

/// SMSG_ITEM_PUSH_RESULT, Player::SendNewItem: player guid, uint32 received, uint32 created, uint32 chat,
/// uint8 bag slot, uint32 slot (-1 when the stack merged), uint32 itemId, uint32 suffix factor,
/// int32 random property, uint32 count, uint32 count in inventory.
struct ItemPushResultData {
    uint64_t playerGuid = 0;
    uint32_t received = 0, created = 0, showInChat = 0;
    uint8_t bagSlot = 0;
    uint32_t slot = 0, itemId = 0, suffixFactor = 0;
    int32_t randomPropertyId = 0;
    uint32_t count = 0, countInInventory = 0;
};
bool parseItemPushResult(network::Packet& packet, ItemPushResultData& out);

/// SMSG_SELL_ITEM, Player::SendSellError: ObjectGuid vendor, ObjectGuid item, uint32 param only when > 0,
/// uint8 msg. SMSG_BUY_FAILED, Player::SendBuyError: ObjectGuid vendor, uint32 item, uint32 param only
/// when > 0, uint8 msg. The optional word is told apart by the packet's length.
struct VendorResultData { uint64_t vendor = 0; uint64_t itemGuid = 0; uint32_t item = 0; uint32_t param = 0; uint8_t msg = 0; };
bool parseSellItemResult(network::Packet& packet, VendorResultData& out);
bool parseBuyFailed(network::Packet& packet, VendorResultData& out);

/// SMSG_BUY_ITEM, Player::_StoreOrEquipNewItem: ObjectGuid vendor, uint32 vendor slot + 1, int32 new count
/// (0xFFFFFFFF unlimited), uint32 count.
struct BuyItemData { uint64_t vendor = 0; uint32_t vendorSlot = 0; uint32_t newCount = 0; uint32_t count = 0; };
bool parseBuyItem(network::Packet& packet, BuyItemData& out);

/// SMSG_INVENTORY_CHANGE_FAILURE, Player::SendEquipError: uint8 msg; unless OK: ObjectGuid item1,
/// ObjectGuid item2, uint8 0, then per msg: CANT_EQUIP_LEVEL_I (1) / PURCHASE_LEVEL_TOO_LOW (87) uint32
/// required level; EVENT_AUTOEQUIP_BIND_CONFIRM (81) ObjectGuid, uint32 slot, ObjectGuid;
/// ITEM_MAX_LIMIT_CATEGORY_* (84, 85, 89) uint32 limit category.
struct InventoryChangeFailureData {
    uint8_t msg = 0;
    uint64_t item1 = 0, item2 = 0;
    uint8_t bagSubclass = 0;
    uint32_t requiredLevel = 0, limitCategory = 0;
};
bool parseInventoryChangeFailure(network::Packet& packet, InventoryChangeFailureData& out);

/// SMSG_EQUIPMENT_SET_SAVED, Player::SetEquipmentSet: uint32 index, packed set guid.
bool parseEquipmentSetSaved(network::Packet& packet, uint32_t& index, uint64_t& setGuid);

/// SMSG_LOOT_MONEY_NOTIFY, WorldSession::HandleLootMoneyOpcode: uint32 money, uint8 sole looter.
bool parseLootMoneyNotify(network::Packet& packet, uint32_t& money, uint8_t& soleLooter);

/// SMSG_SOCKET_GEMS_RESULT, Item::SendUpdateSockets: ObjectGuid item, uint32 enchant id for slots
/// SOCK_ENCHANTMENT_SLOT (2) to BONUS_ENCHANTMENT_SLOT (5).
struct SocketGemsResultData { uint64_t itemGuid = 0; std::array<uint32_t, 4> enchantIds{}; };
bool parseSocketGemsResult(network::Packet& packet, SocketGemsResultData& out);

// ---- World session notices ----

/// One packed guid: SMSG_BREAK_TARGET (Unit::BreakTarget: GetPackGUID), SMSG_PRE_RESURRECT
/// (Player::BuildPlayerRepop: GetPackGUID). SMSG_UPDATE_COMBO_POINTS (Unit::SendComboPoints) adds uint8 points.
bool parsePackedGuidNotice(network::Packet& packet, uint64_t& guid);
/// uint32 + ObjectGuid: SMSG_PLAY_OBJECT_SOUND (WorldPackets::Misc::PlayObjectSound::Write: SoundKitID,
/// SourceObjectGUID).
bool parseU32GuidNotice(network::Packet& packet, uint32_t& value, uint64_t& guid);
/// uint8 + uint32: SMSG_SET_PROFICIENCY (Player::SendProficiency: uint8 itemClass, uint32 subclass mask).
bool parseU8U32Notice(network::Packet& packet, uint8_t& first, uint32_t& second);
/// Three uint32s: SMSG_OVERRIDE_LIGHT (Map::SendZoneDynamicInfo: default light, override light, fade ms).
bool parseU32TripleNotice(network::Packet& packet, uint32_t& a, uint32_t& b, uint32_t& c);

/// SMSG_DEATH_RELEASE_LOC, Player::ResurrectPlayer: uint32 map (-1 clears), float x, y, z.
struct DeathReleaseLocData { uint32_t mapId = 0; float x = 0, y = 0, z = 0; };
bool parseDeathReleaseLoc(network::Packet& packet, DeathReleaseLocData& out);

/// SMSG_WEATHER, WorldPackets::Misc::Weather::Write: uint32 WeatherID, float Intensity, uint8 Abrupt.
struct WeatherData { uint32_t weatherId = 0; float intensity = 0; uint8_t abrupt = 0; };
bool parseWeather(network::Packet& packet, WeatherData& out);

/// SMSG_START_MIRROR_TIMER, WorldPackets::Misc::StartMirrorTimer::Write: uint32 Timer, uint32 Value,
/// uint32 MaxValue, int32 Scale, uint8 Paused, uint32 SpellID.
struct StartMirrorTimerData { uint32_t timer = 0; int32_t value = 0, maxValue = 0, scale = 0; uint8_t paused = 0; uint32_t spellId = 0; };
bool parseStartMirrorTimer(network::Packet& packet, StartMirrorTimerData& out);
/// SMSG_PAUSE_MIRROR_TIMER, PauseMirrorTimer::Write: uint32 Timer, uint8 Paused. SMSG_STOP_MIRROR_TIMER,
/// StopMirrorTimer::Write: uint32 Timer (parseU32Notice).
bool parsePauseMirrorTimer(network::Packet& packet, uint32_t& timer, uint8_t& paused);

/// SMSG_CROSSED_INEBRIATION_THRESHOLD, CrossedInebriationThreshold::Write: Guid, uint32 Threshold, uint32 ItemID.
struct InebriationData { uint64_t guid = 0; uint32_t threshold = 0, itemId = 0; };
bool parseCrossedInebriation(network::Packet& packet, InebriationData& out);

/// SMSG_NEW_WORLD, Player::TeleportTo: uint32 mapid, then x, y, z, o (PositionXYZOStream).
struct NewWorldData { uint32_t mapId = 0; float x = 0, y = 0, z = 0, o = 0; };
bool parseNewWorld(network::Packet& packet, NewWorldData& out);

/// SMSG_LEVELUP_INFO, WorldPackets::Misc::LevelUpInfo::Write: uint32 Level, uint32 HealthDelta,
/// MAX_POWERS (7) x uint32 PowerDelta, MAX_STATS (5) x uint32 StatDelta.
struct LevelUpInfoData { uint32_t level = 0, healthDelta = 0; std::array<uint32_t, 7> powerDelta{}; std::array<uint32_t, 5> statDelta{}; };
bool parseLevelUpInfo(network::Packet& packet, LevelUpInfoData& out);

/// SMSG_TUTORIAL_FLAGS, WorldSession::SendTutorialsData: MAX_ACCOUNT_TUTORIAL_VALUES (8) x uint32.
bool parseTutorialFlags(network::Packet& packet, std::array<uint32_t, 8>& out);

/// SMSG_COMPRESSED_UPDATE_OBJECT, EncryptableAndCompressiblePacket::CompressIfNeeded (WorldSocket.cpp):
/// uint32 uncompressed size, then the zlib stream of the SMSG_UPDATE_OBJECT body (compressBuff, deflate to
/// Z_FINISH). Inflates it into `out`; false on a bad size (0 or over 5 MB) or a zlib error. Reads to the end.
bool inflateCompressedUpdate(network::Packet& packet, std::vector<uint8_t>& out);

/// SMSG_WHO, WorldSession::HandleWhoOpcode: uint32 displaycount (put at 0), uint32 matchCount (put at 4), then
/// per shown player: name, guild name, uint32 level, uint32 class, uint32 race, uint8 gender, uint32 zone.
struct WhoRow { std::string name, guild; uint32_t level = 0, classId = 0, raceId = 0; uint8_t gender = 0; uint32_t zoneId = 0; };
struct WhoData { uint32_t displayCount = 0, matchCount = 0; std::vector<WhoRow> rows; };
bool parseWho(network::Packet& packet, WhoData& out);

/// SMSG_LFG_PLAYER_INFO, WorldSession::HandleLfgPlayerLockInfoRequestOpcode: uint8 random dungeon count, per
/// dungeon { uint32 entry, uint8 done, uint32 money, uint32 xp, uint32 0, uint32 0, uint8 item count,
/// count x { uint32 item, uint32 displayId, uint32 count } } (a dungeon with no reward quest writes the same
/// shape zeroed), then BuildPlayerLockDungeonBlock: uint32 n, n x { uint32 entry, uint32 status }.
struct LfgRewardItemRow { uint32_t itemId = 0, displayInfoId = 0, count = 0; };
struct LfgRewardRow { uint32_t entry = 0; bool done = false; uint32_t money = 0, xp = 0; std::vector<LfgRewardItemRow> items; };
struct LfgPlayerInfoData { std::vector<LfgRewardRow> rewards; std::vector<std::pair<uint32_t, uint32_t>> locks; };
bool parseLfgPlayerInfo(network::Packet& packet, LfgPlayerInfoData& out);

/// SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT, InstanceScript::SendEncounterUnit: uint32 type; ENGAGE (0) /
/// DISENGAGE (1) / UPDATE_PRIORITY (2): packed unit guid, uint8 param1; ADD_TIMER (3) / ENABLE_OBJECTIVE (4) /
/// DISABLE_OBJECTIVE (6): uint8 param1; UPDATE_OBJECTIVE (5): uint8 param1, uint8 param2; REFRESH_FRAMES (7):
/// nothing.
struct EncounterUnitData { uint32_t type = 0; uint64_t guid = 0; uint8_t param1 = 0, param2 = 0; };
bool parseEncounterUnit(network::Packet& packet, EncounterUnitData& out);

// ---- Chat, guild, petitions (no channel opcodes) ----

/// SMSG_PETITION_QUERY_RESPONSE, WorldSession::SendPetitionQueryOpcode: uint32 petitionId, ObjectGuid owner,
/// name, uint8 0 (an empty string), guild: uint32 needed, needed, 0 / arena: type-1, type-1, type; then
/// uint32 0 x 4, uint16 0, uint32 0 x 3, ten uint8 0, uint32 0, uint32 (1 for an arena team).
struct PetitionQueryData {
    uint32_t petitionId = 0;
    uint64_t owner = 0;
    std::string name, body;
    uint32_t needed = 0, neededAgain = 0, arenaType = 0;
    uint32_t isArena = 0;
};
bool parsePetitionQueryResponse(network::Packet& packet, PetitionQueryData& out);

/// SMSG_PETITION_SIGN_RESULTS, WorldSession::HandlePetitionSignOpcode: ObjectGuid petition, ObjectGuid player,
/// uint32 result.
struct PetitionSignResultData { uint64_t petition = 0, player = 0; uint32_t result = 0; };
bool parsePetitionSignResults(network::Packet& packet, PetitionSignResultData& out);

/// MSG_QUERY_GUILD_BANK_TEXT reply, WorldPackets::Guild::GuildBankTextQueryResult::Write: uint8 Tab, Text.
bool parseGuildBankText(network::Packet& packet, uint8_t& tab, std::string& text);

// ---- PvP, quests, NPC services ----

/// uint32 + three uint8: SMSG_BATTLEFIELD_MGR_ENTERED (WorldSession::SendBfEntered: battleId, 1, 1, AFK cleared)
/// and SMSG_BATTLEFIELD_MGR_EJECTED (WorldSession::SendBfLeaveMessage: battleId, reason, status 2, relocated).
struct U32ThreeBytesData { uint32_t value = 0; uint8_t a = 0, b = 0, c = 0; };
bool parseU32ThreeBytes(network::Packet& packet, U32ThreeBytesData& out);
/// uint32 + uint8: SMSG_BATTLEFIELD_MGR_QUEUE_INVITE (WorldSession::SendBfInvitePlayerToQueue: battleId, 1).
bool parseU32U8Notice(network::Packet& packet, uint32_t& value, uint8_t& flag);
/// Two cstrings: SMSG_ARENA_TEAM_INVITE (WorldSession::HandleArenaTeamInviteOpcode: inviter name, team name).
bool parseTwoStrings(network::Packet& packet, std::string& first, std::string& second);
/// SMSG_TRAINER_BUY_FAILED, WorldPackets::NPC::TrainerBuyFailed::Write: TrainerGUID, int32 SpellID,
/// int32 TrainerFailedReason. SMSG_TRAINER_BUY_SUCCEEDED, TrainerBuySucceeded::Write: TrainerGUID, int32 SpellID
/// (parseGuidU32Notice).
bool parseTrainerBuyFailed(network::Packet& packet, uint64_t& trainer, uint32_t& spellId, uint32_t& reason);

/// SMSG_ARENA_TEAM_EVENT, ArenaTeam::BroadcastEvent: uint8 event, uint8 strCount, strCount strings (up to
/// three), then the ObjectGuid when one is given.
struct ArenaTeamEventData { uint8_t event = 0; std::vector<std::string> strings; uint64_t guid = 0; };
bool parseArenaTeamEvent(network::Packet& packet, ArenaTeamEventData& out);

/// SMSG_QUEST_QUERY_RESPONSE, PlayerMenu::SendQuestQueryResponse (WotLK): uint32 id, method, int32 level, min
/// level, int32 zoneOrSort, type, suggested players, rep faction, rep value, rep faction 2, rep value 2, next quest,
/// XP id, int32 money (0 with hidden rewards), money at max level, reward spell, int32 spell cast, honor addition,
/// float honor multiplier, source item, flags & 0xFFFF, title id, players slain, bonus talents, arena points,
/// uint32 0, 4 x { reward item, count }, 6 x { choice item, count }, 5 faction ids, 5 int32 value ids, 5 int32
/// overrides, POI map, float POI x, float POI y, POI option, title, objectives, details, area description,
/// completed text, 4 x { int32 npcOrGo (go | 0x80000000), count, item drop, uint32 0 }, 6 x { item, count },
/// 4 objective texts.
struct QuestQueryData {
    uint32_t questId = 0, method = 0;
    int32_t level = 0;
    uint32_t minLevel = 0;
    int32_t zoneOrSort = 0;
    uint32_t type = 0, suggestedPlayers = 0, nextQuest = 0, xpId = 0;
    int32_t rewardMoney = 0;
    uint32_t rewardMoneyMaxLevel = 0, rewardSpell = 0;
    int32_t rewardSpellCast = 0;
    uint32_t rewardHonor = 0;
    float honorMultiplier = 0;
    uint32_t sourceItem = 0, flags = 0, titleId = 0, playersSlain = 0, bonusTalents = 0, arenaPoints = 0;
    std::array<uint32_t, 4> rewardItem{}, rewardItemCount{};
    std::array<uint32_t, 6> choiceItem{}, choiceItemCount{};
    std::array<uint32_t, 5> factionId{};
    std::array<int32_t, 5> factionValue{}, factionOverride{};
    uint32_t poiMap = 0; float poiX = 0, poiY = 0; uint32_t poiOpt = 0;
    std::string title, objectives, details, areaDescription, completedText;
    std::array<int32_t, 4> npcOrGo{};
    std::array<uint32_t, 4> npcOrGoCount{}, itemDrop{};
    std::array<uint32_t, 6> requiredItem{}, requiredItemCount{};
    std::array<std::string, 4> objectiveText;
};
bool parseQuestQueryResponse(network::Packet& packet, QuestQueryData& out);

/// SMSG_NPC_TEXT_UPDATE, WorldSession::HandleNpcTextQueryOpcode: uint32 textID, then MAX_GOSSIP_TEXT_OPTIONS (8)
/// x { float probability, text0, text1, uint32 language, MAX_GOSSIP_TEXT_EMOTES (3) x { uint32 delay, uint32 emote } }
/// (an unknown text writes the same shape: 0, "Greetings $N" twice, seven zero words).
struct NpcTextOption { float probability = 0; std::string text0, text1; uint32_t language = 0; std::array<uint32_t, 6> emotes{}; };
struct NpcTextData { uint32_t textId = 0; std::vector<NpcTextOption> options; };
bool parseNpcText(network::Packet& packet, NpcTextData& out);

/// SMSG_QUEST_POI_QUERY_RESPONSE, WorldSession::HandleQuestPOIQuery: uint32 quest count, per quest { uint32 questId,
/// uint32 POI count, per POI { uint32 id, int32 objective index, uint32 map, area, floor, unk3, unk4, uint32 point
/// count, count x { int32 x, int32 y } } }.
struct QuestPoiPointData { int32_t x = 0, y = 0; };
struct QuestPoiData { uint32_t id = 0; int32_t objectiveIndex = 0; uint32_t mapId = 0, areaId = 0, floorId = 0; std::vector<QuestPoiPointData> points; };
struct QuestPoiQuestData { uint32_t questId = 0; std::vector<QuestPoiData> pois; };
bool parseQuestPoiQueryResponse(network::Packet& packet, std::vector<QuestPoiQuestData>& out);

// ---- Chat channels (AC Channel.cpp, ChannelHandler.cpp) ----

/// SMSG_CHANNEL_NOTIFY, Channel::MakeNotifyPacket: uint8 notice, channel name, then per notice (Channel::Make*):
///   JOINED 0, LEFT 1, PASSWORD_CHANGED 7, OWNER_CHANGED 8, ANNOUNCEMENTS_ON/OFF 13/14, MODERATION_ON/OFF 15/16,
///   PLAYER_ALREADY_MEMBER 23, INVITE 24, VOICE_ON/OFF 34/35: ObjectGuid
///   YOU_JOINED 2: uint8 flags, uint32 channel id, uint32 0
///   YOU_LEFT 3: uint32 channel id, uint8 constant
///   PLAYER_NOT_FOUND 9, CHANNEL_OWNER 11, PLAYER_NOT_BANNED 22, PLAYER_INVITED 29, PLAYER_INVITE_BANNED 30: name
///   MODE_CHANGE 12: ObjectGuid, uint8 old flags, uint8 new flags
///   PLAYER_KICKED 18, PLAYER_BANNED 20, PLAYER_UNBANNED 21: ObjectGuid target, ObjectGuid by
///   every other notice: nothing.
struct ChannelNoticeData {
    uint8_t notice = 0;
    std::string channel;
    uint64_t guid = 0, guid2 = 0;
    std::string name;
    uint8_t flags = 0, oldFlags = 0, newFlags = 0, constant = 0;
    uint32_t channelId = 0;
};
bool parseChannelNotify(network::Packet& packet, ChannelNoticeData& out);

/// SMSG_CHANNEL_MEMBER_COUNT, WorldSession::HandleGetChannelMemberCount: channel name, uint8 flags, uint32 count.
bool parseChannelMemberCount(network::Packet& packet, std::string& channel, uint8_t& flags, uint32_t& count);

} // namespace game
} // namespace wowee
