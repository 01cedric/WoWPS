#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include "game/local_rest.hpp"
#include "game/local_item_durations.hpp"
#include "game/local_seasonal_quests.hpp"
#include "game/local_deserter.hpp"
#include "game/local_realm.hpp"
#include "game/local_spirit.hpp"
#include "game/seed_spellbook.hpp"
#include "game/local_heroic.hpp"
#include "game/local_hunter_pet.hpp"
#include "game/local_trainers.hpp"
#include "game/local_salvage.hpp"
#include "game/local_pet_talents.hpp"
#include "game/local_bg_spirit_channel.hpp"
#include "game/local_preparation_reagents.hpp"
#include "game/local_go_animation_delivery.hpp"
#include "game/local_wsg_objectives.hpp"
#include "game/local_arathi_basin.hpp"
#include "game/local_eye_of_the_storm.hpp" // 4.903
#include "game/local_strand_of_the_ancients.hpp" // 4.942
#include "game/local_alterac_valley.hpp" // 4.909
#include "game/local_alterac_valley_data.hpp"
#include "game/local_wsg_spell_metadata.hpp"
#include "game/local_wsg_aura.hpp"
#include "game/local_combat_reach.hpp"
#include "game/local_instance_content.hpp"
#include "game/local_vehicle_projectile.hpp"
#include "game/local_forms.hpp"
#include "game/local_combo.hpp"
#include "game/local_npc_auras.hpp"
#include "game/local_threat_view.hpp"
#include "game/local_combat_state.hpp"
#include "game/local_human_ratings.hpp"
#include "game/local_arena_teams.hpp"
#include "game/local_petitions.hpp" // 4.962
#include "game/local_currency.hpp" // 4.1887
#include "game/local_arena_season_rewards.hpp" // 4.1900
#include "game/local_character_change.hpp" // 4.1905
#include "game/local_quest_eligibility.hpp" // P20 LAN272
#include <sstream>
#include "game/local_pet_stable_codec.hpp"
#include "game/local_pet_action_bar_save.hpp"
#include "game/local_stable_slot_prices.hpp"
#include "game/local_stable_owner_snapshot.hpp"
#include "game/local_npc_stable_flags.hpp"
#include "game/local_arena_settlement.hpp"
#include "game/local_arena_score_pages.hpp"
#include "game/local_cooldowns.hpp"
#include "game/local_item_use_spells.hpp"
#include "game/local_weapon_imbue.hpp" // 4.72 rogue poisons
#include "game/local_item_enchant.hpp" // 4.135
#include "game/local_mount.hpp" // 4.373 riding ranks
#include "game/local_unit_movement_speeds.hpp" // P20 LAN267
#include "game/local_item_spell_shapes.hpp" // 4.362
#include "game/local_item_loot.hpp" // 4.206
#include "game/local_melee.hpp"
#include "game/local_proc_rules.hpp"
#include "game/local_stand_state.hpp"
#include "game/local_auction_catalog.hpp"
#include "game/lan_discovery.hpp"
#include "game/local_day_clock.hpp"
#include "core/local_time.hpp"
#include "core/snapshot_writer.hpp"
#include <random>
#include <ctime>
#ifdef WOWEE_PS4
#include <orbis/Rtc.h>
#endif
#include "game/local_services.hpp"
#include "game/local_talents.hpp"
#include "game/local_talent_groups.hpp"
#include "game/local_stat_auras.hpp"
#include "game/local_regeneration.hpp"
#include "game/local_area_aura.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/local_quest_dialogue.hpp"
#include "game/local_scripted_portals.hpp"
#include "game/local_world_catalog.hpp"
#include "game/local_achievements.hpp"
#include "game/local_holiday_dates.hpp" // 4.921
#include "network/net_platform.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <utility>
#include <deque>
#include <optional>
#include <unordered_map>
#ifdef _WIN32
#include <windows.h>
#endif

namespace wowee::game {
namespace {
double steadySeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
bool readLocalClockHours(float& hours) {
#ifdef WOWEE_PS4
    // Use console LOCAL RTC on every poll, including user timezone/DST edits.
    // libc can expose an uptime/1970 epoch here. Preserve the previous clock
    // on RTC failure rather than falling back to that unrelated time source.
    // The SDK subsecond field is undersized: reserve trailing native storage.
    struct alignas(8) ClockStorage { TimeTable value; uint8_t tail[32]; } rtc{};
    if (sceRtcGetCurrentClockLocalTime(&rtc.value) != 0 ||
        rtc.value.hour >= 24 || rtc.value.minute >= 60 || rtc.value.second >= 60) return false;
    hours = float(rtc.value.hour) + float(rtc.value.minute)/60 + float(rtc.value.second)/3600;
#else
    const auto raw = std::time(nullptr);
    if (raw == std::time_t(-1)) return false;
    const auto local = core::localTime(raw);
    hours = float(local.tm_hour) + float(local.tm_min)/60 + float(local.tm_sec)/3600;
#endif
    return std::isfinite(hours) && hours >= 0 && hours < 24;
}
bool readLocalCalendar(LocalCalendarTime& value) {
#ifdef WOWEE_PS4
    struct alignas(8) CalendarStorage { TimeTable value; uint8_t tail[32]; } rtc{};
    if(sceRtcGetCurrentClockLocalTime(&rtc.value)!=0)return false;
    value={int(rtc.value.year),unsigned(rtc.value.month),unsigned(rtc.value.day),unsigned(rtc.value.hour),unsigned(rtc.value.minute),unsigned(rtc.value.second)};
#else
    const auto raw=std::time(nullptr);if(raw==std::time_t(-1))return false;
    const auto local=core::localTime(raw);
    value={local.tm_year+1900,unsigned(local.tm_mon+1),unsigned(local.tm_mday),unsigned(local.tm_hour),unsigned(local.tm_min),unsigned(local.tm_sec)};
#endif
    return validLocalCalendarTime(value);
}
constexpr uint32_t WireMagic = 0x57504c52; // WPLR
constexpr uint32_t SaveMagic = 0x57505253; // WPRS
constexpr uint32_t IdentityMagic = 0x57504944; // WPID
// LAN256: Version is the 16-bit gameplay version, compared in Hello/Welcome; every datagram header carries
// WireByte (lan::WireVersionEscape) where builds up to 255 carried their version, so older peers reject us cleanly.
constexpr uint16_t Version = lan::GameplayVersion; constexpr uint8_t WireByte = lan::WireVersionEscape; // LAN157: private stable subscription protocol.
constexpr uint8_t SaveVersion = 109;  // P15 the realm's world states (`worldstates`); P15 the repeatable quests rewarded once; P13 the item instances' prismatic socket and wrapped gift; 4.1905 the at-login character services; 4.1887 the auctions' house and the known currencies; 4.1703 Sun's Reach Reclamation; 4.1487 the taxi route's remaining legs; 4.1051 raid difficulty; 4.1050 timed quests; 4.1047 dungeon difficulty; 4.1042 extended raid locks; 4.1040 hidden helm and cloak; 4.1038 mail delivery delay (4.1031 seasonal quests; 4.1025 failed quests; 4.1022 weapon skills; 4.1018 item durations; 4.1016 the rest bonus; 4.1008 the talent reset cost; 4.1006 the bank's bag slots; 4.1004 the bags; 4.1001 the factions' war and inactive flags; 4.1000 tradeable soulbound loot; 4.989 corpse reclaim delay; 4.980 mail expiry; 4.978 trade skill cooldowns; 4.976 the auctions' deposit; 4.967 the day's Call to Arms win; 4.965 refundable purchases; 4.926 the PvP wish; 4.887 honorable kills; 4.878 titles; 4.877 explored zones; 4.876 achievements); Save78 and older remain readable.
constexpr uint8_t kSaveAchievementsVersion = 76, kSaveExploredZonesVersion = 77, kSaveTitlesVersion = 78, kSaveHonorKillsVersion = 79, kSavePvpVersion = 80;
constexpr uint8_t kSaveItemRefundVersion = 81, kSaveRandomBgVersion = 82, kSaveCraftCooldownVersion = 84, kSaveReclaimDelayVersion = 86, kSaveBopTradeVersion = 87;
constexpr uint8_t kSaveTaxiLegsVersion = 103; // 4.1487
constexpr uint8_t kSaveSunsReachVersion = 104; // 4.1703 WorldState's SAVE_ID_QUEL_DANAS (local_suns_reach.inc)
constexpr uint8_t kSaveAtLoginVersion = 106; // 4.1905 LocalRealmPlayer::atLoginFlags (characters.at_login)
constexpr uint8_t kSaveWorldStatesVersion = 109; // P15 WorldState::LoadWorldStates / setWorldState (the characters' `worldstates` table)
constexpr uint8_t kSaveAuctionHouseVersion = 105; // 4.1887 AuctionEntry::houseId (separate Alliance, Horde and neutral houses), knownCurrencies
constexpr uint8_t kSaveTemporaryEnchantTimeVersion = 69;
constexpr uint8_t kSaveItemChargesVersion = 70;
constexpr uint8_t kSaveDrunkVersion = 71;
static_assert(SaveVersion>=kLocalArenaResultTeamIdsVersion);
constexpr size_t HeaderSize = 20, MaxPacket = 1400, MaxSavedPlayers = 128;
constexpr size_t VehicleWireBytes = 14;
// Count the actual writePlayer/writeNetworkVitals/writeAppearance layout,
// including LAN121's offered resurrector GUID, LAN123's power carry and
// LAN124's fourteen-byte rune projection and LAN134's public phase mask.
constexpr size_t PlayerWireBytes = 8 + 17 + 20 + 4;
constexpr size_t VitalsWireBytes = 16 + 1 + 4 + 4 * kLocalEquipmentSlotCount + 8 + 1 + 4 + 1;
constexpr size_t NetworkVitalsWireBytes = VitalsWireBytes + 4 + 4 + 30 + VehicleWireBytes + 1 + 8 + 14 + 4 + 1 + 8 + 1 + 1 // LAN158 summon offer, LAN160 flight, LAN190 PvP
    + 3 + 4 * kLocalMaxPetTalentSpells + 4 * 4 // talents and action bar
    + 2 + 4 * kLocalMaxPetBookSpells + 8 * kLocalMaxPetCooldowns // LAN241 count bytes and entries
    + 9 + 5 + 12 + 1 // breath, fatigue, shared quest and LAN267 confirmation
    + 2 + 8 + 1 + 1 + 1 // weather, bind, raid, ram and inebriation
    + 12 + 2; // channel and override spells
constexpr size_t PublicPlayerBytes = PlayerWireBytes + NetworkVitalsWireBytes + 6;
constexpr size_t PlayersPerPage = 3; // upper bound for ordinary rosters
constexpr size_t SnapshotPrefixBytes = 9;
static_assert(LocalRealm::MaxPlayers<=kLocalMaxNpcThreat,"Threat capacity must cover all local players");
// Worst case for one creature on the wire, term by term against writeNpc:
// 114 fixed bytes plus one count byte for each of the four transient lists,
// then each list at its own bound. The stormstrike block was missing from this
// figure previously and the control block is new, so the budget understated a
// full creature by 204 bytes and the page count derived from it was wrong. The
// consequence was never fragmentation - send() refuses an oversized datagram -
// but a silently dropped NPC page, which is worse.
constexpr size_t NpcWireBytes = 114 + 4 + 6 + 32 + 24
    + 16 * kLocalMaxNpcSnares + 21 * kLocalMaxNpcDamageAuras
    + 17 * kLocalMaxNpcStormstrikeAuras + 21 * kLocalMaxNpcControls
    // LAN107: one count byte and 22 bytes per creature buff; P14 LAN264: 23 (the stack count a u16).
    + 1 + 23 * kLocalMaxNpcBuffs
    + 1 // LAN139: canonical guide cosmetic channel, not npcChanneling.
    + 1 // LAN150: effective generic gossip and questgiver flags.
    + 5 // LAN233: SET_EMOTE_STATE's override.
    + 21 // LAN234: SmartAI mount, equipment and scale.
    + 9 // LAN235: UNIT_FIELD_BYTES_1 and UNIT_DYNAMIC_FLAGS.
    + 13 // LAN239: the companion flag, its owner and spell.
    + 4 // LAN254 (4.1580): the vehicle's action bar entry, written after the seat bytes and missing here until 4.1895.
    + 8 // 4.1669 LAN257: the possessing character (UNIT_FIELD_CHARMEDBY).
    + 12 // P19 LAN262: the channel spell and its object (UNIT_CHANNEL_SPELL / UNIT_FIELD_CHANNEL_OBJECT).
    + 10; // P20 LAN273: the cast's time left and flags, the interrupt counter and spell.
// LAN107: the creature buff block pushed one creature past half a datagram,
// so a page carries one creature; the deck sends every page each cycle as before.
constexpr size_t NpcsPerPage = 1;
constexpr size_t VehicleProjectileWireBytes=60;
static_assert(HeaderSize+21+kLocalMaxVehicleProjectiles*VehicleProjectileWireBytes<=MaxPacket,
              "Vehicle projectile snapshots must fit one datagram");
constexpr size_t VehicleCastWireBytes=58; // P14 LAN265: + the hull's bar entry and Vehicle.dbc id
constexpr size_t VehicleCastDeckBytes=HeaderSize+21+kLocalMaxVehicleCasts*VehicleCastWireBytes;
static_assert(VehicleCastWireBytes==58 && kLocalMaxVehicleCasts==16 && VehicleCastDeckBytes==969,
              "LAN265 vehicle-cast wire contract changed");
static_assert(VehicleCastDeckBytes<=MaxPacket,
              "Vehicle cast snapshots must fit one datagram");
constexpr size_t ScriptDialogueWireBytes=8+8+1+4+4+1+255, /* LAN231 + the sound, LAN232 + the emote */ ScriptDialoguesPerPage=4,MaxScriptDialoguePages=4;
static_assert(HeaderSize+20+ScriptDialoguesPerPage*ScriptDialogueWireBytes<=MaxPacket,
              "Script dialogue pages must fit one datagram");
constexpr size_t MaxNpcPages = (LocalGameplay::MaxNpcs + NpcsPerPage - 1) / NpcsPerPage;
static_assert(HeaderSize + 19 + NpcsPerPage * NpcWireBytes <= MaxPacket,
              "NPC deck offsets must not cause IP fragmentation");
// Owned creatures travel and are saved through one codec: 112 fixed bytes, then
// the summon's name as a counted string bounded by validLocalPet's own 96.
constexpr size_t PetWireBytes = 112 + 1 + 96, PetsPerPage = 4;
// the deck carries the totems too (kLocalMaxOwnedCreatures); a save never does.
constexpr size_t MaxPetPages = (kLocalMaxOwnedCreatures + PetsPerPage - 1) / PetsPerPage;
// LAN110: a transient object on the wire (guid, entry, map, instance, x, y, z, o, GO state);
// 30 to a page, at most 9 pages for the authority's 256.
constexpr size_t TransientObjectWireBytes=8+4+4+4+16+1+4, TransientObjectsPerPage=30;
// 2.97 (LAN114): the changed instance objects of the viewer's instance.
constexpr size_t InstanceObjectWireBytes=4+4+1+1+4+4+4 /* 4.1793 phaseMask */, InstanceObjectsPerPage=48, MaxInstanceObjectPages=32;
static_assert(HeaderSize+23+InstanceObjectsPerPage*InstanceObjectWireBytes<=MaxPacket,"Instance object pages must fit one datagram");
constexpr size_t MaxTransientObjectPages=(kLocalMaxTransientObjects+TransientObjectsPerPage-1)/TransientObjectsPerPage;
static_assert(HeaderSize+23+TransientObjectsPerPage*TransientObjectWireBytes<=MaxPacket,"Summoned object pages must fit one datagram");
constexpr size_t GameObjectWireBytes=13, GameObjectsPerPage=64;
constexpr size_t MaxGameObjectPages=(kLocalMaxGameObjects+GameObjectsPerPage-1)/GameObjectsPerPage;
static_assert(HeaderSize+23+GameObjectsPerPage*GameObjectWireBytes<=MaxPacket,
              "Shared object pages must fit one datagram");
constexpr size_t WorldEventWireBytes=17;
static_assert(HeaderSize+17+kLocalMaxWorldEvents*WorldEventWireBytes<=MaxPacket,
              "Shared event snapshot must fit one datagram");
static_assert(HeaderSize + 19 + PetsPerPage * PetWireBytes <= MaxPacket,
              "Pet deck offsets must not cause IP fragmentation");
constexpr size_t MaxPlayerPages = LocalRealm::MaxPlayers; // one fully populated pet per player
static_assert(HeaderSize + SnapshotPrefixBytes + PublicPlayerBytes <= MaxPacket && MaxPlayerPages <= 255,
              "Every player must fit on a page and each page must be addressable");
// Cast, combo points and bounded owner damage/healing presentation: 66 fixed
// bytes, then four 39-byte views. LAN 84 appended `resisted` (4 bytes) to each
// view after every LAN 83 field, so the 35-byte prefix keeps its offsets.
constexpr size_t CastWireBytes = 62 + 4 * 39 + 4 + 1; // 3.53 LAN117: the channel flag
// P03/D2 raid area auras. An emitter is 17 bytes - spell, map, instance,
// amount and the effect mask - and deliberately carries no `generation`: that
// is authority-only identity of one activation, exactly like
// LocalStatAura::applicationGeneration, and is reissued when a save is read.
// A derived application adds the source GUID and the two presentation flags,
// and likewise omits `emitterGeneration`, which no client can act on.
constexpr size_t AreaEmitterWireBytes = 4 + 4 + 4 + 4 + 1;
constexpr size_t AreaAuraViewWireBytes = 4 + 4 + 4 + 8 + 4 + 1 + 1;
constexpr size_t AreaAuraWireBytes = 1 + kLocalMaxAreaAuraEmitters * AreaEmitterWireBytes +
                                     1 + kLocalMaxAreaAuraApplications * AreaAuraViewWireBytes;
static_assert(HeaderSize + 10 + AreaAuraWireBytes <= MaxPacket,
              "Area aura emitters and derived applications must fit one datagram without IP fragmentation");
constexpr size_t WelcomeWireBytes = HeaderSize + 2 /* 4.1665 the 16-bit version */ + 26 + PublicPlayerBytes + CastWireBytes + 1;
static_assert(WelcomeWireBytes <= MaxPacket, "Welcome carries only the owner");
// Save33/LAN88 item-instance snapshot: flags, two enchants, three sockets,
// durability pair, random property/suffix and soulbound bit. Owner progress
// carries one of these for every occupied bag/bank slot.
constexpr size_t ItemInstanceWireBytes = 62; // P13 Save107 / LAN271: 41 + the extension's mask (1), prismatic enchantment (4) and gift (16)
// Cooldowns are counted at their own bound rather than the spellbook's. They
// used to be budgeted at MaxSpells, which was harmless while a character could
// know sixteen abilities and wrong the moment class trainers raised that to
// forty-eight: the sum reached 1493 bytes against a 1400-byte promise, and the
// assert below is what said so. A character may have many more abilities than
// it can have on cooldown at once, and MaxCooldowns is the number the reader
// already rejects a packet for exceeding.
// LAN107 harmful (creature-cast) aura row: the LAN106 28 bytes plus attack
// power, flat damage done/taken (3 x u32), four percentages (u16), the school
// mask and the break-on-damage flag; then the knockback block and up to eight
// school lockouts (mask + remaining).
// LAN108 appends the cast speed (i16), hit chance, dodge, parry and block
// (i8), a scoped resistance (i32 + school) and the disarm flag: 12 more bytes.
// LAN111 (2.54) appends MOD_TOTAL_STAT_PERCENTAGE per stat (5 x i8).
constexpr size_t HarmfulViewWireBytes = 28 + 12 + 8 + 1 + 1 + 12 + 5, KnockbackWireBytes = 4 + 4 * 4;
static_assert(HarmfulViewWireBytes == 67 && KnockbackWireBytes == 20, "LAN111 harmful-view wire contract changed");
// LAN122 (4.51): the charge block after the lockouts (sequence, point, speed).
constexpr size_t ChargeWireBytes = 4 + 4 * 4;
// LAN109 (2.40): the owner's gossip page - creature, menu, text, revision,
// offered quest, the quest-list flag and at most 32 options of 12 bytes.
constexpr size_t GossipWireBytes = 8 + 4 + 4 + 4 + 4 + 1 + 1 + kLocalMaxGossipOptions * 12;
static_assert(GossipWireBytes == 410, "LAN109 gossip wire contract changed");
constexpr size_t TalentGroupWireBytes = 2 + 1 + 71 * 5 + 1 + kLocalMaxTalentGroupSpells * 4 + 2 * kLocalGlyphSockets * 2;
// Save53 appended caster level (u8) and effect modifier (u16) to the old
// 49-byte row. Save55 adds eight bytes for rune counts/actual duration.
// Session application/effect tokens remain absent from the wire.
constexpr size_t StatAuraWireBytes = 4*4 + 8 + 4 + 1 + 1 + 4 + 4 + 1 + 4 + 4 + 2 + 1 + 2 + 1 + 3 + 4
    + 2 + 4; // Save72 effectModFlat, Save73 transformDisplayId
static_assert(StatAuraWireBytes==66, "Save73 stat-aura wire contract changed");
constexpr size_t MaxOwnerProgressBytes = 1 + 21 + HeaderSize + 8 + 16 + 20 + 34 + 4 * kLocalEquipmentSlotCount + 22 + // LAN143 honor + LAN147 Arena currencies
    // Six bytes of stack identity plus the Save33 item-instance snapshot and
    // the later one-byte bag layout entry for every inventory slot.
    1 + LocalGameplay::MaxInventory * (7 + ItemInstanceWireBytes) + 4 * (6 + ItemInstanceWireBytes) + 1 + 48 * (6 + ItemInstanceWireBytes) + // 4.1004 bags, pending letter
    1 + 7 * (6 + ItemInstanceWireBytes) + 2 + 7 * 36 * (7 + ItemInstanceWireBytes) + 8 + 9 + // 4.1006 the bank's bags, 4.1008 talent reset cost, 4.1016 rest
    1 + LocalGameplay::MaxQuests * 14 +
    1 + LocalGameplay::MaxSpells * 4 + 1 + LocalGameplay::MaxCooldowns * 8 + 2 + kLocalMaxCategoryCooldowns * 16 + 25 +
    // Professions (count plus six bytes each), Save35's u16 recipe count plus
    // four bytes per learned recipe, and the inn binding.
    1 + LocalGameplay::MaxProfessions * 6 + 2 + LocalGameplay::MaxRecipes * 4 +
    1 + 4 + 16 + 4 + 25 + 17 + 20 + 12 + 4 + kLocalBankSlots * (6 + ItemInstanceWireBytes) + LocalGameplay::MaxProfessions * 2 + 2 + 2 + 512 * 4 + 53 + 1 + 71 * 5 + 1 + kLocalMaxStatAuras * StatAuraWireBytes + 1 + kLocalMaxHealingAuraViews * 21 + 1 + kLocalMaxHealingAuraViews * HarmfulViewWireBytes + KnockbackWireBytes + 1 + kLocalMaxSchoolLockouts * 5 + ChargeWireBytes + 4 * 39 + 4 +
    // Save29: the owner's saved emitters, plus the derived applications the
    // owner-directed message carries for its own buff display only.
    AreaAuraWireBytes + 30 +
    // Save34: bounded faction reputation table (count + faction/value pairs).
    1 + kLocalMaxReputations * 8 +
    // Save36: persistent phase mask plus bounded generic script/event state.
    4 + 1 + kLocalMaxScriptStates * 8 +
    // Save37: bounded one-shot scheduler state (timer id + remaining ms).
    1 + kLocalMaxScriptTimers * 8 + 4 + VehicleWireBytes + 1 + kLocalMaxScriptAreas * 4 + 4 + 32 +
    // LAN109: the owner's gossip page (ids only; texts come from the catalog).
    GossipWireBytes +
    // Save47/LAN112: the talent groups - count, active group, the inactive
    // allocation and talent-based spells - and both groups' glyph sockets.
    TalentGroupWireBytes + 2 + // LAN124 owner-only current types, not a save field.
    7 + 5 + kLocalKillLogSize * 29 + // P20 LAN267 the logout state, LAN268 the kill notices (owner-only, never saved).
    2 + 64 * 4; // P20 LAN272 the marker state (writeMarkerState: kMaxMarkerRepeatables)
constexpr size_t ProgressChunkBytes = 1200;
constexpr size_t MaxProgressChunks = (MaxOwnerProgressBytes + ProgressChunkBytes - 1) / ProgressChunkBytes;
static_assert(MaxOwnerProgressBytes <= 57344 && MaxProgressChunks <= 48); // P13 52866 with the item instances' extension; 4.960 Save72/73 stat-aura fields counted: 16469 (4.1004 the bags' 160 cells)
static_assert(HeaderSize + 10 + ProgressChunkBytes <= MaxPacket);
constexpr size_t HistoryPageEntries = 256;
constexpr size_t MaxHistoryPages = (LocalGameplay::MaxCompletedQuests + HistoryPageEntries - 1) / HistoryPageEntries;
// Every character may reach the documented history cap; never write a save
// larger than the parser can subsequently read.
// A maximum-sized letter carries twelve complete item-instance snapshots. Keep
// the save-file ceiling in lockstep with the codec rather than the old
// template-only 512-byte approximation.
constexpr size_t MaxMailWireBytes = 4 + 8 + 8 + 17 + (1 + 64) + (1 + 160) + 4 + 4 + 1 +
    12 * (4 + 2 + ItemInstanceWireBytes);
static_assert(HeaderSize + 15 + MaxMailWireBytes <= MaxPacket,
              "One maximum-sized mail row must fit one LAN datagram");
constexpr size_t MaxSaveSize = MaxSavedPlayers * (LocalGameplay::MaxCompletedQuests * 4 + MaxOwnerProgressBytes + 2048 +
    4 + std::size(kLocalAchievements) * 8 + std::size(kLocalAchievementCriteria) * 12 /* 4.876 */ + 1 + 128 * 5 /* 4.877 */ + 28 /* 4.878 */) + 65536 +
    2 + LocalVendorInventory::MaxDepletedOffers * 28 + LocalMailbox::MaxMessages * MaxMailWireBytes +
    1 + kLocalMaxPets * PetWireBytes + 2 + kLocalMaxGameObjects*GameObjectWireBytes +
    1 + kLocalMaxWorldEvents*WorldEventWireBytes + 8 + 2 + kLocalArenaResultJournalMax *
    (20 + 10 * kLocalArenaResultRowBytes) + kLocalArenaTeamStoreMaxBytes;
constexpr double SendInterval = 0.1, HelloInterval = 0.5, JoinTimeout = 10.0;
constexpr double PeerTimeout = 8.0, LoadingTimeout = 180.0, SaveInterval = 5.0;
// a guest that loses its host keeps knocking with the same character this long before it gives up.
constexpr double ReconnectWindow = 60.0;
// the periodic autosave: its snapshot and validation run on the main
// thread (a deep copy of every saved character), and the world is dirty
// almost every frame, so it hitched every 5 s. Transactions (purchases,
// auctions, mail, logout) still save at once; only the background autosave
// waits 30 s. The reference's player autosave is 15 minutes.
constexpr double AutosaveInterval = 30.0;
// A returning owner can replace its own silent session without waiting out a
// long world-load lease. Active clients continue to refresh at 10 Hz.
constexpr double ReconnectSilence = 2.0;
enum class Message : uint8_t { Hello = 1, Welcome, Position, Snapshot, Leave, Reject, Command, ActionResult, Progress, Npcs, History, HistoryAck, Clock, CharacterRequest, CharacterReply, AbortJoin, Auctions, MerchantQuery, MerchantState, PartyState, ChatRequest, ChatResult, ChatDelivery, ChatAck, SocialState, MailQuery, MailState, Pets, VehicleProjectiles, GameObjects, WorldEvents, ScriptDialogues, VehicleCasts, TransientObjects, InstanceObjects, BattlegroundState, PlayerAuras, PlayerAuraIcons, ArenaScore, BgSpiritRequest, BgSpiritState, WsgState, ArenaTeams, ArenaTeamRoster, ArathiBasinState, GameObjectAnimation, GameObjectAnimationAck, StableQuery, StableState, StableAck, GuildState, GuildNotes, GuildBank, GuildBankItems, LootRolls, AchievementState, EyeOfTheStormState, AlteracValleyState, LfgPacket, CalendarRequest, CalendarAck, CalendarPacket, OutdoorPvpState, StrandOfTheAncientsState, IsleOfConquestState, PetitionState, GuildRanks, GuildLog, GuildTexts, MasterLoot, MotionTransports,
    PlayerCasts, PlayerEmotes, InspectRequest, InspectReply, UnitMovement, InspectAchievementsRequest, InspectAchievementsReply, MovementReport, QuestPushResults, TicketRequest, TicketPacket,
    ThreatLists, PlayerZones, CombatLogs, UnitNotices, LootWindow }; // P20 LAN267, P20 LAN268, P20 LAN269
// P20 the LAN mirror of the WoW protocol, kept beside the writers and readers below: for every LAN message (in enum order),
// the AzerothCore 4e80596 server opcodes (SMSG_ / MSG_) whose state it carries from the host to a guest, and the client
// code that turns that state into the reference client's event (the LocalRealm accessor and the presenter). A guest-to-host
// message names no server opcode. tools/local_realm/lan_mirror_census.py reads this table and scores it against
// tools/tests/fixtures/PROTOCOL_CENSUS_REPORT.json; tools/tests/lan_message_mirror_test.cpp checks that every message has its row, in order,
// and round-trips the LAN267 messages. An opcode listed with a "~" prefix is carried only in part (the reason is the
// census's partial note); the census counts it as half. "OP:subject" carries the opcode for one kind of subject (the
// owner's own character, other players, creatures); a row the census knows to concern several counts as carried when each
// subject has a full carrier.
// Rows the census lists as not applicable (tools/local_realm/lan_mirror_census.py NOT_APPLICABLE) because no LAN realm can
// produce them: SMSG_PLAY_TIME_WARNING is WorldSession::CheckPlayedTimeLimit's, run only when IsAffectedByCAIS - the realm
// config CAIS.Enable, 0 in worldserver.conf.dist; SMSG_PROPOSE_LEVEL_GRANT / SMSG_REFER_A_FRIEND_FAILURE answer
// CMSG_GRANT_LEVEL, whose levels exist only for an account with a recruiter (Player::GiveLevel's ++m_grantableLevels under
// GetRecruiterId(), the auth database's account.recruiter) - a LAN character has no account, so no grantable level, no
// PLAYER_FIELD_BYTES grant flag and no Grant Level in the client.
// P20 SMSG_SPLINE_SET_TURN_RATE never arises, nor SMSG_SPLINE_SET_PITCH_RATE: AzerothCore 4e80596 sends them only from
// Unit::SetSpeed(MOVE_TURN_RATE / MOVE_PITCH_RATE) of a unit no client controls, and nothing calls it with those types -
// Unit::UpdateSpeed refuses them ("Unsupported move type"), Vehicle::InstallAllAccessories' two calls are commented out,
// and SMART_ACTION_SET_MOVEMENT_SPEED's smart_scripts rows name MOVE_WALK (1 row) and MOVE_RUN (28 rows) only. A creature's
// turn and pitch rates stay the base 3.141594 / 3.14 (UnitMovement's speeds carry them as such).
struct LanMessageMirror { Message message; const char* opcodes; const char* consumers; };
constexpr LanMessageMirror kLanMessageMirror[] = {
    {Message::Hello, "", ""},
    // P20 SMSG_FEATURE_SYSTEM_STATUS / SMSG_LEARNED_DANCE_MOVES: HandlePlayerLoginFromDB's constants (the complaint system on,
    // no voice, no dance moves), presented as the Welcome's character enters the world (presentLocalLoginFeatures).
    {Message::Welcome, "SMSG_AUTH_RESPONSE SMSG_LOGIN_VERIFY_WORLD SMSG_FEATURE_SYSTEM_STATUS SMSG_LEARNED_DANCE_MOVES",
     "connectCharacter beginLocalExploration presentLocalLoginFeatures"},
    {Message::Position, "", ""},
    {Message::Snapshot,
     "SMSG_UPDATE_OBJECT SMSG_COMPRESSED_UPDATE_OBJECT SMSG_DESTROY_OBJECT SMSG_NAME_QUERY_RESPONSE SMSG_NEW_WORLD SMSG_TRANSFER_PENDING "
     "MSG_MOVE_HEARTBEAT MSG_MOVE_START_FORWARD MSG_MOVE_START_BACKWARD MSG_MOVE_STOP MSG_MOVE_START_STRAFE_LEFT "
     "MSG_MOVE_START_STRAFE_RIGHT MSG_MOVE_STOP_STRAFE MSG_MOVE_START_TURN_LEFT MSG_MOVE_START_TURN_RIGHT MSG_MOVE_STOP_TURN "
     "MSG_MOVE_SET_FACING MSG_MOVE_TELEPORT MSG_MOVE_TELEPORT_ACK MSG_MOVE_KNOCK_BACK SMSG_MOVE_KNOCK_BACK "
     "SMSG_MOVE_SET_COLLISION_HGT MSG_MOVE_SET_COLLISION_HGT "
     "SMSG_STANDSTATE_UPDATE SMSG_DISMOUNT SMSG_MOUNTSPECIAL_ANIM SMSG_ATTACKSTART SMSG_ATTACKSTOP SMSG_POWER_UPDATE "
     "SMSG_SET_PHASE_SHIFT SMSG_RESURRECT_REQUEST SMSG_SUMMON_REQUEST MSG_MOVE_UPDATE_CAN_FLY SMSG_MOVE_SET_CAN_FLY "
     "SMSG_MOVE_UNSET_CAN_FLY SMSG_PET_SPELLS SMSG_PET_LEARNED_SPELL SMSG_PET_UNLEARNED_SPELL SMSG_START_MIRROR_TIMER "
     "SMSG_STOP_MIRROR_TIMER SMSG_PAUSE_MIRROR_TIMER MSG_SET_DUNGEON_DIFFICULTY MSG_SET_RAID_DIFFICULTY SMSG_INSTANCE_DIFFICULTY "
     "SMSG_WEATHER SMSG_INSTANCE_LOCK_WARNING_QUERY SMSG_CROSSED_INEBRIATION_THRESHOLD ~MSG_CHANNEL_START:players ~MSG_CHANNEL_UPDATE:players "
     "SMSG_PLAYER_VEHICLE_DATA SMSG_CLIENT_CONTROL_UPDATE SMSG_CONVERT_RUNE SMSG_RESYNC_RUNES SMSG_ADD_RUNE_POWER "
     "SMSG_DEATH_RELEASE_LOC SMSG_CORPSE_RECLAIM_DELAY MSG_CORPSE_QUERY SMSG_CORPSE_MAP_POSITION_QUERY_RESPONSE "
     "SMSG_PRE_RESURRECT SMSG_ON_CANCEL_EXPECTED_RIDE_VEHICLE_AURA SMSG_PET_ACTION_SOUND SMSG_WHO",
     "players syncLocalRealmPlayer syncLocalExplorationPlayer removeLocalExplorationPlayer syncLocalCharacterChannel friendInfo queryWho setLocalWhoResults "
     "localCollisionHeight"},
    {Message::Leave, "SMSG_LOGOUT_COMPLETE", "error status"},
    {Message::Reject, "SMSG_CHARACTER_LOGIN_FAILED", "error status"},
    {Message::Command, "", ""},
    // P20 LAN269 SMSG_PET_CAST_FAILED: AzerothCore sends Spell::SendPetCastResult only from the owner's pet commands
    // (HandlePetActionHelper, HandlePetCastSpellOpcode - never from the pet AI's own casts), so a refused pet spell is the
    // owner's PetAction command result here, as a refused cast of its own is SMSG_CAST_FAILED. SMSG_CORPSE_NOT_IN_INSTANCE:
    // MapMgr::PlayerCannotEnter's refusal of a ghost whose corpse lies outside the instance it enters is the EnterPortal
    // command's ("This entrance does not lead to your corpse"), as SMSG_TRANSFER_ABORTED's refusals are.
    {Message::ActionResult,
     "SMSG_PET_CAST_FAILED SMSG_CORPSE_NOT_IN_INSTANCE SMSG_CAST_FAILED SMSG_INVENTORY_CHANGE_FAILURE SMSG_BUY_FAILED SMSG_QUESTLOG_FULL SMSG_QUESTGIVER_QUEST_INVALID "
     "SMSG_TRAINER_BUY_FAILED SMSG_TRAINER_BUY_SUCCEEDED SMSG_BUY_BANK_SLOT_RESULT SMSG_SOCKET_GEMS_RESULT SMSG_STABLE_RESULT "
     "SMSG_PET_NAME_INVALID SMSG_PARTY_COMMAND_RESULT SMSG_ATTACKSWING_NOTINRANGE SMSG_ATTACKSWING_BADFACING "
     "SMSG_ATTACKSWING_DEADTARGET SMSG_ATTACKSWING_CANT_ATTACK SMSG_ACTIVATETAXIREPLY SMSG_TRANSFER_ABORTED "
     "SMSG_RESET_FAILED_NOTIFY SMSG_INSTANCE_RESET SMSG_INSTANCE_RESET_FAILED SMSG_READ_ITEM_FAILED SMSG_READ_ITEM_OK "
     "SMSG_EQUIPMENT_SET_USE_RESULT SMSG_BARBER_SHOP_RESULT SMSG_DISPEL_FAILED SMSG_PET_TAME_FAILURE SMSG_ARENA_ERROR "
     "SMSG_GUILD_COMMAND_RESULT SMSG_ARENA_TEAM_COMMAND_RESULT SMSG_SEND_MAIL_RESULT SMSG_AUCTION_COMMAND_RESULT "
     "SMSG_ITEM_REFUND_RESULT SMSG_CHAT_PLAYER_NOT_FOUND SMSG_AREA_TRIGGER_MESSAGE SMSG_FISH_NOT_HOOKED ~MSG_QUEST_PUSH_RESULT",
     "actionStatus actionStatusRevision"},
    // P20 SMSG_MULTIPLE_MOVES: Player::SendInitialPacketsAfterAddToMap's compound of SMSG_FORCE_MOVE_ROOT / MOVE_FEATHER_FALL /
    // MOVE_WATER_WALK / MOVE_SET_HOVER at login and after a teleport - the owner's own root and FEATHER_FALL / WATER_WALK /
    // HOVER auras, which its progress record carries from the first one on the new map (the camera controller's
    // setFeatherFallActive / setWaterWalkActive / setHoverActive and the root of syncLocalRealmPlayer read it every frame).
    {Message::Progress,
     "SMSG_INITIAL_SPELLS SMSG_LEARNED_SPELL SMSG_REMOVED_SPELL SMSG_SUPERCEDED_SPELL SMSG_SEND_UNLEARN_SPELLS "
     "SMSG_SPELL_COOLDOWN SMSG_COOLDOWN_EVENT SMSG_CLEAR_COOLDOWN SMSG_MODIFY_COOLDOWN SMSG_ITEM_COOLDOWN SMSG_TALENTS_INFO "
     "MSG_TALENT_WIPE_CONFIRM SMSG_ITEM_PUSH_RESULT SMSG_ITEM_ENCHANT_TIME_UPDATE SMSG_ITEM_TIME_UPDATE SMSG_LOG_XPGAIN "
     "SMSG_LEVELUP_INFO SMSG_EXPLORATION_EXPERIENCE SMSG_INITIALIZE_FACTIONS SMSG_SET_FACTION_STANDING SMSG_SET_FACTION_VISIBLE "
     "SMSG_BINDPOINTUPDATE SMSG_PLAYED_TIME SMSG_QUESTUPDATE_ADD_KILL SMSG_QUESTUPDATE_ADD_ITEM SMSG_QUESTUPDATE_COMPLETE "
     "SMSG_QUESTUPDATE_FAILEDTIMER SMSG_QUESTUPDATE_ADD_PVP_KILL SMSG_QUESTGIVER_QUEST_FAILED SMSG_QUESTGIVER_QUEST_COMPLETE "
     "SMSG_AURA_UPDATE:owner SMSG_AURA_UPDATE_ALL:owner SMSG_SET_PROFICIENCY SMSG_UPDATE_COMBO_POINTS SMSG_ATTACKERSTATEUPDATE "
     "~SMSG_SPELLNONMELEEDAMAGELOG ~SMSG_SPELLHEALLOG ~SMSG_SPELLLOGMISS ~SMSG_PERIODICAURALOG "
     "~SMSG_SPELLDAMAGESHIELD SMSG_PROCRESIST SMSG_SPELLORDAMAGE_IMMUNE "
     "SMSG_FORCE_RUN_SPEED_CHANGE SMSG_FORCE_RUN_BACK_SPEED_CHANGE SMSG_FORCE_SWIM_SPEED_CHANGE SMSG_FORCE_SWIM_BACK_SPEED_CHANGE "
     "SMSG_FORCE_WALK_SPEED_CHANGE SMSG_FORCE_TURN_RATE_CHANGE SMSG_FORCE_FLIGHT_SPEED_CHANGE SMSG_FORCE_FLIGHT_BACK_SPEED_CHANGE "
     "SMSG_FORCE_PITCH_RATE_CHANGE SMSG_FORCE_MOVE_ROOT SMSG_FORCE_MOVE_UNROOT SMSG_MOVE_WATER_WALK SMSG_MOVE_LAND_WALK "
     "SMSG_MOVE_FEATHER_FALL SMSG_MOVE_NORMAL_FALL SMSG_MOVE_SET_HOVER SMSG_MOVE_UNSET_HOVER SMSG_NEW_TAXI_PATH "
     "SMSG_SHOWTAXINODES SMSG_TAXINODE_STATUS SMSG_TITLE_EARNED SMSG_ENABLE_BARBER_SHOP SMSG_SPELL_FAILURE:owner SMSG_SPELL_DELAYED:owner "
     "SMSG_DURABILITY_DAMAGE_DEATH SMSG_EQUIPMENT_SET_LIST SMSG_EQUIPMENT_SET_SAVED SMSG_RAID_INSTANCE_INFO "
     "SMSG_RAID_GROUP_ONLY SMSG_UPDATE_LAST_INSTANCE SMSG_INSTANCE_SAVE_CREATED SMSG_TOTEM_CREATED "
     "SMSG_SPELLLOGEXECUTE SMSG_PET_UPDATE_COMBO_POINTS SMSG_ITEM_REFUND_INFO_RESPONSE SMSG_TRIGGER_CINEMATIC "
     "SMSG_GOSSIP_MESSAGE SMSG_GOSSIP_COMPLETE SMSG_GOSSIP_POI SMSG_NPC_TEXT_UPDATE SMSG_QUESTGIVER_STATUS SMSG_QUESTGIVER_STATUS_MULTIPLE "
     "SMSG_QUESTGIVER_QUEST_LIST SMSG_QUESTGIVER_QUEST_DETAILS SMSG_QUESTGIVER_REQUEST_ITEMS SMSG_QUESTGIVER_OFFER_REWARD SMSG_TRAINER_LIST "
     "SMSG_QUEST_CONFIRM_ACCEPT SMSG_LOGOUT_RESPONSE SMSG_LOGOUT_CANCEL_ACK SMSG_UPDATE_INSTANCE_OWNERSHIP "
     "SMSG_PVP_CREDIT SMSG_PARTYKILLLOG SMSG_SET_FLAT_SPELL_MODIFIER SMSG_SET_PCT_SPELL_MODIFIER SMSG_MULTIPLE_MOVES",
     "localPlayer syncLocalRealmPlayer presentLocalCast setFeatherFallActive setWaterWalkActive setHoverActive questsFor gossipText trainableSpells completeIntro QUEST_ACCEPT_CONFIRM updateLocalLogout "
     "updateLocalInstanceOwnership updateLocalKillLog updateLocalSpellMods"},
    // P20 SMSG_AI_REACTION (Unit::Attack's AI_REACTION_HOSTILE as a creature takes a victim) is the target the NPC record carries
    // (localUnitPresentationEvents' aggro); SMSG_SET_FORCED_REACTIONS (ReputationMgr's forced ranks) is applied by the host to
    // each viewer's hostile / aggressive bits (LocalGameplay::canAttack / isAggressive read localPlayerForcedRank).
// P20 LAN273 a creature's cast travels whole (spell, target, time left, channel and missile flags: SMSG_SPELL_START /
// MSG_CHANNEL_START / MSG_CHANNEL_UPDATE / SMSG_SPELL_DELAYED - until LAN272 a guest saw only the channel, without a bar),
// and Spell::SendInterrupted's counter and spell (LocalGameplay::Impl::npcCastInterrupted at every Spell::cancel and
// _cast refusal): SMSG_SPELL_FAILED_OTHER of the creatures, presented by SpellHandler::interruptLocalUnitCast.
    {Message::Npcs,
     "SMSG_MONSTER_MOVE SMSG_MONSTER_MOVE_TRANSPORT SMSG_EMOTE:creatures SMSG_SPELL_START:creatures "
     "SMSG_SPELL_FAILED_OTHER:creatures MSG_CHANNEL_START:creatures MSG_CHANNEL_UPDATE:creatures SMSG_AURA_UPDATE:creatures "
     "SMSG_AURA_UPDATE_ALL:creatures "
     "SMSG_BINDER_CONFIRM SMSG_SHOW_BANK SMSG_SHOW_MAILBOX MSG_TABARDVENDOR_ACTIVATE SMSG_SPIRIT_HEALER_CONFIRM "
     "SMSG_PETITION_SHOWLIST SMSG_AI_REACTION SMSG_SET_FORCED_REACTIONS",
     "npcs syncLocalRealmNpc removeLocalRealmNpc syncLocalUnitCast interruptLocalUnitCast presentLocalMeleeImpact greetLocalRealmNpc"},
    {Message::History, "SMSG_QUERY_QUESTS_COMPLETED_RESPONSE", "localPlayer syncLocalRealmPlayer"},
    {Message::HistoryAck, "", ""},
    {Message::Clock, "SMSG_LOGIN_SETTIMESPEED SMSG_QUERY_TIME_RESPONSE", "worldTimeHours"},
    {Message::CharacterRequest, "", ""},
    {Message::CharacterReply,
     "SMSG_CHAR_ENUM SMSG_CHAR_CREATE SMSG_CHAR_DELETE SMSG_CHAR_RENAME SMSG_CHAR_CUSTOMIZE SMSG_CHAR_FACTION_CHANGE",
     "remoteCharacters characterListRevision takeCharacterChangeResponse"},
    {Message::AbortJoin, "", ""},
    {Message::Auctions,
     "MSG_AUCTION_HELLO SMSG_AUCTION_LIST_RESULT SMSG_AUCTION_OWNER_LIST_RESULT SMSG_AUCTION_BIDDER_LIST_RESULT "
     "SMSG_AUCTION_LIST_PENDING_SALES SMSG_AUCTION_OWNER_NOTIFICATION SMSG_AUCTION_BIDDER_NOTIFICATION",
     "auctions AUCTION_ITEM_LIST_UPDATE"},
    {Message::MerchantQuery, "", ""},
    {Message::MerchantState, "SMSG_LIST_INVENTORY SMSG_BUY_ITEM SMSG_SELL_ITEM", "vendorStock vendorRemaining vendorBuyback"},
    {Message::PartyState,
     "SMSG_GROUP_LIST SMSG_GROUP_INVITE SMSG_GROUP_DECLINE SMSG_GROUP_DESTROYED SMSG_GROUP_SET_LEADER SMSG_GROUP_UNINVITE "
     "SMSG_PARTY_MEMBER_STATS SMSG_PARTY_MEMBER_STATS_FULL MSG_RAID_TARGET_UPDATE MSG_MINIMAP_PING",
     "partyView partyRevision partyRosterRevision"},
    {Message::ChatRequest, "", ""},
    {Message::ChatResult, "SMSG_CHAT_RESTRICTED SMSG_CHAT_WRONG_FACTION SMSG_CHAT_PLAYER_AMBIGUOUS", "actionStatus"},
    {Message::ChatDelivery,
     "SMSG_MESSAGECHAT SMSG_GM_MESSAGECHAT SMSG_TEXT_EMOTE SMSG_CHANNEL_NOTIFY SMSG_CHANNEL_LIST SMSG_CHANNEL_MEMBER_COUNT "
     "SMSG_USERLIST_ADD SMSG_USERLIST_REMOVE SMSG_USERLIST_UPDATE SMSG_MOTD SMSG_NOTIFICATION SMSG_CHAT_SERVER_MESSAGE "
     "MSG_RANDOM_ROLL SMSG_RAID_INSTANCE_MESSAGE SMSG_ZONE_UNDER_ATTACK",
     "takeChatMessages"},
    {Message::ChatAck, "", ""},
    {Message::SocialState,
     "SMSG_TRADE_STATUS SMSG_TRADE_STATUS_EXTENDED SMSG_DUEL_REQUESTED SMSG_DUEL_COUNTDOWN SMSG_DUEL_COMPLETE SMSG_DUEL_WINNER "
     "SMSG_DUEL_INBOUNDS SMSG_DUEL_OUTOFBOUNDS MSG_RAID_READY_CHECK MSG_RAID_READY_CHECK_CONFIRM MSG_RAID_READY_CHECK_FINISHED",
     "tradeView duelView readyTimeLeft socialRevision"},
    {Message::MailQuery, "", ""},
    {Message::MailState, "SMSG_MAIL_LIST_RESULT SMSG_RECEIVED_MAIL MSG_QUERY_NEXT_MAIL_TIME SMSG_ITEM_TEXT_QUERY_RESPONSE",
     "mailAccess mailRevision mailResultRevision"},
    // P20 SMSG_MIRRORIMAGE_DATA: a mage's Mirror Image is its Pets record (owner, entry) drawn from the caster's public
    // player record - appearance and equipped items (GameHandler::presentLocalMirrorImage, HandleMirrorImageDataRequest).
    {Message::Pets, "SMSG_PET_NAME_QUERY_RESPONSE SMSG_PET_DISMISS_SOUND SMSG_PET_ACTION_FEEDBACK SMSG_MIRRORIMAGE_DATA",
     "pets syncLocalRealmPet removeLocalRealmPet presentLocalMirrorImage"},
    {Message::VehicleProjectiles, "SMSG_SET_PROJECTILE_POSITION", "vehicleProjectiles"},
    {Message::GameObjects, "SMSG_GAMEOBJECT_DESPAWN_ANIM SMSG_GAMEOBJECT_PAGETEXT", "gameObjectState"},
    {Message::WorldEvents, "", "questObjectPresent"},
    {Message::ScriptDialogues, "SMSG_PLAY_SOUND SMSG_PLAY_OBJECT_SOUND SMSG_PLAY_MUSIC", "scriptDialogues presentLocalEmote presentLocalMusic"},
    {Message::VehicleCasts, "", "vehicleCasts"},
    {Message::TransientObjects, "", "transientObjects"},
    {Message::InstanceObjects, "SMSG_DESTRUCTIBLE_BUILDING_DAMAGE", "instanceObjectState"},
    {Message::BattlegroundState,
     "SMSG_BATTLEFIELD_STATUS SMSG_BATTLEFIELD_LIST SMSG_GROUP_JOINED_BATTLEGROUND SMSG_BATTLEGROUND_PLAYER_JOINED "
     "SMSG_BATTLEGROUND_PLAYER_LEFT",
     "battlegroundView updateLocalBattlegroundClientEvents"},
    {Message::PlayerAuras, "", "players"},
    {Message::PlayerAuraIcons, "SMSG_AURA_UPDATE:players SMSG_AURA_UPDATE_ALL:players", "players"},
    {Message::ArenaScore, "MSG_PVP_LOG_DATA SMSG_ARENA_UNIT_DESTROYED", "arenaScoreView"},
    {Message::BgSpiritRequest, "", ""},
    {Message::BgSpiritState, "SMSG_AREA_SPIRIT_HEALER_TIME", "battlegroundSpiritView"},
    {Message::WsgState, "SMSG_INIT_WORLD_STATES SMSG_UPDATE_WORLD_STATE SMSG_WORLD_STATE_UI_TIMER_UPDATE MSG_BATTLEGROUND_PLAYER_POSITIONS",
     "battlegroundObjectiveView refreshLocalWsgWorldStates"},
    {Message::ArenaTeams, "SMSG_ARENA_TEAM_QUERY_RESPONSE SMSG_ARENA_TEAM_STATS SMSG_ARENA_TEAM_EVENT SMSG_ARENA_TEAM_INVITE",
     "arenaTeamView arenaTeamRevision"},
    {Message::ArenaTeamRoster, "SMSG_ARENA_TEAM_ROSTER", "arenaTeamRosterView arenaTeamRosterRevision"},
    {Message::ArathiBasinState, "SMSG_UPDATE_WORLD_STATE", "arathiBasinView"},
    {Message::GameObjectAnimation, "SMSG_GAMEOBJECT_CUSTOM_ANIM", "takeGameObjectAnimations"},
    {Message::GameObjectAnimationAck, "", ""},
    {Message::StableQuery, "", ""},
    {Message::StableState, "MSG_LIST_STABLED_PETS", "stableOwnerSnapshot stableOwnerRevision"},
    {Message::StableAck, "", ""},
    {Message::GuildState, "SMSG_GUILD_QUERY_RESPONSE SMSG_GUILD_INFO SMSG_GUILD_ROSTER SMSG_GUILD_EVENT SMSG_GUILD_INVITE MSG_SAVE_GUILD_EMBLEM",
     "guildView guildRevision"},
    {Message::GuildNotes, "SMSG_GUILD_ROSTER", "guildView"},
    {Message::GuildBank, "SMSG_GUILD_BANK_LIST MSG_GUILD_BANK_MONEY_WITHDRAWN", "guildView"},
    {Message::GuildBankItems, "SMSG_GUILD_BANK_LIST", "guildBankItem"},
    {Message::LootRolls, "SMSG_LOOT_START_ROLL SMSG_LOOT_ROLL SMSG_LOOT_ROLL_WON SMSG_LOOT_ALL_PASSED", "lootRolls lootRollRevision"},
    {Message::AchievementState,
     "SMSG_ALL_ACHIEVEMENT_DATA SMSG_ACHIEVEMENT_EARNED SMSG_CRITERIA_UPDATE SMSG_ACHIEVEMENT_DELETED SMSG_CRITERIA_DELETED "
     "SMSG_SERVER_FIRST_ACHIEVEMENT",
     "syncLocalAchievements"},
    {Message::EyeOfTheStormState, "SMSG_UPDATE_WORLD_STATE", "eyeOfTheStormView"},
    {Message::AlteracValleyState, "SMSG_UPDATE_WORLD_STATE", "alteracValleyView"},
    {Message::LfgPacket,
     "SMSG_LFG_JOIN_RESULT SMSG_LFG_UPDATE_PLAYER SMSG_LFG_UPDATE_PARTY SMSG_LFG_ROLE_CHOSEN SMSG_LFG_ROLE_CHECK_UPDATE "
     "SMSG_LFG_QUEUE_STATUS SMSG_LFG_PROPOSAL_UPDATE SMSG_LFG_BOOT_PROPOSAL_UPDATE SMSG_LFG_PLAYER_REWARD SMSG_LFG_TELEPORT_DENIED "
     "SMSG_LFG_OFFER_CONTINUE SMSG_LFG_PLAYER_INFO SMSG_UPDATE_LFG_LIST SMSG_LFG_PARTY_INFO SMSG_LFG_UPDATE_SEARCH",
     "lfgPackets updateLocalLfgClientEvents"},
    {Message::CalendarRequest, "", ""},
    {Message::CalendarAck, "", "calendarPackets"},
    {Message::CalendarPacket,
     "SMSG_CALENDAR_SEND_CALENDAR SMSG_CALENDAR_SEND_EVENT SMSG_CALENDAR_EVENT_INVITE SMSG_CALENDAR_EVENT_INVITE_ALERT "
     "SMSG_CALENDAR_EVENT_INVITE_REMOVED SMSG_CALENDAR_EVENT_INVITE_REMOVED_ALERT SMSG_CALENDAR_EVENT_STATUS "
     "SMSG_CALENDAR_EVENT_UPDATED_ALERT SMSG_CALENDAR_EVENT_REMOVED_ALERT SMSG_CALENDAR_EVENT_MODERATOR_STATUS_ALERT "
     "SMSG_CALENDAR_COMMAND_RESULT SMSG_CALENDAR_CLEAR_PENDING_ACTION SMSG_CALENDAR_SEND_NUM_PENDING SMSG_CALENDAR_FILTER_GUILD "
     "SMSG_CALENDAR_ARENA_TEAM SMSG_CALENDAR_RAID_LOCKOUT_ADDED SMSG_CALENDAR_RAID_LOCKOUT_REMOVED SMSG_CALENDAR_RAID_LOCKOUT_UPDATED",
     "calendarPackets updateLocalCalendarClientEvents"},
    {Message::OutdoorPvpState, "SMSG_UPDATE_WORLD_STATE SMSG_INIT_WORLD_STATES", "outdoorWorldStates"},
    {Message::StrandOfTheAncientsState, "SMSG_UPDATE_WORLD_STATE", "strandOfTheAncientsView"},
    {Message::IsleOfConquestState, "SMSG_UPDATE_WORLD_STATE", "isleOfConquestView"},
    {Message::PetitionState,
     "SMSG_PETITION_QUERY_RESPONSE SMSG_PETITION_SHOW_SIGNATURES SMSG_PETITION_SIGN_RESULTS SMSG_TURN_IN_PETITION_RESULTS "
     "MSG_PETITION_DECLINE MSG_PETITION_RENAME",
     "petitionView petitionRevision"},
    {Message::GuildRanks, "MSG_GUILD_PERMISSIONS", "guildView"},
    {Message::GuildLog, "MSG_GUILD_EVENT_LOG_QUERY MSG_GUILD_BANK_LOG_QUERY", "guildView"},
    {Message::GuildTexts, "MSG_QUERY_GUILD_BANK_TEXT", "guildView"},
    {Message::MasterLoot, "SMSG_LOOT_MASTER_LIST", "masterLoot masterLootRevision"},
    {Message::MotionTransports, "", "transports"},
    {Message::PlayerCasts,
     "SMSG_SPELL_START:players SMSG_SPELL_GO:players SMSG_SPELL_DELAYED:players SMSG_SPELL_FAILED_OTHER:players "
     "SMSG_SPELL_FAILURE:players MSG_CHANNEL_START:players MSG_CHANNEL_UPDATE:players",
     "players presentLocalRemoteCast syncLocalUnitCast"},
    {Message::PlayerEmotes, "SMSG_EMOTE:players", "takePlayerEmotes updateLocalPlayerEmotes"},
    {Message::InspectRequest, "", ""},
    {Message::InspectReply, "SMSG_INSPECT_TALENT MSG_INSPECT_HONOR_STATS MSG_INSPECT_ARENA_TEAMS",
     "requestInspect inspectView inspectRevision updateLocalInspect applyLocalInspect hasHonorData INSPECT_HONOR_UPDATE"},
    // P20 SMSG_SPLINE_MOVE_START_SWIM / STOP_SWIM: a creature's swim state from the host's liquid (Creature::SetSwim,
    // LocalGameplay::npcMovementView with the LocalLiquidSampler); SMSG_SPLINE_MOVE_WATER_WALK / LAND_WALK / FEATHER_FALL /
    // NORMAL_FALL: its WATER_WALK / FEATHER_FALL auras (Unit::SetWaterWalking / SetFeatherFall).
// P20 SMSG_MOVE_GRAVITY_DISABLE / ENABLE and MSG_MOVE_GRAVITY_CHNG: Unit::SetDisableGravity (SmartAI SET_FLY's
// disableGravity, held by LocalGameplay until the creature's next UpdateMovementFlags) of a creature a character's client
// controls - a possessed creature or a driven vehicle (IsClientControlled): the controller's client takes the record's
// DISABLE_GRAVITY as its own mover's (GameHandler::applyLocalControlledMovement, the order SMSG_MOVE_GRAVITY_*), and the
// others see the acknowledged flag (HandleMoveFlagChangeOpcode's MSG_MOVE_GRAVITY_CHNG) in the same record; a creature
// no client controls is SMSG_SPLINE_MOVE_GRAVITY_* as before. AzerothCore 4e80596's scripts call SetDisableGravity on
// creatures only (the Light of Dawn's 53658 aura is the death knights' own, Devour Humanoid's the crusader's); a
// character's own gravity is changed by no code path but the GM command .debug moveflags.
    {Message::UnitMovement,
     "MSG_MOVE_JUMP MSG_MOVE_FALL_LAND MSG_MOVE_START_SWIM MSG_MOVE_STOP_SWIM MSG_MOVE_START_ASCEND MSG_MOVE_STOP_ASCEND "
     "MSG_MOVE_START_DESCEND MSG_MOVE_START_PITCH_UP MSG_MOVE_START_PITCH_DOWN MSG_MOVE_STOP_PITCH MSG_MOVE_SET_PITCH "
     "MSG_MOVE_SET_WALK_MODE MSG_MOVE_SET_RUN_MODE MSG_MOVE_ROOT MSG_MOVE_UNROOT MSG_MOVE_FEATHER_FALL MSG_MOVE_HOVER MSG_MOVE_WATER_WALK "
     "MSG_MOVE_SET_RUN_SPEED MSG_MOVE_SET_RUN_BACK_SPEED MSG_MOVE_SET_WALK_SPEED MSG_MOVE_SET_SWIM_SPEED MSG_MOVE_SET_SWIM_BACK_SPEED "
     "MSG_MOVE_SET_FLIGHT_SPEED MSG_MOVE_SET_FLIGHT_BACK_SPEED MSG_MOVE_SET_TURN_RATE MSG_MOVE_SET_PITCH_RATE "
     "SMSG_SPLINE_MOVE_SET_WALK_MODE SMSG_SPLINE_MOVE_SET_RUN_MODE SMSG_SPLINE_MOVE_ROOT SMSG_SPLINE_MOVE_UNROOT "
     "SMSG_SPLINE_MOVE_SET_FLYING SMSG_SPLINE_MOVE_UNSET_FLYING SMSG_SPLINE_MOVE_GRAVITY_DISABLE SMSG_SPLINE_MOVE_GRAVITY_ENABLE "
     "SMSG_SPLINE_MOVE_SET_HOVER SMSG_SPLINE_MOVE_UNSET_HOVER SMSG_SPLINE_SET_WALK_SPEED SMSG_SPLINE_SET_RUN_SPEED "
     "SMSG_SPLINE_SET_RUN_BACK_SPEED SMSG_SPLINE_SET_SWIM_SPEED SMSG_SPLINE_SET_SWIM_BACK_SPEED SMSG_SPLINE_SET_FLIGHT_SPEED "
     "SMSG_SPLINE_SET_FLIGHT_BACK_SPEED "
     "SMSG_SPLINE_MOVE_START_SWIM SMSG_SPLINE_MOVE_STOP_SWIM SMSG_SPLINE_MOVE_WATER_WALK SMSG_SPLINE_MOVE_LAND_WALK "
     "SMSG_SPLINE_MOVE_FEATHER_FALL SMSG_SPLINE_MOVE_NORMAL_FALL "
     "SMSG_MOVE_GRAVITY_DISABLE SMSG_MOVE_GRAVITY_ENABLE MSG_MOVE_GRAVITY_CHNG",
     "unitMovement updateLocalUnitMovement applyLocalControlledMovement"},
    {Message::InspectAchievementsRequest, "", ""},
    {Message::InspectAchievementsReply, "SMSG_RESPOND_INSPECT_ACHIEVEMENTS",
     "requestInspectAchievements inspectAchievements inspectAchievementsRevision updateLocalInspect INSPECT_ACHIEVEMENT_READY"},
    {Message::MovementReport, "", ""},
    // The sharing outcomes (SHARING_QUEST, CANT_TAKE_QUEST, BUSY, LOG_FULL, HAVE_QUEST) reach the sharer in its QuestPush
    // command's ActionResult line; the members' answers (ACCEPT_QUEST, DECLINE_QUEST) here.
    {Message::QuestPushResults, "MSG_QUEST_PUSH_RESULT", "takeQuestPushResults updateLocalQuestPushResults"},
    {Message::TicketRequest, "", ""},
    {Message::TicketPacket,
     "SMSG_GMTICKET_CREATE SMSG_GMTICKET_UPDATETEXT SMSG_GMTICKET_DELETETICKET SMSG_GMTICKET_GETTICKET SMSG_GMTICKET_SYSTEMSTATUS "
     "SMSG_COMPLAIN_RESULT SMSG_GMRESPONSE_STATUS_UPDATE",
     "ticketPackets updateLocalTicketClientEvents"},
    // P20 LAN268 ThreatManager::SendThreatListToClients / SendRemoveToClients / SendClearAllThreatToClients to every client in
    // range of the creature: its whole threat list (the viewer's own standing rides the NPC record as before).
    {Message::ThreatLists, "SMSG_THREAT_UPDATE SMSG_HIGHEST_THREAT_UPDATE SMSG_THREAT_REMOVE SMSG_THREAT_CLEAR",
     "threatList threatListRevision updateLocalThreatLists"},
    // P20 LAN268 SocialMgr::GetFriendInfo's zone of every character of the viewer's team, which the public vitals have no
    // room for: with the roster's online state, level and class it completes SMSG_FRIEND_STATUS and SMSG_CONTACT_LIST's
    // rows. The rows themselves are this console's friends and ignore files (as SMSG_ACTION_BUTTONS' bars are its config).
    {Message::PlayerZones, "SMSG_FRIEND_STATUS SMSG_CONTACT_LIST", "friendInfo friendList ignoredNames onlinePlayerNamed"},
    // P20 LAN268 the combat log of the fights around the viewer (local_combat_log_relay.hpp): every log packet the reference
    // sends the clients in range that the viewer's own melee views (Progress) do not carry - other units' melee, spells,
    // misses, damage shields, periodic ticks and heals, and every periodic heal and proc energize. Together with those views
    // they are the whole of SMSG_SPELLNONMELEEDAMAGELOG / SPELLHEALLOG / SPELLLOGMISS / PERIODICAURALOG / SPELLDAMAGESHIELD;
    // P20 LAN272 a spell's direct Spell::EffectEnergize / EffectEnergizePct / EffectPowerDrain records its energize as well
    // (LocalGameplay's energizeLog: potions, Life Tap, the talents' and glyphs' energize spells, the creatures' energizes), so
    // every SMSG_SPELLENERGIZELOG; and a creature's SpellCast is a row of its own - Spell::SendSpellGo's SMSG_SPELL_GO of the
    // creatures (a character's is its PlayerCasts record).
    {Message::CombatLogs,
     "SMSG_SPELLNONMELEEDAMAGELOG SMSG_SPELLHEALLOG SMSG_SPELLLOGMISS SMSG_PERIODICAURALOG SMSG_SPELLDAMAGESHIELD SMSG_SPELLENERGIZELOG "
     "SMSG_SPELL_GO:creatures",
     "takeCombatLogRows updateLocalCombatLogs addCombatLogRow presentLocalUnitSpellGo"},
    // P20 LAN268 the authority's notices outside the combat log (LocalUnitNotice): SMSG_CANCEL_COMBAT, SMSG_CANCEL_AUTO_REPEAT,
    // SMSG_FISH_ESCAPED, SMSG_BREAK_TARGET, SMSG_CLEAR_TARGET and SMSG_ENCHANTMENTLOG, each to the clients the reference sends
    // it to.
    // P20 LAN269 SMSG_LOOT_MONEY_NOTIFY (each sharer of a corpse's coin), SMSG_LOOT_LIST (Unit::Kill's looters of a corpse:
    // Group::SendLooter to each member on the corpse's map, else to the killer's set), SMSG_PLAYERBOUND (EffectBind) and
    // SMSG_SPELLDISPELLOG / SMSG_SPELLSTEALLOG (EffectDispel / EffectStealBeneficialBuff of characters and creatures) and the
    // Wintergrasp Battlefield Manager's queue / war invitations, entry and ejection (SMSG_BATTLEFIELD_MGR_*).
    // P20 LAN270 Unit::SendPlaySpellImpact (its one caller: Trainer::TeachSpell's 362 at the pupil) and SendPlaySpellVisual -
    // carried in part: the trainer's 179 and Player::RegenerateAll's food / drink kits 406 / 438, not SMART_ACTION_PLAY_SPELL_VISUAL
    // nor the boss scripts' and spell scripts' kits; SMSG_SPELLINSTAKILLLOG in part: Divine Intervention, Death Pact and a vehicle
    // drain's kill, not the item uses' (Suicide, the Sanctified Crystal) nor the creature casts' INSTAKILL.
    // P20 LAN272 SMART_ACTION_PLAY_SPELL_VISUAL and Halls of Reflection's Uther despawn kit; SMSG_SPELLINSTAKILLLOG of the item
    // uses (Suicide, Area Death, the Sanctified Crystal, Experimental Mixture, the gems' harvest) and the creature casts' INSTAKILL;
    // SMSG_TRIGGER_MOVIE (SMART_ACTION_PLAYMOVIE), SMSG_OVERRIDE_LIGHT (Malygos' zone lights), SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT
    // (Razorscale, the Blood Prince Council, the Icecrown gunships, Halion) and SMSG_ENVIRONMENTAL_DAMAGE_LOG to the set.
    // P20 the rest of SendPlaySpellVisual's callers: spell_gen_food_heart_emote's 6552 (29007 / 29008, at the apply and every
    // 5 s) and the Ashbringer event's spell scripts (spell_transform_ghost_visual 500, spell_forgiveness_dummy_visual 317 and its
    // KillSelf; the event's trigger, the Corrupted Ashbringer's 28282 -> 28441 every 5 s, is run) - every caller in
    // 4e80596 but the GM's .debug play visual; and every Spell::EffectInstaKill the boss ports carry as a kill (Burning
    // Adrenaline 23644, Meltdown 61889, Destroy Soul 74086, Consume Soul 41080, Feed 25721 at the character and the larva,
    // Lightning Destruction 62392, Flash Freeze 62226, Gastric Explosion 72227, Fel Lightning 67888, the Halls of Reflection
    // leader's Suicide 69908, Web Wrap's 52512, Murmur's Wrath 33331, Doomwalker's Aura of Death 37131) and the Gift of the
    // Harvester trap's 52479 (caster: GameObject::CastSpell's world trigger).
    {Message::UnitNotices, "SMSG_CANCEL_COMBAT SMSG_CANCEL_AUTO_REPEAT SMSG_FISH_ESCAPED SMSG_BREAK_TARGET SMSG_CLEAR_TARGET SMSG_ENCHANTMENTLOG "
     "SMSG_PLAY_SPELL_VISUAL SMSG_PLAY_SPELL_IMPACT SMSG_SPELLINSTAKILLLOG "
     "SMSG_TRIGGER_MOVIE SMSG_OVERRIDE_LIGHT SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT SMSG_ENVIRONMENTAL_DAMAGE_LOG "
     "SMSG_LOOT_MONEY_NOTIFY SMSG_LOOT_LIST SMSG_PLAYERBOUND SMSG_SPELLDISPELLOG SMSG_SPELLSTEALLOG "
     "SMSG_BATTLEFIELD_MGR_QUEUE_INVITE SMSG_BATTLEFIELD_MGR_QUEUE_REQUEST_RESPONSE SMSG_BATTLEFIELD_MGR_ENTRY_INVITE "
     "SMSG_BATTLEFIELD_MGR_ENTERED SMSG_BATTLEFIELD_MGR_EJECTED",
     "takeUnitNotices updateLocalUnitNotices"},
    // P20 LAN269 the loot window the guest's character has open (LocalGameplay::lootWindowView): Player::SendLoot's
    // SMSG_LOOT_RESPONSE when it opens, SMSG_LOOT_REMOVED for each item someone took from it, SMSG_LOOT_CLEAR_MONEY when its
    // coin went and SMSG_LOOT_RELEASE_RESPONSE when it closed (GameHandler::updateLocalLootWindow); the guest's
    // CMSG_LOOT / CMSG_AUTOSTORE_LOOT_ITEM / CMSG_LOOT_MONEY / CMSG_LOOT_RELEASE are the LootOpen .. LootRelease commands.
    // P20 LAN270 every loot source: a client's LootWindows command (GameHandler::updateLocalLootWindow, on the host's
    // console as on a guest) opens chests and gathering nodes (GameObject loot), containers and salvaged items (an item's
    // loot and coin), fishing catches, pickpocketing and skinning loot in the window as well (LocalLootStore, with its
    // LootType); the coin of each is SMSG_LOOT_MONEY_NOTIFY's "You loot..." (UnitNotices). The one-step loot-all stays for
    // callers without windows (the corpse's Loot command, bots).
    {Message::LootWindow, "SMSG_LOOT_RESPONSE SMSG_LOOT_REMOVED SMSG_LOOT_CLEAR_MONEY SMSG_LOOT_RELEASE_RESPONSE",
     "lootWindow lootWindowRevision updateLocalLootWindow"},
};
static_assert(std::size(kLanMessageMirror) == size_t(Message::LootWindow), "P20 every LAN message has its mirror row");
constexpr size_t StableChunkBytes=1200;
constexpr size_t MaxStableChunks=(kLocalStableOwnerMaxBytes+StableChunkBytes-1)/StableChunkBytes;
static_assert(HeaderSize+30+StableChunkBytes<=MaxPacket&&MaxStableChunks<=65535);
struct StableSubscription {
    LocalStableOwnerView query,view;
    std::vector<uint8_t> bytes;
    size_t cursor=0;
    uint64_t acknowledged=0;
    double lastRefresh=-1,lastSend=-1,lastQuery=-1;
};
static_assert(HeaderSize+36<=MaxPacket,"A complete animation event fits one datagram");
// a raid's forty members travel in pages of PartyPageMembers, each page carrying the group's header.
constexpr size_t PartyPageMembers = 14, PartyMaxPages = (LocalPartyDirector::MaxMembers + PartyPageMembers - 1) / PartyPageMembers;
static_assert(HeaderSize + 42 + PartyPageMembers * 68 + 64 + 3 + 8 /* 4.1492 the master looter */ <= MaxPacket,
              "A page of the owner party snapshot must fit one datagram");
constexpr size_t MerchantOffersPerPage = 128, MaxMerchantPages = 2;
static_assert(HeaderSize + 20 + 5 + kLocalMaxBuyback * 14 + MerchantOffersPerPage * 8 <= MaxPacket,
              "Selected merchant stock and owner buyback must fit one datagram");
// How many listings fit one datagram. A listing now carries a complete item
// instance snapshot; page below the MTU so LAN replication never relies on IP
// fragmentation.
constexpr size_t AuctionBytes = 4 + 4 + 2 + ItemInstanceWireBytes + 4 + 4 + 8 + 17 + 4 + 4 + 8 + 4 + 1; // 4.976 deposit, 4.1887 house
constexpr size_t AuctionsPerPage = 10; // P13 LAN271: ten rows of the 62-byte item instance fit one datagram
static_assert(HeaderSize + 8 + AuctionsPerPage * AuctionBytes <= MaxPacket,
              "Auction pages must fit one datagram without IP fragmentation");
constexpr size_t MaxAuctionPages = (LocalBotDirector::MaxAuctions + AuctionsPerPage - 1) / AuctionsPerPage;

struct Writer {
    std::vector<uint8_t> bytes;
    void u8(uint8_t n) { bytes.push_back(n); }
    void u16(uint16_t n) { u8(n >> 8); u8(n); }
    void u32(uint32_t n) { u16(n >> 16); u16(n); }
    void u64(uint64_t n) { u32(n >> 32); u32(n); }
    void f32(float f) { uint32_t n; std::memcpy(&n, &f, sizeof(n)); u32(n); }
    void text(const std::string& s) { const auto n = std::min(size_t(160), s.size()); u8(uint8_t(n)); for (size_t i = 0; i < n; ++i) u8(uint8_t(s[i])); }
    void text255(const std::string& s) { const auto n=std::min(size_t(255),s.size());u8(uint8_t(n));for(size_t i=0;i<n;++i)u8(uint8_t(s[i])); }
    void name(const std::string& s) {
        for (size_t i = 0; i < 17; ++i) u8(i < s.size() ? uint8_t(s[i]) : 0);
    }
};

struct Reader {
    const uint8_t* data;
    size_t size, offset = 0;
    bool valid = true;
    Reader(const uint8_t* p, size_t n) : data(p), size(n) {}
    uint8_t u8() { if (offset >= size) { valid = false; return 0; } return data[offset++]; }
    uint16_t u16() { uint16_t hi = u8(); return uint16_t((hi << 8) | u8()); }
    uint32_t u32() { uint32_t hi = u16(); return (hi << 16) | u16(); }
    uint64_t u64() { uint64_t hi = u32(); return (hi << 32) | u32(); }
    float f32() { uint32_t n = u32(); float f; std::memcpy(&f, &n, sizeof(f)); return f; }
    std::string text() { const auto n = u8(); if (n > 160) valid = false; std::string s; for (unsigned i = 0; i < n; ++i) s.push_back(char(u8())); return s; }
    std::string text255() { const auto n=u8();std::string s;s.reserve(n);for(unsigned i=0;i<n;++i)s.push_back(char(u8()));return s; }
    std::string name() {
        std::string result;
        bool ended = false;
        for (size_t i = 0; i < 17; ++i) {
            uint8_t c = u8();
            if (!c) ended = true;
            else if (ended || i == 16) valid = false;
            else result.push_back(char(c));
        }
        return result;
    }
    bool done() const { return valid && offset == size; }
};

// P13 `extended` (Save107 and the guild registry 0x57474C38 on, LAN271): a mask byte, then PRISMATIC_ENCHANTMENT_SLOT (1) and a
// wrapped gift's character_gifts row and ITEM_FIELD_GIFTCREATOR (2).
void writeItemInstance(Writer& w,const LocalItemInstanceState& i,bool extended=true) {
    w.u32(i.instanceFlags);w.u32(i.permanentEnchantId);w.u32(i.temporaryEnchantId);
    for(auto socket:i.socketEnchantIds)w.u32(socket);
    w.u32(i.curDurability);w.u32(i.maxDurability);w.u32(uint32_t(i.randomPropertyId));w.u32(i.suffixFactor);w.u8(i.soulbound?1:0);
    if(!extended)return;
    const uint8_t mask=uint8_t((i.prismaticEnchantId?1u:0u)|(i.giftEntry?2u:0u));w.u8(mask);
    if(mask&1u)w.u32(i.prismaticEnchantId);
    if(mask&2u){w.u32(i.giftEntry);w.u32(i.giftFlags);w.u64(i.giftCreator);}
}
LocalItemInstanceState readItemInstance(Reader& r,bool extended=true) {
    LocalItemInstanceState i;i.instanceFlags=r.u32();i.permanentEnchantId=r.u32();i.temporaryEnchantId=r.u32();
    for(auto& socket:i.socketEnchantIds)socket=r.u32();
    i.curDurability=r.u32();i.maxDurability=r.u32();i.randomPropertyId=int32_t(r.u32());i.suffixFactor=r.u32();
    const auto bound=r.u8();if(bound>1)r.valid=false;i.soulbound=bound!=0;
    if((i.maxDurability && i.curDurability>i.maxDurability) || (!i.maxDurability && i.curDurability))r.valid=false;
    if(extended) {
        const auto mask=r.u8();if(mask>3)r.valid=false;
        if(mask&1u){i.prismaticEnchantId=r.u32();if(!i.prismaticEnchantId)r.valid=false;}
        if(mask&2u){i.giftEntry=r.u32();i.giftFlags=r.u32();i.giftCreator=r.u64();if(!i.giftEntry||!i.giftCreator)r.valid=false;}
    }
    return i;
}

bool validBuyback(uint32_t serial, const std::vector<LocalMerchantBuyback>& rows) {
    if (rows.size() > kLocalMaxBuyback) return false;
    uint64_t previous = uint64_t(serial) + 1;
    for (const auto& row : rows) {
        if (!row.id || row.id >= previous || !row.itemId || !row.count || row.price > 1000000000) return false;
        previous = row.id;
    }
    return true;
}
void writeBuyback(Writer& w, uint32_t serial, const std::vector<LocalMerchantBuyback>& rows) {
    w.u32(serial); w.u8(uint8_t(rows.size()));
    for (const auto& row : rows) { w.u32(row.id); w.u32(row.itemId); w.u32(row.price); w.u16(row.count); }
}
bool readBuyback(Reader& r, uint32_t& serial, std::vector<LocalMerchantBuyback>& rows) {
    serial = r.u32(); const auto count = r.u8(); if (count > kLocalMaxBuyback) return false;
    std::vector<LocalMerchantBuyback> incoming;
    for (unsigned i = 0; i < count; ++i) incoming.push_back({r.u32(), r.u32(), r.u32(), r.u16()});
    if (!r.valid || !validBuyback(serial, incoming)) return false;
    rows = std::move(incoming); return true;
}
struct MerchantOfferState {
    uint32_t itemId = 0; int32_t remaining = 0;
    bool operator==(const MerchantOfferState&) const = default;
};

bool validName(const std::string& s) {
    if (s.empty() || s.size() > 16) return false;
    for (unsigned char c : s)
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    return true;
}
bool validPosition(uint32_t map, float x, float y, float z, float o) {
    return map <= 10000 && std::isfinite(x) && std::isfinite(y) &&
           std::isfinite(z) && std::isfinite(o) && std::abs(x) <= 100000 &&
           std::abs(y) <= 100000 && std::abs(z) <= 20000 && std::abs(o) <= 100000;
}
// LAN110: one summoned object of a page - the guid (a transient object guid),
// the template entry, the map and instance, the place.
void writeTransientObjectView(Writer& w,const LocalTransientObjectView& o) {
    w.u64(o.guid);w.u32(o.entry);w.u32(o.mapId);w.u32(o.instanceId);w.f32(o.x);w.f32(o.y);w.f32(o.z);w.f32(o.orientation);w.u8(o.goState);w.u32(o.flags);
}
bool readTransientObjectView(Reader& r,LocalTransientObjectView& o) {
    o.guid=r.u64();o.entry=r.u32();o.mapId=r.u32();o.instanceId=r.u32();o.x=r.f32();o.y=r.f32();o.z=r.f32();o.orientation=r.f32();o.goState=r.u8();o.flags=r.u32();
    return r.valid && (o.guid&0xffff000000000000ULL)==0xf120000000000000ULL && o.entry &&
        (o.goState==255||o.goState<=2) && validPosition(o.mapId,o.x,o.y,o.z,o.orientation);
}
// `bot`: a snapshot's row may be one of the host's playerbots (kLocalBotGuidPrefix), replicated as an ordinary player.
bool validPlayer(const LocalRealmPlayer& p, bool bot = false) {
    return p.guid && (p.guid <= 0x0000ffffffffffffULL || (bot && localBotGuid(p.guid))) && validName(p.name) &&
           validPosition(p.mapId, p.x, p.y, p.z, p.orientation) &&
           LocalGameplay::validCharacterOptions(p.race, p.classId, p.gender) && p.level >= 1 && p.level <= 80;
}
void writePosition(Writer& w, const LocalRealmPlayer& p) {
    w.u32(p.mapId); w.f32(p.x); w.f32(p.y); w.f32(p.z); w.f32(p.orientation);
}
void readPosition(Reader& r, LocalRealmPlayer& p) {
    p.mapId = r.u32(); p.x = r.f32(); p.y = r.f32(); p.z = r.f32(); p.orientation = r.f32();
}
void writePlayer(Writer& w, const LocalRealmPlayer& p) {
    w.u64(p.guid); w.name(p.name); writePosition(w, p);
    w.u8(p.race); w.u8(p.classId); w.u8(p.gender); w.u8(p.level);
}
LocalRealmPlayer readPlayer(Reader& r, bool bot = false) {
    LocalRealmPlayer p;
    p.guid = r.u64(); p.name = r.name(); readPosition(r, p);
    p.race = r.u8(); p.classId = r.u8(); p.gender = r.u8(); p.level = r.u8();
    if (!validPlayer(p, bot)) r.valid = false;
    return p;
}
void writeVitals(Writer& w, const LocalRealmPlayer& p, uint8_t version = SaveVersion) {
    w.u32(p.health); w.u32(p.maxHealth); w.u32(p.mana); w.u32(p.maxMana);
    w.u8(p.dead ? 1 : 0); w.u32(p.positionRevision);
    for (auto item : p.equipment) w.u32(item);
    w.u64(p.attackTarget); w.u8(uint8_t(p.resourceType)); w.u32(p.instanceId);
    if(version>=54)w.u8(p.runicPowerTenths);
}
void readVitals(Reader& r, LocalRealmPlayer& p, uint8_t version = SaveVersion) {
    p.health = r.u32(); p.maxHealth = r.u32(); p.mana = r.u32(); p.maxMana = r.u32();
    const auto dead = r.u8(); p.dead = dead != 0; p.positionRevision = r.u32();
    p.equipment.fill(0);
    if (version < 5) {
        for (auto slot : kLegacyLocalEquipmentSlots) p.equipment[slot] = r.u32();
    } else for (auto& item : p.equipment) item = r.u32();
    p.attackTarget = r.u64();
    if (version >= 3) {
        const auto type = r.u8(); p.resourceType = LocalResourceType(type); p.instanceId = r.u32();
        if ((type != 0 && type != 1 && type != 3 && type != 6) || p.instanceId > 65535) r.valid = false;
    }
    p.runicPowerTenths=version>=54?r.u8():0;
    if(!validLocalRunicPower(p))r.valid=false;
    if (dead > 1 || !p.maxHealth || p.maxHealth > 1000000 || p.maxMana > 1000000 ||
        p.health > p.maxHealth || p.mana > p.maxMana || p.dead != (p.health == 0)) r.valid = false;
}
void copyDeathState(LocalRealmPlayer& to,const LocalRealmPlayer& from) {
    to.ghost=from.ghost;to.corpseValid=from.corpseValid;to.resurrectGuid=from.resurrectGuid; // 4.34
    to.corpseMapId=from.corpseMapId;to.corpseInstanceId=from.corpseInstanceId;to.corpseZoneId=from.corpseZoneId;
    to.corpseX=from.corpseX;to.corpseY=from.corpseY;to.corpseZ=from.corpseZ;to.corpseOrientation=from.corpseOrientation;
}
void writeDeathState(Writer& w,const LocalRealmPlayer& p) {
    w.u8(p.ghost);w.u8(p.corpseValid);w.u32(p.corpseMapId);w.u32(p.corpseInstanceId);w.u32(p.corpseZoneId);
    w.f32(p.corpseX);w.f32(p.corpseY);w.f32(p.corpseZ);w.f32(p.corpseOrientation);
}
bool readDeathState(Reader& r,LocalRealmPlayer& p) {
    const auto ghost=r.u8(),valid=r.u8();p.ghost=ghost!=0;p.corpseValid=valid!=0;
    p.corpseMapId=r.u32();p.corpseInstanceId=r.u32();p.corpseZoneId=r.u32();
    p.corpseX=r.f32();p.corpseY=r.f32();p.corpseZ=r.f32();p.corpseOrientation=r.f32();
    if(ghost>1||valid>1 || (p.ghost&&(!p.dead||!p.corpseValid)) || (p.corpseValid&&(!p.dead||p.corpseInstanceId>65535||p.corpseZoneId>100000||
        !validPosition(p.corpseMapId,p.corpseX,p.corpseY,p.corpseZ,p.corpseOrientation))))r.valid=false;
    return r.valid;
}
// Active riding is session state, sent with wire 14 but never inserted into
// the save payload. The learned spell already uses the durable knownSpells list.
void writeVehicle(Writer& w,const LocalRealmPlayer& p) {
    w.u64(p.vehicleGuid);w.u32(p.vehicleId);w.u8(p.vehicleSeat);w.u8(p.vehicleControl?1:0);
}
bool readVehicle(Reader& r,LocalRealmPlayer& p) {
    p.vehicleGuid=r.u64();p.vehicleId=r.u32();p.vehicleSeat=r.u8();const auto control=r.u8();p.vehicleControl=control!=0;
    return r.valid && control<=1 && validLocalVehicleState(p);
}
// LAN119 (3.72): the stand state follows the vehicle block.
// LAN121: the resurrection offered to a dead character (its caster), the
// SMSG_RESURRECT_REQUEST its owner answers; the rest of the offer stays with
// the authority.
void writeRuneTypes(Writer& w,const LocalRealmPlayer& p) {
    // Invalid producer state must be refused by the receiver, never normalized
    // into invented base types. No guest message can send this to authority.
    w.u16(packLocalRuneTypes(p.runeTypes).value_or(0xffff));
}
bool readRuneTypes(Reader& r,LocalRealmPlayer& p) {
    const auto types=unpackLocalRuneTypes(r.u16());
    if(!r.valid||!types||!validLocalPlayerRuneTypes(p.classId,*types)){r.valid=false;return false;}
    p.runeTypes=*types;return true;
}
void writeNetworkVitals(Writer& w,const LocalRealmPlayer& p) {writeVitals(w,p);w.u32(p.mountSpellId);w.u32(p.formSpellId);writeDeathState(w,p);writeVehicle(w,p);w.u8(p.standState);
    w.u64(p.resurrectGuid);writeRuneTypes(w,p);for(const auto remaining:p.runeCooldownMs)w.u16(remaining);
    w.u32(p.phaseMask); // LAN134: phase admission must use the actual public roster.
    w.u8(p.authorityInCombat&&!p.dead&&!p.ghost&&p.health?1:0);
    w.u64(p.summonOfferGuid); // LAN158
    w.u8(p.mountCanFly?1:0); // LAN160
    w.u8(p.petTalentTree);w.u8(p.petTalentPointsMax);w.u8(uint8_t(p.petTalentSpells.size()));
    for(const auto id:p.petTalentSpells)w.u32(id); // LAN162
    for(const auto button:p.petBarSpells)w.u32(button); // LAN163
    w.u8(uint8_t(std::min(p.petBookSpells.size(),kLocalMaxPetBookSpells))); // LAN241 the pet spellbook
    for(size_t i=0;i<p.petBookSpells.size()&&i<kLocalMaxPetBookSpells;++i)w.u32(p.petBookSpells[i]);
    w.u8(uint8_t(std::min(p.petCooldowns.size(),kLocalMaxPetCooldowns))); // LAN241 the pet cooldowns
    for(size_t i=0;i<p.petCooldowns.size()&&i<kLocalMaxPetCooldowns;++i){w.u32(p.petCooldowns[i].first);w.u32(p.petCooldowns[i].second);}
    w.u32(uint32_t(p.breathMs));w.u32(uint32_t(p.breathMaxMs));w.u8(uint8_t(p.breathScale)); // LAN180 the breath timer
    w.u32(uint32_t(p.fatigueMs));w.u8(uint8_t(p.fatigueScale)); // LAN204 the fatigue timer
    w.u32(p.questShareId);w.u64(p.questShareFrom); // LAN210 the quest a party member shares
    w.u8(p.questShareConfirm?1:0); // P20 LAN267 asked by SendQuestConfirmAccept (QUEST_FLAGS_PARTY_ACCEPT), not shared
    w.u8(uint8_t((p.pvpActive?1:0)|(p.pvpDesired?2:0)|(p.pvpActive&&p.pvpEndMs?4:0)|(p.ffaPvp?8:0)|((p.hideAppearance&3)<<4)|(p.dungeonDifficulty?64:0)));w.u8(p.weatherType);w.u8(p.weatherGrade);w.u32(p.pendingBindMs);w.u32(p.pendingBindMask);w.u8(p.raidDifficulty);w.u8(p.brewfestRam);
    w.u8(p.drunk);
    // P19 LAN262 the character's channel as its unit fields carry it: a channel in the cast slot (its target) or a script's
    // channel outside it (auraChannelSpell) - the guests' view of every character's channel beam.
    {const bool slot=p.castChanneling&&p.castingSpellId;const uint32_t spell=slot?p.castingSpellId:(p.dead?0u:p.auraChannelSpell);
     w.u32(spell);w.u64(slot?p.castTarget:(spell?p.auraChannelTarget:0u));}
    w.u16(uint16_t(p.dead?0u:std::min<uint32_t>(p.overrideSpellsId,0xffffu))); // P16 LAN263 the override action bar's OverrideSpellData id
    } // LAN255 PLAYER_BYTES_3's inebriation; LAN247 the Brewfest ram; LAN190 IsPvP, IN_PVP, the toggle-off timer; LAN216 FFA; LAN219 weather; LAN224 the pending bind
void readNetworkVitals(Reader& r,LocalRealmPlayer& p) {readVitals(r,p);p.mountSpellId=r.u32();p.formSpellId=r.u32();if(!validLocalFormState(p)||!readDeathState(r,p)||!readVehicle(r,p))r.valid=false;
    p.standState=r.u8();if(!localClientStandState(p.standState))r.valid=false;
    p.resurrectGuid=r.u64();if(p.resurrectGuid&&(!p.dead||p.resurrectGuid==p.guid))r.valid=false;
    LocalRuneCooldowns runes{};const bool typesValid=readRuneTypes(r,p);for(auto& remaining:runes)remaining=r.u16();
    if(!typesValid||!r.valid||!validLocalRunes(runes))r.valid=false;else p.runeCooldownMs=runes;
    p.phaseMask=r.u32();if(!p.phaseMask)r.valid=false;
    const auto combat=r.u8();if(combat>1||(combat&&(p.dead||p.ghost||!p.health)))r.valid=false;
    p.authorityInCombat=combat==1;
    p.summonOfferGuid=r.u64();if(p.summonOfferGuid&&p.summonOfferGuid==p.guid)r.valid=false; // LAN158 (no offer is zero)
    const auto fly=r.u8();if(fly>1)r.valid=false;p.mountCanFly=fly==1; // LAN160 (4.380 an elixir flies unmounted too)
    p.petTalentTree=r.u8();p.petTalentPointsMax=r.u8();const auto petTalents=r.u8(); // LAN162
    if(p.petTalentTree>kLocalNoPetTalentTree||petTalents>kLocalMaxPetTalentSpells)r.valid=false;
    p.petTalentSpells.clear();for(uint8_t i=0;i<petTalents&&r.valid;++i)p.petTalentSpells.push_back(r.u32());
    for(auto& button:p.petBarSpells)button=r.u32(); // LAN163
    {   // LAN241
        const auto books=r.u8();if(books>kLocalMaxPetBookSpells)r.valid=false;
        p.petBookSpells.clear();for(uint8_t i=0;i<books&&r.valid;++i)p.petBookSpells.push_back(r.u32());
        const auto cooldowns=r.u8();if(cooldowns>kLocalMaxPetCooldowns)r.valid=false;
        p.petCooldowns.clear();
        for(uint8_t i=0;i<cooldowns&&r.valid;++i){const auto spell=r.u32();const auto remaining=r.u32();
            if(!spell||!remaining||remaining>3600000)r.valid=false;p.petCooldowns.emplace_back(spell,remaining);}
    }
    p.breathMs=int32_t(r.u32());p.breathMaxMs=int32_t(r.u32());p.breathScale=int8_t(r.u8()); // LAN180
    if(p.breathMs<-1||p.breathMaxMs<0||p.breathMaxMs>600000||p.breathMs>p.breathMaxMs||(p.breathScale!=0&&p.breathScale!=-1&&p.breathScale!=10)||
       (p.breathMs<0)!=(p.breathScale==0))r.valid=false;
    p.fatigueMs=int32_t(r.u32());p.fatigueScale=int8_t(r.u8()); // LAN204
    p.questShareId=r.u32();p.questShareFrom=r.u64();if(bool(p.questShareId)!=bool(p.questShareFrom))r.valid=false; // LAN210
    {const auto confirm=r.u8();if(confirm>1||(confirm&&!p.questShareId))r.valid=false;p.questShareConfirm=confirm!=0;} // P20 LAN267
    if(p.fatigueMs<-1||p.fatigueMs>60000||(p.fatigueScale!=0&&p.fatigueScale!=-1&&p.fatigueScale!=10)||(p.fatigueMs<0)!=(p.fatigueScale==0))r.valid=false;
    const auto pvp=r.u8();if(pvp>127||((pvp&4)&&!(pvp&1))||((pvp&2)&&!(pvp&1)))r.valid=false; // LAN190, LAN216
    p.pvpActive=(pvp&1)!=0;p.pvpDesired=(pvp&2)!=0;p.pvpEndMs=(pvp&4)?1:0;p.ffaPvp=(pvp&8)!=0;p.hideAppearance=uint8_t((pvp>>4)&3);p.dungeonDifficulty=(pvp&64)?1:0; // LAN221, LAN226
    p.weatherType=r.u8();p.weatherGrade=r.u8();if(p.weatherType>3||(!p.weatherType&&p.weatherGrade))r.valid=false;
    p.pendingBindMs=r.u32();p.pendingBindMask=r.u32();if(p.pendingBindMs>60000)r.valid=false;
    p.raidDifficulty=r.u8();if(p.raidDifficulty>3)r.valid=false;
    p.brewfestRam=r.u8();if(!localValidBrewfestRam(p.brewfestRam))r.valid=false;
    // LAN255 the character's inebriation (Player::SetDrunkValue's PLAYER_BYTES_3, 0..100): the guest's own client
    // announces the drunken state it crosses (SMSG_CROSSED_INEBRIATION_THRESHOLD) from it; the sobering timer stays with
    // the authority.
    p.drunk=r.u8();if(p.drunk>100)r.valid=false;
    // P19 LAN262 the character's channel: kept as its script channel (the guest's presentation shows it); P20 LAN267's
    // PlayerCasts record then moves a slot channel back into the cast slot (projectPublicCast).
    {const uint32_t spell=r.u32();const uint64_t object=r.u64();if(!spell&&object)r.valid=false;p.auraChannelSpell=spell;p.auraChannelTarget=object;}
    p.overrideSpellsId=r.u16();if(p.overrideSpellsId&&p.dead)r.valid=false; // P16 LAN263 (PLAYER_FIELD_BYTES2's uint16)
    } // LAN247 // LAN227 // LAN219, LAN224

// P03/D2: what an owner projects. Save29 state, written with the character in
// exactly the same shape as its timed auras. `generation` is authority-only
// identity of one activation and is never in the payload; a restored emitter is
// handed a fresh one below, so a reloaded activation can never be mistaken for
// a live one. The counter sits above the range LocalGameplay hands out at
// runtime (it allocates from one upwards, per realm), which keeps a restored
// identity distinct from every identity the authority issues afterwards.
std::atomic<uint64_t> restoredAreaAuraGeneration{1ull << 48};
uint64_t nextRestoredAreaAuraGeneration() {
    const auto generation = restoredAreaAuraGeneration.fetch_add(1, std::memory_order_relaxed);
    if (!generation) std::abort(); // Never reissue an identity already handed out.
    return generation;
}
void writeAreaEmitters(Writer& w, const LocalRealmPlayer& p) {
    w.u8(uint8_t(p.areaEmitters.size()));
    for (const auto& e : p.areaEmitters) { w.u32(e.spellId); w.u32(e.mapId); w.u32(e.instanceId); w.u32(e.amount); w.u8(e.effectMask); }
}
bool readAreaEmitters(Reader& r, LocalRealmPlayer& p) {
    const auto count = r.u8(); if (count > kLocalMaxAreaAuraEmitters) return false;
    // Built aside and installed only once the whole list validates, so a
    // malformed row leaves the previous emitters untouched rather than half
    // replaced - the discipline restorePets already applies to the roster.
    std::vector<LocalAreaAuraEmitter> incoming;
    for (unsigned i = 0; i < count; ++i) {
        LocalAreaAuraEmitter e;
        e.spellId = r.u32(); e.mapId = r.u32(); e.instanceId = r.u32(); e.amount = r.u32(); e.effectMask = r.u8();
        e.generation = nextRestoredAreaAuraGeneration();
        incoming.push_back(e);
    }
    if (!r.valid || !validLocalAreaAuraEmitters(incoming)) return false;
    p.areaEmitters = std::move(incoming); return true;
}
// What the owner currently receives. Derived authority state: rebuilt by
// LocalGameplay every reconcile, never written to a save, and present here only
// so the owner's own client can draw the buff. This pair is used by the
// owner-directed progress message alone, which travels host to guest; the
// guest's Position, Command and Hello payloads carry no aura state at all, so
// an applied copy has no route back into the authority.
void writeAreaAuraViews(Writer& w, const LocalRealmPlayer& p) {
    w.u8(uint8_t(p.areaAuras.size()));
    for (const auto& a : p.areaAuras) {
        w.u32(a.spellId); w.u32(a.mapId); w.u32(a.instanceId); w.u64(a.emitterGuid);
        w.u32(a.amount); w.u8(a.effectMask); w.u8(a.effective ? 1 : 0);
    }
}
// 2.40 (LAN109): the owner's gossip page as the authority holds it. The
// option ids alone travel; the guest resolves their texts from the same
// catalog (the content fingerprint guarantees the same gossip packs).
void writeGossip(Writer& w, const LocalRealmPlayer& p) {
    const auto& g = p.gossip;
    w.u64(g.npcGuid); w.u32(g.menuId); w.u32(g.textId); w.u32(g.revision); w.u32(g.offeredQuestId); w.u8(g.questMenu ? 1 : 0);
    const auto count = std::min(g.options.size(), kLocalMaxGossipOptions); w.u8(uint8_t(count));
    for (size_t i = 0; i < count; ++i) { const auto& o = g.options[i]; w.u16(o.id); w.u8(o.icon); w.u8(o.type); w.u32(o.actionMenuId); w.u32(o.boxMoney); }
}
bool readGossip(Reader& r, LocalRealmPlayer& p) {
    LocalGossipState g;
    g.npcGuid = r.u64(); g.menuId = r.u32(); g.textId = r.u32(); g.revision = r.u32(); g.offeredQuestId = r.u32();
    const auto questMenu = r.u8(); if (questMenu > 1) return false; g.questMenu = questMenu != 0;
    const auto count = r.u8(); if (count > kLocalMaxGossipOptions) return false;
    for (unsigned i = 0; i < count; ++i) {
        LocalGossipShownOption o; o.id = r.u16(); o.icon = r.u8(); o.type = r.u8(); o.actionMenuId = r.u32(); o.boxMoney = r.u32();
        if (i && g.options.back().id >= o.id) return false;
        g.options.push_back(o);
    }
    if (!r.valid) return false;
    if (!g.npcGuid) { g.menuId = 0; g.options.clear(); g.questMenu = false; g.offeredQuestId = 0; }
    p.gossip = std::move(g); return true;
}
bool readAreaAuraViews(Reader& r, LocalRealmPlayer& p) {
    const auto count = r.u8(); if (count > kLocalMaxAreaAuraApplications) return false;
    std::vector<LocalAreaAuraApplication> incoming;
    for (unsigned i = 0; i < count; ++i) {
        LocalAreaAuraApplication a;
        a.spellId = r.u32(); a.mapId = r.u32(); a.instanceId = r.u32(); a.emitterGuid = r.u64();
        a.amount = r.u32(); a.effectMask = r.u8();
        const auto effective = r.u8(); if (effective > 1) return false;
        a.effective = effective != 0;
        // emitterGeneration stays zero on a recipient's copy: it identifies an
        // activation inside the authority session and means nothing off it.
        incoming.push_back(a);
    }
    if (!r.valid || !validLocalAreaAuraApplications(incoming)) return false;
    p.areaAuras = std::move(incoming); return true;
}
void writeGameObjectState(Writer& w,const LocalGameObjectState& object) {
    w.u32(object.id);w.u32(object.revision);w.u8(object.status);w.u32(object.remainingMs);
}
LocalGameObjectState readGameObjectState(Reader& r) {
    LocalGameObjectState object;
    object.id=r.u32();object.revision=r.u32();object.status=r.u8();object.remainingMs=r.u32();
    return object;
}
void writeWorldEventState(Writer& w,const LocalWorldEventState& event) {
    w.u32(event.id);w.u32(event.revision);w.u32(event.remainingMs);w.u32(event.cycle);
    w.u8(uint8_t((event.enabled?1:0)|(event.active?2:0)));
}
LocalWorldEventState readWorldEventState(Reader& r) {
    LocalWorldEventState event;
    event.id=r.u32();event.revision=r.u32();event.remainingMs=r.u32();event.cycle=r.u32();
    const auto flags=r.u8();if(flags&~3u)r.valid=false;
    event.enabled=(flags&1u)!=0;event.active=(flags&2u)!=0;
    return event;
}
void writePendingScriptKill(Writer& w,const LocalPendingScriptKill& kill) {
    w.u64(kill.playerGuid);w.u32(kill.npcEntry);w.u64(kill.xp);w.u32(kill.count);
}
LocalPendingScriptKill readPendingScriptKill(Reader& r) {
    LocalPendingScriptKill kill;
    kill.playerGuid=r.u64();kill.npcEntry=r.u32();kill.xp=r.u64();kill.count=r.u32();
    return kill;
}
// Player::SendRaidInfo's rows: every instance save the player is permanently bound to.
std::vector<LocalInstanceLockView> localInstanceLockViews(const std::vector<LocalInstanceState>& instances,uint64_t guid) {
    std::vector<LocalInstanceLockView> out;
    for(const auto& instance:instances) {
        if(!instance.resetDay||std::find(instance.permanentPlayers.begin(),instance.permanentPlayers.end(),guid)==instance.permanentPlayers.end())continue;
        out.push_back({instance.mapId,instance.resetDay,instance.difficulty,
            std::find(instance.extendedPlayers.begin(),instance.extendedPlayers.end(),guid)!=instance.extendedPlayers.end()});
        if(out.size()>=32)break;
    }
    return out;
}
// P20 LAN267 the owner's logout (HandleLogoutRequestOpcode / HandleLogoutCancelOpcode / ShouldLogOut): serial, phase,
// LogoutResult and flags. The twenty seconds are counted by the client from LogoutResponse, as the reference client does.
void writeLogout(Writer& w, const LocalRealmPlayer& p) {
    w.u32(p.logoutSerial); w.u8(p.logoutPhase); w.u8(p.logoutResult); w.u8(p.logoutFlags);
}
bool readLogout(Reader& r, LocalRealmPlayer& p) {
    p.logoutSerial = r.u32(); p.logoutPhase = r.u8(); p.logoutResult = r.u8(); p.logoutFlags = r.u8();
    if (!r.valid || p.logoutPhase > kLocalLogoutCancelled || p.logoutResult > 3 || p.logoutFlags > 3 ||
        (p.logoutPhase && !p.logoutSerial) || (p.logoutResult != 0) != (p.logoutPhase == kLocalLogoutRefused) ||
        ((p.logoutFlags & kLocalLogoutHeld) && p.logoutPhase != kLocalLogoutCounting) ||
        ((p.logoutFlags & kLocalLogoutInstant) && p.logoutPhase != kLocalLogoutComplete && p.logoutPhase != kLocalLogoutRefused)) return false;
    p.logoutStartedAt = 0;
    return true;
}
// P20 LAN272 what the guest's quest-giver markers read beside the quest log (localQuestMarkerStatus's localQuestChainSatisfied):
// the spawn mode of the owner's map (CONDITION_SPAWNMASK, Map::GetSpawnMode, 0..3) and, of the repeatable quests rewarded
// once (Save108, m_RewardedQuests), the ones a chain gate's RewardedRepeatable condition names (`gated`, the guest's own
// content - fingerprint-checked at the join - names the same). CONDITION_AREAID's area needs no byte: the authority's
// region pass copies it from the guest's own ReportArea, which the guest keeps (LocalRealm::setLocalArea).
constexpr size_t kMaxMarkerRepeatables = 64;
void writeMarkerState(Writer& w, const LocalRealmPlayer& p, const std::vector<uint32_t>& gated) {
    w.u8(uint8_t(std::min<uint8_t>(p.mapSpawnMode, 3)));
    std::vector<uint32_t> shown;
    for (const auto quest : p.rewardedRepeatableQuests)
        if (shown.size() < kMaxMarkerRepeatables && std::binary_search(gated.begin(), gated.end(), quest)) shown.push_back(quest);
    w.u8(uint8_t(shown.size()));
    for (const auto quest : shown) w.u32(quest);
}
bool readMarkerState(Reader& r, LocalRealmPlayer& p, const std::vector<uint32_t>& gated) {
    p.mapSpawnMode = r.u8(); const auto n = r.u8();
    if (!r.valid || p.mapSpawnMode > 3 || n > kMaxMarkerRepeatables || n > gated.size()) return false;
    p.rewardedRepeatableQuests.clear();
    for (unsigned k = 0; k < n; ++k) {
        const auto quest = r.u32();
        if (!r.valid || !std::binary_search(gated.begin(), gated.end(), quest) ||
            (!p.rewardedRepeatableQuests.empty() && quest <= p.rewardedRepeatableQuests.back())) return false;
        p.rewardedRepeatableQuests.push_back(quest);
    }
    return true;
}
// P20 LAN268 the owner's kill notices (SMSG_PVP_CREDIT / SMSG_PARTYKILLLOG): the log's serial and its records, oldest first.
bool newer(uint32_t value, uint32_t previous);
void writeKillLog(Writer& w, const LocalRealmPlayer& p) {
    w.u32(p.killLogSerial);
    const auto n = std::count_if(p.killLog.begin(), p.killLog.end(), [](const LocalKillRecord& k) { return k.serial != 0; });
    w.u8(uint8_t(n));
    for (const auto& k : p.killLog) if (k.serial) { w.u32(k.serial); w.u8(k.kind); w.u32(k.honor); w.u32(k.rank); w.u64(k.killer); w.u64(k.victim); }
}
bool readKillLog(Reader& r, LocalRealmPlayer& p) {
    p.killLog = {}; p.killLogSerial = r.u32(); const auto n = r.u8();
    if (!r.valid || n > kLocalKillLogSize || (n && !p.killLogSerial)) return false;
    uint32_t last = 0;
    for (size_t i = kLocalKillLogSize - n; i < kLocalKillLogSize; ++i) {
        auto& k = p.killLog[i]; k.serial = r.u32(); k.kind = r.u8(); k.honor = r.u32(); k.rank = r.u32(); k.killer = r.u64(); k.victim = r.u64();
        // Serials rise to the log's; a credit names no killer (the owner earned it), a party kill no honour.
        if (!r.valid || !k.serial || (last && !newer(k.serial, last)) || newer(k.serial, p.killLogSerial) || k.rank > 255 ||
            (k.kind == kLocalKillPvpCredit ? k.killer != 0 : k.kind != kLocalKillPartyKill || !k.killer || !k.victim ||
             k.killer == k.victim || k.honor || k.rank)) return false;
        last = k.serial;
    }
    return true;
}
void writeProgress(Writer& w, const LocalRealmPlayer& p, uint8_t version = SaveVersion, bool forSave = false) {
    writeVitals(w, p, version); w.u32(p.xp); w.u32(p.xpToLevel); w.u32(p.money); w.u8(p.level);
    w.u8(p.gameplayInitialized ? 1 : 0);
    w.u8(uint8_t(p.inventory.size()));
    for (const auto& item : p.inventory) { w.u32(item.itemId); w.u16(item.count); if(version>=33)writeItemInstance(w,item.instance,version>=107); }
    w.u8(uint8_t(p.quests.size()));
    for (const auto& q : p.quests) {
        w.u32(q.id); w.u8(uint8_t(q.status)); w.u8(uint8_t(q.progress.size()));
        for (auto count : q.progress) w.u16(count);
    }
    w.u8(uint8_t(p.knownSpells.size())); for (auto id : p.knownSpells) w.u32(id);
    w.u8(uint8_t(std::count_if(p.cooldowns.begin(),p.cooldowns.end(),[&](const auto& cd){return !forSave||!cd.infinite;})));
    for (const auto& cd : p.cooldowns) {
        if(forSave&&cd.infinite)continue;
        w.u32(cd.spellId); w.u32(cd.remainingMs|(version>=66&&cd.infinite?0x80000000u:0u));
    }
    w.u8(p.hasInstanceReturn ? 1 : 0); w.u32(p.returnMapId); w.u32(p.returnInstanceId);
    w.f32(p.returnX); w.f32(p.returnY); w.f32(p.returnZ); w.f32(p.returnOrientation);
    // Save version 7 / wire version 10.
    w.u8(uint8_t(p.professions.size()));
    for (const auto& skill : p.professions) { w.u16(skill.skillId); w.u16(skill.current); w.u16(skill.max); }
    // Save35 widens the learned-recipe count from u8 to u16. Production always
    // writes the wide form; the narrow branch exists only for migration tests
    // and old save-layout fixtures. LAN90 uses the same owner-progress codec.
    if(version>=35) w.u16(uint16_t(p.knownRecipes.size()));
    else w.u8(uint8_t(p.knownRecipes.size()));
    for (auto spellId : p.knownRecipes) w.u32(spellId);
    w.u8(p.hasHome ? 1 : 0); w.u32(p.homeMapId);
    w.f32(p.homeX); w.f32(p.homeY); w.f32(p.homeZ); w.f32(p.homeOrientation);
    w.f32(p.hearthCooldown);
    w.u32(p.transportEntry); w.f32(p.transportOffsetX); w.f32(p.transportOffsetY);
    w.f32(p.transportOffsetZ); w.f32(p.transportLastYaw);
    for(const auto remaining:p.runeCooldownMs) w.u16(remaining);
    if (version >= 12) {
        for (const auto& slot : p.bank) { w.u32(slot.itemId); w.u16(slot.count); if(version>=33)writeItemInstance(w,slot.instance,version>=107&&slot.itemId); } // P13 an empty slot carries no extension
        for (const auto& skill : p.professions) w.u16(skill.progress);
    }
    if(version>=15){const auto slots=localInventoryLayout(p);for(size_t i=0;i<p.inventory.size();++i)w.u8(slots[i]);}
    if(version>=89){ // 4.1004 the bag slots and the stacks a system letter still owes
        for(const auto& bag:p.bags){w.u32(bag.itemId);if(bag.itemId){w.u16(bag.count);writeItemInstance(w,bag.instance,version>=107);}}
        w.u8(uint8_t(std::min<size_t>(p.pendingSystemMail.size(),48)));
        for(size_t i=0;i<p.pendingSystemMail.size()&&i<48;++i){const auto& s=p.pendingSystemMail[i];w.u32(s.itemId);w.u16(s.count);writeItemInstance(w,s.instance,version>=107);}
    }
    if(version>=90){ // 4.1006 the bank's bought bag slots, their bags and the stacks in them
        w.u8(p.bankBagSlots);
        for(const auto& bag:p.bankBags){w.u32(bag.itemId);if(bag.itemId){w.u16(bag.count);writeItemInstance(w,bag.instance,version>=107);}}
        w.u16(uint16_t(std::count_if(p.bankBagItems.begin(),p.bankBagItems.end(),[](const auto& s){return s.itemId!=0;})));
        for(size_t i=0;i<p.bankBagItems.size();++i)if(const auto& s=p.bankBagItems[i];s.itemId){w.u8(uint8_t(i));w.u32(s.itemId);w.u16(s.count);writeItemInstance(w,s.instance,version>=107);}
    }
    if(version>=91){w.u32(p.resetTalentsCost);w.u32(p.resetTalentsTime);} // 4.1008
    // the rest bonus; a save also records its time and whether the character rests (Player::SaveToDB).
    if(version>=92){w.f32(p.restBonus);w.u32(forSave?uint32_t(std::time(nullptr)):0u);w.u8(p.restFlags?1:0);}
    if(version>=16){
        w.u16(p.migrateLegacyRiding?65535:p.ridingSkill);w.u16(uint16_t(p.knownTaxiNodes.size()));for(auto id:p.knownTaxiNodes)w.u32(id);
        w.u8(p.flight.active?1:0);
        if(p.flight.active){const auto& f=p.flight;w.u32(f.pathId);w.u32(f.destinationNode);w.f32(f.travelled);w.f32(f.totalLength);w.f32(f.speed);
            w.u32(f.originMap);w.f32(f.originX);w.f32(f.originY);w.f32(f.originZ);w.f32(f.originOrientation);
            // Player::m_taxi's destination tail (characters.taxi_path) and each leg's price.
            if(version>=kSaveTaxiLegsVersion){w.u8(uint8_t(std::min(f.nextPaths.size(),kLocalMaxTaxiLegs)));
                for(size_t i=0;i<f.nextPaths.size()&&i<kLocalMaxTaxiLegs;++i){w.u32(f.nextPaths[i]);w.u32(i<f.nextCosts.size()?f.nextCosts[i]:0u);}}}
    }
    if(version>=74)w.u8(p.coldWeatherFlying?1:0); // 4.373
    if(version>=75){w.u32(p.playedTotal);w.u32(p.playedLevel);w.u8(p.playedLevelOf);} // 4.859
    if(version>=18){w.u8(uint8_t(p.statAuras.size()));for(const auto& a:p.statAuras){w.u32(a.spellId);w.u32(a.remainingMs);w.u32(a.mapId);w.u32(a.instanceId);if(version>=19){w.u64(a.casterGuid);w.u32(a.absorbRemaining);}if(version>=20)w.u8(a.stacks);if(version>=21){w.u8(a.procCharges);w.u32(a.procCooldownMs);w.u32(a.manaRegenRemainder);}if(version>=23){w.u8(a.hasProcAmountSnapshot?1:0);w.u32(a.procAmountSnapshot);}if(version>=26)w.u32(a.buffArmorSnapshot);if(version>=27)w.u16(a.reflectChanceBasisPointsSnapshot);if(version>=53){w.u8(a.casterLevel);w.u16(a.effectModPct);}if(version>=55){w.u8(a.hasRuneAuraSnapshot?1:0);for(const auto count:a.runeAuraCounts)w.u8(count);w.u32(version>=56||a.hasRuneAuraSnapshot?a.applicationDurationMs:0);}if(version>=72)w.u16(a.effectModFlat);if(version>=73)w.u32(a.transformDisplayId);}}
    if(version>=17){w.u8(uint8_t(p.talents.size()));for(auto [id,rank]:p.talents){w.u32(id);w.u8(rank);}}
    if(version>=22){
        w.u8(p.migrateLegacyCooldowns?1:0);
        w.u8(uint8_t(std::count_if(p.categoryCooldowns.begin(),p.categoryCooldowns.end(),[&](const auto& cd){return !forSave||!cd.infinite;})));
        for(const auto& a:p.categoryCooldowns){
            if(forSave&&a.infinite)continue;
            w.u32(a.category);w.u32(a.family);w.u32(a.remainingMs);
            if(version>=66)w.u32(a.originSpellId|(uint32_t(a.arenaClearPolicy)<<29)|(a.infinite?0x80000000u:0u));
            else if(version>=65)w.u32(a.originSpellId);
        }
    }
    if(version>=24){w.u32(p.manaRegenDelayMs);w.u32(p.resourceRegenRemainder);}
    if(version>=25){w.u32(p.formSpellId);w.u32(p.druidMana);w.u32(p.druidManaRemainder);}
    // Save29. Appended, so every offset a save 1-28 reader already knows is
    // unchanged and such a file simply has no emitter block to read.
    if(version>=29)writeAreaEmitters(w,p);
    if(version>=32)writeDeathState(w,p);
    if(version>=34){
        w.u8(uint8_t(p.reputations.size()));
        for(const auto& rep:p.reputations){w.u32(rep.factionId);w.u32(uint32_t(rep.standing));if(version>=88){w.u16(rep.flags);w.u8(rep.flagsKnown?1:0);}} // 4.1001 Save88
    }
    if(version>=36){
        w.u32(p.phaseMask);w.u8(uint8_t(p.scriptStates.size()));
        for(const auto& state:p.scriptStates){w.u32(state.scriptId);w.u32(uint32_t(state.value));}
    }
    if(version>=37){
        w.u8(uint8_t(p.scriptTimers.size()));
        for(const auto& timer:p.scriptTimers){w.u32(timer.timerId);w.u32(timer.remainingMs);}
    }
    if(version>=38)w.u32(p.vehicleGuid?p.vehicleId:p.vehicleRecoveryId);
    if(version>=39) {
        w.u8(uint8_t(p.scriptAreaIds.size()));for(auto id:p.scriptAreaIds)w.u32(id);
        w.u32(p.scriptAreaInstanceId);
    }
    if(version>=40){const auto& e=p.escort;w.u32(e.routeId);w.u32(e.nextPoint);w.u32(e.waitMs);w.u32(e.remainingMs);w.f32(e.x);w.f32(e.y);w.f32(e.z);}
    if(version>=41)w.u32(p.escort.guideHealth);
    // Save47 / LAN112: Dual Talent Specialization and glyph sockets.
    if(version>=47){
        w.u8(p.talentGroupCount);w.u8(p.activeTalentGroup);
        w.u8(uint8_t(p.inactiveTalents.size()));for(auto [id,rank]:p.inactiveTalents){w.u32(id);w.u8(rank);}
        w.u8(uint8_t(p.inactiveTalentSpells.size()));for(auto id:p.inactiveTalentSpells)w.u32(id);
        for(auto glyph:p.glyphs)w.u16(glyph);
        for(auto glyph:p.inactiveGlyphs)w.u16(glyph);
    }
    if(version>=57)w.u32(p.honorPoints);
    if(version>=61)w.u32(p.arenaPoints);
    if(version>=kSaveAuctionHouseVersion)w.u64(p.knownCurrencies|localHeldCurrencies(p)); // 4.1887
    if(version>=kSaveAtLoginVersion)w.u16(p.atLoginFlags); // 4.1905
}
// Save76: the character_achievement and character_achievement_progress rows (each sorted by its id).
void writeAchievements(Writer& w, const LocalRealmPlayer& p) {
    w.u16(uint16_t(p.achievementsEarned.size()));
    for (const auto& e : p.achievementsEarned) { w.u32(e.achievement); w.u32(e.date); }
    w.u16(uint16_t(p.achievementProgress.size()));
    for (const auto& c : p.achievementProgress) { w.u32(c.criteria); w.u32(c.counter); w.u32(c.date); }
}
bool readAchievements(Reader& r, LocalRealmPlayer& p) {
    p.achievementsEarned.clear(); p.achievementProgress.clear();
    const auto earned = r.u16(); if (earned > std::size(kLocalAchievements)) return false;
    for (unsigned i = 0; i < earned; ++i) {
        LocalAchievementEarned e; e.achievement = r.u32(); e.date = r.u32();
        if (!localAchievement(e.achievement) || (!p.achievementsEarned.empty() && p.achievementsEarned.back().achievement >= e.achievement)) return false;
        p.achievementsEarned.push_back(e);
    }
    const auto progress = r.u16(); if (progress > std::size(kLocalAchievementCriteria)) return false;
    for (unsigned i = 0; i < progress; ++i) {
        LocalAchievementProgress c; c.criteria = r.u32(); c.counter = r.u32(); c.date = r.u32();
        if (!c.criteria || (!p.achievementProgress.empty() && p.achievementProgress.back().criteria >= c.criteria)) return false;
        p.achievementProgress.push_back(c);
    }
    return r.valid;
}
// Save77: the characters table's exploredZones (the nonzero words of PLAYER_EXPLORED_ZONES).
void writeExploredZones(Writer& w, const LocalRealmPlayer& p) {
    w.u8(uint8_t(std::count_if(p.exploredZones.begin(), p.exploredZones.end(), [](uint32_t v) { return v != 0; })));
    for (size_t i = 0; i < p.exploredZones.size(); ++i) if (p.exploredZones[i]) { w.u8(uint8_t(i)); w.u32(p.exploredZones[i]); }
}
bool readExploredZones(Reader& r, LocalRealmPlayer& p) {
    p.exploredZones = {};
    const auto count = r.u8(); if (count > p.exploredZones.size()) return false;
    for (unsigned i = 0; i < count; ++i) {
        const auto index = r.u8(); const auto value = r.u32();
        if (index >= p.exploredZones.size() || !value || p.exploredZones[index]) return false;
        p.exploredZones[index] = value;
    }
    return r.valid;
}
// CharSections indices retain their full uint8 domain; only the model selector
// is a boolean. Asset-specific option ranges are resolved by the character UI.
void writeAppearance(Writer& w, const LocalRealmPlayer& p) {
    w.u8(p.skin); w.u8(p.face); w.u8(p.hairStyle); w.u8(p.hairColor); w.u8(p.facialHair);
    w.u8(p.useFemaleModel ? 1 : 0);
}
bool readAppearance(Reader& r, LocalRealmPlayer& p) {
    p.skin = r.u8(); p.face = r.u8(); p.hairStyle = r.u8(); p.hairColor = r.u8(); p.facialHair = r.u8();
    const auto female = r.u8(); if (female > 1) return false;
    p.useFemaleModel = female != 0;
    return r.valid;
}
bool readProgress(Reader& r, LocalRealmPlayer& p, uint8_t version = SaveVersion) {
    // Save54 and older never carry current types. Network owner projection
    // supplies them separately immediately after this common saved payload.
    p.runeTypes=kLocalBaseRuneTypes;
    p.runeOwners={};
    readVitals(r, p, version); p.xp = r.u32(); p.xpToLevel = r.u32(); p.money = r.u32(); p.level = r.u8();
    const auto initialized = r.u8(); p.gameplayInitialized = initialized != 0;
    if (initialized > 1 || p.xp > 1000000000 || !p.xpToLevel || p.xpToLevel > 1000000 || p.money > 1000000000 || !p.level || p.level > 80) return false;
    uint8_t count = r.u8(); if (count > LocalGameplay::MaxInventory) return false;
    p.inventory.clear();
    for (unsigned i = 0; i < count; ++i) {
        LocalItemStack s; s.itemId = r.u32(); s.count = r.u16(); if(version>=33)s.instance=readItemInstance(r,version>=107);
        if (!s.itemId || !s.count || !validLocalItemInstance(s)) return false;
        p.inventory.push_back(s);
    }
    count = r.u8(); if (count > LocalGameplay::MaxQuests) return false; p.quests.clear();
    std::vector<uint32_t> questIds;
    for (unsigned i = 0; i < count; ++i) {
        LocalQuestProgress q; q.id = r.u32(); const auto status = r.u8(); q.status = LocalQuestStatus(status);
        const auto objectives = r.u8(); if (!q.id || (status > (version < 5 ? 2 : 1) && !(version >= 95 && status == 3)) || objectives > kLocalMaxQuestObjectives) return false; // 4.1025 Failed; 4.1565 eleven objectives (was 4)
        if (std::find(questIds.begin(), questIds.end(), q.id) != questIds.end()) return false;
        questIds.push_back(q.id);
        for (unsigned o = 0; o < objectives; ++o) q.progress.push_back(r.u16());
        if (q.status == LocalQuestStatus::Rewarded) p.completedQuestIds.push_back(q.id);
        else p.quests.push_back(std::move(q));
    }
    if (version < 5) std::sort(p.completedQuestIds.begin(), p.completedQuestIds.end());
    count = r.u8(); if (count > LocalGameplay::MaxSpells) return false; p.knownSpells.clear();
    for (unsigned i = 0; i < count; ++i) {
        const auto id = r.u32(); if (!id || std::find(p.knownSpells.begin(), p.knownSpells.end(), id) != p.knownSpells.end()) return false;
        p.knownSpells.push_back(id);
    }
    count = r.u8(); if (count > LocalGameplay::MaxCooldowns) return false; p.cooldowns.clear();
    for (unsigned i = 0; i < count; ++i) {
        LocalCooldown cd; cd.spellId = r.u32(); cd.remainingMs = r.u32();
        if(version>=66){cd.infinite=(cd.remainingMs&0x80000000u)!=0;cd.remainingMs&=0x7fffffffu;}
        cd.maxDurationMs=cd.remainingMs;
        if (cd.remainingMs > kLocalMaxItemCooldownMs || // 4.1894 an item's recovery up to 24 h (local_item_use_spells.hpp)
            (std::find(p.knownSpells.begin(), p.knownSpells.end(), cd.spellId) == p.knownSpells.end() &&
             !localCatalogItemCooldownSpell(cd.spellId))) return false;
        for (const auto& other : p.cooldowns) if (other.spellId == cd.spellId) return false;
        p.cooldowns.push_back(cd);
    }
    if (version >= 3) {
        const auto hasReturn = r.u8(); p.hasInstanceReturn = hasReturn != 0;
        p.returnMapId = r.u32(); p.returnInstanceId = r.u32();
        p.returnX = r.f32(); p.returnY = r.f32(); p.returnZ = r.f32(); p.returnOrientation = r.f32();
        if (hasReturn > 1 || p.returnInstanceId > 65535 || !validPosition(p.returnMapId, p.returnX, p.returnY, p.returnZ, p.returnOrientation)) return false;
    }
    if (version >= 7) {
        count = r.u8(); if (count > LocalGameplay::MaxProfessions) return false;
        p.professions.clear();
        for (unsigned i = 0; i < count; ++i) {
            LocalProfessionSkill skill; skill.skillId = r.u16(); skill.current = r.u16(); skill.max = r.u16();
            // Bounds only; whether the cap is a rank this realm ever sold is
            // LocalGameplay::validatePlayer's question, because it owns the
            // rank ladder and this reader must not duplicate it.
            if (!skill.skillId || !skill.current || skill.current > skill.max || skill.max > 450) return false;
            for (const auto& other : p.professions) if (other.skillId == skill.skillId) return false;
            p.professions.push_back(skill);
        }
        const uint16_t recipeCount = version>=35 ? r.u16() : r.u8();
        if (recipeCount > LocalGameplay::MaxRecipes) return false;
        p.knownRecipes.clear(); p.knownRecipes.reserve(recipeCount);
        for (unsigned i = 0; i < recipeCount; ++i) {
            const auto spellId = r.u32();
            if (!spellId || std::find(p.knownRecipes.begin(), p.knownRecipes.end(), spellId) !=
                            p.knownRecipes.end()) return false;
            p.knownRecipes.push_back(spellId);
        }
        const auto hasHome = r.u8(); p.hasHome = hasHome != 0;
        p.homeMapId = r.u32(); p.homeX = r.f32(); p.homeY = r.f32(); p.homeZ = r.f32();
        p.homeOrientation = r.f32(); p.hearthCooldown = r.f32();
        if (hasHome > 1 || (p.hasHome && !validPosition(p.homeMapId, p.homeX, p.homeY, p.homeZ, p.homeOrientation)) ||
            !std::isfinite(p.hearthCooldown) || p.hearthCooldown < 0 ||
            p.hearthCooldown > LocalGameplay::HearthCooldownSeconds) return false;
    }
    if (version >= 8) {
        p.transportEntry = r.u32(); p.transportOffsetX = r.f32(); p.transportOffsetY = r.f32();
        p.transportOffsetZ = r.f32(); p.transportLastYaw = r.f32();
        if (!std::isfinite(p.transportOffsetX) || !std::isfinite(p.transportOffsetY) ||
            !std::isfinite(p.transportOffsetZ) || !std::isfinite(p.transportLastYaw) ||
            std::abs(p.transportOffsetX) > 100 || std::abs(p.transportOffsetY) > 100 ||
            std::abs(p.transportOffsetZ) > 100) return false;
    }
    if (version >= 9) {
        for(auto& remaining:p.runeCooldownMs) remaining=r.u16();
        if(!validLocalRunes(p.runeCooldownMs)) return false;
    } else p.runeCooldownMs.fill(0);
    p.bank.fill({});
    if (version >= 12) {
        for (auto& slot : p.bank) {
            slot.itemId = r.u32(); slot.count = r.u16(); if(version>=33)slot.instance=readItemInstance(r,version>=107&&slot.itemId);
            if (!validLocalItemInstance(slot)) return false;
        }
        for (auto& skill : p.professions) { skill.progress = r.u16(); if (skill.progress >= 1000) return false; }
    }
    p.bags={};p.pendingSystemMail.clear();
    if(version>=15)for(auto& item:p.inventory)item.bagSlot=r.u8();
    if(version>=89) { // 4.1004
        for(auto& bag:p.bags){bag.itemId=r.u32();if(bag.itemId){bag.count=r.u16();bag.instance=readItemInstance(r,version>=107);if(bag.count!=1||!localBagItem(bag.itemId))return false;}}
        const auto pending=r.u8();if(pending>48)return false;
        for(unsigned i=0;i<pending;++i){LocalItemStack s;s.itemId=r.u32();s.count=r.u16();s.instance=readItemInstance(r,version>=107);
            if(!s.itemId||!s.count||!validLocalItemInstance(s))return false;p.pendingSystemMail.push_back(s);}
    }
    p.bankBagSlots=0;p.bankBags={};p.bankBagItems={};
    if(version>=90) { // 4.1006
        p.bankBagSlots=r.u8();if(p.bankBagSlots>kLocalBankBagCount)return false;
        for(auto& bag:p.bankBags){bag.itemId=r.u32();if(bag.itemId){bag.count=r.u16();bag.instance=readItemInstance(r,version>=107);if(bag.count!=1||!localBagItem(bag.itemId))return false;}}
        const auto items=r.u16();if(items>p.bankBagItems.size())return false;
        for(unsigned k=0,last=0;k<items;++k){const auto index=r.u8();LocalItemStack s;s.itemId=r.u32();s.count=r.u16();s.instance=readItemInstance(r,version>=107);
            if(!r.valid||index>=p.bankBagItems.size()||(k&&index<=last)||!s.itemId||!s.count||!validLocalItemInstance(s))return false;
            if(!localBankCellAccepts(p,uint32_t(kLocalBankSlots+1+index),s.itemId))return false;
            p.bankBagItems[index]=s;last=index;}
    }
    p.resetTalentsCost=0;p.resetTalentsTime=0;
    if(version>=91){p.resetTalentsCost=r.u32();p.resetTalentsTime=r.u32();} // 4.1008
    p.restBonus=0;p.logoutTime=0;p.logoutResting=false;
    if(version>=92){p.restBonus=r.f32();p.logoutTime=r.u32();const auto resting=r.u8();if(resting>1||!std::isfinite(p.restBonus)||p.restBonus<0)return false;
        p.logoutResting=resting;if(!p.logoutTime)p.restFlags=resting?p.restFlags|kLocalRestFlagCity:0;} // 4.1016 a guest's copy shows the authority's resting
    // an older save keeps its 24 cells until migrateLegacyBackpack (after the blocks that name stacks by index).
    if(version<15)for(auto& item:p.inventory)item.bagSlot=uint8_t(&item-p.inventory.data());
    if(version>=89 && !validLocalInventoryLayout(p))return false;
    p.flight={};p.knownTaxiNodes.clear();p.ridingSkill=0;p.migrateLegacyRiding=version<16;
    if(version>=16){
        p.ridingSkill=r.u16();if(p.ridingSkill==65535){p.migrateLegacyRiding=true;p.ridingSkill=0;}
        if(!localValidRidingSkill(p.ridingSkill))return false;
        const auto nodes=r.u16();if(nodes>512)return false;
        for(unsigned i=0;i<nodes;++i){const auto id=r.u32();if(!id || id>1000000 || std::find(p.knownTaxiNodes.begin(),p.knownTaxiNodes.end(),id)!=p.knownTaxiNodes.end())return false;p.knownTaxiNodes.push_back(id);}
        const auto active=r.u8();if(active>1)return false;p.flight.active=active;
        if(active){auto& f=p.flight;f.pathId=r.u32();f.destinationNode=r.u32();f.travelled=r.f32();f.totalLength=r.f32();f.speed=r.f32();
            f.originMap=r.u32();f.originX=r.f32();f.originY=r.f32();f.originZ=r.f32();f.originOrientation=r.f32();
            if(version>=kSaveTaxiLegsVersion){const auto legs=r.u8();if(legs>kLocalMaxTaxiLegs)return false; // 4.1487
                for(unsigned i=0;i<legs;++i){const auto path=r.u32(),cost=r.u32();if(!path)return false;f.nextPaths.push_back(path);f.nextCosts.push_back(cost);}}
            if(p.dead || p.instanceId || p.transportEntry || !f.pathId || !f.destinationNode ||
                !std::isfinite(f.travelled) || !std::isfinite(f.totalLength) || !std::isfinite(f.speed) ||
                f.travelled<0 || f.totalLength<=0 || f.totalLength>10000000 || f.travelled>f.totalLength || f.speed!=LocalTravelNetwork::DefaultFlightSpeed ||
                !validPosition(f.originMap,f.originX,f.originY,f.originZ,f.originOrientation))return false;
        }
    }
    p.coldWeatherFlying=false;
    if(version>=74){const auto cwf=r.u8();if(cwf>1||(cwf&&p.ridingSkill<225))return false;p.coldWeatherFlying=cwf;} // 4.373
    p.playedTotal=p.playedLevel=0;p.playedLevelOf=p.level;
    if(version>=75){p.playedTotal=r.u32();p.playedLevel=r.u32();p.playedLevelOf=r.u8();if(p.playedLevel>p.playedTotal)return false;} // 4.859
    p.healingAuras.clear();p.harmfulAuras.clear();
    p.statAuras.clear();
    if(version>=18){const auto count=r.u8();if(count>kLocalMaxStatAuras)return false;
        for(unsigned i=0;i<count;++i){LocalStatAura a;a.spellId=r.u32();a.remainingMs=r.u32();a.mapId=r.u32();a.instanceId=r.u32();if(version>=19){a.casterGuid=r.u64();a.absorbRemaining=r.u32();}if(version>=20)a.stacks=r.u8();if(version>=21){a.procCharges=r.u8();a.procCooldownMs=r.u32();a.manaRegenRemainder=r.u32();}if(version>=23){const auto has=r.u8();if(has>1)return false;a.hasProcAmountSnapshot=has!=0;a.procAmountSnapshot=r.u32();}if(version>=26)a.buffArmorSnapshot=r.u32();if(version>=27)a.reflectChanceBasisPointsSnapshot=r.u16();if(version>=53){a.casterLevel=r.u8();a.effectModPct=r.u16();}if(version>=55){const auto has=r.u8();if(has>1)return false;a.hasRuneAuraSnapshot=has!=0;for(auto& amount:a.runeAuraCounts)amount=r.u8();a.applicationDurationMs=r.u32();if(version==55&&!a.hasRuneAuraSnapshot&&a.applicationDurationMs)return false;}if(version>=72)a.effectModFlat=r.u16();if(version>=73)a.transformDisplayId=r.u32();p.statAuras.push_back(a);}
        if(!validLocalStatAuras(p))return false;
    }
    p.talents.clear();
    if(version>=17){const auto count=r.u8();if(count>71)return false;for(unsigned i=0;i<count;++i){const auto id=r.u32();const auto rank=r.u8();p.talents.emplace_back(id,rank);}if(!validLocalTalents(p))return false;}
    p.categoryCooldowns.clear();p.migrateLegacyCooldowns=version<22;
    if(version>=22){
        const auto legacy=r.u8(),count=r.u8();if(legacy>1||count>kLocalMaxCategoryCooldowns)return false;
        p.migrateLegacyCooldowns=legacy!=0;
        for(unsigned i=0;i<count;++i){
            LocalCategoryCooldown a;a.category=r.u32();a.family=r.u32();a.remainingMs=r.u32();a.maxDurationMs=a.remainingMs;
            if(version>=65)a.originSpellId=r.u32();
            if(version>=66){a.infinite=(a.originSpellId&0x80000000u)!=0;a.arenaClearPolicy=uint8_t((a.originSpellId>>29)&3u);a.originSpellId&=0x1fffffffu;}
            p.categoryCooldowns.push_back(a);
        }
        if(!validLocalCategoryCooldowns(p))return false;
    }
    p.manaRegenDelayMs=0;p.resourceRegenRemainder=0;
    if(version>=24){p.manaRegenDelayMs=r.u32();p.resourceRegenRemainder=r.u32();if(p.manaRegenDelayMs>5000||p.resourceRegenRemainder>=1000)return false;}
    p.formSpellId=p.druidMana=p.druidManaRemainder=0;
    if(version>=25){p.formSpellId=r.u32();p.druidMana=r.u32();p.druidManaRemainder=r.u32();if(!validLocalFormState(p))return false;}
    // A save older than 29 projected no area aura and loads with none. A list
    // this reader refuses fails the whole load, and fails it before touching
    // what the character already had, rather than applying part of it.
    if(version>=29){if(!readAreaEmitters(r,p))return false;}
    else p.areaEmitters.clear();
    if(version>=32){if(!readDeathState(r,p))return false;}else{p.ghost=false;p.corpseValid=false;}
    p.reputations.clear();
    p.migrateLegacyReputation = version < 34;
    p.migrateReputationFlags = version < 88; // 4.1001
    if(version>=34){
        const auto reputationCount=r.u8();if(reputationCount>kLocalMaxReputations)return false;
        p.reputations.reserve(reputationCount);
        for(unsigned i=0;i<reputationCount;++i){
            LocalReputationEntry rep;rep.factionId=r.u32();rep.standing=int32_t(r.u32());
            if(version>=88){rep.flags=r.u16();const auto known=r.u8();if(known>1)return false;rep.flagsKnown=known!=0;} // 4.1001
            p.reputations.push_back(rep);
        }
        if(!validLocalReputations(p))return false;
    }
    p.phaseMask=1;p.scriptStates.clear();p.scriptTimers.clear();
    if(version>=36){
        p.phaseMask=r.u32();const auto scriptCount=r.u8();if(!p.phaseMask||scriptCount>kLocalMaxScriptStates)return false;
        p.scriptStates.reserve(scriptCount);
        for(unsigned i=0;i<scriptCount;++i){LocalScriptState state;state.scriptId=r.u32();state.value=int32_t(r.u32());p.scriptStates.push_back(state);}
        if(!validLocalScriptStates(p.scriptStates))return false;
    }
    if(version>=37){
        const auto timerCount=r.u8();if(timerCount>kLocalMaxScriptTimers)return false;
        p.scriptTimers.reserve(timerCount);
        for(unsigned i=0;i<timerCount;++i){LocalScriptTimer timer;timer.timerId=r.u32();timer.remainingMs=r.u32();p.scriptTimers.push_back(timer);}
        if(!validLocalScriptTimers(p.scriptTimers))return false;
    }
    p.vehicleRecoveryId=version>=38?r.u32():0;
    p.scriptAreaIds.clear();p.scriptAreaInstanceId=0;
    if(version>=39) {
        const auto count=r.u8();if(count>kLocalMaxScriptAreas)return false;
        for(unsigned i=0;i<count;++i)p.scriptAreaIds.push_back(r.u32());
        p.scriptAreaInstanceId=r.u32();
        if(!validLocalScriptAreaIds(p.scriptAreaIds) || p.scriptAreaInstanceId>65535 ||
           (p.scriptAreaIds.empty() && p.scriptAreaInstanceId))return false;
    }
    p.escort={};
    if(version>=40){auto& e=p.escort;e.routeId=r.u32();e.nextPoint=r.u32();e.waitMs=r.u32();e.remainingMs=r.u32();e.x=r.f32();e.y=r.f32();e.z=r.f32();if(version>=41)e.guideHealth=r.u32();if(!validLocalEscortProgress(e))return false;}
    // Save47 / LAN112. An older save has one group, the talents above active,
    // and empty sockets.
    p.talentGroupCount=1;p.activeTalentGroup=0;p.inactiveTalents.clear();p.inactiveTalentSpells.clear();p.glyphs={};p.inactiveGlyphs={};
    if(version>=47){
        p.talentGroupCount=r.u8();p.activeTalentGroup=r.u8();
        const auto talents=r.u8();if(talents>71)return false;
        for(unsigned i=0;i<talents;++i){const auto id=r.u32();const auto rank=r.u8();p.inactiveTalents.emplace_back(id,rank);}
        const auto spells=r.u8();if(spells>kLocalMaxTalentGroupSpells)return false;
        for(unsigned i=0;i<spells;++i)p.inactiveTalentSpells.push_back(r.u32());
        for(auto& glyph:p.glyphs)glyph=r.u16();
        for(auto& glyph:p.inactiveGlyphs)glyph=r.u16();
        if(!r.valid||!validLocalTalentGroups(p))return false;
    }
    p.honorPoints=version>=57?r.u32():0;
    if(p.honorPoints>75000)return false;
    p.arenaPoints=version>=61?r.u32():0;
    if(p.arenaPoints>10000)return false;
    // Save105/LAN258 the known currencies; an older save knows what it holds (Player::AddKnownCurrency's callers).
    p.knownCurrencies=version>=kSaveAuctionHouseVersion?r.u64():localHeldCurrencies(p);
    if(p.knownCurrencies&~kLocalKnownCurrencyMask)return false;
    // the at-login services and AT_LOGIN_RESURRECT.
    p.atLoginFlags=version>=kSaveAtLoginVersion?r.u16():0;
    if(p.atLoginFlags&~(kLocalAtLoginServices|kLocalAtLoginResurrect))return false;
    return r.valid;
}
void writeCharacterAuraViews(Writer& w,const LocalRealmPlayer& p){
    w.u8(uint8_t(p.healingAuras.size()));for(const auto& a:p.healingAuras){w.u32(a.spellId);w.u64(a.casterGuid);w.u32(a.remainingMs);w.u32(a.durationMs);w.u8(a.stacks);}
    // LAN103: creature auras on this character, same row shape; LAN104 adds the
    // resolved armor modifier and slow percentage the guest's own client applies,
    // LAN105 the armor percentage, LAN106 the stun/root the guest's client obeys.
    // LAN107 appends the remaining amounts (attack power, damage done and
    // taken, healing and haste percentages with their school), the
    // break-on-damage flag, then the knockback and the school lockouts.
    w.u8(uint8_t(p.harmfulAuras.size()));for(const auto& a:p.harmfulAuras){w.u32(a.spellId);w.u64(a.casterGuid);w.u32(a.remainingMs);w.u32(a.durationMs);w.u8(a.stacks);w.u32(uint32_t(a.armorModifier));w.u8(a.slowPercent);w.u8(uint8_t(a.armorPercent));w.u8(a.controlKind);
        w.u32(uint32_t(a.attackPower));w.u32(uint32_t(a.damageDoneFlat));w.u32(uint32_t(a.damageTakenFlat));w.u16(uint16_t(a.damageDonePct));w.u16(uint16_t(a.damageTakenPct));w.u16(uint16_t(a.healingPct));w.u16(uint16_t(a.hastePct));w.u8(a.schoolMask);w.u8(a.breakOnDamage?1:0);
        // LAN108
        w.u16(uint16_t(a.castSpeedPct));w.u8(uint8_t(a.hitChancePct));w.u8(uint8_t(a.dodgePct));w.u8(uint8_t(a.parryPct));w.u8(uint8_t(a.blockPct));w.u32(uint32_t(a.resistance));w.u8(a.resistanceSchool);w.u8(uint8_t((a.disarmed?1:0)|(a.disarmedOffHand?2:0)|(a.disarmedRanged?4:0)));
        // LAN111
        for(const auto v:a.statPct)w.u8(uint8_t(v));
        // LAN275 P14 round 6 F1b the second damage-done school
        w.u32(uint32_t(a.damageDoneFlat2));w.u8(a.damageDoneSchool2);for(const auto v:a.baseStatLevel)w.u8(uint8_t(v));}
}
void writeHealingViews(Writer& w,const LocalRealmPlayer& p){
    writeCharacterAuraViews(w,p);
    w.u32(p.knockbackSequence);w.f32(p.knockbackCos);w.f32(p.knockbackSin);w.f32(p.knockbackSpeedXY);w.f32(p.knockbackSpeedZ);
    w.u8(uint8_t(p.schoolLockouts.size()));for(const auto& l:p.schoolLockouts){w.u8(l.schoolMask);w.u32(l.remainingMs);}
    // LAN122: the charge the owning client runs (4.51).
    w.u32(p.chargeSequence);w.f32(p.chargeX);w.f32(p.chargeY);w.f32(p.chargeZ);w.f32(p.chargeSpeed);
}
bool readCharacterAuraViews(Reader& r,LocalRealmPlayer& p){
    const auto count=r.u8();if(count>kLocalMaxHealingAuraViews)return false;
    p.healingAuras.clear();for(unsigned i=0;i<count;++i){LocalHealingAuraView a;a.spellId=r.u32();a.casterGuid=r.u64();a.remainingMs=r.u32();a.durationMs=r.u32();a.stacks=r.u8();p.healingAuras.push_back(a);}
    const auto harmful=r.u8();if(harmful>kLocalMaxHealingAuraViews)return false;
    p.harmfulAuras.clear();for(unsigned i=0;i<harmful;++i){LocalHealingAuraView a;a.spellId=r.u32();a.casterGuid=r.u64();a.remainingMs=r.u32();a.durationMs=r.u32();a.stacks=r.u8();a.armorModifier=int32_t(r.u32());a.slowPercent=r.u8();a.armorPercent=int8_t(r.u8());a.controlKind=r.u8();
        a.attackPower=int32_t(r.u32());a.damageDoneFlat=int32_t(r.u32());a.damageTakenFlat=int32_t(r.u32());a.damageDonePct=int16_t(r.u16());a.damageTakenPct=int16_t(r.u16());a.healingPct=int16_t(r.u16());a.hastePct=int16_t(r.u16());a.schoolMask=r.u8();const auto brk=r.u8();if(brk>1)r.valid=false;a.breakOnDamage=brk!=0;
        a.castSpeedPct=int16_t(r.u16());a.hitChancePct=int8_t(r.u8());a.dodgePct=int8_t(r.u8());a.parryPct=int8_t(r.u8());a.blockPct=int8_t(r.u8());a.resistance=int32_t(r.u32());a.resistanceSchool=r.u8();const auto disarmed=r.u8();if(disarmed>7)r.valid=false;a.disarmed=(disarmed&1)!=0;a.disarmedOffHand=(disarmed&2)!=0;a.disarmedRanged=(disarmed&4)!=0;
        for(auto& v:a.statPct)v=int8_t(r.u8());
        a.damageDoneFlat2=int32_t(r.u32());a.damageDoneSchool2=r.u8();for(auto& v:a.baseStatLevel)v=int8_t(r.u8()); // LAN275
        p.harmfulAuras.push_back(a);}
    LocalRealmPlayer projection;projection.healingAuras=p.healingAuras;projection.harmfulAuras=p.harmfulAuras;
    return r.valid&&validLocalHealingAuraViews(projection)&&validLocalHarmfulAuraViews(projection);
}
bool readHealingViews(Reader& r,LocalRealmPlayer& p){
    if(!readCharacterAuraViews(r,p))return false;
    p.knockbackSequence=r.u32();p.knockbackCos=r.f32();p.knockbackSin=r.f32();p.knockbackSpeedXY=r.f32();p.knockbackSpeedZ=r.f32();
    const auto lockouts=r.u8();if(lockouts>kLocalMaxSchoolLockouts)return false;
    p.schoolLockouts.clear();for(unsigned i=0;i<lockouts;++i){LocalSchoolLockout l;l.schoolMask=r.u8();l.remainingMs=r.u32();p.schoolLockouts.push_back(l);}
    p.chargeSequence=r.u32();p.chargeX=r.f32();p.chargeY=r.f32();p.chargeZ=r.f32();p.chargeSpeed=r.f32();
    if(!std::isfinite(p.chargeX)||!std::isfinite(p.chargeY)||!std::isfinite(p.chargeZ)||!std::isfinite(p.chargeSpeed)||p.chargeSpeed<0||p.chargeSpeed>100)return false;
    return r.valid&&validLocalHealingAuraViews(p)&&validLocalHarmfulAuraViews(p);
}
bool validHistory(const std::vector<uint32_t>& ids) {
    if (ids.size() > LocalGameplay::MaxCompletedQuests) return false;
    uint32_t previous = 0;
    for (auto id : ids) { if (!id || id <= previous) return false; previous = id; }
    return true;
}
// Save46: the daily / weekly quests rewarded in their current period.
void writeTimedQuests(Writer& w, const LocalRealmPlayer& p) {
    w.u8(uint8_t(p.timedQuestRewards.size()));
    for (const auto& done : p.timedQuestRewards) { w.u32(done.questId); w.u8(done.kind); w.u32(done.period); }
}
bool readTimedQuests(Reader& r, LocalRealmPlayer& p) {
    const auto count = r.u8(); if (count > kLocalMaxTimedQuestRewards) return false;
    p.timedQuestRewards.clear();
    for (unsigned i = 0; i < count; ++i) {
        LocalTimedQuestReward done; done.questId = r.u32(); done.kind = r.u8(); done.period = r.u32();
        if (!done.questId || done.kind < 1 || done.kind > 3) return false; // 4.1726 3 monthly
        for (const auto& other : p.timedQuestRewards) if (other.questId == done.questId) return false;
        p.timedQuestRewards.push_back(done);
    }
    return r.valid;
}
// Save69: the time a temporary enchantment keeps on its item (a rogue
// poison's hour, Item::GetEnchantmentDuration) for every carried and banked
// stack holding one - a saved record only; the LAN layout never carries it.
void writeEnchantTimes(Writer& w, const LocalRealmPlayer& p) {
    const auto timed=[](const LocalItemStack& s){return s.itemId&&s.instance.temporaryEnchantId&&s.instance.temporaryEnchantRemainingMs;};
    w.u8(uint8_t(std::count_if(p.inventory.begin(),p.inventory.end(),timed)));
    for (size_t i = 0; i < p.inventory.size(); ++i) if (timed(p.inventory[i])) { w.u8(uint8_t(i)); w.u32(p.inventory[i].instance.temporaryEnchantRemainingMs); }
    w.u8(uint8_t(std::count_if(p.bank.begin(),p.bank.end(),timed)));
    for (size_t i = 0; i < p.bank.size(); ++i) if (timed(p.bank[i])) { w.u8(uint8_t(i)); w.u32(p.bank[i].instance.temporaryEnchantRemainingMs); }
}
bool readEnchantTimes(Reader& r, LocalRealmPlayer& p) {
    const auto read=[&](auto& stacks) {
        const auto count = r.u8(); if (count > stacks.size()) return false;
        for (unsigned k = 0, last = 0; k < count; ++k) {
            const auto index = r.u8(); const auto ms = r.u32();
            if (!r.valid || index >= stacks.size() || (k && index <= last) || !ms || ms > 86400000u) return false;
            auto& s = stacks[index]; if (!s.itemId || !s.instance.temporaryEnchantId) return false;
            s.instance.temporaryEnchantRemainingMs = ms; last = index;
        }
        return true;
    };
    return read(p.inventory) && read(p.bank) && r.valid;
}
// Save70: the spell charges spent on each carried and banked item that
// has used any (Item::GetSpellCharges) - a saved record only.
void writeItemCharges(Writer& w, const LocalRealmPlayer& p) {
    const auto spent=[](const LocalItemStack& s){return s.itemId&&s.instance.spellChargesSpent;};
    w.u8(uint8_t(std::count_if(p.inventory.begin(),p.inventory.end(),spent)));
    for (size_t i = 0; i < p.inventory.size(); ++i) if (spent(p.inventory[i])) { w.u8(uint8_t(i)); w.u8(p.inventory[i].instance.spellChargesSpent); }
    w.u8(uint8_t(std::count_if(p.bank.begin(),p.bank.end(),spent)));
    for (size_t i = 0; i < p.bank.size(); ++i) if (spent(p.bank[i])) { w.u8(uint8_t(i)); w.u8(p.bank[i].instance.spellChargesSpent); }
}
bool readItemCharges(Reader& r, LocalRealmPlayer& p) {
    const auto read=[&](auto& stacks) {
        const auto count = r.u8(); if (count > stacks.size()) return false;
        for (unsigned k = 0, last = 0; k < count; ++k) {
            const auto index = r.u8(); const auto spent = r.u8();
            if (!r.valid || index >= stacks.size() || (k && index <= last) || !spent) return false;
            auto& s = stacks[index]; if (!s.itemId) return false;
            s.instance.spellChargesSpent = spent; last = index;
        }
        return true;
    };
    return read(p.inventory) && read(p.bank) && r.valid;
}
// Save81: the purchase record of each carried and banked refundable item
// (item_refund_instance: paid money, paid extended cost, the buyer; Item's played time).
void writeItemRefunds(Writer& w, const LocalRealmPlayer& p) {
    const auto refundable=[](const LocalItemStack& s){return s.itemId&&s.instance.refundRecipient;};
    const auto write=[&](const auto& stacks) {
        w.u8(uint8_t(std::count_if(stacks.begin(),stacks.end(),refundable)));
        for (size_t i = 0; i < stacks.size(); ++i) if (refundable(stacks[i])) {
            const auto& s = stacks[i].instance;
            w.u8(uint8_t(i)); w.u32(s.refundMoney); w.u32(s.refundExtendedCost); w.u32(s.refundPlayedAt); w.u64(s.refundRecipient);
        }
    };
    write(p.inventory); write(p.bank);
}
bool readItemRefunds(Reader& r, LocalRealmPlayer& p) {
    const auto read=[&](auto& stacks) {
        const auto count = r.u8(); if (count > stacks.size()) return false;
        for (unsigned k = 0, last = 0; k < count; ++k) {
            const auto index = r.u8(); const auto money = r.u32(); const auto cost = r.u32(); const auto played = r.u32(); const auto buyer = r.u64();
            if (!r.valid || index >= stacks.size() || (k && index <= last) || !cost || !buyer || money > 1000000000u) return false;
            auto& s = stacks[index]; if (!s.itemId || s.count != 1) return false;
            s.instance.refundMoney = money; s.instance.refundExtendedCost = cost; s.instance.refundPlayedAt = played; s.instance.refundRecipient = buyer;
            last = index;
        }
        return true;
    };
    return read(p.inventory) && read(p.bank) && r.valid;
}
// Save87: item_soulbound_trade_data of each carried BOP_TRADEABLE item (the allowed looters, the played time).
// Save93: the seconds left on each carried and banked item of limited duration (ITEM_FIELD_DURATION).
void writeItemDurations(Writer& w, const LocalRealmPlayer& p) {
    const auto timed=[](const LocalItemStack& s){return s.itemId&&s.instance.durationLeft;};
    const auto write=[&](const auto& stacks) {
        w.u8(uint8_t(std::count_if(stacks.begin(),stacks.end(),timed)));
        for (size_t i = 0; i < stacks.size(); ++i) if (timed(stacks[i])) { w.u8(uint8_t(i)); w.u32(stacks[i].instance.durationLeft); }
    };
    write(p.inventory); write(p.bank); write(p.bankBagItems);
}
// Save96: the seasonal quests rewarded and their event's run; an older save's seasonal history takes run 0,
// so it opens again with the event's next run.
void writeSeasonalRewards(Writer& w, const LocalRealmPlayer& p) {
    w.u16(uint16_t(std::min<size_t>(p.seasonalRewards.size(), 1024)));
    for (size_t i = 0; i < p.seasonalRewards.size() && i < 1024; ++i) { w.u32(p.seasonalRewards[i].first); w.u32(p.seasonalRewards[i].second); }
}
bool readSeasonalRewards(Reader& r, LocalRealmPlayer& p, uint8_t version) {
    p.seasonalRewards.clear();
    if (version < 96) {
        for (const auto quest : p.completedQuestIds) if (localSeasonalQuestEvent(quest)) p.seasonalRewards.push_back({quest, 0});
        return true;
    }
    const auto n = r.u16(); if (n > 1024) return false;
    for (unsigned k = 0; k < n; ++k) {
        const auto quest = r.u32(), cycle = r.u32();
        if (!r.valid || !quest) return false;
        p.seasonalRewards.push_back({quest, cycle});
    }
    return r.valid;
}
// P15 Save108: the repeatable quests rewarded at least once (Player::SetRewardedQuest of a repeatable: m_RewardedQuests,
// read by SatisfyQuestPreviousQuest alone); sorted, unique, nonzero. An older save has none.
void writeRewardedRepeatableQuests(Writer& w, const LocalRealmPlayer& p) {
    const size_t n = std::min(p.rewardedRepeatableQuests.size(), kLocalMaxRewardedRepeatableQuests);
    w.u16(uint16_t(n));
    for (size_t k = 0; k < n; ++k) w.u32(p.rewardedRepeatableQuests[k]);
}
bool readRewardedRepeatableQuests(Reader& r, LocalRealmPlayer& p, uint8_t version) {
    p.rewardedRepeatableQuests.clear();
    if (version < 108) return true;
    const auto n = r.u16(); if (n > kLocalMaxRewardedRepeatableQuests) return false;
    for (unsigned k = 0; k < n; ++k) {
        const auto quest = r.u32();
        if (!r.valid || !quest || (!p.rewardedRepeatableQuests.empty() && quest <= p.rewardedRepeatableQuests.back())) return false;
        p.rewardedRepeatableQuests.push_back(quest);
    }
    return r.valid;
}
// Save94: the weapon and defense skills below their level maximum.
void writeWeaponSkills(Writer& w, const LocalRealmPlayer& p) {
    w.u8(uint8_t(std::min<size_t>(p.weaponSkills.size(), 32)));
    for (size_t i = 0; i < p.weaponSkills.size() && i < 32; ++i) { w.u16(p.weaponSkills[i].first); w.u16(p.weaponSkills[i].second); }
}
bool readWeaponSkills(Reader& r, LocalRealmPlayer& p) {
    const auto n = r.u8(); if (n > 32) return false;
    p.weaponSkills.clear();
    for (unsigned k = 0; k < n; ++k) {
        const auto skill = r.u16(), value = r.u16();
        if (!r.valid || !skill || !value || value > 400) return false;
        for (const auto& s : p.weaponSkills) if (s.first == skill) return false;
        p.weaponSkills.push_back({skill, value});
    }
    return r.valid;
}
bool readItemDurations(Reader& r, LocalRealmPlayer& p) {
    const auto read=[&](auto& stacks) {
        const auto count = r.u8(); if (count > stacks.size()) return false;
        for (unsigned k = 0, last = 0; k < count; ++k) {
            const auto index = r.u8(); const auto seconds = r.u32();
            if (!r.valid || index >= stacks.size() || (k && index <= last) || !seconds) return false;
            auto& s = stacks[index]; const auto* d = localItemDuration(s.itemId);
            if (!s.itemId || !d || seconds > d->seconds) return false;
            s.instance.durationLeft = seconds; last = index;
        }
        return true;
    };
    return read(p.inventory) && read(p.bank) && read(p.bankBagItems) && r.valid;
}
void writeBopTrades(Writer& w, const LocalRealmPlayer& p) {
    const auto tradeable=[](const LocalItemStack& s){return s.itemId&&!s.instance.bopTradeAllowed.empty();};
    w.u8(uint8_t(std::count_if(p.inventory.begin(),p.inventory.end(),tradeable)));
    for (size_t i = 0; i < p.inventory.size(); ++i) if (tradeable(p.inventory[i])) {
        const auto& s = p.inventory[i].instance;
        w.u8(uint8_t(i)); w.u32(s.bopTradePlayedAt); w.u8(uint8_t(s.bopTradeAllowed.size())); for (const auto guid : s.bopTradeAllowed) w.u64(guid);
    }
}
bool readBopTrades(Reader& r, LocalRealmPlayer& p) {
    const auto count = r.u8(); if (count > p.inventory.size()) return false;
    for (unsigned k = 0, last = 0; k < count; ++k) {
        const auto index = r.u8(); const auto played = r.u32(); const auto looters = r.u8();
        if (!r.valid || index >= p.inventory.size() || (k && index <= last) || looters < 2 || looters > kLocalBopTradeMaxLooters) return false;
        auto& s = p.inventory[index]; if (!s.itemId || s.count != 1) return false;
        s.instance.bopTradePlayedAt = played; s.instance.bopTradeAllowed.clear();
        for (unsigned g = 0; g < looters; ++g) s.instance.bopTradeAllowed.push_back(r.u64());
        last = index;
    }
    return r.valid;
}
// an older save's 24-cell backpack: what lies beyond the 16 backpack cells moves to a free bank slot, else
// into the system letter the realm sends the character (pendingSystemMail).
void migrateLegacyBackpack(LocalRealmPlayer& p) {
    std::vector<LocalItemStack> overflow;
    for(auto it=p.inventory.begin();it!=p.inventory.end();){if(it->bagSlot<16){++it;continue;}overflow.push_back(*it);it=p.inventory.erase(it);}
    for(auto& s:overflow) {
        s.bagSlot=255;
        if(p.inventory.size()<16){p.inventory.push_back(s);continue;}
        auto free=std::find_if(p.bank.begin(),p.bank.end(),[](const auto& b){return !b.itemId;});
        if(free!=p.bank.end())*free=s;else p.pendingSystemMail.push_back(s);
    }
    normalizeLocalInventory(p);
}
bool readHistory(Reader& r, LocalRealmPlayer& p) {
    const auto count = r.u32();
    if (count > LocalGameplay::MaxCompletedQuests || count > (r.size - r.offset) / 4) return false;
    p.completedQuestIds.clear(); p.completedQuestIds.reserve(count);
    for (uint32_t i = 0; i < count; ++i) p.completedQuestIds.push_back(r.u32());
    if (!validHistory(p.completedQuestIds)) return false;
    for (const auto& quest : p.quests)
        if (std::binary_search(p.completedQuestIds.begin(), p.completedQuestIds.end(), quest.id)) return false;
    return r.valid;
}
void writeCast(Writer& w, const LocalRealmPlayer& p) {
    w.u32(p.castingSpellId); w.u64(p.castTarget); w.u32(p.castRemainingMs);
    w.u32(p.castTotalMs); w.u32(p.globalCooldownMs); w.u8(uint8_t(p.castStatus));
    w.u32(p.castRevision); w.u32(p.lastCastSpellId); w.u64(p.lastCastTarget);w.u32(p.mountSpellId);
    w.u32(p.castSequence);w.u32(p.castPushbackMs);
    w.u64(p.comboTarget);w.u8(p.comboPoints);w.u32(p.druidManaCapacity);
    for(const auto& stored:p.meleeViews){const auto v=p.meleeViewPositionRevision==p.positionRevision?stored:LocalMeleeView{};w.u32(v.serial);w.u32(v.spell);w.u32(v.amount);w.u32(v.blocked);
        w.u64(v.source);w.u64(v.target);w.u8(uint8_t(v.outcome));w.u8(v.offHand?1:0);w.u8(v.healing?1:0);
        w.u32(v.resisted);} // LAN 84: appended after every LAN 83 view field.
    w.u8(p.castChanneling?1:0); // LAN 117: the cast in progress is a channel.
}
bool readCast(Reader& r, LocalRealmPlayer& p) {
    p.castingSpellId = r.u32(); p.castTarget = r.u64(); p.castRemainingMs = r.u32();
    p.castTotalMs = r.u32(); p.globalCooldownMs = r.u32(); const auto status = r.u8();
    p.castRevision = r.u32(); p.lastCastSpellId = r.u32(); p.lastCastTarget = r.u64();p.mountSpellId=r.u32();
    p.castSequence=r.u32();p.castPushbackMs=r.u32();
    p.comboTarget=r.u64();p.comboPoints=r.u8();p.druidManaCapacity=r.u32();
    if(p.druidManaCapacity>1000000||(p.classId!=11&&p.druidManaCapacity))return false;
    p.meleeSerial=0;p.meleeViewPositionRevision=p.positionRevision;
    bool populated=false;
    for(auto& v:p.meleeViews){v.serial=r.u32();v.spell=r.u32();v.amount=r.u32();v.blocked=r.u32();
        v.source=r.u64();v.target=r.u64();const auto outcome=r.u8(),off=r.u8(),healing=r.u8();
        v.resisted=r.u32();
        if(!r.valid||outcome>uint8_t(LocalMeleeOutcome::Deflect)||off>1||healing>1||v.amount>1000000||v.blocked>1000000||v.resisted>1000000)return false;
        v.outcome=LocalMeleeOutcome(outcome);v.offHand=off;v.healing=healing;
        if(!v.serial){if(populated||v.spell||v.amount||v.blocked||v.resisted||v.source||v.target||outcome||off||healing)return false;}
        else {if(!v.source||!v.target||(!healing&&v.source==v.target)||(v.source!=p.guid&&v.target!=p.guid&&(!p.vehicleGuid || (v.source!=p.vehicleGuid && v.target!=p.vehicleGuid)))||
                 (populated&&int32_t(v.serial-p.meleeSerial)<=0))return false;
            // Every damage-nullifying outcome carries no amount and no block.
            if(localOutcomeNullifiesDamage(LocalMeleeOutcome(outcome))&&(v.amount||v.blocked))return false;
            if(healing&&(!v.spell||off||v.blocked||(outcome!=uint8_t(LocalMeleeOutcome::Hit)&&outcome!=uint8_t(LocalMeleeOutcome::Critical))))return false;
            // A resisted amount rides a landed hit (HITINFO_PARTIAL_RESIST on
            // Hit or Critical) or the full-resist outcome itself; a heal, a
            // miss, an immune or a deflected cast never carries one.
            if(v.resisted&&(healing||!v.spell||(outcome!=uint8_t(LocalMeleeOutcome::Hit)&&outcome!=uint8_t(LocalMeleeOutcome::Critical)&&
                                                 outcome!=uint8_t(LocalMeleeOutcome::Resist))))return false;
            p.meleeSerial=v.serial;populated=true;}
    }
    const auto channeling=r.u8();p.castChanneling=channeling==1;
    if(channeling>1||(p.castChanneling&&(!p.castingSpellId||status!=uint8_t(LocalCastStatus::Casting))))return false;
    p.castStatus = LocalCastStatus(status);
    return r.valid && validLocalComboView(p) && status <= uint8_t(LocalCastStatus::Failed) &&
           (p.castRevision ? p.lastCastSpellId != 0 : !p.lastCastSpellId && !p.lastCastTarget) &&
           p.castTotalMs <= 3600000 && p.castRemainingMs <= p.castTotalMs && p.globalCooldownMs <= 3600000 &&
           p.castPushbackMs<=(p.castChanneling?600000u:1000u) && // 3.53 a channel's delay is a quarter of it, twice
           (p.castStatus == LocalCastStatus::Casting ?
            (p.castingSpellId && p.castRemainingMs && p.castSequence) :
            (!p.castingSpellId && !p.castTarget && !p.castRemainingMs && !p.castTotalMs && !p.castPushbackMs));
}
// P20 LAN267 the public half of another character's cast, what the reference broadcasts to the caster's set:
// Spell::SendSpellStart (SMSG_SPELL_START: spell, target, cast time), Spell::SendChannelStart (MSG_CHANNEL_START: spell,
// duration; the channel object stays in the network vitals), Spell::Delayed / DelayedChannel (SMSG_SPELL_DELAYED /
// MSG_CHANNEL_UPDATE: the pushback), Spell::SendSpellGo (SMSG_SPELL_GO: one successful cast - castRevision with its spell
// and target) and Spell::SendInterrupted (SMSG_SPELL_FAILURE / SMSG_SPELL_FAILED_OTHER: the Interrupted / Failed status).
// The owner's own cast keeps its private Progress block (writeCast). Status in the low bits, bit 7 the channel flag.
constexpr size_t PublicCastWireBytes = 4 + 8 + 4 + 4 + 4 + 4 + 1 + 4 + 4 + 8;
void writePublicCast(Writer& w, const LocalRealmPlayer& p) {
    const bool casting = p.castStatus == LocalCastStatus::Casting && p.castingSpellId && p.castRemainingMs && p.castSequence;
    const auto status = casting ? LocalCastStatus::Casting :
        (p.castStatus == LocalCastStatus::Casting ? LocalCastStatus::None : p.castStatus);
    w.u32(casting ? p.castingSpellId : 0); w.u64(casting ? p.castTarget : 0);
    w.u32(casting ? p.castRemainingMs : 0); w.u32(casting ? std::max(p.castTotalMs, p.castRemainingMs) : 0);
    w.u32(casting ? p.castSequence : 0); w.u32(casting ? p.castPushbackMs : 0);
    w.u8(uint8_t(uint8_t(status) | (casting && p.castChanneling ? 0x80 : 0)));
    w.u32(p.lastCastSpellId ? p.castRevision : 0); w.u32(p.castRevision ? p.lastCastSpellId : 0); w.u64(p.castRevision && p.lastCastSpellId ? p.lastCastTarget : 0);
}
bool readPublicCast(Reader& r, LocalRealmPlayer& p) {
    p.castingSpellId = r.u32(); p.castTarget = r.u64(); p.castRemainingMs = r.u32(); p.castTotalMs = r.u32();
    p.castSequence = r.u32(); p.castPushbackMs = r.u32(); const auto flags = r.u8();
    p.castRevision = r.u32(); p.lastCastSpellId = r.u32(); p.lastCastTarget = r.u64();
    const uint8_t status = flags & 0x7f; p.castChanneling = (flags & 0x80) != 0;
    if (!r.valid || status > uint8_t(LocalCastStatus::Failed)) return false;
    p.castStatus = LocalCastStatus(status);
    const bool casting = p.castStatus == LocalCastStatus::Casting;
    return (casting ? (p.castingSpellId && p.castRemainingMs && p.castSequence && p.castRemainingMs <= p.castTotalMs &&
                       p.castTotalMs <= 3600000 && p.castPushbackMs <= (p.castChanneling ? 600000u : 1000u)) :
                      (!p.castingSpellId && !p.castTarget && !p.castRemainingMs && !p.castTotalMs && !p.castSequence &&
                       !p.castPushbackMs && !p.castChanneling)) &&
           (p.castRevision ? p.lastCastSpellId != 0 : (!p.lastCastSpellId && !p.lastCastTarget));
}
// P20 LAN267 PlayerEmotes: one text emote animation (32 bytes); InspectReply: SMSG_INSPECT_TALENT's talent block.
constexpr size_t PlayerEmoteWireBytes = 4 + 8 + 4 + 4 + 4 + 8, MaxPlayerEmotesPerPacket = 24;
void writePlayerEmote(Writer& w, const LocalPlayerEmote& e) {
    w.u32(e.serial); w.u64(e.guid); w.u32(e.mapId); w.u32(e.instanceId); w.u32(e.textEmoteId); w.u64(e.target);
}
bool readPlayerEmote(Reader& r, LocalPlayerEmote& e) {
    e.serial = r.u32(); e.guid = r.u64(); e.mapId = r.u32(); e.instanceId = r.u32(); e.textEmoteId = r.u32(); e.target = r.u64();
    return r.valid && e.serial && e.guid && e.textEmoteId && e.textEmoteId <= 10000 && e.instanceId <= 65535 && e.target != e.guid;
}
// P20 LAN267 UnitMovement: one unit's movement state - the flags, the speeds that differ from the base (a mask bit per
// UnitMoveType), the pitch while it swims or flies (MovementInfo writes it only then) and a character's jump count.
constexpr size_t UnitMovementPageBytes = 1100, MaxUnitMovementPages = 16, MaxUnitMovementsPerPage = 64, UnitMovementRange = 350;
static_assert(HeaderSize + 4 + 2 + 12 + 1 + UnitMovementPageBytes <= MaxPacket && MaxUnitMovementPages <= 32);
static_assert(UnitMovementPageBytes / (8 + 4 + 2 + 1) >= MaxUnitMovementsPerPage);
void writeUnitMovement(Writer& w, const LocalUnitMovement& m) {
    uint16_t mask = 0;
    for (uint8_t i = 0; i < kLocalMoveTypes; ++i) if (m.speeds[i] != kLocalBaseMoveSpeeds[i]) mask |= uint16_t(1u << i);
    w.u64(m.guid); w.u32(m.flags); w.u16(mask);
    for (uint8_t i = 0; i < kLocalMoveTypes; ++i) if (mask & (1u << i)) w.f32(m.speeds[i]);
    if (m.flags & (kLocalMoveSwimming | kLocalMoveFlying)) w.f32(m.pitch);
    w.u8(m.jumpSerial);
}
bool readUnitMovement(Reader& r, LocalUnitMovement& m) {
    m.guid = r.u64(); m.flags = r.u32(); const auto mask = r.u16();
    if (mask >> kLocalMoveTypes) return false;
    for (uint8_t i = 0; i < kLocalMoveTypes; ++i) if (mask & (1u << i)) { m.speeds[i] = r.f32(); if (m.speeds[i] == kLocalBaseMoveSpeeds[i]) return false; }
    m.pitch = (m.flags & (kLocalMoveSwimming | kLocalMoveFlying)) ? r.f32() : 0.f;
    m.jumpSerial = r.u8();
    return r.valid && validLocalUnitMovement(m) && !m.isDefault();
}
// P20 LAN268 ThreatLists: per page the records of the creatures around the viewer, each the creature, its victim and up to
// 255 of its threat entries (guid, thousandths of a threat point); a list longer than a page continues in the next record
// of the same creature (the guest joins them in page order).
constexpr size_t ThreatListPageBytes = 1100, MaxThreatListPages = 16, MaxThreatRecordsPerPage = 64, ThreatRecordBytes = 8 + 8 + 1,
    ThreatEntryBytes = 8 + 8;
static_assert(HeaderSize + 4 + 2 + 12 + 1 + ThreatListPageBytes <= MaxPacket && MaxThreatListPages <= 32);
// P20 LAN268 PlayerZones: a tick and up to MaxPlayers rows (guid, zone) in one datagram.
constexpr size_t PlayerZoneWireBytes = 8 + 4;
static_assert(HeaderSize + 4 + 1 + 100 * PlayerZoneWireBytes <= MaxPacket, "LAN268 the zones of a full realm fit one datagram");
// P20 LAN268 CombatLogs: the viewer's map, instance and position revision, then up to 24 rows (local_combat_log_relay.hpp),
// oldest first; UnitNotices: the same place, then up to 32 notices (sequence, kind, unit, caster, item, enchantment).
constexpr size_t CombatLogRowBytes = 8 + 1 + 8 + 8 + 5 * 4 + 3, MaxCombatLogRowsPerPacket = 24, MaxCombatLogRowsPerSend = 48,
    UnitNoticeBytes = 8 + 1 + 8 + 8 + 4 + 4, MaxUnitNoticesPerPacket = 32;
static_assert(HeaderSize + 13 + MaxCombatLogRowsPerPacket * CombatLogRowBytes <= MaxPacket, "LAN268 a combat log page fits one datagram");
static_assert(HeaderSize + 13 + MaxUnitNoticesPerPacket * UnitNoticeBytes <= MaxPacket, "LAN268 the notices fit one datagram");
void writeCombatLogRow(Writer& w, const LocalCombatLogRow& r) {
    w.u64(r.sequence); w.u8(uint8_t(r.kind)); w.u64(r.source); w.u64(r.target); w.u32(r.spell); w.u32(r.amount); w.u32(r.absorbed);
    w.u32(r.resisted); w.u32(r.blocked); w.u8(uint8_t(r.outcome)); w.u8(r.flags); w.u8(r.powerType);
}
bool readCombatLogRow(Reader& r, LocalCombatLogRow& row, uint64_t self) {
    row.sequence = r.u64(); row.kind = LocalCombatEventKind(r.u8()); row.source = r.u64(); row.target = r.u64(); row.spell = r.u32();
    row.amount = r.u32(); row.absorbed = r.u32(); row.resisted = r.u32(); row.blocked = r.u32(); row.outcome = LocalMeleeOutcome(r.u8());
    row.flags = r.u8(); row.powerType = r.u8();
    return r.valid && validLocalCombatLogRow(row, self);
}
// P20 LAN267 QuestPushResults: one relayed answer (25 bytes).
constexpr size_t QuestPushWireBytes = 4 + 8 + 8 + 4 + 1, MaxQuestPushesPerPacket = 16;
void writeQuestPush(Writer& w, const LocalQuestPushResult& q) { w.u32(q.serial); w.u64(q.sharer); w.u64(q.member); w.u32(q.quest); w.u8(q.message); }
bool readQuestPush(Reader& r, LocalQuestPushResult& q) {
    q.serial = r.u32(); q.sharer = r.u64(); q.member = r.u64(); q.quest = r.u32(); q.message = r.u8();
    return r.valid && q.serial && q.sharer && q.member && q.member != q.sharer && q.quest && (q.message == 2 || q.message == 3);
}
static_assert(HeaderSize + 1 + MaxQuestPushesPerPacket * QuestPushWireBytes <= MaxPacket, "LAN267 the quest push packet fits one datagram");
constexpr size_t MaxInspectTalents = 71;
void writeInspectView(Writer& w, const LocalInspectView& v) {
    w.u64(v.guid); w.u32(v.unspentTalents); w.u8(v.groupCount); w.u8(v.activeGroup);
    for (uint8_t g = 0; g < v.groupCount && g < 2; ++g) {
        const auto n = std::min(v.talents[g].size(), MaxInspectTalents); w.u8(uint8_t(n));
        for (size_t i = 0; i < n; ++i) { w.u32(v.talents[g][i].first); w.u8(v.talents[g][i].second); }
        for (const auto glyph : v.glyphs[g]) w.u16(glyph);
    }
    w.u8(v.honorByte); w.u16(v.todayKills); w.u16(v.yesterdayKills); w.u32(v.todayContribution); w.u32(v.yesterdayContribution); w.u32(v.lifetimeKills);
    const auto teams = std::min<size_t>(v.arenaTeams.size(), 3); w.u8(uint8_t(teams));
    for (size_t i = 0; i < teams; ++i) { const auto& t = v.arenaTeams[i];
        w.u8(t.slot); w.u32(t.teamId); w.u32(t.rating); w.u32(t.seasonGames); w.u32(t.seasonWins); w.u32(t.playerGames); w.u32(t.personalRating); }
}
bool readInspectView(Reader& r, LocalInspectView& v) {
    v = {}; v.guid = r.u64(); v.unspentTalents = r.u32(); v.groupCount = r.u8(); v.activeGroup = r.u8();
    if (!r.valid || !v.guid || v.groupCount < 1 || v.groupCount > 2 || v.activeGroup >= v.groupCount || v.unspentTalents > 71) return false;
    for (uint8_t g = 0; g < v.groupCount; ++g) {
        const auto n = r.u8(); if (n > MaxInspectTalents) return false;
        for (unsigned i = 0; i < n; ++i) { const auto id = r.u32(); const auto rank = r.u8(); if (!id || !rank || rank > 5) return false; v.talents[g].emplace_back(id, rank); }
        for (auto& glyph : v.glyphs[g]) glyph = r.u16();
    }
    v.honorByte = r.u8(); v.todayKills = r.u16(); v.yesterdayKills = r.u16(); v.todayContribution = r.u32(); v.yesterdayContribution = r.u32(); v.lifetimeKills = r.u32();
    const auto teams = r.u8(); if (!r.valid || teams > 3) return false;
    uint8_t slots = 0;
    for (unsigned i = 0; i < teams; ++i) { LocalInspectView::ArenaTeam t; t.slot = r.u8(); t.teamId = r.u32(); t.rating = r.u32(); t.seasonGames = r.u32();
        t.seasonWins = r.u32(); t.playerGames = r.u32(); t.personalRating = r.u32();
        // MAX_ARENA_SLOT 3, one team per slot (Player::GetArenaTeamId), never more wins than games.
        if (!r.valid || t.slot > 2 || (slots & (1u << t.slot)) || !t.teamId || t.seasonWins > t.seasonGames) return false;
        slots |= uint8_t(1u << t.slot); v.arenaTeams.push_back(t); }
    return r.valid;
}
static_assert(HeaderSize + 4 + 1 + 19 * (24 + PublicCastWireBytes) <= MaxPacket, "LAN267 a cast page of nineteen characters fits one datagram");
static_assert(HeaderSize + 1 + MaxPlayerEmotesPerPacket * PlayerEmoteWireBytes <= MaxPacket, "LAN267 the emote packet fits one datagram");
static_assert(HeaderSize + 4 + 14 + 2 * (1 + MaxInspectTalents * 5 + 12) + 17 + 1 + 3 * 25 <= MaxPacket, "LAN267 the inspect reply fits one datagram");
/// Bits of the NPC flags field, which is a u16 since wire version 10: the six
/// original bits ran out when merchants, repair, training and innkeepers were
/// added. Named rather than written inline so writer and reader cannot drift.
enum NpcWireFlag : uint16_t {
    NpcDead = 1, NpcLootable = 2, NpcHostile = 4, NpcAggressive = 8,
    NpcFlightMaster = 16, NpcAuctioneer = 32, NpcVendor = 64, NpcRepairer = 128,
    NpcClassTrainer = 256, NpcProfessionTrainer = 512, NpcInnkeeper = 1024,
    NpcBanker = 2048, NpcVehicleCombat = 4096, NpcBattlemaster = 8192,
    NpcSpiritHealer=16384,NpcSpiritGuide=32768,NpcFlagMask=65535,
};
void writeNpc(Writer& w, const LocalRealmNpc& n) {
    w.u64(n.guid); w.u64(n.targetGuid); w.u64(n.lootOwner); w.u32(n.entry); w.u32(n.mapId);
    w.f32(n.x); w.f32(n.y); w.f32(n.z); w.f32(n.orientation);
    w.u32(n.health); w.u32(n.maxHealth); w.u8(n.level);
    // Bits 4 and up are the services this NPC offers. They travel rather than
    // being re-derived on the guest because the host resolves them against the
    // taxi network and the reconciled npcflag, and a guest that guessed for
    // itself could offer a flight, a shop or training the host would refuse.
    // LAN138 uses the remaining two u16 bits for ordinary healer / BG guide.
    // Explicit zero is authoritative too: never re-enable from a guest template.
    w.u16(uint16_t((n.dead ? NpcDead : 0) | (n.lootable ? NpcLootable : 0) |
                   (n.hostile ? NpcHostile : 0) | (n.aggressive ? NpcAggressive : 0) |
                   (n.flightMaster ? NpcFlightMaster : 0) | (n.auctioneer ? NpcAuctioneer : 0) |
                   (n.vendor ? NpcVendor : 0) | (n.repairer ? NpcRepairer : 0) |
                   (n.classTrainer ? NpcClassTrainer : 0) |
                   (n.banker ? NpcBanker : 0) | (n.professionTrainer ? NpcProfessionTrainer : 0) |
                   (n.innkeeper ? NpcInnkeeper : 0) | (n.viewerVehicleCombat ? NpcVehicleCombat : 0) |
                   (n.battlemaster ? NpcBattlemaster : 0) |
                   (n.npcSpiritHealer ? NpcSpiritHealer : 0) | (n.npcSpiritGuide ? NpcSpiritGuide : 0)));
    w.u8((n.npcGossipFlag?1u:0u)|(n.questGiver?2u:0u)|(n.petitioner?4u:0u)|(n.tabardDesigner?8u:0u)|(n.skinnable?16u:0u)); // 4.962 LAN195, 4.966 LAN196
    w.u32(n.instanceId); w.u32(n.taxiNodeId);
    // What the merchant carries and what the trainer teaches. A guest needs
    // both to draw the shop and the training list from its own content copy
    // without a round trip for every window it opens.
    w.u8(n.vendorCategories); w.u16(n.trainerSkill); w.u8(n.trainerClass);
    w.u32(n.transportEntry); w.f32(n.transportX); w.f32(n.transportY);
    w.f32(n.transportZ); w.f32(n.transportOrientation);
    w.u8(uint8_t(n.snares.size()));
    for(const auto& a:n.snares){w.u32(a.spellId);w.u32(a.remainingMs);w.u64(a.casterGuid);}
    w.u64(n.playerThreat.viewerGuid);w.u64(n.playerThreat.amount);w.u32(n.playerThreat.rawBasisPoints);w.u16(n.playerThreat.scaledBasisPoints);
    w.u8(n.playerThreat.present?uint8_t(0x80|n.playerThreat.status):0);
    w.u8(uint8_t(n.damageAuras.size()));
    for(const auto& a:n.damageAuras){w.u32(a.spellId);w.u32(a.remainingMs);w.u32(a.durationMs);w.u64(a.casterGuid);w.u8(a.stacks);}
    w.u8(uint8_t(n.stormstrikeAuras.size()));
    for(const auto& a:n.stormstrikeAuras){w.u32(a.spellId);w.u32(a.remainingMs);w.u64(a.casterGuid);w.u8(a.charges);}
    // LAN 83. Appended after every existing NPC field, so an 82 reader would
    // simply stop here; the protocol version is what keeps it from trying.
    // casterRevision is authority-only and is deliberately not replicated.
    w.u8(uint8_t(n.controls.size()));
    for(const auto& a:n.controls){w.u32(a.spellId);w.u32(a.remainingMs);w.u64(a.casterGuid);w.u8(a.kind);w.u32(a.transformDisplayId);}
    w.u32(n.vehicleId);w.u8(n.vehicleSeatCount);w.u8(n.vehicleControllerSeat);
    w.u32(n.vehicleBarEntry); // LAN 254 (4.1580)
    w.u32(n.vehiclePower);w.u32(n.vehicleGlobalCooldownMs);
    for(auto cooldown:n.vehicleCooldownMs)w.u32(cooldown);
    // Two signed normalized 12-bit angles per seat. Keep the two-NPC
    // datagram below 1400 bytes instead of doubling the number of packets.
    for(const auto& aim:n.vehicleAim) {
        const auto encode=[](float value,float maximum)->uint32_t {
            if(!std::isfinite(value) || std::abs(value)>maximum)return 4095;
            return uint32_t(std::lround(value/maximum*2047.f)+2047);
        };
        const auto packed=encode(aim[0],kLocalVehiclePi)|(encode(aim[1],1.4f)<<12);
        w.u8(uint8_t(packed));w.u8(uint8_t(packed>>8));w.u8(uint8_t(packed>>16));
    }
    // LAN107: the creature's own buffs (SmartAI self-casts, allies' heals over
    // time) as the guest's target frame draws them; amounts stay on the host.
    w.u8(uint8_t(std::min<size_t>(n.npcBuffs.size(),kLocalMaxNpcBuffs)));
    for(size_t i=0;i<n.npcBuffs.size()&&i<kLocalMaxNpcBuffs;++i){const auto& b=n.npcBuffs[i];w.u32(b.spellId);w.u32(b.remainingMs);w.u32(b.durationMs);w.u64(b.casterGuid);w.u16(b.stacks);w.u8(b.indefinite?1:0);}
    w.u8(localBgSpiritChannelActive(n)?1:0);
    w.u8(n.npcEmoteStateSet?1:0);w.u32(n.npcEmoteState); // LAN233 SET_EMOTE_STATE
    w.u8((n.npcMountSet?1u:0u)|(n.npcEquipSet?2u:0u));w.u32(n.npcMountOverride); // LAN234 mount, equipment, scale
    for(const auto item:n.npcEquipOverride)w.u32(item);
    w.f32(localNpcShownScale(n)); // with a MOD_SCALE debuff's term (Unit::RecalculateObjectScale)
    w.u8(n.npcBytes1Set?1:0);w.u32(n.npcBytes1);w.u32(n.npcDynamicFlags); // LAN235 UNIT_FIELD_BYTES_1, UNIT_DYNAMIC_FLAGS
    // LAN239 (4.1211) a character's companion: its owner (UNIT_FIELD_CRITTER's player) and the spell that called it.
    w.u8(n.npcCompanion?1:0);w.u64(n.npcCompanion?n.npcSummoner:0);w.u32(n.npcCompanion?n.npcSummonSpellId:0);
    // LAN257 Unit::SetCharmedBy(CHARM_TYPE_POSSESS): the character possessing the creature (UNIT_FIELD_CHARMEDBY,
    // UNIT_FLAG_POSSESSED). The possession rides on the vehicle seat (local_possess.inc), so only a seated hull has one.
    w.u64(n.vehicleId?n.npcPossessedBy:0);
    // P19 LAN262 the creature's channel (its spell and its target while it channels; the guide's cosmetic channel has its own
    // LAN139 byte). P20 LAN273 every cast of it, not only the channel: Spell::SendSpellStart / SendChannelStart's spell and
    // target with the time left (the cast bar, a channel's duration; MSG_CHANNEL_UPDATE / SMSG_SPELL_DELAYED as it shrinks or
    // grows), bit 0 the channel, bit 1 a missile in flight (SPELL_STATE_DELAYED: no bar); then Spell::SendInterrupted's
    // counter and spell (SMSG_SPELL_FAILURE / SMSG_SPELL_FAILED_OTHER).
    {const bool casting=n.npcCastingSpellId&&!n.dead;
     w.u32(casting?n.npcCastingSpellId:0u);w.u64(casting?n.npcCastTargetGuid:0u);
     w.u32(!casting?0u:n.npcChanneling?n.npcChannelRemainingMs:n.npcCastRemainingMs);
     w.u8(casting?uint8_t((n.npcChanneling?1u:0u)|(n.npcSpellLaunched&&!n.npcChanneling?2u:0u)):0u);
     w.u8(n.npcCastFailSerial);w.u32(n.npcCastFailSpell);}
}
LocalRealmNpc readNpc(Reader& r, const LocalWorldContent& c) {
    LocalRealmNpc n; n.guid = r.u64(); n.targetGuid = r.u64(); n.lootOwner = r.u64(); n.entry = r.u32(); n.mapId = r.u32();
    n.x = r.f32(); n.y = r.f32(); n.z = r.f32(); n.orientation = r.f32();
    n.health = r.u32(); n.maxHealth = r.u32(); n.level = r.u8(); const auto flags = r.u16();
    n.dead = (flags & NpcDead) != 0; n.lootable = (flags & NpcLootable) != 0;
    n.hostile = (flags & NpcHostile) != 0; n.aggressive = (flags & NpcAggressive) != 0;
    n.flightMaster = (flags & NpcFlightMaster) != 0; n.auctioneer = (flags & NpcAuctioneer) != 0;
    n.vendor = (flags & NpcVendor) != 0; n.repairer = (flags & NpcRepairer) != 0;
    n.classTrainer = (flags & NpcClassTrainer) != 0;
    n.professionTrainer = (flags & NpcProfessionTrainer) != 0;
    n.innkeeper = (flags & NpcInnkeeper) != 0; n.banker = (flags & NpcBanker) != 0;
    n.battlemaster = (flags & NpcBattlemaster) != 0;
    n.npcSpiritServicesKnown=true;
    n.npcSpiritHealer=(flags&NpcSpiritHealer)!=0;n.npcSpiritGuide=(flags&NpcSpiritGuide)!=0;
    const auto dialogueFlags=r.u8();n.npcGossipFlag=(dialogueFlags&1u)!=0;
    n.questGiver=(dialogueFlags&2u)!=0;n.petitioner=(dialogueFlags&4u)!=0;n.tabardDesigner=(dialogueFlags&8u)!=0;
    n.skinnable=(dialogueFlags&16u)!=0; // 4.966 only a corpse is skinnable
    if(n.skinnable&&!n.dead)r.valid=false;
    if(dialogueFlags&~31u)r.valid=false;
    n.instanceId = r.u32(); n.taxiNodeId = r.u32();
    n.vendorCategories = r.u8(); n.trainerSkill = r.u16(); n.trainerClass = r.u8();
    n.transportEntry=r.u32();n.transportX=r.f32();n.transportY=r.f32();
    n.transportZ=r.f32();n.transportOrientation=r.f32();
    const auto snareCount=r.u8();if(snareCount>kLocalMaxNpcSnares){r.valid=false;return n;}
    for(unsigned i=0;i<snareCount;++i){
        LocalNpcSnare a;a.spellId=r.u32();a.remainingMs=r.u32();a.casterGuid=r.u64();
        if(const auto* d=c.spell(a.spellId))a.percent=d->snarePercent;
        n.snares.push_back(a);
    }
    auto& threat=n.playerThreat;threat.viewerGuid=r.u64();threat.amount=r.u64();threat.rawBasisPoints=r.u32();threat.scaledBasisPoints=r.u16();
    const auto threatFlags=r.u8();threat.present=(threatFlags&0x80)!=0;threat.status=threatFlags&3;
    if(!threat.viewerGuid||(threatFlags&~0x83)||threat.amount>1000000000000ULL||threat.rawBasisPoints>1000000||threat.scaledBasisPoints>10000||
       (threat.present?(!threat.amount||n.dead||!n.targetGuid||(threat.status>=2&&n.targetGuid!=threat.viewerGuid)):
        (threat.amount||threat.rawBasisPoints||threat.scaledBasisPoints||threat.status)))r.valid=false;
    const auto damageCount=r.u8();if(damageCount>kLocalMaxNpcDamageAuras){r.valid=false;return n;}
    for(unsigned i=0;i<damageCount;++i){
        LocalHealingAuraView a;a.spellId=r.u32();a.remainingMs=r.u32();a.durationMs=r.u32();a.casterGuid=r.u64();a.stacks=r.u8();n.damageAuras.push_back(a);
    }
    const auto stormstrikeCount=r.u8();if(stormstrikeCount>kLocalMaxNpcStormstrikeAuras){r.valid=false;return n;}
    for(unsigned i=0;i<stormstrikeCount;++i){
        LocalNpcStormstrikeAura a;a.spellId=r.u32();a.remainingMs=r.u32();a.casterGuid=r.u64();a.charges=r.u8();n.stormstrikeAuras.push_back(a);
    }
    const auto controlCount=r.u8();if(controlCount>kLocalMaxNpcControls){r.valid=false;return n;}
    for(unsigned i=0;i<controlCount;++i){
        LocalNpcControl a;a.spellId=r.u32();a.remainingMs=r.u32();a.casterGuid=r.u64();a.kind=r.u8();a.transformDisplayId=r.u32();
        n.controls.push_back(a);
    }
    n.vehicleId=r.u32();n.vehicleSeatCount=r.u8();n.vehicleControllerSeat=r.u8();
    n.vehicleBarEntry=r.u32(); // LAN 254 (4.1580)
    if(n.vehicleBarEntry&&(!n.vehicleId||n.vehicleBarEntry>=0x20000000u))r.valid=false;
    n.vehiclePower=r.u32();n.vehicleGlobalCooldownMs=r.u32();
    for(auto& cooldown:n.vehicleCooldownMs)cooldown=r.u32();
    for(auto& aim:n.vehicleAim) {
        const uint32_t a=r.u8(),b=r.u8(),c=r.u8(),packed=a|(b<<8)|(c<<16);
        const uint32_t yaw=packed&4095,pitch=(packed>>12)&4095;
        if(yaw==4095 || pitch==4095)r.valid=false;
        aim={float(int32_t(yaw)-2047)*(kLocalVehiclePi/2047.f),float(int32_t(pitch)-2047)*(1.4f/2047.f)};
    }
    const auto buffCount=r.u8();if(buffCount>kLocalMaxNpcBuffs){r.valid=false;return n;}
    for(unsigned i=0;i<buffCount;++i){
        LocalNpcBuff b;b.spellId=r.u32();b.remainingMs=r.u32();b.durationMs=r.u32();b.casterGuid=r.u64();b.stacks=r.u16();const auto indefinite=r.u8();
        if(indefinite>1||!b.spellId||!b.stacks||(!indefinite&&(!b.remainingMs||b.remainingMs>b.durationMs||b.durationMs>3600000))||(indefinite&&(b.remainingMs||b.durationMs)))r.valid=false;
        b.indefinite=indefinite!=0;n.npcBuffs.push_back(b);
    }
    const auto spiritChannel=r.u8();n.bgSpiritChannel=spiritChannel==1;
    if(spiritChannel>1 || (n.bgSpiritChannel&&!localBgSpiritChannelActive(n)))r.valid=false;
    const auto emoteSet=r.u8();n.npcEmoteStateSet=emoteSet==1;n.npcEmoteState=r.u32(); // LAN233
    if(emoteSet>1)r.valid=false;
    const auto looks=r.u8();n.npcMountSet=(looks&1u)!=0;n.npcEquipSet=(looks&2u)!=0;n.npcMountOverride=r.u32(); // LAN234
    for(auto& item:n.npcEquipOverride)item=r.u32();
    n.npcScale=r.f32();
    if((looks&~3u)||!std::isfinite(n.npcScale)||n.npcScale<0||n.npcScale>100)r.valid=false;
    const auto bytesSet=r.u8();n.npcBytes1Set=bytesSet==1;n.npcBytes1=r.u32();n.npcDynamicFlags=r.u32(); // LAN235
    if(bytesSet>1)r.valid=false;
    const auto companion=r.u8();const auto companionOwner=r.u64();const auto companionSpell=r.u32(); // LAN239
    if(companion>1||(!companion&&(companionOwner||companionSpell)))r.valid=false;
    if(companion){n.npcCompanion=true;n.npcSummoner=companionOwner;n.npcSummonSpellId=companionSpell;}
    n.npcPossessedBy=r.u64(); // 4.1669 LAN257
    if(n.npcPossessedBy&&!n.vehicleId)r.valid=false; // the possession rides on the seat
    // P19 LAN262 the channel; P20 LAN273 every cast with its time left, the missile flag and the interrupt counter.
    {const uint32_t spell=r.u32();const uint64_t object=r.u64();const uint32_t left=r.u32();const uint8_t castFlags=r.u8();
     n.npcCastFailSerial=r.u8();n.npcCastFailSpell=r.u32();
     if((!spell&&(object||left||castFlags))||castFlags>2||left>3600000u||(spell&&!c.spell(spell))||
        (n.npcCastFailSpell&&!c.spell(n.npcCastFailSpell))||(!n.npcCastFailSpell&&n.npcCastFailSerial))r.valid=false;
     if(spell){n.npcCastingSpellId=spell;n.npcChanneling=(castFlags&1u)!=0;n.npcSpellLaunched=(castFlags&2u)!=0;n.npcCastTargetGuid=object;
               if(n.npcChanneling)n.npcChannelRemainingMs=left;else n.npcCastRemainingMs=left;}}
    n.viewerVehicleCombat=(flags&NpcVehicleCombat)!=0;
    const auto* kit=c.vehicleKitFor(n.vehicleId,localVehicleBarEntry(n));
    if(n.vehiclePower>(kit?kit->maxPower:0) || n.vehicleGlobalCooldownMs>(kit?1000u:0u))r.valid=false;
    for(size_t i=0;i<kLocalVehicleAbilities;++i)
        if(n.vehicleCooldownMs[i]>(kit?kit->abilities[i].cooldownMs:0))r.valid=false;
    for(size_t i=0;i<n.vehicleAim.size();++i) {
        auto& a=n.vehicleAim[i];
        if(!std::isfinite(a[0]) || !std::isfinite(a[1]) || std::abs(a[0])>kLocalVehiclePi ||
           (kit && i<n.vehicleSeatCount ? (a[1]<kit->minPitch-.00035f || a[1]>kit->maxPitch+.00035f) : (a[0]!=0 || a[1]!=0)))r.valid=false;
        if(kit && i<n.vehicleSeatCount)a[1]=std::clamp(a[1],kit->minPitch,kit->maxPitch);
    }
    if(n.vehicleSeatCount>8 || (n.vehicleId==0)!=(n.vehicleSeatCount==0) ||
       (n.vehicleId ? n.vehicleControllerSeat>=n.vehicleSeatCount : n.vehicleControllerSeat!=0))r.valid=false;
    if(!validLocalNpcSnares(n,c)||!validLocalNpcDamageAuras(n,c)||!validLocalNpcStormstrikeAuras(n,c)||
       !validLocalNpcControls(n,c))r.valid=false;
    const auto* def = c.npc(n.entry);
    if (!def || (n.guid & 0xffff000000000000ULL) != 0xf130000000000000ULL || n.instanceId > 65535 || uint32_t((n.guid >> 32) & 0xffff) != n.instanceId ||
        !validPosition(n.mapId, n.x, n.y, n.z, n.orientation) || flags > NpcFlagMask || !n.level || n.level > 83 ||
        !n.maxHealth || n.maxHealth > 1000000000 || n.health > n.maxHealth || n.dead != (n.health == 0) ||
        // A taxi node only means something on a flight master, and one without
        // a node would offer an empty destination list.
        (n.flightMaster != (n.taxiNodeId != 0)) ||
        // The same rule for the other services: goods on something that is not
        // a merchant, or a subject on something that is not that trainer, is a
        // malformed packet rather than an NPC.
        n.vendorCategories > 31 || (n.vendorCategories != 0) != n.vendor ||
        (n.trainerSkill && !n.professionTrainer) || (n.trainerClass && !n.classTrainer) ||
        n.trainerClass > 11 ||
        !std::isfinite(n.transportX) || !std::isfinite(n.transportY) ||
        !std::isfinite(n.transportZ) || !std::isfinite(n.transportOrientation) ||
        std::abs(n.transportX)>128 || std::abs(n.transportY)>128 ||
        std::abs(n.transportZ)>128 || std::abs(n.transportOrientation)>100 ||
        (n.transportEntry && (n.instanceId || n.transportEntry>10000000)) ||
        (!n.transportEntry && (n.transportX || n.transportY || n.transportZ || n.transportOrientation))) r.valid = false;
    if (def) { n.displayId = def->displayId; n.name = def->name; }
    n.spawnId=uint32_t(n.guid);
    if(n.vehicleId)for(const auto& spawn:c.spawns)if(spawn.id==n.spawnId && spawn.entry==n.entry && spawn.vehicleId==n.vehicleId) {
        n.vehicleSeatOffsets=spawn.vehicleSeatOffsets;break;
    }
    return n;
}
void writeVehicleProjectile(Writer& w,const LocalVehicleProjectile& p) {
    w.u32(p.id);w.u32(p.spellId);w.u32(p.remainingMs);w.u64(p.sourceGuid);w.u64(p.ownerGuid);
    w.f32(p.x);w.f32(p.y);w.f32(p.z);w.f32(p.vx);w.f32(p.vy);w.f32(p.vz);w.f32(p.gravity);w.u32(p.phaseMask);
}
LocalVehicleProjectile readVehicleProjectile(Reader& r,uint32_t map,uint32_t instance,const LocalWorldContent& c) {
    LocalVehicleProjectile p;p.mapId=map;p.instanceId=instance;
    p.id=r.u32();p.spellId=r.u32();p.remainingMs=r.u32();p.sourceGuid=r.u64();p.ownerGuid=r.u64();
    p.x=r.f32();p.y=r.f32();p.z=r.f32();p.vx=r.f32();p.vy=r.f32();p.vz=r.f32();p.gravity=r.f32();p.phaseMask=r.u32();
    const auto spawn=std::find_if(c.spawns.begin(),c.spawns.end(),[&](const auto& s){return s.id==uint32_t(p.sourceGuid) && s.mapId==map && s.vehicleId;});
    const auto* kit=spawn!=c.spawns.end()?c.vehicleKitFor(spawn->vehicleId,spawn->entry):nullptr;
    const LocalVehicleAbility* ability=nullptr;
    if(kit)for(const auto& a:kit->abilities)if(a.spellId==p.spellId && a.projectileSpeed>0){ability=&a;break;}
    const bool owner=p.ownerGuid<=0x0000ffffffffffffULL || (p.ownerGuid&0xffff000000000000ULL)==kLocalBotGuidPrefix;
    if(!validLocalVehicleProjectileView(p) || !owner || !ability || !c.spell(p.spellId) ||
       p.remainingMs>(ability?ability->projectileLifetimeMs:0) || p.gravity!=(ability?ability->projectileGravity:0))r.valid=false;
    return p;
}
void writeVehicleCast(Writer& w,const LocalVehicleCast& cast) {
    w.u64(cast.sourceGuid);w.u64(cast.ownerGuid);w.u64(cast.targetGuid);
    w.u32(cast.spellId);w.u32(cast.remainingMs);w.u32(cast.totalMs);w.u32(cast.mapId);w.u32(cast.instanceId);w.u32(cast.phaseMask);
    w.u8(cast.slot);w.u8(cast.seat);w.u32(cast.hullEntry);w.u32(cast.hullVehicleId);
}
LocalVehicleCast readVehicleCast(Reader& r,const LocalWorldContent& content) {
    LocalVehicleCast cast;
    cast.sourceGuid=r.u64();cast.ownerGuid=r.u64();cast.targetGuid=r.u64();
    cast.spellId=r.u32();cast.remainingMs=r.u32();cast.totalMs=r.u32();cast.mapId=r.u32();cast.instanceId=r.u32();cast.phaseMask=r.u32();
    cast.slot=r.u8();cast.seat=r.u8();cast.hullEntry=r.u32();cast.hullVehicleId=r.u32();
    if(!validLocalVehicleCastView(cast,content))r.valid=false;
    return cast;
}
/// One owned creature, in the single layout the save and the pet deck share.
/// summonEpoch is deliberately absent: it identifies a live summon to the
/// authority alone, and LocalGameplay::restorePets allocates a fresh one, so a
/// restored pet can never answer a callback prepared for its predecessor.
///
/// P07  appends the command state, the react state, the attack order and
/// the stay point. Because this is ONE layout for the save and the LAN pet
/// deck, that costs both a Save and a LAN bump: a the implementation peer would read the
/// three new bytes as the start of the name string.
/// P03  adds one canonical 0/1 Firebolt autocast byte. Save30 and older
/// migrate to disabled (Pet::addSpell's newly learned default); protocol 86
/// keeps mixed-layout peers from interpreting
/// that byte as the pet's name length.
///
/// One deviation, stated: the reference persists the react state and the action
/// bar and NOT the command state, the attack order or the stay point, which
/// live in CharmInfo and are session state (Pet::FillPetInfo, Pet.cpp:2466-2483,
/// against PetStable::PetInfo, PetDefines.h:214-233). This build persists all
/// of them because the save and the LAN pet deck are one layout and the deck
/// genuinely needs them: a guest that did not receive the stay point would draw
/// a pet walking back to its owner while the host holds it in place.
void writePet(Writer& w, const LocalRealmPet& p) {
    w.u64(p.guid); w.u64(p.ownerGuid); w.u64(p.targetGuid);
    w.u32(p.entry); w.u32(p.displayId); w.u32(p.mapId); w.u32(p.instanceId); w.u32(p.summonSpellId);
    w.u8(uint8_t(p.kind)); w.u8(p.level); w.u32(p.health); w.u32(p.maxHealth);
    w.u8(p.resourceType); w.u32(p.power); w.u32(p.maxPower); w.u32(p.powerRegenElapsedMs);
    w.u32(p.attackPeriodMs); w.u32(p.remainingMs);
    w.f32(p.x); w.f32(p.y); w.f32(p.z); w.f32(p.orientation); w.f32(p.attackTimer);
    w.u8(p.dead ? 1 : 0);
    w.u8(uint8_t(p.command)); w.u8(uint8_t(p.react)); w.u8(p.commandAttack ? 1 : 0);
    w.f32(p.stayX); w.f32(p.stayY); w.f32(p.stayZ);
    w.u8(p.fireboltAutocast ? 1 : 0);
    w.text(p.name);
}
/// `layoutVersion` is the save version the bytes were written with, so a
/// Save28/29 file - which has no command, react or stay point - still loads.
/// Those pets come back with the defaults, which is exactly the behaviour they
/// had: REACT_AGGRESSIVE and following. The LAN deck always passes the current
/// version, because a mismatched protocol is refused before any pet is read.
LocalRealmPet readPet(Reader& r, unsigned layoutVersion = SaveVersion) {
    LocalRealmPet p;
    p.guid = r.u64(); p.ownerGuid = r.u64(); p.targetGuid = r.u64();
    p.entry = r.u32(); p.displayId = r.u32(); p.mapId = r.u32(); p.instanceId = r.u32(); p.summonSpellId = r.u32();
    p.kind = LocalPetKind(r.u8()); p.level = r.u8();
    p.health = r.u32(); p.maxHealth = r.u32();
    p.resourceType = r.u8(); p.power = r.u32(); p.maxPower = r.u32(); p.powerRegenElapsedMs = r.u32();
    p.attackPeriodMs = r.u32(); p.remainingMs = r.u32();
    p.x = r.f32(); p.y = r.f32(); p.z = r.f32(); p.orientation = r.f32(); p.attackTimer = r.f32();
    const auto dead = r.u8(); p.dead = dead != 0;
    uint8_t commandAttack = 0;
    if (layoutVersion >= 30) {
        p.command = LocalPetCommand(r.u8()); p.react = LocalPetReact(r.u8());
        commandAttack = r.u8(); p.commandAttack = commandAttack != 0;
        p.stayX = r.f32(); p.stayY = r.f32(); p.stayZ = r.f32();
    }
    uint8_t fireboltAutocast = 0;
    if (layoutVersion >= 31) {
        fireboltAutocast = r.u8();
        p.fireboltAutocast = fireboltAutocast != 0;
    }
    p.name = r.text();
    // validLocalPet owns the summon's own rules - including which command and
    // react values exist and when a stay point may be present; the map, the
    // instance and the death flag are this codec's, exactly as they are for a
    // player or an NPC. A stay point has to be somewhere real, on the pet's own
    // map, for the same reason the pet's position does.
    if (dead > 1 || commandAttack > 1 || fireboltAutocast > 1 || p.instanceId > 65535 || p.dead != (p.health == 0) ||
        !validPosition(p.mapId, p.x, p.y, p.z, p.orientation) ||
        (p.command == LocalPetCommand::Stay &&
         !validPosition(p.mapId, p.stayX, p.stayY, p.stayZ, 0.0f)) ||
        !validLocalPet(p)) r.valid = false;
    return p;
}
void writeAuction(Writer& w, const LocalAuction& a) {
    w.u32(a.id); w.u32(a.itemId); w.u16(a.count); writeItemInstance(w,a.instance); w.u32(a.bid); w.u32(a.buyout);
    w.u64(a.seller); w.name(a.sellerName); w.f32(a.remainingSeconds);
    w.u32(a.highestBid); w.u64(a.highestBidder); w.u32(a.deposit); // 4.976 Save83, LAN199
    w.u8(a.houseId); // 4.1887 Save105, LAN258
}
/// `withHouse` false (a save before 105): the listing's house is unknown and left 0 for the loader to resolve.
LocalAuction readAuction(Reader& r, const LocalWorldContent& c, bool requireKnownItem = true, bool withInstance = true, bool withDeposit = true, bool withHouse = true, bool withExtended = true) {
    LocalAuction a;
    a.id = r.u32(); a.itemId = r.u32(); a.count = r.u16(); if(withInstance)a.instance=readItemInstance(r,withExtended); a.bid = r.u32(); a.buyout = r.u32();
    a.seller = r.u64(); a.sellerName = r.name(); a.remainingSeconds = r.f32();
    a.highestBid = r.u32(); a.highestBidder = r.u64(); if (withDeposit) a.deposit = r.u32();
    if (withHouse) { a.houseId = r.u8(); if (!validLocalAuctionHouse(a.houseId)) r.valid = false; } else a.houseId = 0;
    // Network traffic and a fully started realm must reference a real item. A
    // character-roster scan, however, intentionally runs without loading the
    // world catalog. Do not make an unrelated auction listing hide every saved
    // character merely because that lightweight scan cannot resolve item ids.
    LocalItemStack persisted{a.itemId,a.count,255,a.instance};
    if (!a.id || !a.itemId || !a.count || !a.bid || !a.seller || a.sellerName.empty() || !validLocalItemInstance(persisted) ||
        a.instance.soulbound || (a.instance.instanceFlags&1u) ||
        (requireKnownItem && !c.item(a.itemId)) ||
        a.bid > 1000000000u || a.buyout > 1000000000u || a.highestBid > 1000000000u ||
        (a.buyout && (a.bid > a.buyout || a.highestBid >= a.buyout)) ||
        !(a.remainingSeconds >= 0.0f) ||
        a.remainingSeconds > 172800.0f ||
        (a.highestBid != 0) != (a.highestBidder != 0)) r.valid = false;
    return a;
}
bool mailActionKind(LocalAction action) {return action>=LocalAction::MailSend && action<=LocalAction::MailRead;}
void writeMail(Writer& w,const LocalMail& m,bool withDelivery=false) {
    w.u32(m.id);w.u64(m.sender);w.u64(m.recipient);w.name(m.senderName);w.text(m.subject);w.text(m.body);
    w.u32(m.money);w.u32(m.cod);w.u8(m.read | (m.returned<<1) | (m.system<<2));
    for(const auto& item:m.items){w.u32(item.itemId);w.u16(item.count);writeItemInstance(w,item.instance);}
    w.u32(m.expiresAt); // 4.980 Save85, LAN200
    if(withDelivery)w.u32(m.deliverAt); // 4.1038 Save97 only
}
LocalMail readMail(Reader& r,bool withInstance=true,bool withExpiry=true,bool withDelivery=false,bool withExtended=true) {
    LocalMail m;m.id=r.u32();m.sender=r.u64();m.recipient=r.u64();m.senderName=r.name();m.subject=r.text();m.body=r.text();
    m.money=r.u32();m.cod=r.u32();const auto flags=r.u8();m.read=flags&1;m.returned=flags&2;m.system=flags&4;if(flags>7)r.valid=false;
    for(auto& item:m.items){item.itemId=r.u32();item.count=r.u16();if(withInstance)item.instance=readItemInstance(r,withExtended);if(!validLocalItemInstance(item))r.valid=false;}
    if(withExpiry)m.expiresAt=r.u32();else m.expiresAt=LocalMailbox::expiryFor(m); // 4.980 an older letter starts its time now
    if(withDelivery)m.deliverAt=r.u32(); // 4.1038
    if(!localMailTextValid(m.subject,64) || !localMailTextValid(m.body,160))r.valid=false;
    return m;
}
uint32_t checksum(const uint8_t* p, size_t n) {
    uint32_t hash = 2166136261U;
    for (size_t i = 0; i < n; ++i) hash = (hash ^ p[i]) * 16777619U;
    return hash;
}
uint64_t uniqueId() {
    uint64_t id = 0;
    if (FILE* f = std::fopen("/dev/urandom", "rb")) {
        const size_t count = std::fread(&id, sizeof(id), 1, f);
        std::fclose(f);
        if (count == 1 && id) return id;
    }
    // These identify a trusted local session; they are not authentication keys.
    static std::atomic<uint64_t> counter{0x6d2b79f5};
    id = uint64_t(std::chrono::high_resolution_clock::now().time_since_epoch().count()) ^
         counter.fetch_add(0x9e3779b97f4a7c15ULL) ^ uint64_t(reinterpret_cast<uintptr_t>(&id));
    id = (id ^ (id >> 30)) * 0xbf58476d1ce4e5b9ULL;
    id = (id ^ (id >> 27)) * 0x94d049bb133111ebULL;
    return (id ^ (id >> 31)) | 1;
}
bool sameAddress(const sockaddr_in& a, const sockaddr_in& b) {
    return a.sin_family == b.sin_family && a.sin_port == b.sin_port &&
           a.sin_addr.s_addr == b.sin_addr.s_addr;
}
void initAddress(sockaddr_in& address) {
    address = {};
    address.sin_family = AF_INET;
#if defined(WOWEE_PS4) || defined(__FreeBSD__) || defined(__APPLE__)
    address.sin_len = sizeof(address);
#endif
}
bool readFile(const std::string& path, std::vector<uint8_t>& bytes, size_t maxSize) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return false;
    const std::streamoff length = file.tellg();
    if (length < 0 || uint64_t(length) > maxSize) return false;
    bytes.resize(size_t(length));
    file.seekg(0);
    return bytes.empty() || bool(file.read(reinterpret_cast<char*>(bytes.data()), length));
}
bool replacePathAtomically(const std::string& from,const std::string& to) {
#ifdef _WIN32
    // std::rename does not replace an existing destination on Windows, which
    // made every save after the first fail despite the fully written temp file.
    return MoveFileExA(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    return std::rename(from.c_str(),to.c_str())==0;
#endif
}
bool copyFileBytes(const std::string& from, const std::string& to) {
    FILE* in = std::fopen(from.c_str(), "rb");
    if (!in) return false;
    const std::string temp = to + ".tmp";
    FILE* out = std::fopen(temp.c_str(), "wb");
    if (!out) { std::fclose(in); return false; }
    bool ok = true;
    char buffer[16384];
    for (;;) {
        const size_t n = std::fread(buffer, 1, sizeof(buffer), in);
        if (n && std::fwrite(buffer, 1, n, out) != n) { ok = false; break; }
        if (n != sizeof(buffer)) { ok = !std::ferror(in); break; }
    }
    if (std::fclose(in) != 0) ok = false;
    if (std::fflush(out) != 0) ok = false;
#ifndef _WIN32
    if (::fsync(fileno(out)) != 0) ok = false;
#endif
    if (std::fclose(out) != 0) ok = false;
    if (ok && !replacePathAtomically(temp,to)) ok = false;
    if (!ok) std::remove(temp.c_str());
    return ok;
}
bool atomicWrite(const std::string& path, const std::vector<uint8_t>& bytes, bool backup) {
    const std::string temp = path + ".new";
    FILE* f = std::fopen(temp.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    if (std::fflush(f) != 0) ok = false;
#ifndef _WIN32
    if (::fsync(fileno(f)) != 0) ok = false;
#endif
    if (std::fclose(f) != 0) ok = false;
    if (ok && backup) {
        // Plain read/write copy rather than std::filesystem::copy_file: on the
        // console copy_file has failed (the B3 metadata copy moved off it for
        // the same reason), and a failed rotation here used to discard the
        // save that had just been written - every save after the first.
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) {
            if (!copyFileBytes(path, path + ".bak")) ok = false;
        }
    }
    if (ok && !replacePathAtomically(temp,path)) ok = false;
    if (!ok) std::remove(temp.c_str());
    return ok;
}
bool ensureDirectory(const std::string& path) {
    if (path.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
    return !ec && std::filesystem::is_directory(path, ec);
}
bool newer(uint32_t value, uint32_t previous) { return int32_t(value - previous) > 0; }
} // namespace

struct LocalRealm::Impl {
    std::array<uint32_t,12> multiCastSpells{}; // 4.366 the client totem bar
    core::SnapshotWriter autosave{[](const std::string& path, const std::vector<uint8_t>& bytes) {
        return atomicWrite(path, bytes, true);
    }};
    struct PetSpellCommit {
        uint64_t owner,actor,epoch;LocalPetSpellBook expected,committed;
        uint32_t number;std::vector<LocalPetSavedSpell> rows;std::string bar;
    };
    uint64_t petAutosaveReceipt=0;
    std::vector<PetSpellCommit> pendingPetAutosaveCommits;
    void consumePetAutosaveSuccess() {
        const auto receipt=autosave.takeSuccess();
        if(!receipt||receipt!=petAutosaveReceipt)return;
        for(auto& commit:pendingPetAutosaveCommits) {
            auto* record=findSaved(commit.owner);
            if(!record||!record->petStable.currentPet||record->petStable.currentPet->petNumber!=commit.number)continue;
            if(!gameplay.commitControlledPetSpellSave(commit.owner,commit.actor,commit.epoch,
                    commit.expected,std::move(commit.committed)))continue;
            record->petStable.currentPet->savedSpells=std::move(commit.rows);
            record->petStable.currentPet->actionBar=std::move(commit.bar);
        }
        petAutosaveReceipt=0;pendingPetAutosaveCommits.clear();
    }
    struct Identity {
        uint64_t a = 0, b = 0;
        bool operator==(const Identity& rhs) const { return a == rhs.a && b == rhs.b; }
    };
    struct SavedPlayer { Identity identity; LocalRealmPlayer player; LocalPetStable petStable; };
    static bool validStableRecords(const std::vector<SavedPlayer>& records,uint64_t next) {
        if(!next||next>(uint64_t(1)<<32))return false;
        std::unordered_set<uint32_t> numbers;
        for(const auto& record:records) {
            const auto& stable=record.petStable;if(!validLocalPetStable(stable))return false;
            auto add=[&](const LocalStablePetInfo& pet) {
                return pet.petNumber<next&&numbers.insert(pet.petNumber).second;
            };
            if(stable.currentPet&&!add(*stable.currentPet))return false;
            for(const auto& pet:stable.stabledPets)if(pet&&!add(*pet))return false;
            for(const auto& pet:stable.unslottedPets)if(!add(pet))return false;
        }
        return true;
    }
    struct ChatDelivery {uint32_t id=0;LocalChatLine line;double lastSent=-1;};
    struct ChatRequest {uint32_t id=0;LocalChatChannel channel;std::string text,target;double lastSent=-1,enqueued=0;};
    struct Peer {
        sockaddr_in address{};
        Identity identity;
        uint64_t guid = 0, session = 0, joinNonce = 0;
        uint32_t sequence = 0, lastCommand = 0;
        uint32_t bgSpiritRequestSequence=0;
        uint32_t lastChat=0,chatSerial=0;
        bool lastChatSuccess=false;
        std::string lastChatStatus;
        LocalChatRate chatRate;
        std::vector<ChatDelivery> chatOut;
        LocalGoAnimationOutbox goAnimations;
        bool lastCommandSuccess = false;
        std::string lastCommandStatus;
        double lastSeen = 0, lastSnapshot = -1, lastClock = -1;
        size_t auraCursor = 0;
        size_t castCursor = 0; double lastInspect = -1, lastInspectAchievements = -1; uint32_t movementReportSequence = 0; // P20 LAN267
        uint64_t combatLogSent = 0, combatLogPrevious = 0, noticeSent = 0, noticePrevious = 0; // P20 LAN268 each row goes out in two sends
        double lastMailQuery=-1;
        bool loading = true;
        double loadingSince = 0;
        uint32_t historyRevision = 0, historyCount = 0;
        size_t historyCursor = 0;
        std::vector<bool> historyAcked;
        std::vector<double> historySent;
        uint64_t merchantGuid = 0;
        uint32_t merchantRequest = 0;
        double lastMerchantQuery = -1, lastMerchantSnapshot = -1, lastPartySnapshot = -1, lastArenaTeamSnapshot=-1, lastSocialSnapshot=-1, lastGuildSnapshot=-1, lastGuildBankItems=-1, lastLootRolls=-1, lastMasterLoot=-1;
        bool lootRollsShown=false; // 4.862
        bool masterLootShown=false; // 4.1492
        double lastLootWindow=-1;bool lootWindowShown=false; // P20 LAN269
        uint64_t achievementDigest=0; double lastAchievementCheck=-1,lastAchievementSend=-1; // 4.889
        uint32_t guildBankRevisionSent=0; // 4.861
        uint64_t guildLogFingerprint=0;double lastGuildLog=-1; // 4.998
        uint32_t requestedArenaTeamRoster=0,arenaTeamRosterTick=0;
        double lastArenaTeamRosterSnapshot=-1;
        StableSubscription stable;
    };
    LocalRealmState state = LocalRealmState::Stopped;
    std::string realmName = "LAN Realm";
    double discoveryWindow = -1; unsigned discoveryReplies = 0;
    std::string error, status = "Local realm stopped", directory, actionStatus;
    // World entry recovery (local_entry_recovery.hpp): the floor sampler over the client's map data, and the line the
    // character screen / the world shows for what the last start or relocation corrected.
    LocalGroundSampler entryFloorSampler;
    std::string entryNotice;
    uint64_t actionStatusRevision = 0;
    LocalGameplay gameplay;
    // Solo-Balance (local_solo_balance.hpp): the options the settings asked for, and what the gameplay is given - only a
    // single-player realm (no LAN peer can exist there) hands them on, with its own character's guid; any other state
    // gives the default, every rule off, so a LAN host and its guests run AzerothCore's rules.
    LocalSoloBalance soloBalanceOptions;
    LocalSoloBalance effectiveSoloBalance() const {
        if(state!=LocalRealmState::SinglePlayer||!peers.empty()||!self.guid||!soloBalanceOptions.enabled)return {};
        LocalSoloBalance live=soloBalanceOptions;live.player=self.guid;return live;
    }
    void pushSoloBalance(){if(gameplay.soloBalance()!=effectiveSoloBalance())gameplay.setSoloBalance(effectiveSoloBalance());}
    std::function<std::optional<bool>(uint32_t)> petSpellMetadataResolver;
    LocalStableSlotPrices stableSlotPrices;
    uint64_t stableOwnerViewSerial=0;
    LocalStableOwnerView stableQuery,localStableOwner;
    uint32_t stableRequestSerial=0;
    uint64_t stableUiRevision=0,stableCollectingRevision=0;
    std::vector<uint8_t> stableIncoming;
    std::vector<bool> stablePartsReceived;
    double stableLastQuery=-1,stableLocalRefresh=-1;
    size_t stableSendCursor=0;
    LocalGoAnimationInbox goAnimationInbox;
    uint32_t goAnimationSerial=0;
    size_t goAnimationCursor=0;
    LocalPartyDirector partyDirector;
    LocalBattlegroundDirector battlegroundDirector;
    struct BattlegroundTransfer {
        uint64_t match=0;
        uint32_t world=0,revision=0;
        LocalRealmPlayer source;
        LocalPvpLocation exit;
        bool activeEver=false;
        bool startPowersApplied=false; // Session-only: one start reset, not active healing.
        bool resultApplied=false; // Session-only: EndBattleground once, not a repeat heal.
    };
    std::map<uint64_t,BattlegroundTransfer> battlegroundTransfers;
    std::map<uint64_t,uint64_t> battlegroundPreparationResetAt; // One clock per actual match.
    std::vector<LocalBgBattlemaster> battlemasters;
    LocalBgOwnerView localBattleground;
    uint32_t battlegroundTick = 0, battlegroundSequence = 0;
    std::map<uint64_t,std::vector<LocalArenaScoreIdentity>> arenaScoreIdentities;
    std::map<uint64_t,std::array<int32_t,2>> arenaScoreTeamRatingChanges;
    std::vector<LocalArenaMatchResult> arenaResultJournal;
    uint64_t arenaMatchSequence=1;
    uint64_t nextStablePetNumber=1;
    // Playerbots' pets (LocalBotDirector::tendPet through the player's own Tame Beast, Call Pet and summon paths): the
    // stable each bot's pet is born into, recalled from and retired to - transient like the bot, never saved - and their
    // numbers, from a range of their own so the durable counter never moves for a bot.
    std::unordered_map<uint64_t,LocalPetStable> botStables;
    uint64_t nextBotPetNumber=0xF0000000u;
    bool botOwner(const LocalRealmPlayer& owner) const {
        return localBotGuid(owner.guid)&&botDirector.state(owner.guid)&&
            std::any_of(botPlayers.begin(),botPlayers.end(),[&](const LocalRealmPlayer& b){return &b==&owner;});
    }
    LocalArenaTeamStore arenaTeams;
    uint32_t arenaWeekPeriod=0;
    double arenaWeekRetryAfter=0;
    LocalArenaTeamDirector arenaTeamDirector;
    LocalArenaTeamView localArenaTeamView;
    uint64_t arenaTeamRevision=0;
    uint32_t arenaTeamTick=0,arenaTeamSequence=0;
    double lastArenaTeamRefresh=-1;
    LocalArenaTeamRosterView localArenaTeamRosterView;
    uint64_t arenaTeamRosterRevision=0;
    uint32_t arenaTeamRosterTick=0,arenaTeamRosterSequence=0;
    LocalArenaScoreView localArenaScore;
    uint32_t arenaScoreTick=0,arenaScoreSequence=0;
    LocalArenaScorePageAssembler arenaScorePages;
    // the owner's achievement state (achievements, criteria, explored zones, titles, honourable kills), paged.
    uint32_t achievementTick=0,achievementSequence=0,achievementCollecting=0;
    std::vector<uint8_t> achievementBytes;std::vector<bool> achievementReceived;
    LocalWsgView localWsg;
    uint32_t wsgTick=0,wsgSequence=0;
    double wsgLastReceived=-1;
    void clearWsgTracking(){localWsg={};wsgTick=wsgSequence=0;wsgLastReceived=-1;}
    LocalAbView localAb;
    uint32_t abTick=0,abSequence=0;
    double abLastReceived=-1;
    void clearAbTracking(){localAb={};abTick=abSequence=0;abLastReceived=-1;localEy={};eyTick=eySequence=0;eyLastReceived=-1;
        localAv={};avTick=avSequence=0;avLastReceived=-1;localOutdoor.clear();outdoorTick=outdoorSequence=0;outdoorLastReceived=-1;
        localSa={};saTick=saSequence=0;saLastReceived=-1;localIc={};icTick=icSequence=0;icLastReceived=-1;}
    LocalIcView localIc; // 4.950 the Isle of Conquest LAN view
    uint32_t icTick=0,icSequence=0;
    double icLastReceived=-1;
    LocalSaView localSa; // 4.944 the Strand of the Ancients LAN view
    uint32_t saTick=0,saSequence=0;
    double saLastReceived=-1;
    LocalEyView localEy; // 4.904 the Eye of the Storm LAN view
    LocalAvView localAv; // 4.910 the Alterac Valley LAN view
    uint32_t avTick=0,avSequence=0;
    double avLastReceived=-1;
    uint32_t eyTick=0,eySequence=0;
    double eyLastReceived=-1;
    // the outdoor PvP world states of this guest (OutdoorPvP::FillInitialWorldStates and the slider).
    std::vector<std::pair<uint32_t,uint32_t>> localOutdoor;
    uint32_t outdoorTick=0,outdoorSequence=0;
    double outdoorLastReceived=-1;
    std::map<uint64_t,LocalBgSpiritRequest> bgSpiritSubscriptions;
    LocalBgSpiritView localBgSpirit;
    LocalBgSpiritRequest localBgSpiritQuery;
    uint32_t bgSpiritTick=0,bgSpiritSequence=0,bgSpiritClientSerial=0;
    bool bgSpiritRequestPending=false;
    double bgSpiritRequestStarted=-1,lastBgSpiritRequest=-1,bgSpiritLastReceived=-1;
    void clearBgSpiritTracking() {
        bgSpiritSubscriptions.clear();localBgSpirit={};localBgSpiritQuery={};bgSpiritTick=bgSpiritSequence=0;
        bgSpiritRequestPending=false;bgSpiritClientSerial=0;bgSpiritRequestStarted=lastBgSpiritRequest=bgSpiritLastReceived=-1;
    }
    LocalPartyView localParty;
    struct { uint32_t tick=0; uint32_t received=0; std::vector<LocalPartyMember> members; } partyPending; // 4.866 the pages of one snapshot
    std::vector<std::string> ignoreNames;
    bool ignoreWritable=true;
    std::vector<LocalFriend> friends; // 4.851 the character's friends list (SocialMgr's SOCIAL_FLAG_FRIEND rows)
    bool friendsWritable=true;
    std::vector<LocalEquipmentSet> equipmentSets;bool equipmentSetsWritable=true;uint64_t equipmentSetRevision=0; // 4.864
    std::vector<LocalReadyCheck> readyChecks;
    std::vector<LocalTrade> trades;
    LocalReadyCheck localReady;
    LocalTrade localTrade;
    // guilds: the host's registry (saved beside the realm), pending invitations, each peer's view.
    std::vector<LocalGuild> guilds;
    std::map<uint64_t,std::vector<LocalChannelMembership>> channelMembers; // 4.857 host: each connected player's channels
    std::map<std::string,LocalChannelRoom> channelRooms; // 4.1887 host: each channel's rights (team:name[:zone])
    std::vector<std::string> ownChannels; // 4.857 this client's joined channels (rejoined at a zone change)
    uint32_t reportedZone=0,reportedArea=0; // 4.926 the zone and area this guest last told the authority
    struct GuildInvite { uint32_t id=0,guild=0; uint64_t invitee=0; std::string inviter; double deadline=0; };
    std::vector<GuildInvite> guildInvites;
    uint32_t guildBankRevision=1; // 4.861 every committed bank change
    uint32_t nextGuild=0,nextGuildInvite=0,guildSerial=0,guildReceived=0;bool guildsLoaded=false,guildsWritable=true;
    LocalGuildView localGuild;uint64_t guildRevision=0;
    std::unordered_map<uint32_t,std::array<uint64_t,8>> partyIcons; // 4.855 Group::SetTargetIcon per party
    std::vector<LocalDuel> duels; // 4.850
    LocalDuel localDuel;
    uint32_t nextDuel=0;
    uint32_t nextReady=0,nextTrade=0,socialSerial=0,socialReceived=0;
    uint64_t socialRevision=0;
    LocalChatRate localChatRate;
    std::vector<LocalChatLine> chatInbox;
    std::deque<ChatRequest> chatPending;
    uint32_t chatRequestSerial=0,chatReceived=0;
    size_t chatCursor=0;
    void clearChat() {
        chatInbox.clear();chatPending.clear();chatRequestSerial=chatReceived=0;chatCursor=0;channelMembers.clear();channelRooms.clear();ownChannels.clear(); // 4.857, 4.1887
        localChatRate={};for(auto& peer:peers){peer.chatOut.clear();peer.lastChat=peer.chatSerial=0;peer.chatRate={};}
    }
    uint64_t partyRevision = 0, partyRosterRevision = 0;
    uint32_t partyTick = 0, partySequence = 0;
    double lastPartyRefresh = -1;
    // Playerbots. They are LocalRealmPlayers with nobody at the controls, held
    // beside the roster rather than inside it: a bot must not occupy a console
    // slot, must not appear in the character list, and must not be saved as
    // somebody's hero - but it does have to be simulated and replicated like
    // any other player, which is what activePlayers() and refreshPlayers() do
    // with them below.
    LocalBotDirector botDirector;
    std::vector<LocalRealmPlayer> botPlayers;
    /// Whether the tick has already said what it decided about bots. One line
    /// per realm, not one per frame.
    bool botsReported = false;
    uint8_t requestedRace = 1, requestedClass = 1, requestedGender = 0, characterSlot = 0;
    uint8_t requestedSkin = 0, requestedFace = 0, requestedHairStyle = 0, requestedHairColor = 0, requestedFacialHair = 0;
    bool requestedFemaleModel = false;
    std::vector<LocalInstanceState> restoredInstances;
    std::vector<LocalInstanceRespawnState> restoredInstanceRespawns; // 2.96 Save48
    std::vector<LocalInstanceObjectState> restoredInstanceObjects; // 2.97 Save49
    std::vector<LocalInstanceEntryTime> restoredInstanceEntries; // 3.00 Save51
    mutable std::vector<LocalRealmNpc> npcView;
    // The authority's own summons on this character's map, beside the NPC view
    // and rebuilt with it. A guest keeps the replicated roster in gameplay.
    mutable std::vector<LocalRealmPet> petView;
    struct PendingCommand { uint32_t id; LocalRealmCommand command; double lastSent = -1; double enqueued = 0; };
    std::deque<PendingCommand> pendingCommands;
    uint32_t nextCommand = 0, progressSequence = 0, vitalsSequence = 0, worldSequence = 0, worldTick = 0, collectingWorld = 0;
    uint32_t historyRevision = 0, collectingHistory = 0, collectingHistoryCount = 0;
    std::vector<uint32_t> historyIds;
    std::vector<bool> historyReceived;
    struct PendingProgress { LocalRealmPlayer player; uint32_t sequence, historyRevision, historyCount; };
    std::optional<PendingProgress> pendingProgress;
    uint32_t collectingProgress = 0;
    uint16_t progressTotal = 0;
    std::array<uint8_t, MaxOwnerProgressBytes> progressBytes{};
    std::array<bool, MaxProgressChunks> progressReceived{};
    uint8_t worldParts = 0;
    std::array<std::vector<LocalRealmNpc>, MaxNpcPages> worldChunks;
    std::array<bool, MaxNpcPages> worldReceived{};
    // The pet deck, assembled exactly like the NPC one and committed only when
    // every page of a tick has arrived: a half-received roster would make a
    // summon flicker in and out beside its owner.
    uint32_t petTick = 0, petSequence = 0, collectingPets = 0;
    uint32_t projectileTick=0,projectileSequence=0;
    uint8_t petParts = 0;
    std::array<std::vector<LocalRealmPet>, MaxPetPages> petChunks;
    std::array<bool, MaxPetPages> petReceived{};
    // LAN110: the summoned object deck a guest collects.
    // 2.97 (LAN114) the guest's copy of its instance's changed objects.
    uint32_t instanceObjectTick=0,instanceObjectSequence=0,collectingInstanceObjects=0;
    uint32_t motionTransportTick=0,motionTransportSequence=0; // P16 the instance hulls' deck
    uint8_t instanceObjectParts=0;
    std::array<std::vector<LocalInstanceObjectState>,MaxInstanceObjectPages> instanceObjectChunks;
    std::array<bool,MaxInstanceObjectPages> instanceObjectReceived{};
    std::vector<LocalInstanceObjectState> remoteInstanceObjects;
    std::vector<LocalInstanceObjectState> remoteWorldObjects; // 4.1103 the open world's script objects (deck instance 0)
    bool instanceObjectsReady=false;uint32_t instanceObjectMap=0,instanceObjectInstance=0;
    uint32_t transientTick=0,transientSequence=0,collectingTransient=0;
    bool transientObjectsReady=false;
    uint32_t transientMap=0,transientInstance=0,transientPositionRevision=0,transientPhase=0;
    uint32_t collectingTransientMap=0,collectingTransientInstance=0,collectingTransientRevision=0,collectingTransientPhase=0;
    double transientLastReceived=0;
    uint8_t transientParts=0;
    std::array<std::vector<LocalTransientObjectView>,MaxTransientObjectPages> transientChunks;
    std::array<bool,MaxTransientObjectPages> transientReceived{};
    void clearTransientObjectTracking() {
        gameplay.setRemoteTransientObjects({});
        transientSequence=transientTick=collectingTransient=0;transientParts=0;
        transientReceived.fill(false);for(auto& page:transientChunks)page.clear();
        transientObjectsReady=false;transientMap=transientInstance=transientPositionRevision=transientPhase=0;
        collectingTransientMap=collectingTransientInstance=collectingTransientRevision=collectingTransientPhase=0;
        transientLastReceived=0;
    }
    uint32_t gameObjectTick=0,gameObjectSequence=0,collectingGameObjects=0;
    uint32_t gameObjectMap=0,gameObjectInstance=0,gameObjectPositionRevision=0,gameObjectPhase=0;
    bool gameObjectsReady=false;
    uint8_t gameObjectParts=0;
    std::vector<LocalGameObjectState> remoteGameObjects;
    std::array<std::vector<LocalGameObjectState>,MaxGameObjectPages> gameObjectChunks;
    std::array<bool,MaxGameObjectPages> gameObjectReceived{};
    // Save42/LAN100: one authority lifecycle per authored world schedule.
    // Guests replace this only from a complete context-matched deck.
    std::vector<LocalWorldEventState> worldEvents;
    std::vector<LocalHolidayDefinition> holidayCalendar;
    uint32_t worldEventTick=0,worldEventSequence=0;
    uint32_t worldEventMap=0,worldEventInstance=0,worldEventPositionRevision=0;
    bool worldEventsReady=false;
    double worldEventMillisRemainder=0;
    // the wall-clock events' last evaluation: the calendar second and
    // each state it left. Same second and an untouched state give the same
    // answer, so the per-frame re-evaluation (a calendar read and holiday
    // vectors per event) is skipped; the active set is republished on change.
    bool wallClockCacheValid=false;LocalCalendarTime wallClockCacheTime{};
    std::vector<LocalWorldEventState> wallClockCacheStates;std::vector<uint32_t> publishedActiveEvents;bool activeEventsPublished=false;
    uint32_t vehicleCastTick=0,vehicleCastSequence=0;
    uint32_t vehicleCastMap=0,vehicleCastInstance=0,vehicleCastPositionRevision=0,vehicleCastPhase=0;
    bool vehicleCastsReady=false;
    uint32_t dialogueTick=0,dialogueSequence=0,collectingDialogues=0;
    uint32_t dialogueMap=0,dialogueInstance=0,dialoguePositionRevision=0;
    uint8_t dialogueParts=0,dialogueTotal=0;
    bool dialoguesReady=false;
    std::array<std::vector<LocalScriptDialogue>,MaxScriptDialoguePages> dialogueChunks;
    std::array<bool,MaxScriptDialoguePages> dialogueReceived{};
    // The auction board as a guest sees it. The host's own board lives in
    // botDirector; a guest has no director, so the replicated copy is what
    // auctions() returns there. Assembled page by page like the NPC list, and
    // only swapped in once every page of a tick has arrived - a half-received
    // board would flicker listings in and out of the browse window.
    std::vector<LocalAuction> remoteAuctions;
    LocalMailbox mailbox;
    uint64_t mailRevision=1,mailResultRevision=0;
    bool mailResultSuccess=false;
    uint32_t mailTick=0,mailSequence=0,collectingMail=0;
    uint8_t mailParts=0;
    std::vector<LocalMail> remoteMail;
    std::array<std::vector<LocalMail>,LocalMailbox::MaxInbox> mailChunks;
    std::array<bool,LocalMailbox::MaxInbox> mailReceived{};
    double lastMailRequest=-1;
    uint32_t auctionTick = 0, auctionSequence = 0, collectingAuctions = 0;
    uint8_t auctionParts = 0;
    std::array<std::vector<LocalAuction>, MaxAuctionPages> auctionChunks;
    std::array<bool, MaxAuctionPages> auctionReceived{};
    // Only the selected vendor is retained, and only complete snapshot pages
    // commit. The buyback copy belongs to this owner and never public Progress.
    uint64_t merchantGuid = 0;
    uint32_t merchantRequest = 0, merchantTick = 0, merchantSequence = 0, collectingMerchant = 0;
    double lastMerchantRequestSend = -1;
    uint8_t merchantParts = 0;
    bool collectingMerchantAllowed = false;
    uint32_t collectingBuybackSerial = 0;
    std::vector<LocalMerchantBuyback> remoteBuyback, collectingBuyback;
    std::vector<MerchantOfferState> remoteMerchant;
    std::array<std::vector<MerchantOfferState>, MaxMerchantPages> merchantChunks;
    std::array<bool, MaxMerchantPages> merchantReceived{};
    socket_t socket = INVALID_SOCK;
    sockaddr_in host{};
    uint16_t port = 0;
    uint64_t realmId = 0, session = 0, joinNonce = 0, legacyProbeNonce = 0;
    Identity identity;
    std::array<Identity, LocalRealm::MaxCharacterSlots> lobbyIdentities{};
    std::vector<LocalSavedCharacter> remoteCharacters;
    // One bounded, retransmitted request at a time. No world handshake during selection.
    uint64_t lobbyNonce = 0, expectedRealmId = 0, selectedGuid = 0, rosterRevision = 0;
    uint8_t lobbyOperation = 0, lobbySlot = 0; // 0=query, 1=create, 2=delete, 3=character change (4.1907)
    LocalCharacterChange lobbyChange;           // 4.1907 the guest's pending change, for a retransmitted request
    std::optional<uint8_t> lobbyChangeResponse; // 4.1907 the host's ResponseCode for it, until the application takes it
    LocalAreaResolver areaResolver;             // 4.1907 the map data's Map::GetZoneId, for a faction change's flight paths
    bool lobbyPending = false, rosterReady = false, worldLoading = false;
    double lobbyStarted = 0, lobbySent = -1, joinStarted = 0;
    double reconnectUntil = 0; // 4.969 a lost connection retried until then; zero when not reconnecting
    Writer lobbyPayload;
    struct LobbyReplyCache { Identity identity; uint64_t nonce; sockaddr_in address; Writer reply; double time; };
    std::deque<LobbyReplyCache> lobbyReplies;
    LocalRealmPlayer self;
    std::vector<LocalRealmPlayer> players;
    std::vector<LocalRealmPlayer*> activePlayerScratch;
    std::vector<SavedPlayer> saved;
    std::vector<Peer> peers;
    struct CancelledJoin { Identity identity; uint64_t nonce; double time; };
    std::deque<CancelledJoin> cancelledJoins;
    void rememberCancelled(const Identity& id,uint64_t nonce) {
        while(!cancelledJoins.empty() && now-cancelledJoins.front().time>30.0)cancelledJoins.pop_front();
        for(const auto& old:cancelledJoins)if(old.identity==id && old.nonce==nonce)return;
        if(cancelledJoins.size()>=256)cancelledJoins.pop_front();
        cancelledJoins.push_back({id,nonce,now});
    }
    bool joinCancelled(const Identity& id,uint64_t nonce) const {
        for(const auto& old:cancelledJoins)if(old.identity==id && old.nonce==nonce && now-old.time<=30.0)return true;
        return false;
    }
    void resetSavedSession(uint64_t guid) {
        // a departed guest's (left, timed out, refused) reported zone and area go with its session: a rejoin reports them
        // again (setLocalArea runs every frame and its reported pair is reset on connect), so no stale area keeps feeding area
        // auras, spell_area phases or area quest credit while the character is away.
        if(guid!=self.guid)gameplay.setPlayerArea(guid,0,0);
        if(auto* record=findSaved(guid)){
            auto& player=record->player;
            gameplay.detachVehicle(player);
            player.attackTarget=0;player.attackTimer=player.offHandTimer=0;player.meleeViews={};player.meleeSerial=0;
            clearLocalCombo(player);
            player.castingSpellId=player.castRemainingMs=player.castTotalMs=0;clearLocalPreparedCost(player);
            player.castPushbackMs=player.castPushbackCount=0;
            player.castTarget=0;player.castStatus=LocalCastStatus::None;
            dirty=true;
        }
    }
    void sendDeparture() {
        if(socket==INVALID_SOCK)return;
        // Small redundant datagrams, no blocking wait/sleep in render or error
        // callbacks. Session/nonce validation makes delayed duplicates harmless.
        if(state==LocalRealmState::Connected && session){
            Writer w;writePosition(w,self);w.u32(self.positionRevision);w.u32(self.instanceId);
            for(int n=0;n<3;++n)send(Message::Leave,session,w,host);
        } else if(state==LocalRealmState::Connecting && joinNonce && identity.a && identity.b){
            Writer w;w.u64(identity.a);w.u64(identity.b);
            for(int n=0;n<3;++n)send(Message::AbortJoin,joinNonce,w,host);
        } else if(state==LocalRealmState::Hosting){
            Writer empty;
            for(const auto& peer:peers)for(int n=0;n<3;++n)send(Message::Leave,peer.session,empty,peer.address);
        }
    }
    uint32_t sequence = 0, incomingSequence = 0;
    size_t playerLimit = LocalRealm::DefaultPlayers, sendCursor = 0;
    unsigned helloBudget = 4;
    uint32_t playerTick = 0, playerSequence = 0, collectingPlayers = 0, collectingPlayerSequence = 0;
    uint8_t playerParts = 0, playerTotal = 0;
    std::array<std::vector<LocalRealmPlayer>, MaxPlayerPages> playerChunks;
    std::array<bool, MaxPlayerPages> playerReceived{};
    struct PublicCharacterAuras {
        uint32_t sequence=0,iconsSequence=0,map=0,instance=0,revision=0,phase=0;
        bool stateReady=false,iconsReady=false;
        std::vector<LocalHealingAuraView> healing,harmful;
        std::vector<LocalOwnerAuraView> icons;
    };
    std::unordered_map<uint64_t,PublicCharacterAuras> publicCharacterAuras;
    // P20 LAN267 the other characters' public casts a guest received (PlayerCasts), keyed like the public auras: a record only
    // holds while the character stands where it was sent (map, instance, position revision, phase) and is younger than a second.
    struct PublicCast {
        uint32_t map=0,instance=0,revision=0,phase=0,spell=0,remaining=0,total=0,sequence=0,pushback=0,castRevision=0,lastSpell=0;
        uint64_t target=0,lastTarget=0; LocalCastStatus status=LocalCastStatus::None; bool channel=false; double received=0;
    };
    std::unordered_map<uint64_t,PublicCast> publicCasts;
    uint32_t playerCastTick=0,playerCastSequence=0;
    // P20 LAN267 text emote animations: the authority's log (repeated to the guests for two seconds, so a lost datagram is
    // made good), the serial a guest last took, and what the local presentation has not taken yet.
    struct EmoteRecord { LocalPlayerEmote emote; double at=0; };
    std::deque<EmoteRecord> emoteLog;
    std::vector<LocalPlayerEmote> emoteInbox;
    uint32_t emoteSerial=0,emoteSerialSeen=0;
    // P20 LAN267 the members' answers to a shared quest: the authority's log (repeated to the sharer for two seconds), the
    // serial a guest last took, and what the local presentation has not taken yet.
    struct QuestPushRecord { LocalQuestPushResult result; double at=0; };
    std::deque<QuestPushRecord> questPushLog;
    std::vector<LocalQuestPushResult> questPushInbox;
    uint32_t questPushSerial=0,questPushSerialSeen=0;
    // P20 LAN267 inspect: the answers in hand (host: computed at the request; guest: InspectReply) and the guest's open request.
    std::unordered_map<uint64_t,LocalInspectView> inspectViews;
    uint32_t inspectViewRevision=0,inspectRequestId=0; uint64_t inspectRequestGuid=0; double inspectRequestAt=-1;
    // P20 LAN267 UnitMovement: what this console's client reports of its own movement input (sent with Position), and the
    // movement state of the units around it (host: the authority's view, refreshed with the roster; guest: the last complete
    // UnitMovement tick, bound to the map, instance and position revision it was sent for).
    uint32_t reportedMoveFlags=0; float reportedPitch=0; uint8_t reportedJump=0;
    std::unordered_map<uint64_t,LocalUnitMovement> unitMovements;
    struct UnitMovementAssembly { uint32_t tick=0,map=0,instance=0,revision=0; uint8_t pages=0; uint32_t received=0; std::vector<LocalUnitMovement> rows; };
    UnitMovementAssembly unitMovementPending;
    uint32_t unitMovementTick=0,unitMovementSequence=0,unitMovementRevision=0,unitMovementMap=0,unitMovementInstance=0,unitMovementPosition=0;
    double unitMovementReceived=-1,unitMovementRefreshed=-1;
    // P20 LAN268 ThreatLists: the threat lists of the creatures around this console (host: the authority's, refreshed with the
    // roster; guest: the last complete tick, bound to the map, instance and position revision it was sent for).
    std::unordered_map<uint64_t,LocalNpcThreatList> threatLists;
    struct ThreatListPiece { uint8_t page=0; uint64_t npc=0; LocalNpcThreatList list; };
    struct ThreatListAssembly { uint32_t tick=0,map=0,instance=0,revision=0; uint8_t pages=0; uint32_t received=0; std::vector<ThreatListPiece> rows; };
    ThreatListAssembly threatListPending;
    uint32_t threatListTick=0,threatListSequence=0,threatListRevision=0,threatListMap=0,threatListInstance=0,threatListPosition=0;
    double threatListReceived=-1,threatListRefreshed=-1;
    // P20 LAN268 PlayerZones: the zones of the other characters of this console's team (guest: the last tick received).
    std::unordered_map<uint64_t,uint32_t> playerZones; uint32_t playerZoneTick=0,playerZoneSequence=0;
    // P20 LAN268 CombatLogs / UnitNotices: what this console has not presented yet (host: its authority's, guest: received)
    // and the newest authority sequence of each taken.
    std::vector<LocalCombatLogRow> combatLogInbox; uint64_t combatLogLatest=0;
    std::vector<LocalUnitNotice> noticeInbox; uint64_t noticeLatest=0;
    // P20 LAN267 inspected achievements (host: computed at the request; guest: the assembled InspectAchievementsReply pages)
    // and the guest's open request.
    std::unordered_map<uint64_t,LocalInspectAchievements> inspectAchievementViews;
    uint32_t inspectAchievementRevision=0,inspectAchievementRequestId=0,inspectAchievementTick=0; uint64_t inspectAchievementGuid=0;
    double inspectAchievementAt=-1,lastInspectAchievementSend=-1;
    std::vector<uint8_t> inspectAchievementBytes; std::vector<bool> inspectAchievementParts;
    double now = 0, lastSend = -1, lastHello = -1, lastSeen = 0, lastSave = 0;
    float singleElapsed = 0;
    std::chrono::steady_clock::time_point lastPump = std::chrono::steady_clock::now();
    LocalDayClock dayClock;
    LocalWallClockFollower wallClock;
    bool wallClockReadFailed = false;
    uint32_t clockSequence = 0;
    double lastClockSend = -1;
    Impl() {
        gameplay.setAuraOwnerProvider([this]{dirty=true;return allAuraOwners();});
        gameplay.setPvpLifecycleObserver([this](uint64_t match){observeArenaLifecycle(match);});
        gameplay.setPetBirthAuthority([this](LocalRealmPlayer& owner,LocalRealmPet& actor){
            return admitPetBirth(owner,actor);
        });
        // Player::RemovePet -> Pet::SavePetToDB of a hunter pet: the record
        // takes the live state; NOT_IN_SLOT moves it out of the current slot and
        // AS_DELETED (abandon) forgets it.
        gameplay.setPetRetireAuthority([this](uint64_t owner,const LocalRealmPet& actor,LocalPetSaveSlot mode){
            if(!authoritative())return;
            // A playerbot's hunter pet goes back into its transient stable (Revive Pet and Call Pet find it there).
            const auto botStable=localBotGuid(owner)&&botDirector.state(owner)?botStables.find(owner):botStables.end();
            auto* record=botStable==botStables.end()?findSaved(owner):nullptr;
            auto* stable=botStable!=botStables.end()?&botStable->second:record?&record->petStable:nullptr;
            if(!stable||!validLocalPetStable(*stable))return;
            auto staged=*stable;
            if(!staged.currentPet||staged.currentPet->petNumber!=actor.petNumber||staged.currentPet->type!=LocalStablePetType::Hunter)return;
            auto& info=*staged.currentPet;
            info.level=actor.level;info.health=actor.dead?0:actor.health;info.mana=actor.power;
            info.happiness=actor.petHappiness;info.experience=actor.petExperience;info.name=actor.name;info.wasRenamed=actor.petWasRenamed; // 4.1020
            info.reactState=uint8_t(actor.react);info.displayId=actor.displayId;
            // Pet::_SaveSpells: the learned spells with their autocast state.
            info.savedSpells.clear();
            for(const auto& [id,known]:actor.spellBook.spells)
                if(known.state!=LocalPetSpellState::Removed)info.savedSpells.push_back({id,known.active});
            std::sort(info.savedSpells.begin(),info.savedSpells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            const auto timestamp=std::time(nullptr);
            if(timestamp>=0&&uint64_t(timestamp)<=UINT32_MAX)info.lastSaveTime=uint32_t(timestamp);
            if(!localRemoveCurrentStablePet(staged,actor.petNumber,mode))return;
            if(!validLocalPetStable(staged))return;
            *stable=std::move(staged);dirty=dirty||record;
        });
        gameplay.setPetRecallAuthority([this](LocalRealmPlayer& owner,uint32_t entry)->std::optional<LocalStablePetInfo>{
            if(!authoritative())return std::nullopt;
            const LocalPetStable* stable=nullptr;
            if(botOwner(owner)){const auto it=botStables.find(owner.guid);if(it!=botStables.end())stable=&it->second;}
            else if(socialPlayer(owner.guid)==&owner)if(const auto* record=findSaved(owner.guid))stable=&record->petStable;
            if(!stable||!validLocalPetStable(*stable))return std::nullopt;
            const auto selected=localPetInfoForLoad(*stable,entry,0,false);
            return selected.first?std::optional<LocalStablePetInfo>(*selected.first):std::nullopt;
        });
        gameplay.setPersonalArenaRatingProvider([this](uint64_t guid,uint32_t minSlot){
            // Player::GetMaxPersonalArenaRatingRequirement: slots 0/1/2 are the 2v2/3v3/5v5 teams.
            uint32_t best=0;
            for(uint32_t slot=minSlot;slot<3;++slot) {
                const uint8_t type=slot==0?2:slot==1?3:5;
                const auto* team=arenaTeams.teamFor(guid,type);if(!team)continue;
                const auto* member=LocalArenaTeamStore::member(*team,guid);if(!member)continue;
                best=std::max(best,std::min(member->personalRating,team->rating));
            }
            return best;
        });
        gameplay.setPvpResurrectionReadyProvider([this](uint64_t guid){
            if(!authoritative())return false;
            return socialPlayer(guid)!=nullptr;
        });
        wallClock.poll(true, steadySeconds(), 0, dayClock, readLocalClockHours);
    }
    bool dirty = false;
    unsigned arenaCommitDepth=0;
    bool authoritative() const {
        return state == LocalRealmState::SinglePlayer || state == LocalRealmState::Hosting;
    }
    uint32_t networkContentFingerprint() const {
        // Hash current validated geometry, never fold successive installs into
        // shared content. Reordering/reinstall/restart must not change admission.
        uint32_t hash=localGameObjectDisplayBoundsFingerprint(gameplay.gameObjectDisplayBounds(),gameplay.content().fingerprint);
        hash=localWsgSpellMetadataFingerprint(gameplay.wsgSpellMetadata(),hash);
        // the generated script tables are compiled in, not part of the catalog: a guest built from other generated
        // scripts (another release's ports or SmartAI rows) decodes the host's creature casts, ports and instance states
        // with tables that differ from the host's. The value changes, not the Hello layout, so no protocol bump.
        {const uint32_t scripts=LocalGameplay::generatedScriptFingerprint();for(unsigned byte=0;byte<4;++byte)hash=(hash^uint8_t(scripts>>(byte*8)))*16777619U;}
        const auto& rows=gameplay.humanRatingRatios();
        const auto& profiles=battlegroundDirector.profiles();
        if(rows.empty() && profiles.empty())return hash;
        const auto mix=[&](uint32_t word){for(unsigned byte=0;byte<4;++byte)hash=(hash^uint8_t(word>>(byte*8)))*16777619U;};
        if(!rows.empty()){mix(0x48524352);mix(uint32_t(rows.size()));
        for(const auto& row:rows) {
            mix(row.clazz);mix(row.level);
            for(const auto value:row.criticalTaken){uint32_t bits=0;std::memcpy(&bits,&value,sizeof(bits));mix(bits);}
        }
        }
        if(!profiles.empty()) {
            mix(0x42475035);mix(uint32_t(profiles.size()));
            for(const auto& profile:profiles) {
                mix(profile.id);mix(profile.map);mix(profile.arena);mix(profile.minTeam);mix(profile.maxTeam);mix(profile.preparationMs);
                for(const auto& start:profile.start){mix(start.map);for(float value:{start.x,start.y,start.z,start.facing}){uint32_t bits=0;std::memcpy(&bits,&value,4);mix(bits);}}
                mix(uint32_t(profile.brackets.size()));for(const auto& bracket:profile.brackets){mix(bracket.minLevel);mix(bracket.maxLevel);}
                mix(uint32_t(profile.pool.size()));for(const auto& choice:profile.pool){mix(choice.profile);mix(choice.weight);}
            }
            mix(uint32_t(battlemasters.size()));for(const auto& binding:battlemasters){mix(binding.entry);mix(binding.profile);}
        }
        return hash;
    }
    // the guest's connection to its host went silent in the world: keep the character, drop the session,
    // its queued commands and chat, and hello again (the host saved the character when it dropped the peer, and
    // takes the same identity back once ReconnectSilence has passed).
    void beginReconnect(const char* why = nullptr) {
        reconnectUntil = now + ReconnectWindow;
        // the dropped commands are rolled back on this side: the host either ran one (its result is in the
        // next snapshot) or never saw it, and the welcome below starts a new session whose ids begin again at 1.
        // Each is reported as not done; a pending mail action resolves its window instead of waiting forever.
        const size_t dropped = pendingCommands.size();
        for (const auto& action : pendingCommands)
            if (mailActionKind(action.command.action)) { mailResultSuccess = false; ++mailResultRevision; }
        pendingCommands.clear(); chatPending.clear(); pendingProgress.reset();
        // the host's new Peer starts lastCommand, lastChat and chatSerial at zero (it requires id == last + 1),
        // so the guest's own counters restart with the session; keeping them made every command after a reconnect
        // unexecutable (ack timeout, session lost) and dropped every chat delivery as a duplicate.
        nextCommand = 0; chatRequestSerial = 0; chatReceived = 0;
        session = 0; selectedGuid = self.guid; expectedRealmId = realmId;
        joinNonce = uniqueId(); legacyProbeNonce = uniqueId(); joinStarted = now; lastHello = -1;
        state = LocalRealmState::Connecting;
        actionStatus = status = why ? std::string(why) : std::string("Connection to the host lost - reconnecting...");
        if (dropped) actionStatus += dropped == 1 ? " (1 action not done)" : " (" + std::to_string(dropped) + " actions not done)";
        ++actionStatusRevision;
        LOG_WARNING("[local_realm] host connection lost; reconnecting for up to ", ReconnectWindow, " s; dropped actions=", dropped);
    }
    bool fail(const std::string& reason) {
        reconnectUntil = 0;
        sendDeparture();
        error = reason; status = reason; state = LocalRealmState::Error;
        clearSocial();clearChat();clearMail();pendingCommands.clear();pendingProgress.reset();lobbyPending=false;worldLoading=false;reportedZone=reportedArea=0;
        clearStableTracking();
        players.clear();publicCharacterAuras.clear();publicCasts.clear();emoteLog.clear();emoteInbox.clear();questPushLog.clear();questPushInbox.clear();inspectViews.clear();inspectRequestGuid=0;inspectAchievementViews.clear();inspectAchievementGuid=0;unitMovements.clear();unitMovementPending={};unitMovementSequence=0;unitMovementReceived=-1;npcView.clear();petView.clear(); // P20 LAN267
        threatLists.clear();threatListPending={};threatListSequence=0;threatListReceived=-1;playerZones.clear();playerZoneSequence=0; // P20 LAN268
        combatLogInbox.clear();combatLogLatest=0;noticeInbox.clear();noticeLatest=0;
        partyDirector=LocalPartyDirector{};commitParty({});
        clearBattlegrounds();
        gameplay.setPartyMembership({});
        LOG_ERROR("[local_realm] ", reason);
        if (socket != INVALID_SOCK) { net::closeSocket(socket); socket = INVALID_SOCK; }
        return false;
    }
    SavedPlayer* findSaved(uint64_t guid) {
        for (auto& record : saved) if (record.player.guid == guid) return &record;
        return nullptr;
    }
    SavedPlayer* findIdentity(const Identity& id) {
        for (auto& record : saved) if (record.identity == id) return &record;
        return nullptr;
    }
    std::string ignorePath()const{return directory+"/ignore_slot_"+std::to_string(characterSlot)+".dat";}
    bool ignored(const std::string& name)const {for(const auto& row:ignoreNames)if(localChatNameEqual(row,name))return true;return false;}
    void loadIgnores() {
        ignoreNames.clear();ignoreWritable=true;++socialRevision;
        std::error_code ec;if(!std::filesystem::exists(ignorePath(),ec)){if(ec)ignoreWritable=false;return;}
        std::vector<uint8_t> bytes;
        if(readFile(ignorePath(),bytes,1024) && bytes.size()>=25) {
            Reader r(bytes.data(),bytes.size());const auto magic=r.u32();const Identity owner{r.u64(),r.u64()};const auto count=r.u8();std::vector<std::string> names;
            for(unsigned i=0;i<count && i<50;++i){auto name=r.name();if(!validName(name))r.valid=false;for(const auto& old:names)if(localChatNameEqual(old,name))r.valid=false;names.push_back(std::move(name));}
            const auto sum=r.u32();
            if(magic==0x57494731 && count<=50 && r.done() && sum==checksum(bytes.data(),bytes.size()-4)){if(owner==identity)ignoreNames=std::move(names);return;}
        }
        ignoreWritable=false;LOG_WARNING("[LOCAL_IGNORE] unreadable list preserved slot=",unsigned(characterSlot));
    }
    // the friends list beside the ignore list: one file per character slot, the owner's identity, at most
    // 50 friends (SOCIALMGR_FRIEND_LIMIT) with a note of up to 48 bytes each.
    std::string friendsPath()const{return directory+"/friends_slot_"+std::to_string(characterSlot)+".dat";}
    void loadFriends() {
        friends.clear();friendsWritable=true;++socialRevision;
        std::error_code ec;if(!std::filesystem::exists(friendsPath(),ec)){if(ec)friendsWritable=false;return;}
        std::vector<uint8_t> bytes;
        if(readFile(friendsPath(),bytes,8192) && bytes.size()>=25) {
            Reader r(bytes.data(),bytes.size());const auto magic=r.u32();const Identity owner{r.u64(),r.u64()};const auto count=r.u8();std::vector<LocalFriend> rows;
            for(unsigned i=0;i<count && i<kLocalFriendLimit;++i){LocalFriend row;row.name=r.name();row.note=r.text();
                if(!validName(row.name)||!validLocalFriendNote(row.note))r.valid=false;for(const auto& old:rows)if(localChatNameEqual(old.name,row.name))r.valid=false;rows.push_back(std::move(row));}
            const auto sum=r.u32();
            if(magic==0x57465231 && count<=kLocalFriendLimit && r.done() && sum==checksum(bytes.data(),bytes.size()-4)){if(owner==identity)friends=std::move(rows);return;}
        }
        friendsWritable=false;LOG_WARNING("[LOCAL_FRIENDS] unreadable list preserved slot=",unsigned(characterSlot));
    }
    // the character's equipment sets beside its friends (this client's own file).
    std::string equipmentSetsPath()const{return directory+"/equipsets_slot_"+std::to_string(characterSlot)+".dat";}
    void loadEquipmentSets() {
        equipmentSets.clear();equipmentSetsWritable=true;++equipmentSetRevision;
        std::error_code ec;if(!std::filesystem::exists(equipmentSetsPath(),ec)){if(ec)equipmentSetsWritable=false;return;}
        std::vector<uint8_t> bytes;
        if(readFile(equipmentSetsPath(),bytes,8192)&&bytes.size()>=25) {
            Reader r(bytes.data(),bytes.size());const auto magic=r.u32();const Identity owner{r.u64(),r.u64()};const auto count=r.u8();std::vector<LocalEquipmentSet> rows;
            for(unsigned i=0;i<count&&i<kLocalEquipmentSetLimit;++i){LocalEquipmentSet row;row.name=r.text();row.icon=r.text();row.ignoreMask=r.u32();for(auto& item:row.items)item=r.u32();
                if(!validLocalEquipmentSetText(row.name,16)||!validLocalEquipmentSetText(row.icon,64)||(row.ignoreMask>>19))r.valid=false;rows.push_back(std::move(row));}
            const auto sum=r.u32();
            if(magic==0x57455331&&count<=kLocalEquipmentSetLimit&&r.done()&&sum==checksum(bytes.data(),bytes.size()-4)){if(owner==identity)equipmentSets=std::move(rows);return;}
        }
        equipmentSetsWritable=false;LOG_WARNING("[LOCAL_EQUIPSET] unreadable sets preserved slot=",unsigned(characterSlot));
    }
    bool saveEquipmentSets(const std::vector<LocalEquipmentSet>& rows) {
        if(!equipmentSetsWritable)return false;
        Writer w;w.u32(0x57455331);w.u64(identity.a);w.u64(identity.b);w.u8(uint8_t(rows.size()));
        for(const auto& row:rows){w.text(row.name);w.text(row.icon);w.u32(row.ignoreMask);for(const auto item:row.items)w.u32(item);}
        w.u32(checksum(w.bytes.data(),w.bytes.size()));
        return atomicWrite(equipmentSetsPath(),w.bytes,false);
    }
    bool saveFriends(const std::vector<LocalFriend>& rows) {
        Writer w;w.u32(0x57465231);w.u64(identity.a);w.u64(identity.b);w.u8(uint8_t(rows.size()));
        for(const auto& row:rows){w.name(row.name);w.text(row.note);}
        w.u32(checksum(w.bytes.data(),w.bytes.size()));
        return atomicWrite(friendsPath(),w.bytes,false);
    }
    std::string guildsPath()const{return directory+"/guilds.dat";}
    void loadGuilds() {
        if(guildsLoaded||!authoritative())return;
        guildsLoaded=true;guilds.clear();nextGuild=0;
        std::error_code ec;if(!std::filesystem::exists(guildsPath(),ec)){if(ec)guildsWritable=false;return;}
        std::vector<uint8_t> bytes;
        if(readFile(guildsPath(),bytes,1<<20)&&bytes.size()>=13) {
            Reader r(bytes.data(),bytes.size());const auto magic=r.u32();const auto next=r.u32();const auto count=r.u8();std::vector<LocalGuild> rows;
            const bool extended=magic==0x57474C38; // P13 the item instances' prismatic socket and gift (Save107's)
            const bool emblems=magic==0x57474C37||extended; // 4.1071 the emblems
            const bool texts=magic==0x57474C36||emblems; // 4.999 the guild and tab texts
            const bool logs=magic==0x57474C35||texts; // 4.998 the event and bank logs
            const bool notes=magic==0x57474C32||magic==0x57474C33||magic==0x57474C34||logs; // 4.858 the members' notes
            const bool bank=magic==0x57474C33||magic==0x57474C34||logs; // 4.860 the bank
            const bool ranks=magic==0x57474C34||logs; // 4.996 the guild's ranks and the members' withdrawals
            for(unsigned i=0;i<count&&r.valid;++i) {
                LocalGuild g;g.id=r.u32();g.name=r.text();g.motd=r.text();g.leader=r.u64();const auto members=r.u8();
                if(!g.id||g.id>next||!validLocalGuildName(g.name)||!validLocalGuildMotd(g.motd)||members>kLocalGuildMaxMembers)r.valid=false;
                for(unsigned k=0;k<members&&r.valid;++k){LocalGuildMember m;m.guid=r.u64();m.name=r.name();m.rank=r.u8();
                    if(notes){m.publicNote=r.text();m.officerNote=r.text();}
                    if(ranks){for(auto& w:m.withdrawn)w=r.u32();m.withdrawDay=r.u32();}
                    if(!m.guid||!validName(m.name)||m.rank>=kLocalGuildRanksMax||!validLocalGuildNote(m.publicNote)||!validLocalGuildNote(m.officerNote))r.valid=false;g.members.push_back(std::move(m));}
                if(!g.member(g.leader))r.valid=false;
                if(bank&&r.valid){g.bankMoney=r.u64();const auto tabs=r.u8();if(tabs>kLocalGuildBankMaxTabs||g.bankMoney>kLocalGuildBankMoneyMax)r.valid=false;
                    for(unsigned t=0;t<tabs&&r.valid;++t){LocalGuildBankTab tab;tab.name=r.text();tab.icon=r.text();
                        if(!validLocalGuildBankTabText(tab.name,kLocalGuildBankTabNameBytes)||!validLocalGuildBankTabText(tab.icon,kLocalGuildBankTabIconBytes))r.valid=false;
                        for(auto& slot:tab.slots){slot.itemId=r.u32();if(slot.itemId){slot.count=r.u16();slot.instance=readItemInstance(r,extended);if(!slot.count)r.valid=false;}}
                        g.bankTabs.push_back(std::move(tab));}}
                if(ranks&&r.valid){const auto count=r.u8();if(count<kLocalGuildRanksMin||count>kLocalGuildRanksMax)r.valid=false;g.ranks.clear();
                    for(unsigned k=0;k<count&&r.valid;++k){LocalGuildRank rank;rank.name=r.text();rank.rights=r.u32();rank.moneyPerDay=r.u32();
                        for(size_t t=0;t<kLocalGuildBankMaxTabs;++t){rank.tabRights[t]=r.u8();rank.tabSlots[t]=r.u32();}
                        if(!validLocalGuildRankName(rank.name))r.valid=false;g.ranks.push_back(std::move(rank));}}
                if(logs&&r.valid){const auto count=r.u8();if(count>kLocalGuildEventLogMax)r.valid=false;
                    for(unsigned k=0;k<count&&r.valid;++k){LocalGuildEvent e;e.type=r.u8();e.player1=r.u64();e.player2=r.u64();e.rank=r.u8();e.time=int64_t(r.u64());
                        if(!e.type||e.type>6)r.valid=false;g.events.push_back(e);}
                    for(auto& log:g.bankLog){const auto n=r.u8();if(n>kLocalGuildBankLogMax)r.valid=false;
                        for(unsigned k=0;k<n&&r.valid;++k){LocalGuildBankEvent e;e.type=r.u8();e.player=r.u64();e.item=r.u32();e.count=r.u32();e.destTab=r.u8();e.time=int64_t(r.u64());
                            if(!e.type||e.type>9)r.valid=false;log.push_back(e);}}}
                if(texts&&r.valid){g.info=r.text();if(!validLocalGuildText(g.info))r.valid=false;
                    for(auto& tab:g.bankTabs){tab.text=r.text();if(!validLocalGuildText(tab.text))r.valid=false;}}
                if(emblems&&r.valid){for(auto& v:g.emblem)v=r.u8();if(!validLocalGuildEmblem(g.emblem))r.valid=false;}
                // An older registry's members keep their rank among the default five (Guild::LoadFromDB's validation).
                for(auto& m:g.members)if(m.rank>g.lowestRank())m.rank=g.lowestRank();
                rows.push_back(std::move(g));
            }
            const auto sum=r.u32();
            if((magic==0x57474C31||notes||bank||ranks||logs)&&count<=kLocalGuildMaxGuilds&&r.done()&&sum==checksum(bytes.data(),bytes.size()-4)){guilds=std::move(rows);nextGuild=next;return;}
        }
        guildsWritable=false;LOG_WARNING("[LOCAL_GUILD] unreadable guild registry preserved");
    }
    bool saveGuilds(const std::vector<LocalGuild>& rows,uint32_t next) {
        if(!guildsWritable)return false;
        Writer w;w.u32(0x57474C38);w.u32(next);w.u8(uint8_t(rows.size()));
        for(const auto& g:rows){w.u32(g.id);w.text(g.name);w.text(g.motd);w.u64(g.leader);w.u8(uint8_t(g.members.size()));
            for(const auto& m:g.members){w.u64(m.guid);w.name(m.name);w.u8(m.rank);w.text(m.publicNote);w.text(m.officerNote);
                for(const auto v:m.withdrawn)w.u32(v);w.u32(m.withdrawDay);} // 4.996
            w.u64(g.bankMoney);w.u8(uint8_t(g.bankTabs.size())); // 4.860
            for(const auto& tab:g.bankTabs){w.text(tab.name);w.text(tab.icon);
                for(const auto& slot:tab.slots){w.u32(slot.itemId);if(slot.itemId){w.u16(slot.count);writeItemInstance(w,slot.instance);}}}
            w.u8(uint8_t(g.ranks.size())); // 4.996
            for(const auto& rank:g.ranks){w.text(rank.name);w.u32(rank.rights);w.u32(rank.moneyPerDay);
                for(size_t t=0;t<kLocalGuildBankMaxTabs;++t){w.u8(rank.tabRights[t]);w.u32(rank.tabSlots[t]);}}
            w.u8(uint8_t(g.events.size())); // 4.998
            for(const auto& e:g.events){w.u8(e.type);w.u64(e.player1);w.u64(e.player2);w.u8(e.rank);w.u64(uint64_t(e.time));}
            for(const auto& log:g.bankLog){w.u8(uint8_t(log.size()));
                for(const auto& e:log){w.u8(e.type);w.u64(e.player);w.u32(e.item);w.u32(e.count);w.u8(e.destTab);w.u64(uint64_t(e.time));}}
            w.text(g.info);for(const auto& tab:g.bankTabs)w.text(tab.text); // 4.999
            for(const auto v:g.emblem)w.u8(v);} // 4.1071
        w.u32(checksum(w.bytes.data(),w.bytes.size()));
        return atomicWrite(guildsPath(),w.bytes,false);
    }
    LocalGuild* guildOf(uint64_t guid){for(auto& g:guilds)if(g.member(guid))return &g;return nullptr;}
    LocalGuildView guildViewFor(uint64_t guid) {
        LocalGuildView view;
        if(const auto* g=guildOf(guid)) {
            const auto& me=*g->member(guid);const auto day=localGuildDay(int64_t(std::time(nullptr)));
            view.id=g->id;view.name=g->name;view.motd=g->motd;view.rank=me.rank;
            const bool officerNotes=g->rankRights(view.rank)&0x4000u; // GR_RIGHT_VIEWOFFNOTE
            view.ranks=g->ranks; // 4.996
            view.events=g->events;view.bankLog[kLocalGuildBankMaxTabs]=g->bankLog[kLocalGuildBankMaxTabs]; // 4.998
            for(size_t t=0;t<kLocalGuildBankMaxTabs;++t)if(g->tabRight(me,t,kLocalGuildBankRightView))view.bankLog[t]=g->bankLog[t];
            view.info=g->info; // 4.999
            view.emblem=g->emblem; // 4.1071
            for(size_t t=0;t<g->bankTabs.size()&&t<kLocalGuildBankMaxTabs;++t)if(g->tabRight(me,t,kLocalGuildBankRightView))view.tabTexts[t]=g->bankTabs[t].text;
            for(size_t t=0;t<kLocalGuildBankMaxTabs;++t)view.remaining[t]=g->remainingSlots(me,t,day);
            view.remaining[kLocalGuildBankMaxTabs]=g->remainingMoney(me,day);
            view.bankMoney=g->bankMoney;view.bankWithdrawGold=(g->rankRights(view.rank)&kLocalGuildRightWithdrawGold)&&view.remaining[kLocalGuildBankMaxTabs];
            for(const auto& tab:g->bankTabs)view.bankTabs.emplace_back(tab.name,tab.icon);
            view.bankRevision=guildBankRevision;
            for(size_t t=0;t<g->bankTabs.size();++t)if(g->tabRight(me,t,kLocalGuildBankRightView))for(size_t s=0;s<kLocalGuildBankTabSlots;++s)
                if(const auto& slot=g->bankTabs[t].slots[s];slot.itemId)
                    view.bankItems.push_back({uint8_t(t),uint8_t(s),slot.itemId,slot.count,slot.instance.permanentEnchantId,slot.instance.randomPropertyId});
            for(const auto& m:g->members){LocalGuildMemberView v;v.guid=m.guid;v.name=m.name;v.rank=m.rank;v.publicNote=m.publicNote;if(officerNotes)v.officerNote=m.officerNote;
                if(const auto* p=socialPlayer(m.guid)){v.online=true;v.level=uint8_t(std::min<uint32_t>(p->level,255));v.classId=p->classId;v.zoneId=p->zoneId;}
                view.members.push_back(std::move(v));}
        }
        for(const auto& invite:guildInvites)if(invite.invitee==guid)
            for(const auto& g:guilds)if(g.id==invite.guild){view.inviteId=invite.id;view.inviteGuild=g.name;view.inviter=invite.inviter;}
        return view;
    }
    // Player::Update's m_Played_time: every whole second a player is in the world (host side, its records);
    // a new level starts its own count (Player::GiveLevel).
    double playedAt=-1;
    void accruePlayed() {
        if(!authoritative())return;
        if(playedAt<0||now<playedAt){playedAt=now;return;}
        const auto seconds=uint32_t(std::min(now-playedAt,60.0));if(!seconds)return;
        playedAt+=seconds;
        auto add=[&](LocalRealmPlayer& p){
            if(p.playedLevelOf!=p.level){p.playedLevelOf=p.level;p.playedLevel=0;}
            p.playedTotal=uint32_t(std::min<uint64_t>(uint64_t(p.playedTotal)+seconds,UINT32_MAX));
            p.playedLevel=std::min(p.playedLevel+seconds,p.playedTotal);
        };
        if(!worldLoading&&self.guid)add(self);
        for(const auto& peer:peers)if(!peer.loading)if(auto* record=findSaved(peer.guid))add(record->player);
        if(now-playedSavedAt>=300){playedSavedAt=now;dirty=true;} // the count reaches the save at most every five minutes
        // P15 WorldState::setWorldState writes the row at once: a world state set since the last save marks the realm dirty.
        if(localWorldStatesRevision()!=savedWorldStatesRevision)dirty=true;
    }
    uint64_t savedWorldStatesRevision=0;
    double playedSavedAt=0;
    void maintainGuilds() {
        if(!authoritative())return;
        loadGuilds();
        std::erase_if(guildInvites,[&](const auto& i){return now>=i.deadline||!socialPlayer(i.invitee)||guildOf(i.invitee);});
        auto view=guildViewFor(self.guid);
        if(!(view==localGuild)){localGuild=std::move(view);++guildRevision;}
    }
    // Player::DurabilityRepairAll with the guild's money (CMSG_REPAIR_ITEM's guild flag): GR_RIGHT_WITHDRAW_REPAIR,
    // and Guild::HandleMemberWithdrawMoney(cost, repair) within the bank and the rank's gold a day, the member's own money
    // untouched; the repair counts against the day's gold. 4.1491 DurabilityRepair asks the guild once per item: an item the
    // bank or the day's allowance no longer covers stays broken and the others are still repaired and paid (no all or nothing).
    bool executeGuildRepair(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        maintainGuilds();
        auto reject=[&](const std::string& text){result=text;return false;};
        if(!guildsWritable)return reject("The guild registry could not be read; its file was preserved");
        auto rows=guilds;
        auto* mine=[&]()->LocalGuild*{for(auto& g:rows)if(g.member(player.guid))return &g;return nullptr;}();
        if(!mine)return reject("You are not in a guild");
        auto& me=*mine->member(player.guid);const auto day=localGuildDay(int64_t(std::time(nullptr)));
        if(!(mine->rankRights(me.rank)&kLocalGuildRightWithdrawRepair))return reject("You don't have permission to do that");
        const uint64_t allowance=std::min<uint64_t>({mine->bankMoney,uint64_t(mine->remainingMoney(me,day)),0x7FFFFFFFull});
        auto candidate=player;candidate.money=uint32_t(allowance);
        LocalRealmCommand repair=cmd;repair.id=0;std::string why;
        if(!gameplay.execute(candidate,repair,activePlayers(),why))return reject(why=="You don't have enough money"?"The guild bank can't pay for the repairs":why);
        std::string rest; // 4.1491 the items the guild couldn't pay for stay broken
        if(const auto cut=why.find("; you don't have enough money for the rest");cut!=std::string::npos){why.erase(cut);rest="; the guild bank can't pay for the rest";}
        const uint64_t paid=allowance-candidate.money;candidate.money=player.money;
        if(!paid){result=why;return true;}
        mine->bankMoney-=paid;localGuildWithdraw(me,kLocalGuildBankMaxTabs,uint32_t(paid),day);
        mine->logBank(kLocalGuildBankMaxTabs,6,player.guid,0,uint32_t(paid)); // GUILD_BANK_LOG_REPAIR_MONEY
        const auto beforePlayer=player;const auto* localRecord=findSaved(self.guid);
        const auto beforeSavedSelf=localRecord?localRecord->player:LocalRealmPlayer{};const bool beforeDirty=dirty;
        player=std::move(candidate);dirty=true;
        auto restore=[&]{player=beforePlayer;if(auto* local=findSaved(self.guid))local->player=beforeSavedSelf;dirty=beforeDirty;};
        if(!saveRealm()){restore();return reject("The repair was not saved; nothing changed");}
        if(!saveGuilds(rows,nextGuild)){restore();saveRealm();return reject("The guild registry was not saved; nothing changed");}
        guilds=std::move(rows);++guildBankRevision;result=why+" from the guild bank"+rest;maintainGuilds();return true;
    }
    // Guild::HandleInviteMember / AcceptInvite / HandleLeaveMember / HandleRemoveMember / HandleUpdateMemberRank /
    // HandleSetNewGuildMaster / HandleSetMOTD / Disband, against the host's registry; every change saved first.
    bool executeGuild(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        maintainGuilds();
        auto reject=[&](const std::string& text){result=text;return false;};
        if(!guildsWritable)return reject("The guild registry could not be read; its file was preserved");
        auto rows=guilds;auto next=nextGuild;
        auto* mine=[&]()->LocalGuild*{for(auto& g:rows)if(g.member(player.guid))return &g;return nullptr;}();
        auto commit=[&](const std::string& text){if(!saveGuilds(rows,next))return reject("The guild registry was not saved; nothing changed");
            const auto before=guilds;
            guilds=std::move(rows);nextGuild=next;++guildBankRevision;result=text;maintainGuilds();
            calendarGuildDepartures(before); // 4.920
            return true;};
        auto byName=[&](LocalGuild& g,const std::string& name)->LocalGuildMember*{for(auto& m:g.members)if(localChatNameEqual(m.name,name))return &m;return nullptr;};
        const auto& text=cmd.guildText;
        switch(cmd.action) {
        case LocalAction::GuildCreate: {
            // WorldSession::HandleGuildCreateOpcode: "Possible hacking-attempt" - a guild is founded only by turning
            // in a signed guild charter (PetitionsHandler).
            LOG_WARNING("[LOCAL_GUILD] player=",player.guid," tried to create a guild without a charter");
            return reject("Guilds are founded with a signed guild charter from a guild master");
        }
        case LocalAction::GuildInvite: {
            if(!mine)return reject("You are not in a guild");
            if(!(mine->rankRights(mine->member(player.guid)->rank)&0x10u))return reject("You don't have permission to do that");
            LocalRealmPlayer* invitee=nullptr;
            if(localChatNameEqual(self.name,text))invitee=&self;
            for(auto& peer:peers)if(!peer.loading)if(auto* p=socialPlayer(peer.guid);p&&localChatNameEqual(p->name,text))invitee=p;
            if(!invitee||invitee==&player)return reject("Player not found");
            if(localChatTeam(invitee->race)!=localChatTeam(player.race))return reject("That player is not of your faction");
            if(guildOf(invitee->guid))return reject(invitee->name+" is already in a guild");
            if(mine->members.size()>=kLocalGuildMaxMembers)return reject("Your guild is full");
            std::erase_if(guildInvites,[&](const auto& i){return i.invitee==invitee->guid;});
            if(guildInvites.size()>=64)return reject("Too many pending invitations");
            guildInvites.push_back({++nextGuildInvite,mine->id,invitee->guid,player.name,now+120});
            mine->logEvent(1,player.guid,invitee->guid); // GUILD_EVENT_LOG_INVITE_PLAYER
            return commit("You have invited "+invitee->name+" to join your guild");
        }
        case LocalAction::GuildAccept: case LocalAction::GuildDecline: {
            const auto it=std::find_if(guildInvites.begin(),guildInvites.end(),[&](const auto& i){return i.invitee==player.guid;});
            if(it==guildInvites.end())return reject("You have no guild invitation");
            const auto invite=*it;guildInvites.erase(it);
            if(cmd.action==LocalAction::GuildDecline){result="You decline the guild invitation";maintainGuilds();return true;}
            if(mine)return reject("You are already in a guild");
            for(auto& g:rows)if(g.id==invite.guild) {
                if(g.members.size()>=kLocalGuildMaxMembers)return reject("That guild is full");
                LocalGuildMember joined;joined.guid=player.guid;joined.name=player.name;joined.rank=g.lowestRank(); // Guild::AddMember: the lowest rank
                g.members.push_back(std::move(joined));g.logEvent(2,player.guid); // GUILD_EVENT_LOG_JOIN_GUILD
                return commit("You have joined "+g.name);
            }
            return reject("That guild no longer exists");
        }
        default:break;
        }
        if(!mine)return reject("You are not in a guild");
        auto& self_=*mine->member(player.guid);
        // Guild::HandleSetEmblem (MSG_SAVE_GUILD_EMBLEM at a tabard designer): the guild master pays EMBLEM_PRICE.
        if(cmd.action==LocalAction::SaveGuildEmblem) {
            if(!cmd.target||!gameplay.serviceNpc(player,kLocalNpcFlagTabardDesigner,cmd.target))return reject("You are too far away from the tabard designer");
            std::array<uint8_t,5> emblem{};
            {std::istringstream in(text);for(auto& v:emblem){unsigned value=256;in>>value;if(!in||value>255)return reject("Invalid guild emblem");v=uint8_t(value);}}
            if(!validLocalGuildEmblem(emblem))return reject("Invalid guild emblem");
            if(mine->leader!=player.guid)return reject("Only guild leaders can create emblems."); // ERR_GUILDEMBLEM_NOTGUILDMASTER
            if(player.money<kLocalGuildEmblemPrice)return reject("You can't afford to do that."); // ERR_GUILDEMBLEM_NOTENOUGHMONEY
            mine->emblem=emblem;
            auto candidate=player;candidate.money-=kLocalGuildEmblemPrice;
            const auto beforePlayer=player;const auto* localRecord=findSaved(self.guid);
            const auto beforeSavedSelf=localRecord?localRecord->player:LocalRealmPlayer{};const bool beforeDirty=dirty;
            player=std::move(candidate);dirty=true;
            auto restore=[&]{player=beforePlayer;if(auto* local=findSaved(self.guid))local->player=beforeSavedSelf;dirty=beforeDirty;};
            if(!saveRealm()){restore();return reject("The emblem was not saved; nothing changed");}
            if(!saveGuilds(rows,next)){restore();saveRealm();return reject("The guild registry was not saved; nothing changed");}
            guilds=std::move(rows);nextGuild=next;++guildBankRevision;result="Guild emblem saved";maintainGuilds();return true;
        }
        // the guild bank, at a vault (GetGameObjectIfCanInteractWith GAMEOBJECT_TYPE_GUILD_BANK). A move of the member's
        // money is saved with the realm first and the registry after; a registry that cannot be saved puts the money back.
        if(cmd.action>=LocalAction::GuildBankBuyTab&&cmd.action<=LocalAction::GuildBankWithdrawItem) {
            if(!localGuildVaultNear(player,cmd.target))return reject("You are too far away from the guild vault");
            auto commitPlayer=[&](LocalRealmPlayer candidate,const std::string& text){
                const auto beforePlayer=player;const auto* localRecord=findSaved(self.guid);
                const auto beforeSavedSelf=localRecord?localRecord->player:LocalRealmPlayer{};const bool beforeDirty=dirty;
                player=std::move(candidate);dirty=true;
                auto restore=[&]{player=beforePlayer;if(auto* local=findSaved(self.guid))local->player=beforeSavedSelf;dirty=beforeDirty;};
                if(!saveRealm()){restore();return reject("The bank transaction was not saved; nothing changed");}
                if(!saveGuilds(rows,next)){restore();saveRealm();return reject("The guild registry was not saved; nothing changed");}
                guilds=std::move(rows);nextGuild=next;++guildBankRevision;result=text;maintainGuilds();return true;
            };
            auto moveMoney=[&](int64_t delta,const std::string& text){auto candidate=player;candidate.money=uint32_t(int64_t(candidate.money)+delta);return commitPlayer(std::move(candidate),text);};
            // Guild::SwapItems between the member's bags and a tab slot: the rank's tab rights (GUILD_BANK_RIGHT_FULL
            // for the guild master's default rank, none for the others), a tradeable stack (Item::CanBeTraded: not soulbound,
            // not worn), a slot that is empty or holds the same item with room (no swap into an occupied slot here).
            if(cmd.action==LocalAction::GuildBankDepositItem||cmd.action==LocalAction::GuildBankWithdrawItem) {
                const size_t tabIndex=cmd.buyout>>8,slotIndex=cmd.buyout&0xFFu;
                if(tabIndex>=mine->bankTabs.size()||slotIndex>=kLocalGuildBankTabSlots||(cmd.buyout>>16))return reject("Invalid guild bank slot");
                // GUILD_BANK_RIGHT_DEPOSIT_ITEM to put an item in, the tab's items a day (_GetMemberRemainingSlots) to take one.
                const auto day=localGuildDay(int64_t(std::time(nullptr)));
                if(cmd.action==LocalAction::GuildBankDepositItem?!mine->tabRight(self_,tabIndex,kLocalGuildBankRightView|kLocalGuildBankRightPut):
                   !mine->remainingSlots(self_,tabIndex,day))return reject("You don't have permission to do that");
                const auto& content=gameplay.content();const auto* def=content.item(cmd.id);
                if(!def||!cmd.id)return reject("That item is not available");
                auto& slot=mine->bankTabs[tabIndex].slots[slotIndex];
                auto candidate=player;normalizeLocalInventory(candidate);
                if(cmd.action==LocalAction::GuildBankDepositItem) {
                    const auto index=localInventoryIndex(candidate,cmd.bid);
                    if(index>=candidate.inventory.size())return reject("That backpack cell is empty");
                    auto& source=candidate.inventory[index];
                    const uint32_t count=cmd.durationMinutes?cmd.durationMinutes:source.count;
                    const LocalTradeItem offered{cmd.id,uint16_t(std::min<uint32_t>(count,65535)),source.count,uint8_t(cmd.bid)};
                    if(count>65535||!localTradeItemValid(candidate,offered,content))return reject("That item can't be put in the guild bank");
                    if(slot.itemId&&(!sameLocalItemInstance(slot,source)||uint32_t(slot.count)+count>def->stack))return reject("That guild bank slot is occupied");
                    auto incoming=source;incoming.count=uint16_t(count);incoming.bagSlot=255;
                    if(slot.itemId)slot.count=uint16_t(slot.count+count);else slot=incoming;
                    source.count=uint16_t(source.count-count);
                    std::erase_if(candidate.inventory,[](const auto& s){return !s.count;});
                    if(!validLocalInventoryLayout(candidate))return reject("Inventory move would invalidate the layout");
                    mine->logBank(tabIndex,1,player.guid,cmd.id,count); // GUILD_BANK_LOG_DEPOSIT_ITEM
                    return commitPlayer(std::move(candidate),"Item deposited");
                }
                if(!slot.itemId||slot.itemId!=cmd.id)return reject("That guild bank slot changed; look again");
                const uint32_t count=cmd.durationMinutes?cmd.durationMinutes:slot.count;
                if(!count||count>slot.count)return reject("That guild bank slot changed; look again");
                auto incoming=slot;incoming.count=uint16_t(count);incoming.bagSlot=255;
                if(!addLocalInventoryStack(candidate,incoming,content))return reject("Inventory is full");
                slot.count=uint16_t(slot.count-count);if(!slot.count)slot={};
                if(!validLocalInventoryLayout(candidate))return reject("Inventory move would invalidate the layout");
                localGuildWithdraw(self_,tabIndex,1,day); // _UpdateMemberWithdrawSlots: one a move
                mine->logBank(tabIndex,2,player.guid,cmd.id,count); // GUILD_BANK_LOG_WITHDRAW_ITEM
                return commitPlayer(std::move(candidate),"Item withdrawn");
            }
            if(cmd.action==LocalAction::GuildBankBuyTab) {
                // Guild::HandleBuyBankTab: the guild master buys the next tab at its price.
                if(mine->leader!=player.guid)return reject("You don't have permission to do that");
                if(mine->bankTabs.size()>=kLocalGuildBankMaxTabs)return reject("Your guild bank has no more tabs to buy");
                const uint64_t price=uint64_t(kLocalGuildBankTabPriceGold[mine->bankTabs.size()])*10000u;
                if(player.money<price)return reject("You don't have enough money");
                mine->bankTabs.emplace_back();
                return moveMoney(-int64_t(price),"Guild bank tab purchased");
            }
            if(cmd.action==LocalAction::GuildBankDepositMoney) {
                const uint64_t amount=cmd.id;
                if(!amount||amount>player.money)return reject("You don't have enough money");
                if(mine->bankMoney+amount>kLocalGuildBankMoneyMax)return reject("The guild bank is full");
                mine->bankMoney+=amount;mine->logBank(kLocalGuildBankMaxTabs,4,player.guid,0,uint32_t(amount)); // GUILD_BANK_LOG_DEPOSIT_MONEY
                return moveMoney(-int64_t(amount),"Money deposited");
            }
            if(cmd.action==LocalAction::GuildBankWithdrawMoney) {
                // Guild::HandleMemberWithdrawMoney: GR_RIGHT_WITHDRAW_GOLD and the rank's daily allowance (unlimited only
                // for the guild master's default rank).
                const uint64_t amount=cmd.id;const auto day=localGuildDay(int64_t(std::time(nullptr)));
                if(!(mine->rankRights(self_.rank)&kLocalGuildRightWithdrawGold))return reject("You don't have permission to do that");
                if(!amount||amount>mine->bankMoney)return reject("The guild bank does not have enough money");
                if(amount>mine->remainingMoney(self_,day))return reject("You can't withdraw that much today");
                if(uint64_t(player.money)+amount>0x7FFFFFFFu)return reject("You have too much money");
                mine->bankMoney-=amount;localGuildWithdraw(self_,kLocalGuildBankMaxTabs,uint32_t(amount),day);
                mine->logBank(kLocalGuildBankMaxTabs,5,player.guid,0,uint32_t(amount)); // GUILD_BANK_LOG_WITHDRAW_MONEY
                return moveMoney(int64_t(amount),"Money withdrawn");
            }
            // Guild::HandleSetBankTabInfo: GR_RIGHT_ALL's guild master names a tab and its icon.
            const auto first=text.find('\n'),second=first==std::string::npos?first:text.find('\n',first+1);
            if(second==std::string::npos)return reject("Invalid guild bank tab");
            const auto tabText=text.substr(0,first);const auto name=text.substr(first+1,second-first-1),icon=text.substr(second+1);
            if(tabText.size()!=1||tabText[0]<'0'||size_t(tabText[0]-'0')>=mine->bankTabs.size())return reject("Invalid guild bank tab");
            if(mine->leader!=player.guid)return reject("You don't have permission to do that");
            if(name.empty()||icon.empty()||!validLocalGuildBankTabText(name,kLocalGuildBankTabNameBytes)||!validLocalGuildBankTabText(icon,kLocalGuildBankTabIconBytes))
                return reject("Invalid guild bank tab");
            auto& tab=mine->bankTabs[size_t(tabText[0]-'0')];tab.name=name;tab.icon=icon;return commit("Guild bank tab updated");
        }
        if(cmd.action==LocalAction::GuildLeave) {
            if(mine->leader==player.guid&&mine->members.size()>1)return reject("Choose a new guild leader before leaving");
            const auto name=mine->name;const auto id=mine->id;
            std::erase_if(mine->members,[&](const auto& m){return m.guid==player.guid;});
            mine->logEvent(6,player.guid); // GUILD_EVENT_LOG_LEAVE_GUILD
            if(mine->members.empty())std::erase_if(rows,[&](const auto& g){return g.id==id;});
            return commit("You have left "+name);
        }
        if(cmd.action==LocalAction::GuildDisband) {
            if(mine->leader!=player.guid)return reject("Only the guild leader can disband the guild");
            const auto id=mine->id;const auto name=mine->name;std::erase_if(rows,[&](const auto& g){return g.id==id;});
            std::erase_if(guildInvites,[&](const auto& i){return i.guild==id;});
            return commit(name+" has been disbanded");
        }
        if(cmd.action==LocalAction::GuildMotd) {
            if(!(mine->rankRights(self_.rank)&0x1000u))return reject("You don't have permission to do that");
            if(!validLocalGuildMotd(text))return reject("The message of the day holds at most 128 characters");
            mine->motd=text;return commit("Guild message of the day set");
        }
        // Guild::HandleSetMemberNote: GR_RIGHT_EPNOTE / GR_RIGHT_EOFFNOTE; a member may note itself.
        if(cmd.action==LocalAction::GuildPublicNote||cmd.action==LocalAction::GuildOfficerNote) {
            const auto split=text.find('\n');if(split==std::string::npos)return reject("Invalid guild note");
            const auto name=text.substr(0,split),note=text.substr(split+1);
            if(!validLocalGuildNote(note))return reject("Guild notes hold at most 31 characters");
            auto* target=byName(*mine,name);if(!target)return reject("Player not in your guild");
            const bool officer=cmd.action==LocalAction::GuildOfficerNote;
            if(!(mine->rankRights(self_.rank)&(officer?0x8000u:0x2000u)))return reject("You don't have permission to do that");
            (officer?target->officerNote:target->publicNote)=note;return commit(officer?"Officer note set":"Public note set");
        }
        // Guild::HandleSetInfo (GR_RIGHT_MODIFY_GUILD_INFO) and Guild::SetBankTabText (the tab's
        // GUILD_BANK_RIGHT_UPDATE_TEXT, which the client asks before it offers the edit).
        if(cmd.action==LocalAction::GuildInfoText) {
            if(!(mine->rankRights(self_.rank)&0x10000u))return reject("You don't have permission to do that");
            if(!validLocalGuildText(text))return reject("The guild information holds at most 160 characters");
            mine->info=text;return commit("Guild information set");
        }
        if(cmd.action==LocalAction::GuildBankTabText) {
            const auto split=text.find('\n');if(split!=1||text[0]<'0'||size_t(text[0]-'0')>=mine->bankTabs.size())return reject("Invalid guild bank tab");
            const size_t tab=size_t(text[0]-'0');const auto body=text.substr(2);
            if(!mine->tabRight(self_,tab,0x04))return reject("You don't have permission to do that");
            if(!validLocalGuildText(body))return reject("The tab text holds at most 160 characters");
            mine->bankTabs[tab].text=body;return commit("Guild bank tab text set");
        }
        // Guild::HandleAddNewRank / HandleRemoveLowestRank / HandleSetRankInfo: the leader's alone.
        if(cmd.action==LocalAction::GuildAddRank||cmd.action==LocalAction::GuildDelRank||cmd.action==LocalAction::GuildSetRank) {
            if(mine->leader!=player.guid)return reject("You don't have permission to do that");
            if(cmd.action==LocalAction::GuildAddRank) {
                if(mine->ranks.size()>=kLocalGuildRanksMax)return reject("Your guild has the most ranks it can hold");
                if(!validLocalGuildRankName(text))return reject("Invalid rank name");
                LocalGuildRank rank;rank.name=text;mine->ranks.push_back(std::move(rank));return commit("Guild rank "+text+" added");
            }
            if(cmd.action==LocalAction::GuildDelRank) {
                if(mine->ranks.size()<=kLocalGuildRanksMin)return reject("Your guild has the fewest ranks it can hold");
                mine->ranks.pop_back();
                for(auto& m:mine->members)if(m.rank>mine->lowestRank())m.rank=mine->lowestRank();
                return commit("Guild rank removed");
            }
            // "rank\nname\nrights\ngold a day\n" then the six tabs' "rights slots" pairs, space separated.
            std::vector<std::string> fields;size_t at=0;
            for(int k=0;k<4;++k){const auto nl=text.find('\n',at);if(nl==std::string::npos)return reject("Invalid guild rank");fields.push_back(text.substr(at,nl-at));at=nl+1;}
            const auto number=[](const std::string& s,uint64_t& out){if(s.empty()||s.size()>10||!std::all_of(s.begin(),s.end(),[](char c){return c>='0'&&c<='9';}))return false;out=std::stoull(s);return out<=0xFFFFFFFFull;};
            uint64_t rankId=0,rights=0,money=0;
            if(!number(fields[0],rankId)||!number(fields[2],rights)||!number(fields[3],money)||rankId>=mine->ranks.size())return reject("Invalid guild rank");
            if(!validLocalGuildRankName(fields[1]))return reject("Invalid rank name");
            LocalGuildRank rank=mine->ranks[rankId];rank.name=fields[1];rank.rights=uint32_t(rights)|0x40u; // GR_RIGHT_EMPTY
            rank.moneyPerDay=uint32_t(money);
            std::string rest=text.substr(at);std::vector<uint64_t> values;
            for(size_t p=0;p<rest.size();){const auto sp=rest.find(' ',p);const auto token=rest.substr(p,sp==std::string::npos?std::string::npos:sp-p);
                uint64_t v=0;if(!number(token,v))return reject("Invalid guild rank");values.push_back(v);if(sp==std::string::npos)break;p=sp+1;}
            if(values.size()!=2*kLocalGuildBankMaxTabs)return reject("Invalid guild rank");
            for(size_t t=0;t<kLocalGuildBankMaxTabs;++t){if(values[2*t]>0xFF)return reject("Invalid guild rank");rank.tabRights[t]=uint8_t(values[2*t]);rank.tabSlots[t]=uint32_t(values[2*t+1]);}
            if(rankId==0)rank=localGuildMasterRank(rank); // SetGuildMasterValues
            mine->ranks[rankId]=std::move(rank);return commit("Guild rank "+fields[1]+" updated");
        }
        auto* other=byName(*mine,text);
        if(!other||other->guid==player.guid)return reject("Player not in your guild");
        const auto otherName=other->name;
        if(cmd.action==LocalAction::GuildRemove) {
            if(!(mine->rankRights(self_.rank)&0x20u)||other->rank<=self_.rank)return reject("You don't have permission to do that");
            const auto guid=other->guid;std::erase_if(mine->members,[&](const auto& m){return m.guid==guid;});
            mine->logEvent(5,player.guid,guid); // GUILD_EVENT_LOG_UNINVITE_PLAYER
            return commit(otherName+" has been removed from the guild");
        }
        if(cmd.action==LocalAction::GuildPromote) {
            if(!(mine->rankRights(self_.rank)&0x80u)||other->rank<=self_.rank+1)return reject("You don't have permission to do that");
            --other->rank;mine->logEvent(3,player.guid,other->guid,other->rank); // GUILD_EVENT_LOG_PROMOTE_PLAYER
            return commit(otherName+" has been promoted to "+mine->rankName(other->rank));
        }
        if(cmd.action==LocalAction::GuildDemote) {
            if(!(mine->rankRights(self_.rank)&0x100u)||other->rank<=self_.rank||other->rank>=mine->lowestRank())return reject("You don't have permission to do that");
            ++other->rank;mine->logEvent(4,player.guid,other->guid,other->rank); // GUILD_EVENT_LOG_DEMOTE_PLAYER
            return commit(otherName+" has been demoted to "+mine->rankName(other->rank));
        }
        if(cmd.action==LocalAction::GuildLeader) {
            if(mine->leader!=player.guid)return reject("Only the guild leader can do that");
            self_.rank=1;other->rank=0;mine->leader=other->guid;return commit(otherName+" is the new guild leader");
        }
        return reject("Unknown guild action");
    }
    // charters (PetitionsHandler.cpp, PetitionMgr): the host's store, saved beside the guilds; the charter each
    // player was last offered (CMSG_OFFER_PETITION's SMSG_PETITION_SHOW_SIGNATURES), and the owners' decline notices.
    std::vector<LocalPetition> petitions;uint32_t nextPetition=0;bool petitionsLoaded=false,petitionsWritable=true;
    std::map<uint64_t,uint32_t> petitionOffers;
    std::map<uint64_t,std::pair<uint32_t,std::string>> petitionDeclines;uint32_t petitionDeclineSerial=0;
    LocalPetitionView localPetitions;uint64_t petitionRevision=0;uint32_t petitionSerial=0,petitionReceived=0;
    std::string petitionsPath()const{return directory+"/petitions.dat";}
    void loadPetitions() {
        if(petitionsLoaded||!authoritative())return;
        petitionsLoaded=true;petitions.clear();nextPetition=0;
        std::error_code ec;if(!std::filesystem::exists(petitionsPath(),ec)){if(ec)petitionsWritable=false;return;}
        std::vector<uint8_t> bytes;
        if(readFile(petitionsPath(),bytes,1<<20)&&bytes.size()>=14) {
            Reader r(bytes.data(),bytes.size());const auto magic=r.u32();const auto next=r.u32();const auto count=r.u16();std::vector<LocalPetition> rows;
            for(unsigned i=0;i<count&&r.valid&&i<=kLocalMaxPetitions;++i) {
                LocalPetition p;p.id=r.u32();p.owner=r.u64();p.ownerName=r.name();p.type=r.u8();p.name=r.text();const auto signs=r.u8();
                if(signs>9){r.valid=false;break;}
                for(unsigned k=0;k<signs;++k){LocalPetitionSignature s;s.guid=r.u64();s.name=r.name();s.accountA=r.u64();s.accountB=r.u64();p.signs.push_back(std::move(s));}
                rows.push_back(std::move(p));
            }
            const auto sum=r.u32();
            if(magic==0x57504531&&r.done()&&sum==checksum(bytes.data(),bytes.size()-4)&&validLocalPetitions(rows,next)){petitions=std::move(rows);nextPetition=next;return;}
        }
        petitionsWritable=false;LOG_WARNING("[LOCAL_PETITION] unreadable charter store preserved");
    }
    bool savePetitions(const std::vector<LocalPetition>& rows,uint32_t next) {
        if(!petitionsWritable||!validLocalPetitions(rows,next))return false;
        Writer w;w.u32(0x57504531);w.u32(next);w.u16(uint16_t(rows.size()));
        for(const auto& p:rows){w.u32(p.id);w.u64(p.owner);w.name(p.ownerName);w.u8(p.type);w.text(p.name);w.u8(uint8_t(p.signs.size()));
            for(const auto& s:p.signs){w.u64(s.guid);w.name(s.name);w.u64(s.accountA);w.u64(s.accountB);}}
        w.u32(checksum(w.bytes.data(),w.bytes.size()));
        return atomicWrite(petitionsPath(),w.bytes,false);
    }
    static bool holdsCharter(const LocalRealmPlayer& p,uint8_t type) {
        const auto item=localCharterItem(type);
        return item&&std::any_of(p.inventory.begin(),p.inventory.end(),[&](const auto& s){return s.itemId==item&&s.count;});
    }
    bool arenaInvited(uint64_t guid)const{
        return std::any_of(arenaTeamDirector.invitations().begin(),arenaTeamDirector.invitations().end(),[&](const auto& i){return i.to==guid;});
    }
    bool guildInvited(uint64_t guid)const{return std::any_of(guildInvites.begin(),guildInvites.end(),[&](const auto& i){return i.invitee==guid;});}
    bool guildNameTaken(const std::string& name)const{return std::any_of(guilds.begin(),guilds.end(),[&](const auto& g){return localChatNameEqual(g.name,name);});}
    bool arenaNameTaken(const std::string& name)const{
        return std::any_of(arenaTeams.teams().begin(),arenaTeams.teams().end(),[&](const auto& t){return localArenaTeamNameEqual(t.name,name);});
    }
    /// Player::RemovePetitionsAndSigns on joining a guild (Guild::AddMember) or an arena team (ArenaTeam::AddMember): a
    /// member's own charters and signatures of that type are void; applied to the store as the host sees the memberships.
    bool voidPetitionsOfMembers(std::vector<LocalPetition>& rows) {
        bool changed=false;
        auto member=[&](uint64_t guid,uint8_t type){return type==kLocalGuildCharterType?guildOf(guid)!=nullptr:arenaTeams.teamFor(guid,type)!=nullptr;};
        const auto before=rows.size();
        std::erase_if(rows,[&](const auto& p){return member(p.owner,p.type);});changed|=rows.size()!=before;
        for(auto& p:rows){const auto signs=p.signs.size();std::erase_if(p.signs,[&](const auto& s){return member(s.guid,p.type);});changed|=p.signs.size()!=signs;}
        return changed;
    }
    LocalPetitionView petitionViewFor(uint64_t guid) {
        LocalPetitionView view;
        for(const auto& p:petitions)if(p.owner==guid&&view.own.size()<4)view.own.push_back(localPetitionPublic(p));
        if(const auto it=petitionOffers.find(guid);it!=petitionOffers.end())
            for(const auto& p:petitions)if(p.id==it->second&&p.owner!=guid)view.offer=localPetitionPublic(p);
        if(const auto it=petitionDeclines.find(guid);it!=petitionDeclines.end()){view.declineSerial=it->second.first;view.decliner=it->second.second;}
        return view;
    }
    void maintainPetitions() {
        if(!authoritative())return;
        loadPetitions();
        if(petitionsWritable) {
            auto rows=petitions;
            if(voidPetitionsOfMembers(rows)&&savePetitions(rows,nextPetition)){petitions=std::move(rows);LOG_INFO("[LOCAL_PETITION] void charters and signatures of new members removed");}
        }
        std::erase_if(petitionOffers,[&](const auto& o){return !socialPlayer(o.first)||std::none_of(petitions.begin(),petitions.end(),[&](const auto& p){return p.id==o.second;});});
        auto view=petitionViewFor(self.guid);
        if(!(view==localPetitions)){localPetitions=std::move(view);++petitionRevision;}
    }
    bool executePetition(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        maintainGuilds();maintainPetitions();
        auto reject=[&](const std::string& text){result=text;return false;};
        if(!authoritative()||socialPlayer(player.guid)!=&player)return reject("Charters are unavailable");
        if(!petitionsWritable)return reject("The charter store could not be read; its file was preserved");
        auto rows=petitions;auto next=nextPetition;
        auto find=[&](uint32_t id)->LocalPetition*{for(auto& p:rows)if(p.id==id)return &p;return nullptr;};
        const auto& content=gameplay.content();
        // Saves the player's record with the realm first and the store after; a store that cannot be saved puts the
        // player back (as the guild bank's moves do).
        auto commitPlayer=[&](LocalRealmPlayer candidate,const std::function<bool()>& after,const std::string& text){
            const auto beforePlayer=player;const auto* localRecord=findSaved(self.guid);
            const auto beforeSavedSelf=localRecord?localRecord->player:LocalRealmPlayer{};const bool beforeDirty=dirty;
            player=std::move(candidate);dirty=true;
            auto restore=[&]{player=beforePlayer;if(auto* local=findSaved(self.guid))local->player=beforeSavedSelf;dirty=beforeDirty;};
            if(!saveRealm()){restore();return reject("The charter was not saved; nothing changed");}
            if(!after()){restore();saveRealm();return reject("The charter store was not saved; nothing changed");}
            result=text;maintainPetitions();return true;
        };
        auto commit=[&](const std::string& text){if(!savePetitions(rows,next))return reject("The charter store was not saved; nothing changed");
            petitions=std::move(rows);nextPetition=next;result=text;maintainPetitions();return true;};
        switch(cmd.action) {
        case LocalAction::PetitionBuy: {
            // HandlePetitionBuyOpcode: GetNPCIfCanInteractWith(UNIT_NPC_FLAG_PETITIONER); a tabard designer sells the
            // guild charter, any other petitioner the arena charter of the client's index (arena slot + 1).
            const auto* npc=gameplay.serviceNpc(player,kLocalNpcFlagPetitioner,cmd.target);
            if(!cmd.target||!npc)return reject("You are too far away from the petitioner");
            uint8_t type=0;
            if(npc->tabardDesigner){if(guildOf(player.guid))return reject("You are already in a guild");type=kLocalGuildCharterType;}
            else {
                if(player.level<kLocalPetitionMaxPlayerLevel)return reject("You must be level 80 to form an arena team");
                type=localArenaCharterType(cmd.id);if(!type)return reject("Unknown arena charter");
                if(arenaTeams.teamFor(player.guid,type))return reject("You are already in an arena team of that size");
            }
            const auto& name=cmd.guildText;
            if(type==kLocalGuildCharterType?guildNameTaken(name):arenaNameTaken(name))return reject("That name is already taken");
            if(!localCharterNameValid(type,name))return reject("That name is invalid");
            const auto itemId=localCharterItem(type);const auto* def=content.item(itemId);const auto cost=localCharterCost(type);
            if(!def)return reject("That charter is not available");
            if(player.money<cost)return reject("You don't have enough money");
            uint64_t owned=0;for(const auto& s:player.inventory)if(s.itemId==itemId)owned+=s.count;for(const auto& s:player.bank)if(s.itemId==itemId)owned+=s.count;
            if(def->maxCount&&owned+1>def->maxCount)return reject("You can't carry any more of those items");
            auto candidate=player;LocalItemStack charter;charter.itemId=itemId;charter.count=1;
            if(!addLocalInventoryStack(candidate,charter,content))return reject("Inventory is full");
            candidate.money-=cost;
            if(rows.size()>=kLocalMaxPetitions||next==UINT32_MAX)return reject("Charter limit reached");
            // A petition of the same owner and type is replaced ("a petition is invalid, if both the owner and the type matches").
            std::erase_if(rows,[&](const auto& p){return p.owner==player.guid&&p.type==type;});
            LocalPetition p;p.id=++next;p.owner=player.guid;p.ownerName=player.name;p.type=type;p.name=name;rows.push_back(std::move(p));
            const auto id=next;
            return commitPlayer(std::move(candidate),[&]{if(!savePetitions(rows,next))return false;petitions=std::move(rows);nextPetition=next;return true;},
                std::string(type==kLocalGuildCharterType?"Guild":"Arena team")+" charter purchased ("+std::to_string(id)+")");
        }
        case LocalAction::PetitionOffer: {
            // HandleOfferPetitionOpcode: a connected player of the owner's faction who could sign it.
            const auto* p=find(cmd.id);if(!p||p->owner!=player.guid)return reject("That charter is not yours");
            LocalRealmPlayer* target=cmd.target&&cmd.target!=player.guid?socialPlayer(cmd.target):nullptr;
            if(!target)return reject("Player not found");
            if(localChatTeam(target->race)!=localChatTeam(player.race))return reject("That player is not of your faction");
            if(p->type==kLocalGuildCharterType) {
                if(guildOf(target->guid))return reject(target->name+" is already in a guild");
                if(guildInvited(target->guid))return reject(target->name+" has already been invited to a guild");
            } else {
                if(target->level<kLocalPetitionMaxPlayerLevel)return reject(target->name+" is not high enough level to join an arena team");
                if(arenaTeams.teamFor(target->guid,p->type))return reject(target->name+" is already in an arena team of that size");
                if(arenaInvited(target->guid))return reject(target->name+" has already been invited to an arena team");
            }
            petitionOffers[target->guid]=p->id;result="Charter offered to "+target->name;maintainPetitions();return true;
        }
        case LocalAction::PetitionSign: {
            // HandlePetitionSignOpcode: not the owner, the owner's faction, free to join, at most `type` signatures and one
            // per account (PETITION_SIGN_ALREADY_SIGNED).
            auto* p=find(cmd.id);if(!p)return reject("That charter no longer exists");
            if(p->owner==player.guid)return reject("You can't sign your own charter");
            const auto* owner=findSaved(p->owner);const auto* signer=findSaved(player.guid);
            if(!signer)return reject("Charters are unavailable");
            if(owner&&localChatTeam(owner->player.race)!=localChatTeam(player.race))return reject("That charter is not of your faction");
            if(p->type==kLocalGuildCharterType) {
                if(guildOf(player.guid))return reject("You are already in a guild");
                if(guildInvited(player.guid))return reject("You have already been invited to a guild");
            } else {
                if(player.level<kLocalPetitionMaxPlayerLevel)return reject("You must be level 80 to join an arena team");
                if(arenaTeams.teamFor(player.guid,p->type))return reject("You are already in an arena team of that size");
                if(arenaInvited(player.guid))return reject("You have already been invited to an arena team");
            }
            if(p->signs.size()+1>p->type)return reject("That charter has all the signatures it can hold");
            for(const auto& s:p->signs)if(s.guid==player.guid||(s.accountA==signer->identity.a&&s.accountB==signer->identity.b))
                {petitionOffers.erase(player.guid);maintainPetitions();return reject("You have already signed that charter");}
            p->signs.push_back({player.guid,player.name,signer->identity.a,signer->identity.b});
            petitionOffers.erase(player.guid);
            return commit("You have signed "+p->name+"'s charter");
        }
        case LocalAction::PetitionDecline: {
            // MSG_PETITION_DECLINE to the owner when it is online.
            const auto* p=find(cmd.id);if(!p)return reject("That charter no longer exists");
            petitionOffers.erase(player.guid);
            if(socialPlayer(p->owner)){if(!++petitionDeclineSerial)++petitionDeclineSerial;petitionDeclines[p->owner]={petitionDeclineSerial,player.name};}
            result="You decline the charter";maintainPetitions();return true;
        }
        case LocalAction::PetitionRename: {
            // MSG_PETITION_RENAME: the charter in the owner's bags, a valid name not yet taken.
            auto* p=find(cmd.id);if(!p||p->owner!=player.guid||!holdsCharter(player,p->type))return reject("That charter is not yours");
            const auto& name=cmd.guildText;
            if(p->type==kLocalGuildCharterType?guildNameTaken(name):arenaNameTaken(name))return reject("That name is already taken");
            if(!localCharterNameValid(p->type,name))return reject("That name is invalid");
            p->name=name;return commit("Charter renamed to "+name);
        }
        case LocalAction::PetitionTurnIn: {
            // HandleTurnInPetitionOpcode.
            const auto* found=find(cmd.id);if(!found||!holdsCharter(player,found->type))return reject("You don't have that charter");
            if(found->owner!=player.guid)return reject("Only the charter's owner can turn it in");
            const auto petition=*found;
            if(petition.type==kLocalGuildCharterType) {
                if(guildOf(player.guid))return reject("You are already in a guild"); // PETITION_TURN_ALREADY_IN_GUILD
                if(guildNameTaken(petition.name))return reject("That guild name is taken");
            } else {
                if(arenaTeams.teamFor(player.guid,petition.type))return reject("You are already in an arena team of that size");
                if(arenaNameTaken(petition.name))return reject("That arena team name is taken");
            }
            if(petition.signs.size()<localPetitionRequiredSigns(petition.type))return reject("You need more signatures"); // PETITION_TURN_NEED_MORE_SIGNATURES
            // DestroyItem: the charter leaves the bags.
            auto candidate=player;const auto itemId=localCharterItem(petition.type);
            for(auto& s:candidate.inventory)if(s.itemId==itemId&&s.count){--s.count;break;}
            std::erase_if(candidate.inventory,[](const auto& s){return !s.count;});
            std::erase_if(rows,[&](const auto& p){return p.id==petition.id;});
            for(auto& [guid,id]:petitionOffers)if(id==petition.id)id=0;
            std::erase_if(petitionOffers,[](const auto& o){return !o.second;});
            if(petition.type==kLocalGuildCharterType) {
                // Guild::Create with the owner as master, then Guild::AddMember for each signer not already in a guild.
                auto guildRows=guilds;auto guildNext=nextGuild;
                if(!guildsWritable||guildRows.size()>=kLocalGuildMaxGuilds||guildNext==UINT32_MAX)return reject("Guild limit reached");
                LocalGuild g;g.id=++guildNext;g.name=petition.name;g.leader=player.guid;g.members.push_back({player.guid,player.name,0});
                for(const auto& s:petition.signs)if(!guildOf(s.guid)&&g.members.size()<kLocalGuildMaxMembers)g.members.push_back({s.guid,s.name,g.lowestRank()});
                guildRows.push_back(std::move(g));
                const bool ok=commitPlayer(std::move(candidate),[&]{
                    if(!saveGuilds(guildRows,guildNext))return false;
                    guilds=std::move(guildRows);nextGuild=guildNext;++guildBankRevision;
                    auto voided=rows;voidPetitionsOfMembers(voided);
                    if(!savePetitions(voided,next))LOG_WARNING("[LOCAL_PETITION] the turned-in charter stays in the store until the next save");
                    else{petitions=std::move(voided);nextPetition=next;}
                    return true;},"Guild "+petition.name+" created");
                if(ok){std::erase_if(guildInvites,[&](const auto& i){return guildOf(i.invitee)!=nullptr;});maintainGuilds();}
                return ok;
            }
            // ArenaTeam::Create with the owner as captain, then ArenaTeam::AddMember for each signer.
            auto teams=arenaTeams;uint32_t created=0;
            if(!teams.create(player.guid,petition.type,petition.name,0,1500,created))return reject("The arena team could not be created");
            for(const auto& s:petition.signs)teams.add(player.guid,created,s.guid,0,1500);
            const auto beforeTeams=arenaTeams;arenaTeams=std::move(teams);
            const bool ok=commitPlayer(std::move(candidate),[&]{
                auto voided=rows;voidPetitionsOfMembers(voided);
                if(!savePetitions(voided,next))LOG_WARNING("[LOCAL_PETITION] the turned-in charter stays in the store until the next save");
                else{petitions=std::move(voided);nextPetition=next;}
                return true;},"Arena team "+petition.name+" created");
            if(!ok){arenaTeams=beforeTeams;return false;}
            syncArenaTeams(true);return true;
        }
        default:break;
        }
        return reject("Unknown charter action");
    }
    void sendPetitions(Peer& peer) {
        static_assert(HeaderSize+4+1+5*(4+8+13+1+25+1+9*21)+4+13<=MaxPacket,"A charter view fits one LAN datagram");
        auto w=petitionState(peer.guid);
        send(Message::PetitionState,peer.session,w,peer.address);
    }
    Writer petitionState(uint64_t guid) {
        const auto view=petitionViewFor(guid);
        Writer w;w.u32(++petitionSerial);
        auto write=[&](const LocalPetition& p){w.u32(p.id);w.u64(p.owner);w.name(p.ownerName);w.u8(p.type);w.text(p.name);w.u8(uint8_t(p.signs.size()));
            for(const auto& s:p.signs){w.u64(s.guid);w.name(s.name);}};
        w.u8(uint8_t(view.own.size()));for(const auto& p:view.own)write(p);
        w.u8(view.offer.id?1:0);if(view.offer.id)write(view.offer);
        w.u32(view.declineSerial);if(view.declineSerial)w.name(view.decliner);
        return w;
    }
    void receivePetitions(Reader& r) {
        const auto tick=r.u32();if(!tick||!newer(tick,petitionReceived))return;
        LocalPetitionView view;
        auto read=[&](LocalPetition& p){p.id=r.u32();p.owner=r.u64();p.ownerName=r.name();p.type=r.u8();p.name=r.text();const auto signs=r.u8();
            if(signs>9){r.valid=false;return;}
            for(unsigned i=0;i<signs&&r.valid;++i){LocalPetitionSignature s;s.guid=r.u64();s.name=r.name();p.signs.push_back(std::move(s));}};
        const auto own=r.u8();if(own>4)return;
        for(unsigned i=0;i<own&&r.valid;++i){LocalPetition p;read(p);view.own.push_back(std::move(p));}
        const auto offer=r.u8();if(offer>1)return;if(offer)read(view.offer);
        view.declineSerial=r.u32();if(view.declineSerial)view.decliner=r.name();
        if(!r.done()||!validLocalPetitionView(view,self.guid))return;
        petitionReceived=tick;if(!(view==localPetitions)){localPetitions=std::move(view);++petitionRevision;}
    }
    void sendGuild(Peer& peer) {
        static_assert(HeaderSize+4+4+25+130+1+1+kLocalGuildMaxMembers*(8+17+1+1+1+4+1)+4+25+17<=MaxPacket,"A guild view fits one LAN datagram");
        const auto view=guildViewFor(peer.guid);
        Writer w;w.u32(++guildSerial);w.u32(view.id);
        if(view.id){w.text(view.name);w.text(view.motd);w.u8(view.rank);w.u8(uint8_t(view.members.size()));
            for(const auto& m:view.members){w.u64(m.guid);w.name(m.name);w.u8(m.rank);w.u8(m.level);w.u8(m.classId);w.u32(m.zoneId);w.u8(m.online?1:0);}}
        w.u32(view.inviteId);if(view.inviteId){w.text(view.inviteGuild);w.name(view.inviter);}
        send(Message::GuildState,peer.session,w,peer.address);peer.lastGuildSnapshot=now;
        // the members' notes, in pages of 15 (a page and the state together would not fit one datagram).
        static_assert(HeaderSize+4+4+1+1+15*(8+2*(kLocalGuildNoteBytes+2))+4<=MaxPacket,"A guild note page fits one LAN datagram");
        for(size_t first=0;view.id&&first<view.members.size();first+=15) {
            const auto count=std::min<size_t>(15,view.members.size()-first);
            Writer n;n.u32(guildSerial);n.u32(view.id);n.u8(uint8_t(first));n.u8(uint8_t(count));
            for(size_t i=first;i<first+count;++i){const auto& m=view.members[i];n.u64(m.guid);n.text(m.publicNote);n.text(m.officerNote);}
            send(Message::GuildNotes,peer.session,n,peer.address);
        }
        // the bank's money, allowance and tabs.
        static_assert(HeaderSize+4+4+8+1+1+kLocalGuildBankMaxTabs*(2+kLocalGuildBankTabNameBytes+kLocalGuildBankTabIconBytes)+4<=MaxPacket,"A guild bank state fits one LAN datagram");
        if(view.id) {
            Writer b;b.u32(guildSerial);b.u32(view.id);b.u64(view.bankMoney);b.u8(view.bankWithdrawGold?1:0);b.u8(uint8_t(view.bankTabs.size()));
            for(const auto& [name,icon]:view.bankTabs){b.text(name);b.text(icon);}
            send(Message::GuildBank,peer.session,b,peer.address);
        }
        // the guild's ranks and the member's remaining withdrawals (MSG_GUILD_PERMISSIONS, the roster's rank rows).
        static_assert(HeaderSize+4+4+(kLocalGuildBankMaxTabs+1)*(1+kLocalGuildTextBytes)<=MaxPacket,"The guild texts fit one LAN datagram");
        static_assert(HeaderSize+4+4+1+kLocalGuildRanksMax*(2+kLocalGuildRankNameBytes+4+4+kLocalGuildBankMaxTabs*5)+(kLocalGuildBankMaxTabs+1)*4<=MaxPacket,"A guild rank state fits one LAN datagram");
        if(view.id) {
            Writer k;k.u32(guildSerial);k.u32(view.id);k.u8(uint8_t(view.ranks.size()));
            for(const auto& rank:view.ranks){k.text(rank.name);k.u32(rank.rights);k.u32(rank.moneyPerDay);
                for(size_t t=0;t<kLocalGuildBankMaxTabs;++t){k.u8(rank.tabRights[t]);k.u32(rank.tabSlots[t]);}}
            for(const auto v:view.remaining)k.u32(v);
            send(Message::GuildRanks,peer.session,k,peer.address);
            // the guild and tab texts.
            Writer x;x.u32(guildSerial);x.u32(view.id);x.text(view.info);for(const auto& t:view.tabTexts)x.text(t);
            for(const auto v:view.emblem)x.u8(v); // 4.1071 LAN230 the emblem
            send(Message::GuildTexts,peer.session,x,peer.address);
        }
        // the event log (kind 0, pages of 50) and the bank logs (kinds 1-7, one page each), after a change and
        // every thirty seconds.
        static_assert(HeaderSize+4+4+1+1+1+50*(1+8+8+1+8)<=MaxPacket,"A guild event log page fits one LAN datagram");
        static_assert(HeaderSize+4+4+1+1+1+kLocalGuildBankLogMax*(1+8+4+4+1+8)<=MaxPacket,"A guild bank log page fits one LAN datagram");
        if(view.id) {
            uint64_t print=1469598103934665603ULL;auto mix=[&](uint64_t v){print^=v;print*=1099511628211ULL;};
            mix(view.events.size());if(!view.events.empty())mix(uint64_t(view.events.back().time)^view.events.back().player1);
            for(const auto& log:view.bankLog){mix(log.size());if(!log.empty())mix(uint64_t(log.back().time)^log.back().count);}
            if(print!=peer.guildLogFingerprint||now-peer.lastGuildLog>=30.0) {
                peer.guildLogFingerprint=print;peer.lastGuildLog=now;
                for(size_t first=0;first==0||first<view.events.size();first+=50) {
                    const auto count=std::min<size_t>(50,view.events.size()-first);
                    Writer e;e.u32(guildSerial);e.u32(view.id);e.u8(0);e.u8(uint8_t(view.events.size()));e.u8(uint8_t(first));
                    for(size_t i=first;i<first+count;++i){const auto& x=view.events[i];e.u8(x.type);e.u64(x.player1);e.u64(x.player2);e.u8(x.rank);e.u64(uint64_t(x.time));}
                    send(Message::GuildLog,peer.session,e,peer.address);
                    if(view.events.empty())break;
                }
                for(size_t t=0;t<view.bankLog.size();++t) {
                    Writer b;b.u32(guildSerial);b.u32(view.id);b.u8(uint8_t(t+1));b.u8(uint8_t(view.bankLog[t].size()));b.u8(0);
                    for(const auto& x:view.bankLog[t]){b.u8(x.type);b.u64(x.player);b.u32(x.item);b.u32(x.count);b.u8(x.destTab);b.u64(uint64_t(x.time));}
                    send(Message::GuildLog,peer.session,b,peer.address);
                }
            }
        }
        // the slots the member may see, in pages of 64, after a change and every five seconds.
        static_assert(HeaderSize+4+4+4+2+2+1+64*(1+1+4+2+4+4)<=MaxPacket,"A guild bank item page fits one LAN datagram");
        if(view.id&&(peer.guildBankRevisionSent!=view.bankRevision||now-peer.lastGuildBankItems>=5.0)) {
            peer.guildBankRevisionSent=view.bankRevision;peer.lastGuildBankItems=now;
            const size_t total=view.bankItems.size();
            for(size_t first=0;first==0||first<total;first+=64) {
                const auto count=std::min<size_t>(64,total-first);
                Writer p;p.u32(guildSerial);p.u32(view.id);p.u32(view.bankRevision);p.u16(uint16_t(total));p.u16(uint16_t(first));p.u8(uint8_t(count));
                for(size_t i=first;i<first+count;++i){const auto& it=view.bankItems[i];p.u8(it.tab);p.u8(it.slot);p.u32(it.item);p.u16(it.count);p.u32(it.enchant);p.u32(uint32_t(it.randomProperty));}
                send(Message::GuildBankItems,peer.session,p,peer.address);
                if(!total)break;
            }
        }
    }
    // a client's assembly of the item pages of one bank revision.
    uint32_t bankItemsRevision=0;std::vector<LocalGuildBankItemView> bankItemsPending;std::vector<bool> bankItemsSeen;
    void receiveGuildBankItems(Reader& r) {
        const auto tick=r.u32();const auto id=r.u32();const auto revision=r.u32();const auto total=r.u16();const auto first=r.u16();const auto count=r.u8();
        if(!tick||tick!=guildReceived||!id||id!=localGuild.id||!revision||total>kLocalGuildBankMaxTabs*kLocalGuildBankTabSlots||count>64||first+count>total||(total&&!count))return;
        if(revision!=bankItemsRevision||bankItemsPending.size()!=total){bankItemsRevision=revision;bankItemsPending.assign(total,{});bankItemsSeen.assign(total,false);}
        for(unsigned i=0;i<count;++i){LocalGuildBankItemView it;it.tab=r.u8();it.slot=r.u8();it.item=r.u32();it.count=r.u16();it.enchant=r.u32();it.randomProperty=int32_t(r.u32());
            if(it.tab>=kLocalGuildBankMaxTabs||it.slot>=kLocalGuildBankTabSlots||!it.item||!it.count)return;
            bankItemsPending[first+i]=it;bankItemsSeen[first+i]=true;}
        if(!r.done()||!std::all_of(bankItemsSeen.begin(),bankItemsSeen.end(),[](bool b){return b;}))return;
        auto view=localGuild;view.bankRevision=revision;view.bankItems=bankItemsPending;
        if(!(view==localGuild)){localGuild=std::move(view);++guildRevision;}
    }
    void receiveGuildBank(Reader& r) {
        const auto tick=r.u32();const auto id=r.u32();
        if(!tick||tick!=guildReceived||!id||id!=localGuild.id)return;
        auto view=localGuild;view.bankMoney=r.u64();const auto withdraw=r.u8();const auto tabs=r.u8();
        if(withdraw>1||tabs>kLocalGuildBankMaxTabs||view.bankMoney>kLocalGuildBankMoneyMax)return;
        view.bankWithdrawGold=withdraw!=0;view.bankTabs.clear();
        for(unsigned i=0;i<tabs;++i){auto name=r.text();auto icon=r.text();
            if(!validLocalGuildBankTabText(name,kLocalGuildBankTabNameBytes)||!validLocalGuildBankTabText(icon,kLocalGuildBankTabIconBytes))return;
            view.bankTabs.emplace_back(std::move(name),std::move(icon));}
        if(!r.done())return;
        if(!(view==localGuild)){localGuild=std::move(view);++guildRevision;}
    }
    std::vector<LocalGuildEvent> guildEventsPending;std::vector<bool> guildEventsSeen;
    void receiveGuildLog(Reader& r) {
        const auto tick=r.u32();const auto id=r.u32();const auto kind=r.u8();const auto total=r.u8();const auto first=r.u8();
        if(!tick||tick!=guildReceived||!id||id!=localGuild.id||kind>kLocalGuildBankMaxTabs+1)return;
        auto view=localGuild;
        if(kind==0) {
            if(total>kLocalGuildEventLogMax||first>total)return;
            if(guildEventsPending.size()!=total||first==0){guildEventsPending.assign(total,{});guildEventsSeen.assign(total,false);}
            for(size_t i=first;i<total&&!r.done();++i){LocalGuildEvent e;e.type=r.u8();e.player1=r.u64();e.player2=r.u64();e.rank=r.u8();e.time=int64_t(r.u64());
                if(!r.valid||!e.type||e.type>6)return;guildEventsPending[i]=e;guildEventsSeen[i]=true;}
            if(!r.done()||!std::all_of(guildEventsSeen.begin(),guildEventsSeen.end(),[](bool b){return b;}))return;
            view.events=guildEventsPending;
        } else {
            if(total>kLocalGuildBankLogMax||first)return;
            std::vector<LocalGuildBankEvent> log;
            for(unsigned i=0;i<total;++i){LocalGuildBankEvent e;e.type=r.u8();e.player=r.u64();e.item=r.u32();e.count=r.u32();e.destTab=r.u8();e.time=int64_t(r.u64());
                if(!e.type||e.type>9)return;log.push_back(e);}
            if(!r.done())return;
            view.bankLog[kind-1]=std::move(log);
        }
        if(!(view==localGuild)){localGuild=std::move(view);++guildRevision;}
    }
    void receiveGuildTexts(Reader& r) {
        const auto tick=r.u32();const auto id=r.u32();
        if(!tick||tick!=guildReceived||!id||id!=localGuild.id)return;
        auto view=localGuild;view.info=r.text();for(auto& t:view.tabTexts)t=r.text();
        for(auto& v:view.emblem)v=r.u8(); // 4.1071
        if(!r.done()||!validLocalGuildText(view.info)||!validLocalGuildEmblem(view.emblem))return;
        if(!(view==localGuild)){localGuild=std::move(view);++guildRevision;}
    }
    void receiveGuildRanks(Reader& r) {
        const auto tick=r.u32();const auto id=r.u32();
        if(!tick||tick!=guildReceived||!id||id!=localGuild.id)return;
        auto view=localGuild;const auto count=r.u8();
        if(count<kLocalGuildRanksMin||count>kLocalGuildRanksMax)return;
        view.ranks.clear();
        for(unsigned i=0;i<count;++i){LocalGuildRank rank;rank.name=r.text();rank.rights=r.u32();rank.moneyPerDay=r.u32();
            for(size_t t=0;t<kLocalGuildBankMaxTabs;++t){rank.tabRights[t]=r.u8();rank.tabSlots[t]=r.u32();}
            if(!validLocalGuildRankName(rank.name))return;view.ranks.push_back(std::move(rank));}
        for(auto& v:view.remaining)v=r.u32();
        if(!r.done()||view.rank>=view.ranks.size())return;
        if(!(view==localGuild)){localGuild=std::move(view);++guildRevision;}
    }
    void receiveGuildNotes(Reader& r) {
        const auto tick=r.u32();const auto id=r.u32();const auto first=r.u8();const auto count=r.u8();
        if(!tick||tick!=guildReceived||!id||id!=localGuild.id||count>15)return;
        auto view=localGuild;
        for(unsigned i=0;i<count;++i){const auto guid=r.u64();auto pub=r.text();auto off=r.text();
            if(!validLocalGuildNote(pub)||!validLocalGuildNote(off)||first+i>=view.members.size()||view.members[first+i].guid!=guid)return;
            view.members[first+i].publicNote=std::move(pub);view.members[first+i].officerNote=std::move(off);}
        if(!r.done())return;
        if(!(view==localGuild)){localGuild=std::move(view);++guildRevision;}
    }
    void receiveGuild(Reader& r) {
        const auto tick=r.u32();if(!tick||!newer(tick,guildReceived))return;
        LocalGuildView view;view.id=r.u32();
        if(view.id){view.name=r.text();view.motd=r.text();view.rank=r.u8();const auto count=r.u8();
            if(!validLocalGuildName(view.name)||!validLocalGuildMotd(view.motd)||view.rank>=kLocalGuildRanksMax||count>kLocalGuildMaxMembers)return;
            bool own=false;
            for(unsigned i=0;i<count;++i){LocalGuildMemberView m;m.guid=r.u64();m.name=r.name();m.rank=r.u8();m.level=r.u8();m.classId=r.u8();m.zoneId=r.u32();const auto online=r.u8();
                if(!m.guid||!validName(m.name)||m.rank>=kLocalGuildRanksMax||online>1)return;m.online=online!=0;own|=m.guid==self.guid;view.members.push_back(std::move(m));}
            if(!own)return;
        }
        view.inviteId=r.u32();if(view.inviteId){view.inviteGuild=r.text();view.inviter=r.name();if(!validLocalGuildName(view.inviteGuild)||!validName(view.inviter))return;}
        if(!r.done())return;
        // the notes arrive in their own pages after this state: a member keeps the notes last received for it.
        for(auto& m:view.members)for(const auto& old:localGuild.members)if(old.guid==m.guid){m.publicNote=old.publicNote;m.officerNote=old.officerNote;}
        if(view.id==localGuild.id){view.bankMoney=localGuild.bankMoney;view.bankTabs=localGuild.bankTabs;view.bankWithdrawGold=localGuild.bankWithdrawGold;
            view.bankRevision=localGuild.bankRevision;view.bankItems=localGuild.bankItems; // 4.860 likewise the bank
            view.ranks=localGuild.ranks;view.remaining=localGuild.remaining; // 4.996 and the ranks
            view.events=localGuild.events;view.bankLog=localGuild.bankLog; // 4.998 and the logs
            view.info=localGuild.info;view.tabTexts=localGuild.tabTexts; // 4.999 and the texts
            view.emblem=localGuild.emblem;} // 4.1071 and the emblem
        guildReceived=tick;if(!(view==localGuild)){localGuild=std::move(view);++guildRevision;}lastSeen=now;
    }
    LocalRealmPlayer* socialPlayer(uint64_t guid) {
        if(guid==self.guid)return worldLoading?nullptr:&self;
        for(const auto& peer:peers)if(peer.guid==guid && !peer.loading){auto* record=findSaved(guid);return record?&record->player:nullptr;}
        return nullptr;
    }
    bool tradeAvailable(const LocalRealmPlayer& p)const {
        if(!localTradeAvailable(p))return false;
        if(gameplay.combatActive(p))return false;
        return true;
    }
    LocalTrade* activeTrade(uint64_t guid) {
        for(auto& trade:trades)if(trade.live() && trade.side(guid)>=0)return &trade;return nullptr;
    }
    void closeTrade(LocalTrade& trade,uint8_t state) {
        trade.state=state;trade.accepted={};trade.deadline=now+10;
        if(trade.revision<UINT32_MAX)++trade.revision;
    }
    void maintainSocial() {
        if(!authoritative())return;
        for(auto& check:readyChecks)if(check.state==1) {
            const auto* party=partyDirector.party(check.initiator);
            bool same=party && party->id==check.party && party->members.size()==check.members.size() && party->members.front()==check.initiator;
            if(same)for(const auto& member:check.members)if(std::find(party->members.begin(),party->members.end(),member.guid)==party->members.end() || !socialPlayer(member.guid))same=false;
            if(!same){check.state=3;check.deadline=now+10;}
            else if(now>=check.deadline){for(auto& m:check.members)if(!m.answer)m.answer=2;check.state=2;check.deadline=now+10;}
        }
        std::erase_if(readyChecks,[&](const auto& check){return check.state!=1 && now>=check.deadline;});
        for(auto& trade:trades)if(trade.live()) {
            auto* a=socialPlayer(trade.players[0]);auto* b=socialPlayer(trade.players[1]);
            if(!a || !b || !localTradeReach(*a,*b) || !tradeAvailable(*a) || !tradeAvailable(*b) || now>=trade.deadline || trade.revision==UINT32_MAX){closeTrade(trade,4);continue;}
            const std::array<LocalRealmPlayer*,2> participants{a,b};bool changed=false;
            for(unsigned side=0;side<2;++side) {
                const auto fingerprint=localTradeFingerprint(*participants[side]);
                if(fingerprint!=trade.fingerprints[side]) {
                    changed=true;trade.fingerprints[side]=fingerprint;
                    for(size_t slot=0;slot<6;++slot)if(auto& item=trade.items[side][slot];!localTradeItemValid(*participants[side],item,gameplay.content(),participants[1-side]->guid))item={};
                    if(!localTradeNonTradedValid(*participants[side],trade.items[side][6],gameplay.content())){trade.items[side][6]={};trade.enchant[1-side]=0;} // 4.1045
                    if(trade.enchant[side]&&trade.items[1-side][6].item&&!gameplay.tradeEnchantRefusal(*participants[side],
                        participants[1-side]->inventory[localInventoryIndex(*participants[1-side],trade.items[1-side][6].bag)],trade.enchant[side]).empty())trade.enchant[side]=0;
                    if(trade.money[side]>participants[side]->money)trade.money[side]=0;
                }
            }
            if(changed){trade.accepted={};++trade.revision;}
        }
        std::erase_if(trades,[&](const auto& trade){return !trade.live() && now>=trade.deadline;});
        LocalReadyCheck ready;for(const auto& check:readyChecks)for(const auto& member:check.members)if(member.guid==self.guid)ready=check;
        LocalTrade trade;for(const auto& row:trades)if(row.side(self.guid)>=0)trade=row;
        if(!(ready==localReady) || !(trade==localTrade)){localReady=std::move(ready);localTrade=std::move(trade);++socialRevision;}
    }
    void clearSocial(){readyChecks.clear();trades.clear();duels.clear();gameplay.setDuelPairs({});gameplay.setMountedDuelPairs({});localReady={};localTrade={};localDuel={};++socialRevision;socialReceived=0;}
    // Player::DuelComplete: the result, the combat between the two ended, the result kept 10 s for the clients.
    void finishDuel(LocalDuel& duel,uint8_t state,uint64_t winner) {
        auto* a=socialPlayer(duel.players[0]);auto* b=socialPlayer(duel.players[1]);
        if(a&&b&&duel.state==3)gameplay.endDuelCombat(*a,*b);
        // Player::DuelComplete(DUEL_WON): the winner's WIN_DUEL, the loser's LOSE_DUEL.
        if(a&&b&&state==4&&winner){auto* won=winner==a->guid?a:b;auto* lost=won==a?b:a;
            gameplay.achievementEvent(*won,LocalAchievementType::WinDuel,1);gameplay.achievementEvent(*lost,LocalAchievementType::LoseDuel,1);}
        duel.state=state;duel.winner=winner;duel.deadline=now+10;
        LOG_INFO("[LOCAL_DUEL] id=",duel.id," state=",unsigned(state)," winner=",winner);
    }
    // spell_gen_tournament_duel: the rider's Mounted Duel (62875) at the character the mount's Duel (62863) hit - a
    // duel request like CMSG_DUEL_PROPOSED's, flagged mounted.
    void pumpMountedDuels() {
        if(!authoritative())return;
        for(const auto& [challenger,challenged]:gameplay.takeMountedDuelRequests()) {
            auto* player=socialPlayer(challenger);if(!player)continue;
            LocalRealmCommand cmd{LocalAction::DuelRequest,challenged};std::string result;
            const bool ok=executeDuel(*player,cmd,result,true);
            LOG_INFO("[LOCAL_DUEL] mounted request challenger=",challenger," challenged=",challenged," ok=",ok?1:0," ",result);
            if(ok)++socialRevision;
        }
    }
    void maintainDuels() {
        if(!authoritative()||duels.empty())return;
        const auto losses=gameplay.takeDuelLosses();
        std::vector<std::pair<uint64_t,uint64_t>> pairs,mountedPairs;
        for(auto& duel:duels)if(duel.live()) {
            auto* a=socialPlayer(duel.players[0]);auto* b=socialPlayer(duel.players[1]);
            if(!a||!b||a->dead||b->dead||a->mapId!=duel.mapId||b->mapId!=duel.mapId||a->instanceId!=duel.instanceId||b->instanceId!=duel.instanceId) {
                // a player gone, dead by another hand or across a map: the duel is interrupted (a fled one in progress).
                if(duel.state==3&&a&&b&&!a->dead&&!b->dead)finishDuel(duel,5,a->mapId!=duel.mapId||a->instanceId!=duel.instanceId?b->guid:a->guid);
                else finishDuel(duel,6,0);
                continue;
            }
            // Unit::_ExitVehicle: a rider of a mounted duel who leaves the mount loses it (DUEL_FLED); before the start
            // the request is withdrawn.
            if(duel.mounted&&(!a->vehicleGuid||!b->vehicleGuid)) {
                if(duel.state==3)finishDuel(duel,5,a->vehicleGuid?a->guid:b->guid);else finishDuel(duel,6,0);
                continue;
            }
            if(duel.state==1&&now>=duel.deadline){finishDuel(duel,6,0);continue;}
            if(duel.state==2&&now>=duel.deadline){duel.state=3;duel.deadline=0;}
            if(duel.state!=3)continue;
            const auto loss=std::find_if(losses.begin(),losses.end(),[&](const auto& l){return duel.side(l.first)>=0&&duel.side(l.second)>=0;});
            if(loss!=losses.end()){finishDuel(duel,4,loss->second);continue;}
            // Player::CheckDuelDistance: beyond the flag's radius for 10 s is a flight.
            bool fled=false;
            for(unsigned side=0;side<2&&!fled;++side) {
                const auto* p=side?b:a;
                const double x=double(p->x)-duel.flagX,y=double(p->y)-duel.flagY,z=double(p->z)-duel.flagZ;
                if(x*x+y*y+z*z<=double(kLocalDuelBounds)*kLocalDuelBounds){duel.outSince[side]=0;continue;}
                if(!duel.outSince[side])duel.outSince[side]=now;
                else if(now-duel.outSince[side]>=kLocalDuelFleeSeconds){finishDuel(duel,5,duel.players[1-side]);fled=true;}
            }
            if(!fled){pairs.push_back({duel.players[0],duel.players[1]});if(duel.mounted)mountedPairs.push_back(pairs.back());}
        }
        gameplay.setDuelPairs(std::move(pairs));gameplay.setMountedDuelPairs(std::move(mountedPairs)); // 4.1669
        std::erase_if(duels,[&](const auto& d){return !d.live()&&now>=d.deadline;});
        LocalDuel view;for(const auto& d:duels)if(d.side(self.guid)>=0)view=d;
        if(!(view==localDuel)){localDuel=std::move(view);++socialRevision;}
    }
    // WorldSession::HandleRandomRollOpcode: urand(min, max) at the host, shown to the roller's group (or the
    // roller alone) as the stock client's "rolls N (min-max)" line.
    // Group::SetTargetIcon: any member marks a unit; the icon leaves its previous unit and the unit its previous icon.
    bool executeRaidMark(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        const auto* party=partyDirector.party(player.guid);
        if(!party){result="You are not in a party";return false;}
        if(cmd.id>8||!cmd.target){result="Invalid raid target icon";return false;}
        // WorldSession::HandleRaidTargetUpdateOpcode: in a raid only the leader or an assistant.
        if(party->raid&&party->members.front()!=player.guid&&!party->assistant(player.guid)){result="You don't have permission to do that";return false;}
        auto& icons=partyIcons[party->id];
        for(auto& icon:icons)if(icon==cmd.target)icon=0;
        if(cmd.id<8)icons[cmd.id]=cmd.target;
        std::erase_if(partyIcons,[&](const auto& row){return !std::any_of(partyDirector.parties().begin(),partyDirector.parties().end(),[&](const auto& p){return p.id==row.first;});});
        result="Raid target set";return true;
    }
    bool executeRoll(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        const uint32_t low=cmd.id,high=cmd.bid;
        if(low>high||high>10000){result="Invalid roll range";return false;}
        std::uniform_int_distribution<uint32_t> roll(low,high);const auto value=roll(rollRng);
        std::vector<uint64_t> recipients;
        if(const auto* party=partyDirector.party(player.guid)){for(const auto guid:party->members)if(socialPlayer(guid))recipients.push_back(guid);}
        else recipients.push_back(player.guid);
        LocalChatLine line{LocalChatChannel::TextEmote,player.guid,player.name,"","rolls "+std::to_string(value)+" ("+std::to_string(low)+"-"+std::to_string(high)+")"};
        return deliverChat(std::move(line),recipients,result);
    }
    std::mt19937 rollRng{std::random_device{}()};
    // an item script's Unit::TextEmote (CONFIG_LISTEN_RANGE_TEXTEMOTE: the /e listeners around the user) and
    // Player::DoRandomRoll (the same line HandleRandomRollOpcode sends), queued by the gameplay at the cast.
    void pumpItemScriptEmotes() {
        if(!authoritative())return;
        for(const auto& e:gameplay.takeItemScriptEmotes()) {
            const auto* row=localItemScriptEmote(e.spell);auto* player=socialPlayer(e.player);
            if(!row||!player)continue;
            std::string result;
            try {
                const auto route=routeLocalChat(chatActors(),player->guid,LocalChatChannel::Emote,"x","");
                if(route.error.empty())deliverChat(LocalChatLine{LocalChatChannel::Emote,player->guid,player->name,"",e.gender==1?row->female:row->male},route.recipients,result);
            } catch(const std::bad_alloc&) {continue;}
            for(uint8_t k=0;k<row->rolls;++k){LocalRealmCommand cmd{LocalAction::RandomRoll,0,1,row->rollMax};executeRoll(*player,cmd,result);}
        }
    }
    bool executeDuel(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result,bool mounted=false) {
        maintainDuels();
        auto reject=[&](const char* text){result=text;return false;};
        const auto busy=[&](uint64_t guid){return std::any_of(duels.begin(),duels.end(),[&](const auto& d){return d.live()&&d.side(guid)>=0;});};
        if(cmd.action==LocalAction::DuelRequest) {
            auto* peer=socialPlayer(cmd.target);
            // a mounted duel (only from pumpMountedDuels: the tournament mounts' Duel 62863, never a client command):
            // both ride a tournament mount (Player On Tournament Mount 63034) instead of standing on the ground.
            const auto onTournamentMount=[](const LocalRealmPlayer& p){return p.vehicleGuid&&p.vehicleId==349u;};
            if(!peer||peer==&player||peer->dead||player.dead||peer->ghost||player.ghost||peer->mapId!=player.mapId||peer->instanceId!=player.instanceId||
               player.flight.active||peer->flight.active||
               (mounted?!(onTournamentMount(player)&&onTournamentMount(*peer)):(player.vehicleGuid||peer->vehicleGuid)))return reject("Choose a living player near you");
            const double x=double(peer->x)-player.x,y=double(peer->y)-player.y,z=double(peer->z)-player.z;
            if(!std::isfinite(x*x+y*y+z*z)||x*x+y*y+z*z>double(kLocalDuelReach)*kLocalDuelReach)return reject("Out of range");
            if(gameplay.combatActive(player))return reject("You are in combat");
            if(busy(player.guid)||busy(peer->guid))return reject("A participant is already dueling");
            if(duels.size()>=50||nextDuel==UINT32_MAX)return reject("Duel limit reached");
            LocalDuel duel;duel.id=++nextDuel;duel.state=1;duel.players={player.guid,peer->guid};duel.names={player.name,peer->name};duel.mounted=mounted;
            // Spell::EffectDuel: the arbiter flag halfway between the two.
            duel.flagX=(player.x+peer->x)/2.f;duel.flagY=(player.y+peer->y)/2.f;duel.flagZ=(player.z+peer->z)/2.f;
            duel.mapId=player.mapId;duel.instanceId=player.instanceId;duel.deadline=now+kLocalDuelRequestSeconds;
            duels.push_back(std::move(duel));result="You have challenged "+peer->name+" to a duel";maintainDuels();return true;
        }
        LocalDuel* duel=nullptr;for(auto& d:duels)if(d.id==cmd.id&&d.live()&&d.side(player.guid)>=0)duel=&d;
        if(!duel)return reject("This duel is no longer active");
        if(cmd.action==LocalAction::DuelAccept) {
            if(duel->state!=1||duel->side(player.guid)!=1)return reject("Only the challenged player can accept this duel");
            duel->state=2;duel->deadline=now+kLocalDuelCountdownSeconds;result="You accept the duel";maintainDuels();return true;
        }
        if(cmd.action==LocalAction::DuelCancel) {
            // HandleDuelCancelledOpcode: before the start an interruption, after it a forfeit (the other wins).
            if(duel->state==3)finishDuel(*duel,4,duel->players[1-duel->side(player.guid)]);else finishDuel(*duel,6,0);
            result=duel->state==4?"You have forfeited the duel":"The duel was cancelled";maintainDuels();return true;
        }
        return reject("Unknown duel action");
    }
    bool executeSocial(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        syncParty(true);maintainSocial();
        auto reject=[&](const char* text){result=text;return false;};
        if(cmd.action==LocalAction::ReadyStart) {
            const auto* party=partyDirector.party(player.guid);
            if(!party || party->members.front()!=player.guid)return reject("Only the party leader can start a ready check");
            for(const auto& old:readyChecks)if(old.party==party->id)return reject("Wait for the previous ready check to finish");
            if(readyChecks.size()>=50 || nextReady==UINT32_MAX)return reject("Ready check limit reached");
            LocalReadyCheck check;check.id=nextReady+1;check.party=party->id;check.initiator=player.guid;check.deadline=now+30;check.state=1;
            for(auto guid:party->members){auto* p=socialPlayer(guid);if(!p)return reject("A party member is loading or disconnected");check.members.push_back({guid,p->name,uint8_t(guid==player.guid?1:0)});}
            readyChecks.push_back(std::move(check));++nextReady;result="Ready check started";maintainSocial();return true;
        }
        if(cmd.action==LocalAction::ReadyAnswer) {
            if(cmd.target>1)return reject("Invalid ready check answer");
            for(auto& check:readyChecks)if(check.id==cmd.id && check.state==1)for(auto& member:check.members)if(member.guid==player.guid) {
                if(member.answer)return reject("This ready check answer is already final");
                member.answer=cmd.target?1:2;
                if(std::all_of(check.members.begin(),check.members.end(),[](const auto& m){return m.answer!=0;})){check.state=2;check.deadline=now+10;}
                result="Ready check answered";maintainSocial();return true;
            }
            return reject("This ready check is no longer active");
        }
        if(cmd.action==LocalAction::TradeRequest) {
            auto* peer=socialPlayer(cmd.target);auto* own=socialPlayer(player.guid);
            if(!peer || !own || peer==own || !localTradeReach(*own,*peer) || !tradeAvailable(*own) || !tradeAvailable(*peer))return reject("Choose a nearby available player of your faction");
            if(activeTrade(player.guid) || activeTrade(peer->guid))return reject("A participant is already trading");
            if(trades.size()>=50 || nextTrade==UINT32_MAX)return reject("Trade session limit reached");
            LocalTrade trade;trade.id=nextTrade+1;trade.revision=1;trade.state=1;trade.players={player.guid,peer->guid};trade.names={player.name,peer->name};
            trade.fingerprints={localTradeFingerprint(player),localTradeFingerprint(*peer)};trade.deadline=now+30;
            trades.push_back(std::move(trade));++nextTrade;result="Trade requested";maintainSocial();return true;
        }
        LocalTrade* current=nullptr;for(auto& trade:trades)if(trade.id==cmd.id && trade.side(player.guid)>=0)current=&trade;
        if(!current || !current->live())return reject("This trade is no longer active");
        auto& trade=*current;const auto side=unsigned(trade.side(player.guid));
        if(cmd.action==LocalAction::TradeCancel){closeTrade(trade,4);result="Trade cancelled";maintainSocial();return true;}
        if(cmd.bid!=trade.revision)return reject("Trade changed; review the current offer");
        if(cmd.action==LocalAction::TradeOpen){
            if(trade.state!=1 || side!=1)return reject("Only the invited player can open this trade");
            trade.state=2;++trade.revision;trade.deadline=now+120;result="Trade opened";maintainSocial();return true;
        }
        if(trade.state!=2)return reject("Wait for the other player to open the trade");
        if(cmd.action==LocalAction::TradeOffer) {
            if(cmd.durationMinutes>=7 || cmd.buyout>=LocalGameplay::MaxInventory || cmd.target>65535)return reject("Invalid trade slot or quantity");
            LocalTradeItem item;
            if(cmd.target){item={uint32_t(cmd.serviceNpcGuid>>32),uint16_t(cmd.target),uint16_t(cmd.serviceNpcGuid),uint8_t(cmd.buyout)};
                // TRADE_SLOT_NONTRADED takes any unequipped stack of the owner's, bound ones too.
                if(cmd.durationMinutes==6?!localTradeNonTradedValid(player,item,gameplay.content()):!localTradeItemValid(player,item,gameplay.content(),trade.players[1-side]))
                    return reject("Choose an unbound, unequipped stack with known item data");
                for(unsigned i=0;i<7;++i)if(i!=cmd.durationMinutes && trade.items[side][i].item && trade.items[side][i].bag==item.bag)return reject("This stack is already offered");
            }
            if(cmd.durationMinutes==6)trade.enchant[1-side]=0; // TradeData::SetItem(TRADE_SLOT_NONTRADED): the partner's spell goes
            trade.items[side][cmd.durationMinutes]=item;trade.accepted={};++trade.revision;trade.deadline=now+120;
        } else if(cmd.action==LocalAction::TradeEnchant) { // 4.1045 a cast at the partner's non-traded item (TradeData::SetSpell)
            const auto& kept=trade.items[1-side][6];auto* partner=socialPlayer(trade.players[1-side]);
            if(!kept.item||!partner||!localTradeNonTradedValid(*partner,kept,gameplay.content()))return reject("Your trade partner offers nothing to enchant");
            if(const auto why=gameplay.tradeEnchantRefusal(player,partner->inventory[localInventoryIndex(*partner,kept.bag)],uint32_t(cmd.target));!why.empty())return reject(why.c_str());
            trade.enchant[side]=uint32_t(cmd.target);trade.accepted={};++trade.revision;trade.deadline=now+120;
        } else if(cmd.action==LocalAction::TradeMoney) {
            if(cmd.target>player.money || cmd.target>1000000000)return reject("Not enough money for that offer");
            trade.money[side]=uint32_t(cmd.target);trade.accepted={};++trade.revision;trade.deadline=now+120;
        } else if(cmd.action==LocalAction::TradeUnaccept) {trade.accepted={};++trade.revision;}
        else if(cmd.action==LocalAction::TradeAccept) {
            trade.accepted[side]=true;
            if(trade.accepted[0] && trade.accepted[1]) {
                auto* a=socialPlayer(trade.players[0]);auto* b=socialPlayer(trade.players[1]);LocalRealmPlayer nextA,nextB;
                const LocalTradeEnchanter enchanter{[&](LocalItemStack& target,uint32_t spell){gameplay.enchantTradeTarget(target,spell);},
                    [&](LocalRealmPlayer& caster,uint32_t spell,std::string& why){return gameplay.consumeTradeEnchant(caster,spell,why);}}; // 4.1045
                if(!a || !b || !prepareLocalTrade(trade,*a,*b,gameplay.content(),nextA,nextB,result,&enchanter)){trade.accepted={};++trade.revision;maintainSocial();return false;}
                auto scriptCheckpoint=gameplay.scriptActionCheckpoint();
                const auto& authorityPlayers=activePlayers();
                std::string scriptError;
                if(!gameplay.refreshInventoryObjectives(nextA,authorityPlayers,scriptError) ||
                   !gameplay.refreshInventoryObjectives(nextB,authorityPlayers,scriptError)) {
                    gameplay.restoreScriptActionCheckpoint(std::move(scriptCheckpoint));
                    trade.accepted={};++trade.revision;
                    result="Trade quest completion failed: "+scriptError;maintainSocial();return false;
                }
                auto* savedSelf=findSaved(self.guid);LocalRealmPlayer previousSelf=savedSelf?savedSelf->player:LocalRealmPlayer{};
                // P20 LAN268 the enchanted non-traded item's Item::SetEnchantment: the enchanter's SendEnchantmentLog.
                for(size_t s=0;s<2;++s)if(trade.enchant[s]) {
                    const auto& kept=trade.items[1-s][6];const auto& before=s?*a:*b;const auto& after=s?nextA:nextB;
                    const auto i=localInventoryIndex(before,kept.bag);
                    if(i<before.inventory.size()&&i<after.inventory.size())
                        gameplay.recordEnchantmentLog(after,trade.players[s],kept.item,before.inventory[i].instance.permanentEnchantId,after.inventory[i].instance.permanentEnchantId,true);
                }
                std::swap(*a,nextA);std::swap(*b,nextB);
                if(!saveRealm()){
                    std::swap(*a,nextA);std::swap(*b,nextB);if(savedSelf)savedSelf->player=std::move(previousSelf);
                    gameplay.restoreScriptActionCheckpoint(std::move(scriptCheckpoint));
                    trade.accepted={};++trade.revision;result="Trade was not saved; no items or money changed";maintainSocial();return false;
                }
                closeTrade(trade,3);result="Trade completed and saved";
                for(auto& peer:peers)if(trade.side(peer.guid)>=0)progress(peer);
                maintainSocial();return true;
            }
        } else return reject("Unknown social action");
        result="Trade updated";maintainSocial();return true;
    }
    void sendSocial(Peer& peer) {
        static_assert(HeaderSize+6+19+5*26+8+2*(30+7*9+4)+1+4+2*(8+30)+8+2+2<=MaxPacket,"Owner social state must fit one LAN datagram");
        Writer w;w.u32(++socialSerial);
        const LocalReadyCheck* check=nullptr;for(const auto& row:readyChecks)for(const auto& member:row.members)if(member.guid==peer.guid)check=&row;
        w.u8(check?check->state:0);
        if(check){w.u32(check->id);w.u32(check->party);w.u64(check->initiator);w.u16(uint16_t(std::clamp((check->deadline-now)*1000.0,0.0,30000.0)));w.u8(uint8_t(check->members.size()));for(const auto& m:check->members){w.u64(m.guid);w.name(m.name);w.u8(m.answer);}}
        const LocalTrade* trade=nullptr;for(const auto& row:trades)if(row.side(peer.guid)>=0)trade=&row;
        w.u8(trade?trade->state:0);
        if(trade){w.u32(trade->id);w.u32(trade->revision);for(unsigned side=0;side<2;++side){w.u64(trade->players[side]);w.name(trade->names[side]);w.u32(trade->money[side]);w.u8(trade->accepted[side]?1:0);for(const auto& item:trade->items[side]){w.u32(item.item);w.u16(item.count);w.u16(item.sourceCount);w.u8(item.bag);}w.u32(trade->enchant[side]);}}
        // LAN164 (4.850): the peer's duel - id, both players, the winner, the time left of a request or countdown.
        const LocalDuel* duel=nullptr;for(const auto& row:duels)if(row.side(peer.guid)>=0)duel=&row;
        w.u8(duel?duel->state:0);
        if(duel){w.u32(duel->id);for(unsigned side=0;side<2;++side){w.u64(duel->players[side]);w.name(duel->names[side]);}w.u64(duel->winner);
            w.u16(uint16_t(std::clamp((duel->deadline-now)*1000.0,0.0,60000.0)));w.u8(duel->mounted?1:0); // 4.1669 LAN257
            // P20 LAN267 Player::CheckDuelDistance: the peer beyond the flag's radius (SMSG_DUEL_OUTOFBOUNDS, back inside SMSG_DUEL_INBOUNDS).
            const int side=duel->side(peer.guid);w.u8(duel->state==3&&side>=0&&duel->outSince[size_t(side)]>0?1:0);}
        send(Message::SocialState,peer.session,w,peer.address);peer.lastSocialSnapshot=now;
    }
    void receiveSocial(Reader& r) {
        const auto tick=r.u32();LocalReadyCheck ready;LocalTrade trade;ready.state=r.u8();
        if(!tick || !newer(tick,socialReceived) || ready.state>3)return;
        if(ready.state){ready.id=r.u32();ready.party=r.u32();ready.initiator=r.u64();const auto ms=r.u16();const auto count=r.u8();ready.deadline=now+ms/1000.0;
            if(!ready.id || !ready.party || ms>30000 || count<2 || count>5)return;
            bool owner=false,leader=false;
            for(unsigned i=0;i<count;++i){LocalReadyMember m;m.guid=r.u64();m.name=r.name();m.answer=r.u8();if(!m.guid || !validName(m.name) || m.answer>2)return;for(const auto& old:ready.members)if(old.guid==m.guid)return;owner|=m.guid==self.guid;leader|=m.guid==ready.initiator;ready.members.push_back(std::move(m));}
            if(!owner || !leader)return;
        }
        trade.state=r.u8();if(trade.state>4)return;
        if(trade.state){trade.id=r.u32();trade.revision=r.u32();if(!trade.id || !trade.revision)return;
            for(unsigned side=0;side<2;++side){trade.players[side]=r.u64();trade.names[side]=r.name();trade.money[side]=r.u32();const auto accepted=r.u8();if(!trade.players[side] || !validName(trade.names[side]) || trade.money[side]>1000000000 || accepted>1)return;trade.accepted[side]=accepted!=0;
                for(auto& item:trade.items[side]){item.item=r.u32();item.count=r.u16();item.sourceCount=r.u16();item.bag=r.u8();if(item.bag>=LocalGameplay::MaxInventory || (item.item && (!item.count || item.count>item.sourceCount || !gameplay.content().item(item.item))) || (!item.item && (item.count || item.sourceCount)))return;}
                trade.enchant[side]=r.u32();} // 4.1045
            if(trade.players[0]==trade.players[1] || trade.side(self.guid)<0)return;
        }
        LocalDuel duel;duel.state=r.u8();if(duel.state>6)return;
        if(duel.state){duel.id=r.u32();for(unsigned side=0;side<2;++side){duel.players[side]=r.u64();duel.names[side]=r.name();if(!duel.players[side]||!validName(duel.names[side]))return;}
            duel.winner=r.u64();const auto ms=r.u16();duel.deadline=now+ms/1000.0;
            const auto mounted=r.u8();duel.mounted=mounted==1; // 4.1669 LAN257
            const auto out=r.u8();const int side=duel.side(self.guid); // P20 LAN267 the owner's out-of-bounds timer started (kept from the last state)
            if(out>1||(out&&duel.state!=3))return;
            if(out&&side>=0)duel.outSince[size_t(side)]=localDuel.id==duel.id&&localDuel.outSince[size_t(side)]>0?localDuel.outSince[size_t(side)]:std::max(now,0.001);
            if(mounted>1||!duel.id||ms>60000||duel.players[0]==duel.players[1]||duel.side(self.guid)<0||(duel.winner&&duel.side(duel.winner)<0))return;
        }
        if(!r.done())return;
        localReady=std::move(ready);localTrade=std::move(trade);localDuel=std::move(duel);socialReceived=tick;++socialRevision;lastSeen=now;
    }

    bool loadIdentity() {
        const std::string file = directory + (characterSlot ? "/console_slot_" + std::to_string(characterSlot) + ".identity" : "/console.identity");
        std::error_code ec;
        if (std::filesystem::exists(file, ec)) {
            std::vector<uint8_t> bytes;
            if (!readFile(file, bytes, 32)) return fail("Cannot read local console identity");
            Reader r(bytes.data(), bytes.size());
            if (r.u32() != IdentityMagic) return fail("Invalid local console identity");
            identity = {r.u64(), r.u64()};
            uint32_t sum = r.u32();
            if (!r.done() || !identity.a || !identity.b || bytes.size() != 24 ||
                sum != checksum(bytes.data(), 20)) return fail("Damaged local console identity");
            loadIgnores();loadFriends();loadEquipmentSets();return true;
        }
        identity = {uniqueId(), uniqueId()};
        Writer w; w.u32(IdentityMagic); w.u64(identity.a); w.u64(identity.b);
        w.u32(checksum(w.bytes.data(), w.bytes.size()));
        if(!atomicWrite(file,w.bytes,false))return fail("Cannot save local console identity");
        loadIgnores();loadFriends();loadEquipmentSets();return true;
    }
    bool parseSave(const std::string& path) try {
        std::vector<uint8_t> bytes;
        if (!readFile(path, bytes, MaxSaveSize) || bytes.size() < 19) return false;
        Reader r(bytes.data(), bytes.size());
        if (r.u32() != SaveMagic) return false;
        const auto saveVersion = r.u8(); if (saveVersion < 1 || saveVersion > SaveVersion) return false;
        uint64_t readRealmId = r.u64();
        uint16_t count = r.u16();
        if (!readRealmId || !count || count > MaxSavedPlayers) return false;
        std::vector<SavedPlayer> records;
        for (uint16_t i = 0; i < count; ++i) {
            SavedPlayer record;
            record.identity = {r.u64(), r.u64()}; record.player = readPlayer(r);
            if (saveVersion >= 2 && !readProgress(r, record.player, saveVersion)) return false;
            if (saveVersion >= 4 && !readAppearance(r, record.player)) return false;
           if (saveVersion >= 5 && !readHistory(r, record.player)) return false;
            if (saveVersion >= 6) {
                const auto seen = r.u8(); if (seen > 1) return false;
                record.player.introSeen = seen != 0;
            }
            if (saveVersion >= 10 && !readBuyback(r, record.player.buybackSerial, record.player.buyback)) return false;
            if (saveVersion >= 46 && !readTimedQuests(r, record.player)) return false;
            if (saveVersion >= kSaveTemporaryEnchantTimeVersion && !readEnchantTimes(r, record.player)) return false;
            if (saveVersion >= kSaveItemChargesVersion && !readItemCharges(r, record.player)) return false;
            // the characters table's drunk column (Player::LoadFromDB).
            if (saveVersion >= kSaveDrunkVersion) { record.player.drunk = r.u8(); if (record.player.drunk > 100) return false; }
            if (saveVersion >= kSaveAchievementsVersion && !readAchievements(r, record.player)) return false; // 4.876
            if (saveVersion >= kSaveExploredZonesVersion && !readExploredZones(r, record.player)) return false; // 4.877
            if (saveVersion >= kSaveTitlesVersion) { // 4.878 PLAYER__FIELD_KNOWN_TITLES and PLAYER_CHOSEN_TITLE
                for (auto& bits : record.player.knownTitles) bits = r.u32();
                record.player.chosenTitle = r.u32();
                if (record.player.chosenTitle && !localHasTitle(record.player, record.player.chosenTitle)) return false;
            }
            if (saveVersion >= kSaveHonorKillsVersion) { // 4.887
                record.player.lifetimeHonorableKills = r.u32(); record.player.honorKillDay = r.u32(); record.player.todayHonorableKills = r.u16();
            }
            if (saveVersion >= kSavePvpVersion) { // 4.926 PLAYER_FLAGS_IN_PVP
                const auto desired = r.u8(); if (desired > 1) return false; record.player.pvpDesired = desired != 0;
            }
            if (saveVersion >= kSaveItemRefundVersion && !readItemRefunds(r, record.player)) return false; // 4.965
            if (saveVersion >= kSaveBopTradeVersion && !readBopTrades(r, record.player)) return false; // 4.1000
            if (saveVersion >= 93 && !readItemDurations(r, record.player)) return false; // 4.1018
            if (saveVersion >= 94 && !readWeaponSkills(r, record.player)) return false; // 4.1022
            if (!readSeasonalRewards(r, record.player, saveVersion)) return false; // 4.1031
            if (saveVersion >= 98) { const auto hide = r.u8(); if (hide > 3) return false; record.player.hideAppearance = hide; } // 4.1040
            if (saveVersion >= 100) { const auto difficulty = r.u8(); if (difficulty > 1) return false; record.player.dungeonDifficulty = difficulty; } // 4.1047
            if (saveVersion >= 101) { // 4.1050 the timed quests
                const auto timers = r.u8(); if (timers > 25) return false;
                for (unsigned t = 0; t < timers; ++t) { const auto quest = r.u32(); const auto end = r.u32(); if (!quest) return false; record.player.questTimers.emplace_back(quest, end); }
            }
            if (saveVersion >= 102) { const auto raid = r.u8(); if (raid > 3) return false; record.player.raidDifficulty = raid; } // 4.1051
            if (saveVersion >= kSaveRandomBgVersion) record.player.randomBgWinDay = r.u32(); // 4.967
            if (saveVersion >= kSaveReclaimDelayVersion) { record.player.deathExpireTime = r.u32(); record.player.ghostTime = r.u32(); } // 4.989
            if (saveVersion >= kSaveCraftCooldownVersion) { // 4.978
                const auto n = r.u8(); if (n > kLocalMaxCraftCooldowns) return false;
                for (unsigned k = 0; k < n; ++k) {
                    LocalCraftCooldown cd; cd.key = r.u32(); cd.readyAt = r.u32();
                    if (!cd.key) return false;
                    record.player.craftCooldowns.push_back(cd);
                }
            }
            if (!readRewardedRepeatableQuests(r, record.player, saveVersion)) return false; // P15 Save108
            if (saveVersion < 89) { migrateLegacyBackpack(record.player); if (!validLocalInventoryLayout(record.player)) return false; } // 4.1004
            if (!r.valid || !record.identity.a || !record.identity.b) return false;
            for (const auto& other : records)
                if (other.identity == record.identity || other.player.guid == record.player.guid) return false;
            records.push_back(std::move(record));
        }
        std::vector<LocalInstanceState> loadedInstances;
        std::vector<LocalInstanceRespawnState> loadedInstanceRespawns;
        if (saveVersion >= 3) {
            const auto countInstances = r.u8(); if (countInstances > LocalGameplay::MaxInstances) return false;
            for (unsigned i = 0; i < countInstances; ++i) {
                LocalInstanceState instance; instance.id = r.u32(); instance.mapId = r.u32(); instance.groupId = r.u64();
                if (saveVersion >= 48) instance.completedEncounters = r.u32();
                // Save50: InstanceScript::ReadSaveDataBossStates - a boss
                // saved IN_PROGRESS, FAIL or SPECIAL loads NOT_STARTED.
                if (saveVersion >= 50) {
                    const auto bosses = r.u8(); if (bosses > kLocalMaxInstanceBosses) return false;
                    for (unsigned b = 0; b < bosses; ++b) {
                        const auto state = r.u8(); if (state > kLocalBossSpecial) return false;
                        instance.bossStates.push_back(state == kLocalBossDone ? kLocalBossDone : kLocalBossNotStarted);
                    }
                }
                // Save51: the global reset day and the permanent binds.
                if (saveVersion >= 51) {
                    instance.resetDay = r.u32();
                    const auto binds = r.u8(); if (binds > kLocalMaxInstancePermanentBinds) return false;
                    for (unsigned b = 0; b < binds; ++b) instance.permanentPlayers.push_back(r.u64());
                }
                // Save52: the tracked SetData values. A type the script
                // does not save is not restored (a new server knows nothing
                // of it); one it saves IN_PROGRESS may load as NOT_STARTED.
                if (saveVersion >= 52) {
                    const auto values = r.u8(); if (values > kLocalMaxInstanceDataValues) return false;
                    for (unsigned v = 0; v < values; ++v) {
                        const auto type = r.u32(), value = r.u32();
                        const auto* tracked = localInstanceDataType(instance.mapId, type);
                        if (!tracked || (!instance.data.empty() && instance.data.back().first >= type)) return false;
                        if (!tracked->persisted) continue;
                        instance.data.emplace_back(type, tracked->resetsInProgress && value == kLocalBossInProgress ? kLocalBossNotStarted : value);
                    }
                }
                if (saveVersion >= 99) { // 4.1042 the extended binds
                    const auto extended = r.u8(); if (extended > kLocalMaxInstancePermanentBinds) return false;
                    for (unsigned b = 0; b < extended; ++b) instance.extendedPlayers.push_back(r.u64());
                }
                // 4.1047; 4.1452 a raid's save keeps difficulties 1-3 too (25 normal, 10 / 25 heroic, 4.1051) - a party map's
                // stays at most 1 (localDifficultyMap refuses a mode the map has not).
                if (saveVersion >= 100) { instance.difficulty = r.u8(); if (instance.difficulty > 3) return false; }
                if (!instance.id || instance.id > 65535 || instance.mapId > 10000) return false;
                loadedInstances.push_back(instance);
            }
        }
        // Save48: the instance creatures' pending respawns.
        if (saveVersion >= 48) {
            const auto count = r.u16(); if (count > LocalGameplay::MaxInstanceRespawns) return false;
            for (unsigned i = 0; i < count; ++i) {
                LocalInstanceRespawnState row; row.instanceId = r.u32(); row.spawnId = r.u32(); row.remainingSeconds = r.u32();
                if (!row.instanceId || !row.spawnId || !row.remainingSeconds || row.remainingSeconds > kLocalMaxInstanceRespawnSeconds ||
                    std::none_of(loadedInstances.begin(), loadedInstances.end(), [&](const auto& v) { return v.id == row.instanceId; })) return false;
                loadedInstanceRespawns.push_back(row);
            }
        }
        // Save49: the instance objects' changed states.
        std::vector<LocalInstanceObjectState> loadedInstanceObjects;
        if (saveVersion >= 49) {
            const auto count = r.u16(); if (count > LocalGameplay::MaxInstanceObjectStates) return false;
            for (unsigned i = 0; i < count; ++i) {
                LocalInstanceObjectState o; o.instanceId = r.u32(); o.id = r.u32(); o.revision = r.u32();
                const auto open = r.u8(), activated = r.u8(); o.flags = r.u32(); o.remainingMs = r.u32();
                if (open > 1 || activated > 1 ||
                    std::none_of(loadedInstances.begin(), loadedInstances.end(), [&](const auto& v) { return v.id == o.instanceId; })) return false;
                o.open = open != 0; o.activated = activated != 0; loadedInstanceObjects.push_back(o);
            }
        }
        // Save51: the instances entered within the hour (AccountInstancesPerHour).
        std::vector<LocalInstanceEntryTime> loadedInstanceEntries;
        if (saveVersion >= 51) {
            const auto count = r.u16(); if (count > LocalGameplay::MaxInstanceEntryTimes) return false;
            for (unsigned i = 0; i < count; ++i) {
                LocalInstanceEntryTime e; e.guid = r.u64(); e.instanceId = r.u32(); e.remainingSeconds = r.u32();
                if (!e.guid || !e.instanceId || e.instanceId > 65535 || !e.remainingSeconds || e.remainingSeconds > kLocalInstanceHourSeconds) return false;
                loadedInstanceEntries.push_back(e);
            }
        }
        std::vector<LocalAuction> loadedAuctions;
        std::vector<LocalAuctionDelivery> loadedDeliveries;
        double loadedTransportTime=0;
        if (saveVersion >= 8) {
            loadedTransportTime=double(r.u64())/1000.0;
            if(loadedTransportTime>31557600000.0)return false;
            const auto n = r.u16(); if (n > LocalBotDirector::MaxAuctions) return false;
            // savedCharacters()/freeCharacterSlot() use a temporary Impl that
            // deliberately does not load world.json or the item catalog. In
            // that mode validate the auction structurally here and defer the
            // item-reference check until a real realm start has loaded content.
            const auto& world = gameplay.content();
            const bool worldReferencesAvailable = !world.sourcePath.empty() || world.catalog || !world.items.empty();
            for (unsigned i = 0; i < n; ++i) {
                auto a = readAuction(r, world, worldReferencesAvailable, saveVersion>=33, saveVersion>=83, saveVersion>=kSaveAuctionHouseVersion, saveVersion>=107);
                if (!r.valid) return false;
                loadedAuctions.push_back(std::move(a));
            }
            const auto d = r.u16(); if (d > 1024) return false;
            for (unsigned i = 0; i < d; ++i) {
                LocalAuctionDelivery entry;
                entry.recipient = r.u64(); entry.itemId = r.u32(); entry.money = r.u32(); entry.count = r.u16(); if(saveVersion>=33)entry.instance=readItemInstance(r,saveVersion>=107);
                loadedDeliveries.push_back(entry);
            }
        }
        std::vector<LocalVendorStockRecord> loadedVendorStock;
        if (saveVersion >= 11) {
            const auto stockCount = r.u16();
            if (stockCount > LocalVendorInventory::MaxDepletedOffers) return false;
            loadedVendorStock.reserve(stockCount);
            for (unsigned i = 0; i < stockCount; ++i) {
                LocalVendorStockRecord row;
                row.npcGuid = r.u64(); row.entry = r.u32(); row.itemId = r.u32();
                row.remaining = r.u32(); row.elapsedMs = r.u64();
                loadedVendorStock.push_back(row);
            }
        }
        const uint32_t loadedAuctionSequence = saveVersion >= 13 ? r.u32() : 0;
        LocalMailbox loadedMail;
        if(saveVersion>=14){
            loadedMail.nextId=r.u32();const auto countMail=r.u16();if(countMail>LocalMailbox::MaxMessages)return false;
            for(unsigned i=0;i<countMail;++i)loadedMail.messages.push_back(readMail(r,saveVersion>=33,saveVersion>=85,saveVersion>=97,saveVersion>=107));
            if(!loadedMail.valid())return false;
        }
        // The realm's owned creatures, once for the whole save. A pre-28 file
        // simply has none; an owner who is no longer saved leaves a summon the
        // first authority tick retires, which is not this reader's decision.
        std::vector<LocalRealmPet> loadedPets;
        if(saveVersion>=28){
            const auto countPets=r.u8();if(countPets>kLocalMaxPets)return false;
            // a totem is a TempSummon and never saved: a save holding one is not ours.
            for(unsigned i=0;i<countPets;++i){auto summon=readPet(r,saveVersion);if(!r.valid||summon.kind==LocalPetKind::Totem)return false;loadedPets.push_back(std::move(summon));}
            if(!validLocalPets(loadedPets))return false;
        }
        std::vector<LocalGameObjectState> loadedGameObjects;
        if(saveVersion>=41) {
            const auto objectCount=r.u16();if(objectCount>kLocalMaxGameObjects)return false;
            loadedGameObjects.reserve(objectCount);
            for(unsigned i=0;i<objectCount;++i)loadedGameObjects.push_back(readGameObjectState(r));
        }
        std::vector<LocalWorldEventState> loadedWorldEvents;
        if(saveVersion>=42) {
            const auto eventCount=r.u8();if(eventCount>kLocalMaxWorldEvents)return false;
            loadedWorldEvents.reserve(eventCount);
            for(unsigned i=0;i<eventCount;++i)loadedWorldEvents.push_back(readWorldEventState(r));
        } else if(worldContentAvailable()) {
            loadedWorldEvents.reserve(gameplay.content().worldEvents.size());
            for(const auto& event:gameplay.content().worldEvents)loadedWorldEvents.push_back(localInitialWorldEventState(event));
        }
        // Schedule-ID migration for older saves: the installed content may add
        // or retire events between releases (2.27 adds an interval clock).
        // Simulation state is kept by ID; wall-clock states are recomputed.
        // Save104 too: the Sun's Reach phases left the shared calendar (forcedEvents), so an older save's rows are
        // matched by ID the same way.
        if(saveVersion<kSaveSunsReachVersion && worldContentAvailable()) {
            std::vector<LocalWorldEventState> migrated;
            migrated.reserve(gameplay.content().worldEvents.size());
            for(const auto& schedule:gameplay.content().worldEvents) {
                auto state=localInitialWorldEventState(schedule);
                if(schedule.clock==LocalWorldEventClock::Simulation) {
                    const auto it=std::lower_bound(loadedWorldEvents.begin(),loadedWorldEvents.end(),schedule.id,
                        [](const auto& row,uint32_t id){return row.id<id;});
                    if(it!=loadedWorldEvents.end()&&it->id==schedule.id&&validLocalWorldEventState(*it,&schedule))state=*it;
                }
                migrated.push_back(state);
            }
            loadedWorldEvents=std::move(migrated);
        }
        std::vector<LocalPendingScriptKill> loadedPendingScriptKills;
        if(saveVersion>=43) {
            const auto pendingCount=r.u16();if(pendingCount>LocalGameplay::MaxPendingScriptKills)return false;
            loadedPendingScriptKills.reserve(pendingCount);
            for(unsigned i=0;i<pendingCount;++i)loadedPendingScriptKills.push_back(readPendingScriptKill(r));
            if(!LocalGameplay::validPendingScriptKills(loadedPendingScriptKills))return false;
            for(const auto& kill:loadedPendingScriptKills)
                if(std::count_if(records.begin(),records.end(),[&](const auto& record){return record.player.guid==kill.playerGuid;})!=1)
                    return false;
        }
        uint64_t loadedArenaMatchSequence=1;
        std::vector<LocalArenaMatchResult> loadedArenaResults;
        LocalArenaTeamStore loadedArenaTeams;
        uint32_t loadedArenaWeekPeriod=0;
        if(saveVersion>=58) {
            loadedArenaMatchSequence=r.u64();const auto count=r.u16();
            if(!loadedArenaMatchSequence||count>kLocalArenaResultJournalMax)return false;
            loadedArenaResults.reserve(count);
            for(unsigned i=0;i<count;++i) {
                LocalArenaMatchResult result;
                if(!readLocalArenaMatchResult(r,result,saveVersion))return false;
                loadedArenaResults.push_back(std::move(result));
            }
            if(!validLocalArenaResultJournal(loadedArenaResults)||
               (!loadedArenaResults.empty()&&loadedArenaMatchSequence<=loadedArenaResults.back().match))return false;
        }
        if(saveVersion>=59&&!readLocalArenaTeamStore(r,loadedArenaTeams))return false;
        if(saveVersion>=63)loadedArenaWeekPeriod=r.u32();
        uint64_t loadedNextPetNumber=1;
        if(saveVersion>=67) {
            loadedNextPetNumber=r.u64();const auto stableCount=r.u16();
            if(!r.valid||stableCount>records.size())return false;
            std::unordered_set<uint64_t> owners;
            for(unsigned i=0;i<stableCount;++i) {
                const auto guid=r.u64();if(!guid||!owners.insert(guid).second)return false;
                const auto owner=std::find_if(records.begin(),records.end(),[&](const auto& record){return record.player.guid==guid;});
                if(owner==records.end()||!readLocalPetStable(r,owner->petStable,saveVersion>=68)||owner->petStable.empty())return false;
            }
        }
        if(!validStableRecords(records,loadedNextPetNumber))return false;
        LocalSunsReachState loadedSunsReach; // 4.1703
        if(saveVersion>=kSaveSunsReachVersion) {
            loadedSunsReach.phase=r.u8();loadedSunsReach.subphaseMask=r.u8();
            for(auto& counter:loadedSunsReach.counters)counter=r.u32();
            if(!r.valid||!validLocalSunsReachState(loadedSunsReach))return false;
        }
        std::map<uint32_t,uint32_t> loadedWorldStates; // P15 Save109 (an older save: AC with an empty `worldstates` table)
        if(saveVersion>=kSaveWorldStatesVersion) {
            const auto count=r.u16();if(!r.valid||count>kLocalMaxSavedWorldStates)return false;
            for(unsigned i=0;i<count;++i){const auto index=r.u32(),value=r.u32();if(!r.valid||!loadedWorldStates.emplace(index,value).second)return false;}
        }
        uint32_t sum = r.u32();
        if (!r.done() || sum != checksum(bytes.data(), bytes.size() - 4)) return false;
        // Private durable identities are not in the generic public actor deck.
        // Recover only an exact CurrentPet binding; do not allocate identities
        // or guess numbers for legacy actors with no matching durable record.
        for(auto& pet:loadedPets)if(pet.kind==LocalPetKind::Controlled) {
            const auto owner=std::find_if(records.begin(),records.end(),
                [&](const auto& record){return record.player.guid==pet.ownerGuid;});
            if(owner==records.end()||!owner->petStable.currentPet)continue;
            const auto& info=*owner->petStable.currentPet;
            if(info.creatureId!=pet.entry)continue;
            const bool powerMatches=info.type==LocalStablePetType::Hunter
                ?pet.resourceType==2:pet.resourceType==0;
            if(!powerMatches)continue;
            pet.petNumber=info.petNumber;
            pet.petType=uint8_t(info.type);pet.petExperience=info.experience;
            pet.petHappiness=info.happiness;pet.petWasRenamed=info.wasRenamed;
            pet.petActionBar=info.actionBar;
            pet.pendingSavedSpells=info.savedSpells;
        }
        if(!validLocalPets(loadedPets))return false;
        // Object references must be checked before any live subsystem changes.
        // Slot browsing has no content loaded and performs structural validation.
        // Rows for objects that the installed content no longer keeps shared
        // state for (retired spawns, and 2.26 decoration rows) are dropped;
        // everything else is validated strictly.
        if(saveVersion<45 && worldContentAvailable()) {
            const auto before=loadedGameObjects.size();
            std::erase_if(loadedGameObjects,[&](const auto& row){
                const auto* object=gameplay.content().gameObject(row.id);return !object||!localGameObjectStateful(object->kind);
            });
            if(before!=loadedGameObjects.size())LOG_INFO("[local_realm] Save migration dropped ",before-loadedGameObjects.size()," stateless/retired object rows");
        }
        if(!gameplay.validateGameObjectStates(loadedGameObjects))return false;
        if(!validateWorldEvents(loadedWorldEvents))return false;
        // Save105 migration: before separate houses every listing stood on one board. A character's listing
        // moves to its own faction's house (where AC would have posted it); a simulated market listing gets the same
        // id-based house the market now assigns; anything else the neutral house.
        if (saveVersion < kSaveAuctionHouseVersion) {
            for (auto& a : loadedAuctions) {
                if (a.houseId) continue;
                a.houseId = kLocalAuctionHouseNeutral;
                if (LocalBotDirector::isMarketSeller(a.seller)) {
                    static constexpr uint8_t kMarketHouses[3] = {kLocalAuctionHouseAlliance, kLocalAuctionHouseHorde, kLocalAuctionHouseNeutral};
                    a.houseId = kMarketHouses[a.id % 3u]; continue;
                }
                for (const auto& record : records) if (record.player.guid == a.seller) {
                    const auto team = localChatTeam(record.player.race);
                    a.houseId = team == 1 ? kLocalAuctionHouseAlliance : team == 2 ? kLocalAuctionHouseHorde : kLocalAuctionHouseNeutral;
                    break;
                }
            }
        }
        LocalBotDirector validated;
        std::string validationError;
        if (!validated.restoreAuctions(loadedAuctions, validationError) ||
            !validated.restoreDeliveries(loadedDeliveries) ||
            (saveVersion >= 13 && !validated.restoreAuctionSequence(loadedAuctionSequence, validationError))) return false;
        // Validates before it assigns, so a rejected roster leaves the realm on
        // its previous one rather than half of a new one.
        autosave.flush();consumePetAutosaveSuccess();
        // Receipts belong to the old live roster, never to the loaded one.
        petAutosaveReceipt=0;pendingPetAutosaveCommits.clear();
        if (!gameplay.restorePets(std::move(loadedPets), validationError)) return false;
        if (!gameplay.restoreVendorStock(loadedVendorStock)) return false;
        if(!gameplay.restoreGameObjectStates(loadedGameObjects))return false;
        if(!gameplay.restorePendingScriptKills(std::move(loadedPendingScriptKills)))return false;
        worldEvents=std::move(loadedWorldEvents);worldEventMillisRemainder=0;wallClockCacheValid=false;activeEventsPublished=false;
        gameplay.setTransportTime(loadedTransportTime);
        gameplay.restoreSunsReachState(loadedSunsReach); // 4.1703
        localWorldStates()=std::move(loadedWorldStates);savedWorldStatesRevision=++localWorldStatesRevision(); // P15
        botDirector.restoreAuctions(loadedAuctions, validationError);
        botDirector.restoreDeliveries(loadedDeliveries);
        mailbox=std::move(loadedMail);++mailRevision;
        if (saveVersion >= 13) botDirector.restoreAuctionSequence(loadedAuctionSequence, validationError);
        restoredInstances = std::move(loadedInstances);
        restoredInstanceRespawns = std::move(loadedInstanceRespawns);
        restoredInstanceObjects = std::move(loadedInstanceObjects);
        restoredInstanceEntries = std::move(loadedInstanceEntries);
        realmId = readRealmId; saved = std::move(records);
        nextStablePetNumber=loadedNextPetNumber;
        arenaResultJournal=std::move(loadedArenaResults);arenaMatchSequence=loadedArenaMatchSequence;
        arenaTeams=std::move(loadedArenaTeams);
        arenaWeekPeriod=loadedArenaWeekPeriod;arenaWeekRetryAfter=0;
        LOG_INFO("[local_realm] Restored depleted merchant offers=", loadedVendorStock.size(), " restock=active-simulation-time");
        if (saveVersion < SaveVersion) LOG_INFO("[local_realm] Migrated realm save version ", int(saveVersion), " to ", int(SaveVersion), " preserving identity/progression; Arena journal exists from Save58, team catalog from Save59, rated result team IDs from Save60, Arena currency from Save61, weekly points period from Save63");
        return true;
    }
    catch (const std::exception& exception) {
        LOG_WARNING("[local_realm] Cannot parse save: ", exception.what()); return false;
    }
    // Player::LoadFromDB's recovery for one saved character: outdated content rows dropped, a position that cannot be
    // entered relocated; with probeFloor the floor under the saved spot is asked from the client's map data too.
    // Returns true when the record changed. The status line collects what was corrected.
    bool recoverForEntry(LocalRealmPlayer& p, bool probeFloor) {
        const auto repair = gameplay.repairPlayer(p);
        std::string relocatedTo = repair.relocatedTo;
        if (probeFloor && relocatedTo.empty() && !p.transportEntry && !p.flight.active) {
            const auto floor = localProbeEntryFloor(entryFloorSampler, p.mapId, p.x, p.y, p.z);
            if (floor.kind == LocalEntryFloor::Kind::Lifted) {
                LOG_WARNING("[ENTRY_RECOVERY] guid=", p.guid, " sunk under the floor at z=", p.z, "; standing on ", floor.z);
                p.z = floor.z + 0.05f; ++p.positionRevision; relocatedTo = "floor";
            } else if (floor.kind == LocalEntryFloor::Kind::Unsupported) {
                LOG_WARNING("[ENTRY_RECOVERY] guid=", p.guid, " no floor at map=", p.mapId, " xyz=", p.x, ",", p.y, ",", p.z);
                relocatedTo = gameplay.relocatePlayerToSafety(p, [&](uint32_t map, float x, float y, float z) {
                    return localProbeEntryFloor(entryFloorSampler, map, x, y, z).kind != LocalEntryFloor::Kind::Unsupported;
                });
            }
        }
        if (!repair.changed() && relocatedTo.empty()) return false;
        std::string line;
        if (repair.rebuilt) line = "Old character data could not be converted: " + p.name + " was restored from its core data (level, money, position).";
        else if (!repair.fixes.empty()) line = "Character data of " + p.name + " updated for this version (" + std::to_string(repair.fixes.size()) + " outdated entries corrected).";
        if (!relocatedTo.empty()) line += (line.empty() ? "" : " ") + localEntryRelocationText(p.name, relocatedTo);
        if (!line.empty()) entryNotice += (entryNotice.empty() ? "" : " ") + line;
        return true;
    }
    // A copy of the save as it was before a recovery rewrote it (realm.wprs.recovery-<unix time>).
    bool backupBeforeRecovery(const char* why) {
        std::error_code ec;
        const std::string path = directory + "/realm.wprs";
        if (!std::filesystem::exists(path, ec)) return !ec;
        const std::string prefix = path + ".recovery-" + std::to_string(uint64_t(std::time(nullptr)));
        std::string copy=prefix;
        for (unsigned i=1;std::filesystem::exists(copy,ec);++i) {
            if (i>128) return false;
            copy=prefix+"-"+std::to_string(i);
        }
        if (ec || !copyFileBytes(path, copy)) {
            LOG_ERROR("[ENTRY_RECOVERY] save backup failed");
            return false;
        }
        LOG_WARNING("[ENTRY_RECOVERY] ", why, "; backup of the save kept at ", copy);
        return true;
    }
    bool loadRealm() {
        autosave.flush();
        const std::string path = directory + "/realm.wprs";
        std::error_code ec;
        const bool exists = std::filesystem::exists(path, ec);
        const bool backupExists = std::filesystem::exists(path + ".bak", ec);
        if (!exists && !backupExists) { realmId = uniqueId(); resetWorldEventsFromContent(); return true; }
        if (exists && parseSave(path)) return true;
        if (backupExists && parseSave(path + ".bak")) {
            // Preserve the known-good backup; never copy damaged primary over it.
            std::vector<uint8_t> recovered;
            if (!readFile(path + ".bak", recovered, MaxSaveSize) || !atomicWrite(path, recovered, false))
                return fail("Could not restore local realm backup");
            LOG_WARNING("[local_realm] Restored realm.wprs from valid backup");
            return true;
        }
        // Entry recovery: a save from a newer build cannot be read here; anything else the installed content refuses keeps
        // its characters (read structurally, as the character screen reads them) and resets the shared world state.
        if (const auto version = saveFileVersion(exists ? path : path + ".bak"); version > SaveVersion)
            return fail("This realm save was written by a newer game version (save " + std::to_string(version) + ", this build reads up to " +
                        std::to_string(SaveVersion) + "). Install the same or a newer build; the save was not changed.");
        if ((exists && salvageCharacters(path)) || (backupExists && salvageCharacters(path + ".bak"))) return true;
        return fail("Local realm save is damaged; original files were preserved");
    }
    static uint8_t saveFileVersion(const std::string& file) {
        std::vector<uint8_t> bytes;
        if (!readFile(file, bytes, MaxSaveSize) || bytes.size() < 5) return 0;
        Reader r(bytes.data(), bytes.size());
        return r.u32() == SaveMagic ? r.u8() : 0;
    }
    bool salvageCharacters(const std::string& file) {
        Impl scan; scan.directory = directory;
        if (!scan.parseSave(file) || scan.saved.empty()) return false;
        backupBeforeRecovery("realm save did not match the installed content");
        realmId = scan.realmId; saved = std::move(scan.saved); nextStablePetNumber = scan.nextStablePetNumber;
        arenaTeams = std::move(scan.arenaTeams);
        resetWorldEventsFromContent();
        LOG_WARNING("[ENTRY_RECOVERY] salvaged ", saved.size(), " characters from ", file, "; shared world state reset");
        entryNotice = "The realm save did not match this game version: all characters were kept, shared world state (auctions, mail, "
                      "world objects) was reset. A backup of the old save was kept.";
        return true;
    }
    bool saveRealm(bool asynchronous = false) try {
        if (!authoritative()) return true;
        // Preserve disk ordering: an older worker snapshot must never overwrite
        // a newer explicit save, purchase or auction transaction.
        if (!asynchronous) { autosave.flush(); consumePetAutosaveSuccess(); (void)autosave.takeFailure(); }
        if (auto* local = findSaved(self.guid)) local->player = self;
        auto durableSaved=saved;
        std::vector<PetSpellCommit> petSpellCommits;
        // Stage learned authority state in the immutable save snapshot. An
        // empty, not-yet-loaded book must not erase legacy/private DB rows.
        // Full generic book-load/commit-state reconciliation is separate.
        // A playerbot's pet is as transient as the bot: neither its learned spells nor the pet itself are saved.
        for(const auto& actor:gameplay.pets())if(actor.petNumber&&!actor.spellBook.spells.empty()&&!localBotGuid(actor.ownerGuid)) {
            const auto owner=std::find_if(durableSaved.begin(),durableSaved.end(),
                [&](const auto& record){return record.player.guid==actor.ownerGuid;});
            if(owner==durableSaved.end()||!owner->petStable.currentPet||
               owner->petStable.currentPet->petNumber!=actor.petNumber) {
                error="Cannot save learned pet spells without matching private CurrentPet";return false;
            }
            auto& info=*owner->petStable.currentPet;
            auto prepared=localPreparePetSpellSave(actor.spellBook);
            auto rows=std::move(prepared.rows);
            // Preserve rows outside the currently admitted learning profile.
            for(const auto& prior:info.savedSpells)if(!actor.spellBook.spells.contains(prior.id))rows.push_back(prior);
            std::sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            info.savedSpells=std::move(rows);
            info.actionBar=localSavePetActionBar(actor.loadedActionBar);
            petSpellCommits.push_back({actor.ownerGuid,actor.guid,actor.summonEpoch,
                actor.spellBook,std::move(prepared.committedBook),actor.petNumber,info.savedSpells,info.actionBar});
        }
        for(auto& record:durableSaved)if(!projectBattlegroundSave(record.player))return false;
        if(!validStableRecords(durableSaved,nextStablePetNumber)) {
            error="Cannot save invalid durable pet identities/stables";return false;
        }
        for (const auto& record : durableSaved) {
            if (!validLocalRunicPower(record.player) || record.player.honorPoints>75000 || record.player.arenaPoints>10000 ||
                record.player.inventory.size() > LocalGameplay::MaxInventory || record.player.quests.size() > LocalGameplay::MaxQuests ||
                record.player.knownSpells.size() > LocalGameplay::MaxSpells || record.player.cooldowns.size() > LocalGameplay::MaxCooldowns ||
                record.player.knownRecipes.size() > LocalGameplay::MaxRecipes || record.player.knownTaxiNodes.size()>512 ||
                record.player.professions.size() > LocalGameplay::MaxProfessions ||
                !validBuyback(record.player.buybackSerial, record.player.buyback) ||
                !std::all_of(record.player.inventory.begin(),record.player.inventory.end(),[](const auto& item){return validLocalItemInstance(item);}) ||
                !std::all_of(record.player.bank.begin(),record.player.bank.end(),[](const auto& item){return validLocalItemInstance(item);}) ||
                !validLocalCategoryCooldowns(record.player) || !validLocalStatAuras(record.player) || !validLocalTalents(record.player) || !validLocalTalentGroups(record.player) ||
                !record.player.phaseMask || !validLocalScriptStates(record.player.scriptStates) || !validLocalScriptTimers(record.player.scriptTimers) ||
                !validLocalEscortProgress(record.player.escort) || !validLocalScriptAreaIds(record.player.scriptAreaIds) || record.player.scriptAreaInstanceId>65535 ||
                (record.player.scriptAreaIds.empty() && record.player.scriptAreaInstanceId) ||
                // Never write an emitter list parseSave would refuse to read back.
                !validLocalAreaAuraEmitters(record.player.areaEmitters) || !validLocalReputations(record.player) ||
                !validHistory(record.player.completedQuestIds) || !validLocalRunes(record.player.runeCooldownMs) ||
                !validLocalPlayerRuneTypes(record.player.classId,record.player.runeTypes)) {
                if (error.empty()) error = "Cannot save invalid completed quest history";
                LOG_ERROR("[local_realm] ", error); return false;
            }
        }
        // Never write an owned-creature roster the loader would refuse.
        if (!validLocalPets(gameplay.pets())) {
            if (error.empty()) error = "Cannot save invalid owned creature state";
            LOG_ERROR("[local_realm] ", error); return false;
        }
        auto durablePets=gameplay.pets();
        std::erase_if(durablePets,[](const LocalRealmPet& summon){return localBotGuid(summon.ownerGuid);});
        for(auto& summon:durablePets) {
            const auto* map=gameplay.clientMap(summon.mapId);
            const bool transient=summon.instanceId&&map&&(map->instanceType==3||map->instanceType==4);
            if(summon.kind==LocalPetKind::Totem||(!transient&&!battlegroundTransfers.contains(summon.ownerGuid)))continue;
            const auto owner=std::find_if(durableSaved.begin(),durableSaved.end(),[&](const auto& record){
                return record.player.guid==summon.ownerGuid;
            });
            if(owner==durableSaved.end()) {
                error="Cannot save transient PvP pet without its durable owner";return false;
            }
            // The owner copy already passed the safe-return projection. Never
            // persist its pet in a world the loader will not reconstruct, nor
            // move the live actor while its owner is still playing the match.
            const auto& player=owner->player;
            summon.mapId=player.mapId;summon.instanceId=player.instanceId;
            summon.x=player.x;summon.y=player.y;summon.z=player.z;summon.orientation=player.orientation;
            summon.targetGuid=0;summon.commandAttack=false;summon.attackTimer=0;
            if(summon.command==LocalPetCommand::Stay) {
                summon.stayX=summon.x;summon.stayY=summon.y;summon.stayZ=summon.z;
            }
        }
        if(!validLocalPets(durablePets)) {
            error="Cannot save invalid projected owned creature state";return false;
        }
        if(!gameplay.validateGameObjectStates(gameplay.gameObjectStates())) {
            error="Cannot save invalid shared object state";LOG_ERROR("[local_realm] ",error);return false;
        }
        if(!validateWorldEvents(worldEvents)) {
            error="Cannot save invalid shared world-event state";LOG_ERROR("[local_realm] ",error);return false;
        }
        if(!LocalGameplay::validPendingScriptKills(gameplay.pendingScriptKills())) {
            error="Cannot save invalid deferred script facts";LOG_ERROR("[local_realm] ",error);return false;
        }
        if(!validLocalArenaResultJournal(arenaResultJournal) || !arenaTeams.valid()) {
            error="Cannot save invalid Arena result/team state";LOG_ERROR("[local_realm] ",error);return false;
        }
        std::vector<const LocalPendingScriptKill*> durablePendingScriptKills;
        durablePendingScriptKills.reserve(gameplay.pendingScriptKills().size());
        for(const auto& kill:gameplay.pendingScriptKills()) {
            const auto owners=std::count_if(saved.begin(),saved.end(),[&](const auto& record){return record.player.guid==kill.playerGuid;});
            if(owners==1)durablePendingScriptKills.push_back(&kill);
            else if(!botDirector.isBot(kill.playerGuid)) {
                error="Cannot save deferred script fact for an unknown player";LOG_ERROR("[local_realm] ",error);return false;
            }
            // Walking bots and all of their character progress are transient.
            // Keep a blocked bot fact in the live retry queue, but do not let it
            // prevent or enter the durable human-character snapshot.
        }
        Writer w; w.u32(SaveMagic); w.u8(SaveVersion); w.u64(realmId); w.u16(uint16_t(saved.size()));
        for (const auto& record : durableSaved) {
            w.u64(record.identity.a); w.u64(record.identity.b); writePlayer(w, record.player); writeProgress(w, record.player, SaveVersion, true);
            writeAppearance(w, record.player);
            w.u32(uint32_t(record.player.completedQuestIds.size()));
            for (auto id : record.player.completedQuestIds) w.u32(id);
            w.u8(record.player.introSeen ? 1 : 0);
            writeBuyback(w, record.player.buybackSerial, record.player.buyback);
            writeTimedQuests(w, record.player);
            writeEnchantTimes(w, record.player);
            writeItemCharges(w, record.player);
            w.u8(record.player.drunk);
            writeAchievements(w, record.player); // Save76
            writeExploredZones(w, record.player); // Save77
            for (const auto bits : record.player.knownTitles) w.u32(bits); w.u32(record.player.chosenTitle); // Save78
            w.u32(record.player.lifetimeHonorableKills); w.u32(record.player.honorKillDay); w.u16(record.player.todayHonorableKills); // Save79
            w.u8(record.player.pvpDesired ? 1 : 0); // Save80
            writeItemRefunds(w, record.player); // Save81
            writeBopTrades(w, record.player); // Save87
            writeItemDurations(w, record.player); // Save93
            writeWeaponSkills(w, record.player); // Save94
            writeSeasonalRewards(w, record.player); // Save96
            w.u8(record.player.hideAppearance & 3); // Save98
            w.u8(record.player.dungeonDifficulty); // Save100
            w.u8(uint8_t(std::min<size_t>(record.player.questTimers.size(), 25))); // Save101
            for (size_t t = 0; t < record.player.questTimers.size() && t < 25; ++t) { w.u32(record.player.questTimers[t].first); w.u32(record.player.questTimers[t].second); }
            w.u8(record.player.raidDifficulty); // Save102
            w.u32(record.player.randomBgWinDay); // Save82
            w.u32(record.player.deathExpireTime); w.u32(record.player.ghostTime); // Save86
            w.u8(uint8_t(std::min(record.player.craftCooldowns.size(), kLocalMaxCraftCooldowns))); // Save84
            for (size_t k = 0; k < record.player.craftCooldowns.size() && k < kLocalMaxCraftCooldowns; ++k) {
                w.u32(record.player.craftCooldowns[k].key); w.u32(record.player.craftCooldowns[k].readyAt);
            }
            writeRewardedRepeatableQuests(w, record.player); // Save108
        }
        w.u8(uint8_t(gameplay.instances().size()));
        for (const auto& instance : gameplay.instances()) {
            w.u32(instance.id); w.u32(instance.mapId); w.u64(instance.groupId); w.u32(instance.completedEncounters);
            w.u8(uint8_t(instance.bossStates.size())); for (const auto state : instance.bossStates) w.u8(state);
            w.u32(instance.resetDay);
            w.u8(uint8_t(instance.permanentPlayers.size())); for (const auto guid : instance.permanentPlayers) w.u64(guid);
            w.u8(uint8_t(instance.data.size())); for (const auto& [type, value] : instance.data) { w.u32(type); w.u32(value); }
            w.u8(uint8_t(instance.extendedPlayers.size())); for (const auto guid : instance.extendedPlayers) w.u64(guid); // Save99
            w.u8(instance.difficulty); // Save100
        }
        const auto instanceRespawns = gameplay.instanceRespawns();
        w.u16(uint16_t(instanceRespawns.size()));
        for (const auto& row : instanceRespawns) { w.u32(row.instanceId); w.u32(row.spawnId); w.u32(row.remainingSeconds); }
        const auto instanceObjects = gameplay.instanceObjectStates();
        w.u16(uint16_t(instanceObjects.size()));
        for (const auto& o : instanceObjects) {
            w.u32(o.instanceId); w.u32(o.id); w.u32(o.revision); w.u8(o.open ? 1 : 0); w.u8(o.activated ? 1 : 0); w.u32(o.flags); w.u32(o.remainingMs);
        }
        const auto instanceEntries = gameplay.instanceEntryTimes();
        w.u16(uint16_t(instanceEntries.size()));
        for (const auto& e : instanceEntries) { w.u64(e.guid); w.u32(e.instanceId); w.u32(e.remainingSeconds); }
        w.u64(uint64_t(gameplay.transportTime()*1000.0));
        w.u16(uint16_t(botDirector.auctions().size()));
        for (const auto& a : botDirector.auctions()) writeAuction(w, a);
        w.u16(uint16_t(botDirector.deliveries().size()));
        for (const auto& d : botDirector.deliveries()) {
            w.u64(d.recipient); w.u32(d.itemId); w.u32(d.money); w.u16(d.count); writeItemInstance(w,d.instance);
        }
        const auto vendorStock = gameplay.savedVendorStock();
        w.u16(uint16_t(vendorStock.size()));
        for (const auto& row : vendorStock) {
            w.u64(row.npcGuid); w.u32(row.entry); w.u32(row.itemId);
            w.u32(row.remaining); w.u64(row.elapsedMs);
        }
        w.u32(botDirector.nextAuctionId());
        w.u32(mailbox.nextId);w.u16(uint16_t(mailbox.messages.size()));
        for(const auto& mail:mailbox.messages)writeMail(w,mail,true);
        // without the totems: a TempSummon is not saved (the owner's
        // login does not bring one back).
        w.u8(uint8_t(durablePets.size()-localTotemCount(durablePets)));
        for(const auto& summon:durablePets)if(summon.kind!=LocalPetKind::Totem)writePet(w,summon);
        w.u16(uint16_t(gameplay.gameObjectStates().size()));
        for(const auto& object:gameplay.gameObjectStates())writeGameObjectState(w,object);
        w.u8(uint8_t(worldEvents.size()));
        for(const auto& event:worldEvents)writeWorldEventState(w,event);
        w.u16(uint16_t(durablePendingScriptKills.size()));
        for(const auto* kill:durablePendingScriptKills)writePendingScriptKill(w,*kill);
        const auto nextArenaMatch=std::max(arenaMatchSequence,battlegroundDirector.nextMatchId());
        if(!nextArenaMatch||(!arenaResultJournal.empty()&&nextArenaMatch<=arenaResultJournal.back().match)) {
            error="Arena match ID sequence would repeat a journaled result";return false;
        }
        w.u64(nextArenaMatch);w.u16(uint16_t(arenaResultJournal.size()));
        for(const auto& result:arenaResultJournal)if(!writeLocalArenaMatchResult(w,result,SaveVersion)) {
            error="Cannot encode Arena result journal";LOG_ERROR("[local_realm] ",error);return false;
        }
        if(!writeLocalArenaTeamStore(w,arenaTeams)) {
            error="Cannot encode Arena team catalog";LOG_ERROR("[local_realm] ",error);return false;
        }
        w.u32(arenaWeekPeriod);
        w.u64(nextStablePetNumber);
        w.u16(uint16_t(std::count_if(durableSaved.begin(),durableSaved.end(),[](const auto& record){return !record.petStable.empty();})));
        for(const auto& record:durableSaved)if(!record.petStable.empty()) {
            w.u64(record.player.guid);
            if(!writeLocalPetStable(w,record.petStable,true)) {error="Cannot encode durable pet stable";return false;}
        }
        { // 4.1703 Sun's Reach Reclamation (Save104)
            const auto sunsReach=gameplay.sunsReachState();
            w.u8(sunsReach.phase);w.u8(sunsReach.subphaseMask);
            for(const auto counter:sunsReach.counters)w.u32(counter);
        }
        { // P15 Save109 the world states (WorldState::setWorldState's `worldstates` rows)
            const auto& states=localWorldStates();
            if(states.size()>kLocalMaxSavedWorldStates){error="Cannot encode the world states";return false;}
            w.u16(uint16_t(states.size()));
            for(const auto& [index,value]:states){w.u32(index);w.u32(value);}
            savedWorldStatesRevision=localWorldStatesRevision();
        }
        w.u32(checksum(w.bytes.data(), w.bytes.size()));
        if (w.bytes.size() > MaxSaveSize) {
            error = "Local realm snapshot exceeds save limit";
            return false;
        }
        if (asynchronous) {
            petAutosaveReceipt=autosave.submit(directory + "/realm.wprs", std::move(w.bytes));
            pendingPetAutosaveCommits=std::move(petSpellCommits);
            dirty = false; lastSave = now;
            LOG_DEBUG("[local_realm] Autosave snapshot queued");
            return true;
        }
        if (!atomicWrite(directory + "/realm.wprs", w.bytes, true)) {
            error = "Local realm save failed; check free space and directory permissions";
            LOG_ERROR("[local_realm] ", error);
            return false;
        }
        // Publish private spell/button rows only after the synchronous write.
        // Queued autosaves above intentionally do not claim durable completion.
        for(size_t i=0;i<saved.size();++i)saved[i].petStable=std::move(durableSaved[i].petStable);
        for(auto& commit:petSpellCommits)
            gameplay.commitControlledPetSpellSave(commit.owner,commit.actor,commit.epoch,
                commit.expected,std::move(commit.committed));
        petAutosaveReceipt=0;pendingPetAutosaveCommits.clear();
        dirty = false; lastSave = now; error.clear();
        LOG_INFO("[local_realm] Saved realm=", realmId, " characters=", saved.size());
        return true;
    }
    catch (const std::exception& exception) {
        error = "Local realm save failed; original save preserved";
        LOG_ERROR("[local_realm] ", error, ": ", exception.what()); return false;
    }
    SavedPlayer* createPlayer(const Identity& id, const std::string& name, uint8_t race = 0, uint8_t cls = 0, uint8_t gender = 255,
                              uint8_t forcedLevel = 0) {
        if (saved.size() >= MaxSavedPlayers) return nullptr;
        SavedPlayer record; record.identity = id; record.player.name = name;
        record.player.introSeen = false;
        do { record.player.guid = uniqueId() & 0x0000ffffffffffffULL; }
        while (!record.player.guid || findSaved(record.player.guid));
        record.player.race = race ? race : requestedRace; record.player.classId = cls ? cls : requestedClass; record.player.gender = gender == 255 ? requestedGender : gender;
        if (!race) {
            // This console's own new character: the appearance it chose. A
            // joining peer's arrives with its Hello and is applied there.
            record.player.skin = requestedSkin; record.player.face = requestedFace; record.player.hairStyle = requestedHairStyle;
            record.player.hairColor = requestedHairColor; record.player.facialHair = requestedFacialHair; record.player.useFemaleModel = requestedFemaleModel;
        }
        gameplay.initializePlayer(record.player, true, forcedLevel);
        saved.push_back(std::move(record)); dirty = true;
        return &saved.back();
    }
    std::vector<LocalRealmPlayer*> allAuraOwners() {
        std::vector<LocalRealmPlayer*> result;result.reserve(saved.size()+botPlayers.size()+1);
        if(self.guid)result.push_back(&self);
        // Connected remote actors already live in saved. Skip the host's stale
        // saved mirror; saveRealm copies the live self before serializing it.
        for(auto& record:saved)if(record.player.guid!=self.guid)result.push_back(&record.player);
        for(auto& bot:botPlayers)result.push_back(&bot);
        return result;
    }
    const std::vector<LocalRealmPlayer*>& activePlayers() {
        activePlayerScratch.clear();
        activePlayerScratch.push_back(&self);
        for (const auto& peer : peers) if (auto* record = findSaved(peer.guid)) activePlayerScratch.push_back(&record->player);
        // Bots are simulated exactly like players: creatures aggro them, they
        // take damage, they die and respawn. Leaving them out here would have
        // produced characters that walk through hostile territory untouched.
        for (auto& bot : botPlayers) activePlayerScratch.push_back(&bot);
        return activePlayerScratch;
    }
    bool worldContentAvailable() const {
        const auto& c=gameplay.content();
        return !c.sourcePath.empty() || c.catalog || !c.items.empty() || !c.spells.empty() || !c.npcs.empty() ||
            !c.spawns.empty() || !c.quests.empty() || !c.gameObjects.empty() || !c.worldEvents.empty();
    }
    bool validateWorldEvents(const std::vector<LocalWorldEventState>& states,bool requireContent=true) const {
        if(!validLocalWorldEventStates(states))return false;
        const auto& schedules=gameplay.content().worldEvents;
        if(requireContent && worldContentAvailable()) {
            if(states.size()!=schedules.size())return false;
            for(size_t i=0;i<states.size();++i)
                if(states[i].id!=schedules[i].id || !validLocalWorldEventState(states[i],&schedules[i]))return false;
        }
        return true;
    }
    void resetWorldEventsFromContent() {
        worldEvents.clear();worldEvents.reserve(gameplay.content().worldEvents.size());
        for(const auto& schedule:gameplay.content().worldEvents)worldEvents.push_back(localInitialWorldEventState(schedule));
        worldEventMillisRemainder=0;wallClockCacheValid=false;activeEventsPublished=false;worldEventsReady=authoritative();
    }
    uint32_t worldEventOwnedPhases() const {
        uint32_t mask=0;for(const auto& event:gameplay.content().worldEvents)mask|=event.activePhaseMask|event.inactivePhaseMask;
        return mask;
    }
    bool reconcileWorldEventPhases() {
        const auto owned=worldEventOwnedPhases();if(!owned)return false;
        bool changed=false;
        for(auto* player:allAuraOwners()) {
            uint32_t desired=0;
            for(const auto& state:worldEvents) {
                const auto* schedule=gameplay.content().worldEvent(state.id);
                if(schedule && player->mapId==schedule->mapId && player->instanceId==schedule->instanceId)
                    desired|=state.enabled?(state.active?schedule->activePhaseMask:schedule->inactivePhaseMask):schedule->inactivePhaseMask;
            }
            const auto phase=(player->phaseMask&~owned)|desired;
            if(phase!=player->phaseMask) {
                player->phaseMask=phase?phase:1;
                player->positionRevision=localWorldEventNext(player->positionRevision);
                changed=true;
            }
        }
        return changed;
    }
    bool tickWorldEvents(float seconds) {
        if(!authoritative() || !validateWorldEvents(worldEvents))return false;
        worldEventMillisRemainder+=std::max(0.0,double(seconds))*1000.0;
        const auto whole=uint32_t(std::min(worldEventMillisRemainder,double(UINT32_MAX)));
        worldEventMillisRemainder-=whole;
        bool any=false;
        // one calendar read for the whole pass (was one per event and one more).
        LocalCalendarTime passCalendar{};
        const bool passClockReady=readLocalCalendar(passCalendar);
        const auto sameTime=[](const LocalCalendarTime& a,const LocalCalendarTime& b){
            return a.year==b.year&&a.month==b.month&&a.day==b.day&&a.hour==b.hour&&a.minute==b.minute&&a.second==b.second;};
        const bool sameSecond=passClockReady&&wallClockCacheValid&&sameTime(passCalendar,wallClockCacheTime)&&
            wallClockCacheStates.size()==worldEvents.size();
        for(size_t i=0;i<worldEvents.size();++i) {
            bool changed=false;
            const auto& schedule=gameplay.content().worldEvents[i];
            if(localWorldEventWallClock(schedule.clock)) {
                if(sameSecond&&wallClockCacheStates[i]==worldEvents[i])continue;
                LocalCalendarTime calendar=passCalendar;bool resolved=false;bool active=false;
                const bool clockReady=passClockReady;
                if(schedule.clock==LocalWorldEventClock::WorldState){resolved=true;active=schedule.enabled;} // 4.1307 from the world's start
                else if(schedule.clock==LocalWorldEventClock::Script){resolved=true;active=false;} // 4.1307 its script's StartEvent only
                else if(clockReady&&schedule.enabled)active=schedule.clock==LocalWorldEventClock::Holiday?
                    localHolidayEventActive(schedule,holidayCalendar,calendar,resolved):
                    localIntervalEventActive(schedule,calendar,resolved);
                const bool enabled=schedule.enabled&&(clockReady||schedule.clock==LocalWorldEventClock::WorldState||schedule.clock==LocalWorldEventClock::Script)&&resolved;
                auto next=worldEvents[i];next.remainingMs=0;next.enabled=enabled;next.active=enabled&&active;
                if(next.active&&!worldEvents[i].active)next.cycle=localWorldEventNext(next.cycle);
                if(!next.active&&!next.cycle)next.cycle=0;
                if(next.enabled!=worldEvents[i].enabled||next.active!=worldEvents[i].active)next.revision=localWorldEventNext(next.revision);
                changed=next!=worldEvents[i];worldEvents[i]=next;any=any||changed;
                if(wallClockCacheStates.size()!=worldEvents.size())wallClockCacheStates.assign(worldEvents.size(),LocalWorldEventState{});
                wallClockCacheStates[i]=next;continue;
            }
            auto boundary=[&](LocalWorldEventBoundary kind,const LocalWorldEventSchedule& event,const LocalWorldEventState&) {
                const auto& authoredIds=kind==LocalWorldEventBoundary::Start?event.startActionIds:event.endActionIds;
                if(authoredIds.empty())return true;
                auto ids=authoredIds;
                if(kind==LocalWorldEventBoundary::End) {
                    // A spawn lifetime may equal the active duration. Gameplay
                    // then retires that actor at the same millisecond as the
                    // event's authored despawn. Treat that one action as
                    // already satisfied while preserving the rest of the
                    // atomic end batch.
                    std::erase_if(ids,[&](uint32_t id){
                        const auto* action=gameplay.content().scriptAction(id);
                        return action&&action->kind==LocalScriptActionKind::Despawn&&
                            std::none_of(gameplay.npcs().begin(),gameplay.npcs().end(),[&](const auto& npc){
                                return npc.scriptActorId==action->actorId&&!npc.scriptActorRetired;
                            });
                    });
                    if(ids.empty())return true;
                }
                const auto& authorityPlayers=activePlayers();
                std::vector<LocalRealmPlayer*> scope;
                for(auto* player:authorityPlayers)if(player->mapId==event.mapId&&player->instanceId==event.instanceId)scope.push_back(player);
                // Dialogue is a view notification, not durable world state.
                // An event with nobody in its scope must still start and build
                // its actors; there is no recipient to notify in that case.
                if(scope.empty())std::erase_if(ids,[&](uint32_t id){
                    const auto* action=gameplay.content().scriptAction(id);
                    return action&&(action->kind==LocalScriptActionKind::Dialogue||
                                    action->kind==LocalScriptActionKind::Combat);
                });
                if(ids.empty())return true;
                const auto checkpoint=gameplay.scriptActionCheckpoint();
                std::string actionError;
                if(gameplay.executeScriptActions(ids,scope,authorityPlayers,actionError))return true;
                gameplay.restoreScriptActionCheckpoint(checkpoint);
                LOG_WARNING("[LOCAL_WORLD_EVENT] boundary retry id=",event.id," reason=",actionError);
                return false;
            };
            if(!localAdvanceWorldEvent(worldEvents[i],schedule,whole,boundary,changed)) {
                LOG_ERROR("[LOCAL_WORLD_EVENT] invalid runtime state id=",worldEvents[i].id);
                continue;
            }
            any=any||changed;
        }
        // 2.40: the active events for the gossip conditions (CONDITION_ACTIVE_EVENT).
        {std::vector<uint32_t> active;for(const auto& state:worldEvents)if(state.enabled&&state.active)active.push_back(state.id);
         if(!activeEventsPublished||active!=publishedActiveEvents){publishedActiveEvents=active;activeEventsPublished=true;
             std::vector<std::pair<uint32_t,uint32_t>> cycles;for(const auto& state:worldEvents)cycles.emplace_back(state.id,state.cycle); // 4.1031
             gameplay.setWorldEventCycles(std::move(cycles));gameplay.setActiveWorldEvents(std::move(active));}}
        if(passClockReady){wallClockCacheValid=true;wallClockCacheTime=passCalendar;}
        // the daily (06:00) and weekly (Thursday 06:00; 1970-01-01 was a
        // Thursday) quest reset periods of the console's local calendar.
        {LocalCalendarTime calendar=passCalendar;
         if(passClockReady) {
             const int64_t seconds=localDateSeconds(calendar.year,calendar.month,calendar.day,calendar.hour,calendar.minute,calendar.second);
             const int64_t shifted=seconds-6*3600;
             if(shifted>0) {
                 const auto dayPeriod=uint32_t(shifted/86400);
                 const auto weekPeriod=uint32_t(shifted/604800);
                 // World::ResetMonthlyQuests: the 1st of each month at 06:00 - the months since 1970 of the shifted time.
                 const int64_t shiftedDays=shifted/86400;int64_t y=1970;int64_t left=shiftedDays;
                 const auto leap=[](int64_t yy){return (yy%4==0&&yy%100!=0)||yy%400==0;};
                 while(left>=(leap(y)?366:365)){left-=leap(y)?366:365;++y;}
                 static constexpr int kDays[12]={31,28,31,30,31,30,31,31,30,31,30,31};int m=0;
                 while(m<11&&left>=kDays[m]+(m==1&&leap(y)?1:0)){left-=kDays[m]+(m==1&&leap(y)?1:0);++m;}
                 const auto monthPeriod=uint32_t((y-1970)*12+m+1);
                 gameplay.setQuestResetPeriods(dayPeriod,weekPeriod,monthPeriod);
                 any=processArenaWeeklyReset(weekPeriod)||any;
             }
             // the instance clock: local days from Instance.ResetTimeHour.
             const int64_t instanceShifted=seconds-int64_t(kLocalInstanceResetHour)*3600;
             if(instanceShifted>0)gameplay.setInstanceClock(uint32_t(instanceShifted/86400),uint32_t(instanceShifted%86400));
         }}
        return reconcileWorldEventPhases()||any;
    }
    /// Run gameplay in pieces ending exactly at world-event boundaries. Start
    /// actions therefore happen after the preceding interval, and a short
    /// active phase receives only its authored share of a long render frame.
    /// The playerbots' step (LocalBotDirector::tick) through the realm's command path. Party companions get the realm's
    /// parties with a bot in them, the invitations sent to bots and the loot rolls they owe, every active character and
    /// the travel to their leader; a bot's party and loot commands take the player's own path (runCommand: executeParty,
    /// voteLootRoll), everything else LocalGameplay::execute, a client's command without the LAN wire.
    bool tickBots(float step) {
        // the open world's auctioneers and their houses, for the bots that walk a listing to one.
        if (botDirector.enabled()) {
            std::vector<LocalBotAuctioneer> auctioneers;
            for (const auto& npc : gameplay.npcs())
                if (npc.auctioneer && !npc.instanceId && !npc.dead)
                    auctioneers.push_back({npc.mapId, npc.x, npc.y, npc.z, gameplay.auctionHouseFor(npc)});
            botDirector.setAuctioneers(std::move(auctioneers));
            botDirector.setDropCheck(&localCreatureDropsItem); // collect quests: the generated creature loot index
        }
        if (!botPlayers.empty()) {
            std::vector<LocalBotGroup> groups;
            for (const auto& party : partyDirector.parties())
                if (std::any_of(party.members.begin(), party.members.end(), [](uint64_t g) { return localBotGuid(g); }))
                    groups.push_back({party.id, party.members});
            botDirector.setGroups(std::move(groups));
            std::vector<LocalBotInvite> invites;
            for (const auto& invite : partyDirector.invitations())
                if (botDirector.state(invite.to)) invites.push_back({invite.to, invite.from, invite.id});
            botDirector.setInvitations(std::move(invites));
            std::vector<LocalBotRoll> rolls;
            for (const auto& roll : gameplay.lootRolls()) if (!roll.done)
                for (size_t i = 0; i < roll.players.size(); ++i)
                    if (roll.players[i] && roll.votes[i] == 255 && botDirector.state(roll.players[i])) rolls.push_back({roll.players[i], roll.id, roll.itemId});
            botDirector.setRolls(std::move(rolls));
            // Their pets (the realm's controlled creatures they own), the tameable index for a hunter's Tame Beast, and
            // the stables of bots that are gone let go.
            std::vector<LocalBotPet> pets;
            for (const auto& summon : gameplay.pets())
                if (summon.kind == LocalPetKind::Controlled && localBotGuid(summon.ownerGuid) && botDirector.state(summon.ownerGuid))
                    pets.push_back({summon.ownerGuid, summon.guid, summon.targetGuid, summon.dead, summon.petType == 1, summon.health, summon.maxHealth});
            botDirector.setPets(std::move(pets));
            botDirector.setTameCheck(+[](uint32_t entry) { const auto* t = localTameableCreature(entry); return t && !t->exotic; });
            std::erase_if(botStables, [this](const auto& e) { return !botDirector.state(e.first); });
        }
        // The ground the host's terrain gives (Map::GetHeight): bots walk over it and keep off its drops.
        botDirector.setGround(&gameplay.groundSampler());
        botDirector.setNavigation(&gameplay.pathSampler());
        // With the live creature roster: bots grind, rest, flee and visit town. Through the realm's command path
        // (LocalGameplay::execute, a client's command without the LAN wire) they loot their kills, sell gray items and
        // repair, cast their class spells and work kill quests. A bot's character is transient (never saved); the
        // world state its commands change (a looted corpse) is saved with the realm as a player's is.
        const LocalBotCommandPath botCommand=[this](LocalRealmPlayer& bot,const LocalRealmCommand& cmd,std::string& why){
            // A party answer or a loot roll vote is the player's own command (WorldSession::HandleGroupAcceptOpcode,
            // HandleLootRoll): the realm's party director and the group's roll.
            if(localPartyAction(cmd.action)||cmd.action==LocalAction::LootRollVote)return runCommand(bot,cmd,why);
            const bool done=gameplay.execute(bot,cmd,activePlayers(),why);
            // A node a bot gathered changes shared object state: the guests' decks as a player's use sends them.
            if(done&&cmd.action==LocalAction::UseGameObject){publishGameObjectChange(cmd.id,bot.guid);dirty=true;}
            return done;};
        // A companion's travel to its leader: into the leader's instance through the group's binding (LFGMgr::
        // TeleportPlayer, teleportToFinderDungeon, which keeps the party's instance owner), across the open world as an
        // accepted summon (Player::SummonIfPossible); out of an instance first when the leader is elsewhere, and out of
        // it alone when it left the group there (teleportToEntryPoint).
        LocalBotCompanionPath companionPath;
        if (!botPlayers.empty() && partyDirector.party(self.guid)) {
            gameplay.collectDangerZones(companionPath.hazards);
            companionPath.assistPulls=state==LocalRealmState::SinglePlayer;
        }
        const auto everyone = activePlayers(); // a copy: the command path refills activePlayers() while the tick reads it
        companionPath.everyone = &everyone;
        companionPath.travel = [this](LocalRealmPlayer& bot, const LocalRealmPlayer* leader, std::string& why) {
            if (!leader) return bot.instanceId && gameplay.teleportToEntryPoint(bot, why);
            if (bot.instanceId && (bot.instanceId != leader->instanceId || bot.mapId != leader->mapId) &&
                !gameplay.teleportToEntryPoint(bot, why)) return false;
            const float back = leader->orientation + 3.14159265f;
            const float x = leader->x + std::cos(back) * 2.0f, y = leader->y + std::sin(back) * 2.0f;
            if (!leader->instanceId) return gameplay.summonCompanion(bot, *leader, x, y, leader->z, activePlayers(), why);
            // Only an instance the party's binding owns (an owner with the group bit, EnterPortal's partyInstanceOwners):
            // one the leader entered alone - its private or the legacy shared save - is not the group's to join.
            uint8_t difficulty = 0; bool groupOwned = false;
            for (const auto& instance : gameplay.instances()) if (instance.id == leader->instanceId) {
                difficulty = instance.difficulty; groupOwned = (instance.groupId >> 63) != 0; break; }
            if (!groupOwned) { why = "The leader entered this instance before the group formed"; return false; }
            const uint32_t fromMap = bot.mapId;
            if (!gameplay.teleportToFinderDungeon(bot, leader->mapId, x, y, leader->z, leader->orientation, activePlayers(), why, difficulty))
                return false;
            if (bot.instanceId != leader->instanceId) {
                // The group's binding named another instance (the leader entered it before this bot joined): back out.
                std::string ignored; gameplay.teleportToEntryPoint(bot, ignored);
                why = "Your group is bound to another instance"; return false;
            }
            LOG_INFO("[LOCAL_BOTS] companion ", bot.guid, " joined leader ", leader->guid, " in instance ", bot.instanceId, " map ", bot.mapId,
                     " from map ", fromMap);
            return true;
        };
        // With the realm's object states a bot with Herbalism or Mining gathers the nodes near its camp (GameObject::Use).
        return botDirector.tick(step, gameplay.content(), botPlayers, &gameplay.npcs(), &botCommand,
                                &gameplay.gameObjectStates(), &companionPath);
    }
    // --- `.bot`: party companions (not an AzerothCore command; the playerbots modules' own chat orders) --------------
    uint64_t chatSelection = 0; // LocalRealm::setChatSelection: the unit selected for the next `.bot` line
    /// A `.bot add` companion of this class beside this console's character, given its stats like the roster's bots.
    uint64_t spawnCompanion(uint8_t classId, LocalBotRole role, std::string& why, bool fixed = true) {
        if (self.instanceId || self.dead || self.ghost || self.flight.active) { why = "Add companions in the open world, alive and on the ground"; return 0; }
        botDirector.setGround(&gameplay.groundSampler());
        const auto guid = botDirector.addCompanion(self, botPlayers, classId, role, fixed);
        botDirector.setGround(nullptr);
        if (!guid) { why = "No more companions can be added"; return 0; }
        gameplay.initializePlayer(botPlayers.back(), false);
        refreshPlayers(); dirty = true;
        LOG_INFO("[LOCAL_BOTS] companion added guid=", guid, " class=", int(classId), " role=", LocalBotDirector::roleName(role), " level=", int(botPlayers.back().level));
        return guid;
    }
    const LocalRealmPlayer* botPlayer(uint64_t guid) const {
        if (!botDirector.state(guid)) return nullptr;
        for (const auto& bot : botPlayers) if (bot.guid == guid) return &bot;
        return nullptr;
    }
    static uint8_t botClassNamed(const std::string& word) {
        static constexpr std::pair<const char*, uint8_t> names[] = {{"warrior",1},{"paladin",2},{"hunter",3},{"rogue",4},{"priest",5},
            {"deathknight",6},{"dk",6},{"shaman",7},{"mage",8},{"warlock",9},{"druid",11}};
        for (const auto& [name, id] : names) if (word == name) return id;
        return 0;
    }
    static bool botRoleNamed(const std::string& word, LocalBotRole& role) {
        if (word == "tank") { role = LocalBotRole::Tank; return true; }
        if (word == "heal" || word == "healer") { role = LocalBotRole::Healer; return true; }
        if (word == "dps" || word == "damage") { role = LocalBotRole::Dps; return true; }
        return false;
    }
    static const char* botClassName(uint8_t c) {
        static constexpr const char* names[] = {"", "Warrior", "Paladin", "Hunter", "Rogue", "Priest", "Death Knight", "Shaman", "Mage", "Warlock", "", "Druid"};
        return c < 12 ? names[c] : "";
    }
    /// The bot a `.bot` line names: by name, else the selected unit.
    uint64_t botNamed(const std::string& name) const {
        for (const auto& bot : botPlayers) if (botDirector.state(bot.guid) && !name.empty() && localChatNameEqual(bot.name, name)) return bot.guid;
        return name.empty() && botPlayer(chatSelection) ? chatSelection : 0;
    }
    std::vector<uint64_t> botsInMyParty() const {
        std::vector<uint64_t> out;
        if (const auto* party = partyDirector.party(self.guid))
            for (const auto m : party->members) if (botPlayer(m)) out.push_back(m);
        return out;
    }
    /// `.bot invite [name]`, `.bot add <class> [role]`, `.bot remove [name|all]`, `.bot list`, `.bot follow`, `.bot stay`,
    /// `.bot attack`, `.bot role <tank|heal|dps> [name]`. An invitation is this console's own PartyInvite (the bot answers
    /// it on its next tick); a removal its own PartyRemove (the leader's uninvite).
    bool botChatCommand(const std::string& line, std::string& status) {
        std::vector<std::string> words;
        for (size_t at = 0; at < line.size();) {
            const auto start = line.find_first_not_of(' ', at); if (start == std::string::npos) break;
            const auto end = line.find(' ', start);
            words.push_back(line.substr(start, end == std::string::npos ? std::string::npos : end - start));
            at = end == std::string::npos ? line.size() : end;
        }
        if (words.empty() || words[0] != ".bot") return false;
        std::vector<std::string> lower = words;
        for (auto& w : lower) for (auto& c : w) c = char(std::tolower(static_cast<unsigned char>(c)));
        const std::string verb = lower.size() > 1 ? lower[1] : "";
        const std::string arg = words.size() > 2 ? words[2] : "";
        if (!authoritative()) { status = "Bots are commanded on the realm that runs them (the host)"; return false; }
        const auto invite = [&](uint64_t guid) {
            std::string why;
            const auto* bot = botPlayer(guid);
            if (!bot) { status = "No such bot"; return false; }
            if (!runCommand(self, LocalRealmCommand{LocalAction::PartyInvite, guid}, why)) { status = bot->name + ": " + why; return false; }
            const auto* st = botDirector.state(guid);
            status = "Invited " + bot->name + " (" + botClassName(bot->classId) + " " + std::to_string(bot->level) + ", " +
                (st && st->roleSet ? LocalBotDirector::roleName(st->role) : "role by the group") + ")";
            return true;
        };
        if (verb=="raid") {
            if (state!=LocalRealmState::SinglePlayer || partyDirector.party(self.guid) ||
                !pendingFinderBots.empty() || self.instanceId || self.dead || self.flight.active || gameplay.combatActive(self)) {
                status="Start a solo raid outside combat and outside an instance, without a party or queue";
                return false;
            }
            LocalBotRole human=LocalBotRole::Dps;
            if (!arg.empty() && !botRoleNamed(lower[2],human)) {status="Usage: .bot raid [tank|heal|dps]";return false;}
            if (std::any_of(botDirector.bots().begin(),botDirector.bots().end(),[](const auto& b){return b.companion;})) {
                status="Remove existing companions before creating a raid";return false;
            }
            auto staged=partyDirector;
            std::vector<uint64_t> created;
            const auto rollback=[&]{
                for (auto id:created) botDirector.dismiss(id,botPlayers);
                refreshPlayers();return false;
            };
            bool skipped=false;
            for (const auto& seat:std::array<std::pair<uint8_t,LocalBotRole>,10>{{
                {1,LocalBotRole::Tank},{2,LocalBotRole::Tank},{5,LocalBotRole::Healer},{11,LocalBotRole::Healer},
                {8,LocalBotRole::Dps},{4,LocalBotRole::Dps},{3,LocalBotRole::Dps},{9,LocalBotRole::Dps},
                {7,LocalBotRole::Dps},{1,LocalBotRole::Dps}}}) {
                if (!skipped && seat.second==human) {skipped=true;continue;}
                const auto id=spawnCompanion(seat.first,seat.second,status);
                if (!id) return rollback();
                created.push_back(id);
                const auto actors=partyActors();
                if (!staged.execute(LocalPartyAction::Invite,self.guid,id,0,now,actors,status))return rollback();
                const auto* invite=staged.invitation(id);
                if (!invite || !staged.execute(LocalPartyAction::Accept,id,0,invite->id,now,actors,status))return rollback();
                if (created.size()==1 && !staged.execute(LocalPartyAction::ConvertToRaid,self.guid,0,0,now,actors,status))return rollback();
            }
            partyDirector=std::move(staged);syncParty();refreshPlayers();dirty=true;
            status="Raid formed: 2 tanks, 2 healers, 6 damage dealers";return true;
        }
        if (verb == "invite") {
            uint64_t guid = botNamed(arg);
            if (!guid && !arg.empty()) { status = "No bot named " + arg; return false; }
            if (!guid) {
                // The nearest bot within 100 yd not in a group, else a new companion for the role the party lacks.
                float best = 100.0f * 100.0f;
                for (const auto& bot : botPlayers) {
                    if (!botDirector.state(bot.guid) || partyDirector.party(bot.guid) || bot.dead || bot.mapId != self.mapId || bot.instanceId != self.instanceId) continue;
                    const float dx = bot.x - self.x, dy = bot.y - self.y;
                    if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; guid = bot.guid; }
                }
            }
            if (!guid) {
                bool tank = false, healer = false;
                for (const auto m : botsInMyParty()) if (const auto* st = botDirector.state(m)) { tank |= st->role == LocalBotRole::Tank; healer |= st->role == LocalBotRole::Healer; }
                const uint8_t cls = !tank ? 1 : !healer ? 5 : 8;
                std::string why;
                guid = spawnCompanion(cls, LocalBotDirector::defaultRole(cls), why, false);
                if (!guid) { status = why; return false; }
            }
            return invite(guid);
        }
        if (verb == "add") {
            const uint8_t cls = botClassNamed(lower.size() > 2 ? lower[2] : "");
            if (!cls) { status = "Usage: .bot add <warrior|paladin|hunter|rogue|priest|dk|shaman|mage|warlock|druid> [tank|heal|dps]"; return false; }
            LocalBotRole role = LocalBotDirector::defaultRole(cls);
            if (lower.size() > 3 && !botRoleNamed(lower[3], role)) { status = "Roles: tank, heal, dps"; return false; }
            std::string why;
            const auto guid = spawnCompanion(cls, role, why, lower.size() > 3);
            if (!guid) { status = why; return false; }
            return invite(guid);
        }
        if (verb == "remove") {
            std::vector<uint64_t> targets;
            if (lower.size() > 2 && lower[2] == "all") targets = botsInMyParty();
            else if (const auto guid = botNamed(arg)) targets = {guid};
            else if (arg.empty()) targets = botsInMyParty();
            if (targets.empty()) { status = arg.empty() ? "No bot is in your party" : "No bot named " + arg; return false; }
            std::string names;
            for (const auto guid : targets) {
                const auto* bot = botPlayer(guid);
                if (!bot) continue;
                const std::string name = bot->name;
                std::string why;
                if (partyDirector.party(guid) && partyDirector.party(guid) == partyDirector.party(self.guid) &&
                    !runCommand(self, LocalRealmCommand{LocalAction::PartyRemove, guid}, why)) { status = name + ": " + why; return false; }
                // A `.bot add` companion is dismissed; a roster bot returns to its own goals.
                if (botDirector.state(guid) && botDirector.state(guid)->companion) {
                    botDirector.dismiss(guid, botPlayers);
                    syncParty(true); refreshPlayers(); dirty = true;
                }
                names += (names.empty() ? "" : ", ") + name;
            }
            status = "Removed " + names;
            return true;
        }
        if (verb == "list") {
            const auto mine = botsInMyParty();
            std::string out;
            for (const auto guid : mine) {
                const auto* bot = botPlayer(guid);
                const auto* st = botDirector.state(guid);
                if (!bot || !st) continue;
                out += (out.empty() ? "" : "; ") + bot->name + " (" + botClassName(bot->classId) + " " + std::to_string(bot->level) + ", " +
                    LocalBotDirector::roleName(st->role) + ", " + (st->staying ? "staying" : st->leader ? "following" : "joining") +
                    ", " + std::to_string(bot->health) + "/" + std::to_string(bot->maxHealth) + " hp)";
            }
            const size_t free = size_t(std::count_if(botPlayers.begin(), botPlayers.end(), [&](const LocalRealmPlayer& b) {
                return botDirector.state(b.guid) && !partyDirector.party(b.guid); }));
            status = (out.empty() ? std::string("No bot is in your party") : "Party bots: " + out) + ". Bots without a group: " + std::to_string(free) + ".";
            return true;
        }
        if (verb == "follow" || verb == "stay" || verb == "attack") {
            uint64_t target = 0;
            if (verb == "attack") {
                // The selected creature, else the one this character fights.
                for (const uint64_t guid : {chatSelection, self.attackTarget ? self.attackTarget : self.rangedTarget})
                    if (guid && std::any_of(gameplay.npcs().begin(), gameplay.npcs().end(), [&](const LocalRealmNpc& n) {
                            return n.guid == guid && !n.dead && n.mapId == self.mapId && n.instanceId == self.instanceId; })) { target = guid; break; }
                if (!target) { status = "Select a creature for your bots to attack"; return false; }
            }
            const auto order = verb == "follow" ? LocalBotOrder::Follow : verb == "stay" ? LocalBotOrder::Stay : LocalBotOrder::Attack;
            const size_t taken = botDirector.order(self.guid, order, target);
            if (!taken) { status = "No bot follows you"; return false; }
            status = std::to_string(taken) + (taken == 1 ? " bot " : " bots ") + (verb == "follow" ? "following you" : verb == "stay" ? "staying here" : "attacking your target");
            return true;
        }
        if (verb == "role") {
            LocalBotRole role;
            if (lower.size() < 3 || !botRoleNamed(lower[2], role)) { status = "Usage: .bot role <tank|heal|dps> [name]"; return false; }
            const auto guid = botNamed(words.size() > 3 ? words[3] : "");
            if (!guid) { status = "Name or select a bot"; return false; }
            botDirector.setRole(guid, role);
            status = botPlayer(guid)->name + " is now " + LocalBotDirector::roleName(role);
            return true;
        }
        status = "Bot commands: .bot invite [name], .bot add <class> [role], .bot remove [name|all], .bot list, .bot follow, .bot stay, .bot attack, .bot role <tank|heal|dps> [name]";
        return verb.empty() || verb == "help";
    }
    bool tickAuthoritySimulation(float seconds) {
        bool changed=false;
        pushSoloBalance(); // Solo-Balance follows the realm's state every tick (a LAN session always gets it off)
        double remaining=std::max(0.0,double(seconds));
        const auto boundaryBlocked=[&](const std::vector<LocalWorldEventState>& prior) {
            if(prior.size()!=worldEvents.size())return true;
            for(size_t i=0;i<worldEvents.size();++i)if(gameplay.content().worldEvents[i].clock==LocalWorldEventClock::Simulation&&
                worldEvents[i].enabled&&!worldEvents[i].remainingMs&&prior[i].revision==worldEvents[i].revision&&
                prior[i].cycle==worldEvents[i].cycle&&prior[i].active==worldEvents[i].active)return true;
            return false;
        };
        // A save may contain a pending boundary after an atomic action failure.
        // Retry it before advancing either clock.
        auto before=worldEvents;
        changed=tickWorldEvents(0)||changed;
        bool blocked=boundaryBlocked(before);
        for(unsigned guard=0;remaining>1e-9&&guard<512&&!blocked;++guard) {
            uint32_t next=UINT32_MAX;
            for(size_t i=0;i<worldEvents.size();++i)if(gameplay.content().worldEvents[i].clock==LocalWorldEventClock::Simulation&&worldEvents[i].enabled)
                next=std::min(next,worldEvents[i].remainingMs);
            if(next==UINT32_MAX) {
                changed=gameplay.tick(float(remaining),activePlayers())||changed;remaining=0;break;
            }
            if(!next) {
                before=worldEvents;changed=tickWorldEvents(0)||changed;
                blocked=boundaryBlocked(before);
                continue;
            }
            const double untilBoundary=std::max(0.0,(double(next)-worldEventMillisRemainder)/1000.0);
            const double slice=std::min(remaining,untilBoundary);
            if(slice<=1e-9) {
                // Floating-point residue below one nanosecond cannot represent
                // useful simulation time. Feed it to the event accumulator and
                // retry the now-due boundary without ticking a new actor.
                changed=tickWorldEvents(float(std::min(remaining,1e-6)))||changed;
                remaining-=std::min(remaining,1e-6);continue;
            }
            changed=gameplay.tick(float(slice),activePlayers())||changed;
            before=worldEvents;changed=tickWorldEvents(float(slice))||changed;
            remaining-=slice;
            if(boundaryBlocked(before))blocked=true;
        }
        if(remaining>1e-9&&!blocked) {
            changed=gameplay.tick(float(remaining),activePlayers())||changed;
            changed=tickWorldEvents(float(remaining))||changed;
        }
        // Player::AddKnownCurrency: a currency held once stays known.
        for(auto* player:activePlayers())player->knownCurrencies|=localHeldCurrencies(*player);
        return changed;
    }
    bool restoreWorldEventActions() {
        if(!validateWorldEvents(worldEvents))return false;
        auto checkpoint=gameplay.scriptActionCheckpoint();
        for(const auto& state:worldEvents) {
            // The rebuilt baseline already is the correct inactive state: all
            // authority-only scripted actors are absent. Replaying a normal
            // End=Despawn against that empty roster would turn a valid cooldown
            // save into a startup failure. Only an active phase reconstructs
            // its authored start batch.
            if(!state.cycle||!state.active)continue;
            const auto* event=gameplay.content().worldEvent(state.id);if(!event||localWorldEventWallClock(event->clock))continue;
            auto ids=event->startActionIds;if(ids.empty())continue;
            // Restore actor state only. Dialogue/combat are observations of
            // the historical boundary and must never be replayed on login.
            std::erase_if(ids,[&](uint32_t id){
                const auto* action=gameplay.content().scriptAction(id);
                return action&&(action->kind==LocalScriptActionKind::Dialogue||
                                action->kind==LocalScriptActionKind::Combat);
            });
            if(ids.empty())continue;
            const auto& authorityPlayers=activePlayers();
            std::vector<LocalRealmPlayer*> scope;
            for(auto* player:authorityPlayers)if(player->mapId==event->mapId&&player->instanceId==event->instanceId)scope.push_back(player);
            std::string actionError;
            if(!gameplay.executeScriptActions(ids,scope,authorityPlayers,actionError)) {
                gameplay.restoreScriptActionCheckpoint(std::move(checkpoint));
                error="Cannot restore shared world event "+std::to_string(event->id)+": "+actionError;
                return false;
            }
        }
        return true;
    }
    const LocalRealmPlayer* realPlayer(uint64_t guid) const {
        if (self.guid == guid) return &self;
        for (const auto& peer : peers) if (peer.guid == guid)
            for (const auto& p : saved) if (p.player.guid==guid) return &p.player;
        return nullptr;
    }
    std::vector<LocalPartyActor> partyActors() const {
        std::vector<LocalPartyActor> actors; actors.reserve(peers.size()+1+botPlayers.size());
        if (self.guid) actors.push_back({self.guid,self.race});
        for (const auto& peer : peers) if (const auto* p=realPlayer(peer.guid)) actors.push_back({p->guid,p->race});
        // The director's playerbots answer invitations through the party commands as a guest's client does.
        for (const auto& bot : botPlayers) if (botDirector.state(bot.guid)) actors.push_back({bot.guid,bot.race});
        return actors;
    }
    /// A group member's character: a player's, or one of the director's playerbots.
    const LocalRealmPlayer* partyPlayer(uint64_t guid) const {
        if (const auto* p=realPlayer(guid)) return p;
        if (localBotGuid(guid)&&botDirector.state(guid)) for (const auto& bot : botPlayers) if (bot.guid==guid) return &bot;
        return nullptr;
    }
    uint64_t battlegroundNow() const {
        return uint64_t(std::clamp(now * 1000.0, 0.0, double(UINT64_MAX / 2)));
    }
    #include "game/local_battleground_transfer.inc"
    std::vector<LocalBgActor> battlegroundActors() const {
        std::vector<LocalBgActor> roster;
        const auto add = [&](const LocalRealmPlayer& p, bool loaded) {
            LocalBgActor a; a.guid = p.guid; a.level = p.level;
            a.faction = p.race && p.race <= 32 && (kLocalRaceMaskAlliance & (1u << (p.race - 1))) ? 0 : 1;
            a.online = loaded || battlegroundTransfers.count(p.guid); a.human = true; a.alive = !p.dead && !p.ghost && p.health;
            if(const auto transfer=battlegroundTransfers.find(p.guid);transfer!=battlegroundTransfers.end())
                for(const auto& world:gameplay.pvpInstances())if(world.match==transfer->second.match&&world.arena)
                    a.alive=a.alive&&p.instanceId==world.id&&p.mapId==world.mapId;
            if (const auto* party = partyDirector.party(p.guid)) { a.party = party->id; a.leader = party->members.front(); }
            // Rated queue identity and MMR come only from the persisted Arena
            // catalog, independently for 2v2, 3v3 and 5v5. The Director
            // averages only actual queued participants, never bench members.
            constexpr std::array<uint8_t, 3> arenaSizes{2, 3, 5};
            for (size_t i = 0; i < arenaSizes.size(); ++i) {
                if (const auto* team = arenaTeams.teamFor(p.guid, arenaSizes[i])) {
                    if (arenaTeamHasUnsettledResult(team->id)) continue;
                    const auto* member = LocalArenaTeamStore::member(*team, p.guid);
                    if (!member) continue;
                    const uint32_t mmr = member->matchmakerRating;
                    a.arenaAuthority[i] = {team->id, mmr};
                }
            }
            for (const auto& aura : p.statAuras) if (aura.remainingMs && aura.mapId == p.mapId && aura.instanceId == p.instanceId) {
                a.deserter = a.deserter || aura.spellId == 26013; a.frozen = a.frozen || aura.spellId == 9454;
            }
            a.worldEntryBlocked = p.classId == 6 && p.mapId == 609 &&
                std::find(p.knownSpells.begin(), p.knownSpells.end(), 50977) == p.knownSpells.end();
            a.inCombat = gameplay.combatActive(p); a.controlled = p.vehicleGuid != 0;
            roster.push_back(a);
        };
        if (self.guid) add(self, !worldLoading);
        for (const auto& peer : peers) if (const auto* p = realPlayer(peer.guid)) add(*p, !peer.loading);
        return roster; // Deliberately excludes botPlayers and offline saves.
    }
    void observeArenaLifecycle(uint64_t onlyMatch=0) {
        if(!authoritative()||arenaCommitDepth)return;
        const auto roster=battlegroundActors();
        // No transfer/save/actor storage mutation inside damage or aura callers.
        for(const auto& world:gameplay.pvpInstances())if(world.arena&&(!onlyMatch||world.match==onlyMatch))
            if(battlegroundDirector.evaluateArena(world.match,battlegroundNow(),roster)) {
                gameplay.setPvpMatchActive(world.match,false);dirty=true;
                (void)captureArenaResults();
                localBattleground=battlegroundOwnerView(self.guid);
            }
    }
    bool leaveCurrentBattleground(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        const auto transfer=battlegroundTransfers.find(player.guid);
        const auto* match=battlegroundDirector.match(player.guid);
        if(cmd.target||cmd.id||cmd.bid||cmd.buyout||cmd.durationMinutes||cmd.serviceNpcGuid||
           cmd.bankSourceCount||cmd.bankDestinationCount||cmd.auctionCount!=1||cmd.vehicleAimYaw||cmd.vehicleAimPitch||
           !cmd.mailRecipient.empty()||!cmd.mailSubject.empty()||!cmd.mailBody.empty()||!cmd.mailAttachments.empty()||
           transfer==battlegroundTransfers.end()||!match||match->id!=transfer->second.match) {
            result="Invalid current battleground departure";return false;
        }
        // Player::LeaveBattleground: a battleground (not an arena) left while in progress or
        // waiting to start casts Deserter on the character.
        const bool deserts=!match->key.arenaSize&&(match->phase==LocalBgPhase::Active||match->phase==LocalBgPhase::Preparing);
        auto probe=player;
        if(!battlegroundReturn(probe,transfer->second,false)) {result=error;return false;}
        const auto id=match->id;
        if(!battlegroundDirector.leaveMatch(player.guid,id,battlegroundNow(),battlegroundActors(),result))return false;
        if(deserts)if(const auto* deserter=gameplay.content().spell(kLocalDeserterSpell)) {
            std::erase_if(player.statAuras,[](const LocalStatAura& a){return a.spellId==kLocalDeserterSpell;});
            LocalStatAura aura;aura.spellId=kLocalDeserterSpell;aura.remainingMs=deserter->durationMs;
            aura.mapId=player.mapId;aura.instanceId=player.instanceId;aura.casterGuid=player.guid;
            player.statAuras.push_back(aura);
            LOG_INFO("[local_realm] deserter guid=",player.guid," match=",id);
        }
        syncBattlegrounds();result="Left battlefield";return true;
    }
    void syncBattlegrounds() {
        if (!authoritative()) return;
        (void)captureArenaResults();
        std::erase_if(bgSpiritSubscriptions,[&](const auto& entry){
            return entry.first!=self.guid&&std::none_of(peers.begin(),peers.end(),
                [&](const auto& peer){return peer.guid==entry.first;});
        });
        std::string ignored;
        battlegroundDirector.update(battlegroundNow(), battlegroundActors(), ignored);
        arenaMatchSequence=std::max(arenaMatchSequence,battlegroundDirector.nextMatchId());
        (void)captureArenaResults();
        reconcileBattlegroundTransfers();
        localBattleground = battlegroundOwnerView(self.guid);
    }
    void clearBattlegrounds() {
        (void)captureArenaResults();
        arenaMatchSequence=std::max(arenaMatchSequence,battlegroundDirector.nextMatchId());
        clearBattlegroundTransfers();
        const auto profiles = battlegroundDirector.profiles();
        battlegroundDirector = LocalBattlegroundDirector{};
        std::string ignored;
        if (!profiles.empty()) battlegroundDirector.install(profiles, ignored);
        (void)battlegroundDirector.restoreNextMatchId(arenaMatchSequence);
        localBattleground = {}; battlegroundTick = battlegroundSequence = 0;
        arenaScoreIdentities.clear();localArenaScore={};arenaScoreTick=arenaScoreSequence=0;arenaScorePages.reset();
        clearWsgTracking();
        clearAbTracking();
        clearBgSpiritTracking();
    }
    bool executeBattleground(LocalRealmPlayer& player, const LocalRealmCommand& cmd, std::string& result) {
        const auto reject = [&](const char* reason) { result = reason; return false; };
        if (cmd.bankSourceCount || cmd.bankDestinationCount || cmd.auctionCount != 1 || cmd.vehicleAimYaw || cmd.vehicleAimPitch ||
            !cmd.mailRecipient.empty() || !cmd.mailSubject.empty() || !cmd.mailBody.empty() || !cmd.mailAttachments.empty())
            return reject("Malformed battleground command");
        syncParty(true);
        const auto roster = battlegroundActors();
        bool ok = false;
        if (cmd.action == LocalAction::BattlegroundJoin) {
            if (cmd.target || cmd.bid > 5 || cmd.buyout > 1 || cmd.durationMinutes > 1 || !cmd.id || !cmd.serviceNpcGuid)
                return reject("Malformed battleground join");
            const auto* npc = gameplay.serviceNpc(player, kLocalNpcFlagBattlemaster, cmd.serviceNpcGuid);
            if (!npc || !std::any_of(battlemasters.begin(), battlemasters.end(), [&](const auto& b) {
                return b.entry == npc->entry && b.profile == cmd.id;
            })) return reject("Stand at this battleground's friendly battlemaster");
            const auto profile=std::find_if(battlegroundDirector.profiles().begin(),battlegroundDirector.profiles().end(),
                [&](const auto& row){return row.id==cmd.id;});
            if(profile!=battlegroundDirector.profiles().end()&&profile->arena) {
                const auto active=std::count_if(battlegroundDirector.matches().begin(),battlegroundDirector.matches().end(),
                    [&](const auto& match){return match.key.arenaSize&&
                        std::none_of(arenaResultJournal.begin(),arenaResultJournal.end(),[&](const auto& row){return row.match==match.id;});});
                std::vector<std::pair<LocalBgQueueKey,size_t>> queuedGroups;
                for(const auto& group:battlegroundDirector.queues())if(group.key.arenaSize) {
                    const auto key=std::find_if(queuedGroups.begin(),queuedGroups.end(),[&](const auto& entry){return entry.first==group.key;});
                    if(key==queuedGroups.end())queuedGroups.push_back({group.key,1});else ++key->second;
                }
                size_t queuedResults=0;for(const auto& entry:queuedGroups)queuedResults+=entry.second/2;
                if(arenaResultJournal.size()+size_t(active)+queuedResults>=kLocalArenaResultJournalMax)
                    return reject("Arena result journal is full; preserving all durable results");
            }
            std::vector<uint64_t> members{player.guid};
            if (cmd.durationMinutes) {
                const auto* party = partyDirector.party(player.guid);
                if (!party || party->members.front() != player.guid) return reject("Only the complete party leader may queue");
                members = party->members;
            }
            ok = battlegroundDirector.join(player.guid, cmd.id, uint8_t(cmd.bid), cmd.buyout != 0,
                                          members, battlegroundNow(), roster, result);
        } else if (cmd.action == LocalAction::BattlegroundQueueLeave) {
            if (!cmd.target || cmd.id || cmd.bid || cmd.buyout || cmd.durationMinutes || cmd.serviceNpcGuid)
                return reject("Malformed battleground queue leave");
            ok = battlegroundDirector.leaveQueue(player.guid, cmd.target, result);
        } else if(cmd.action==LocalAction::BattlegroundEntryFailed) {
            const auto transfer=battlegroundTransfers.find(player.guid);
            const auto* match=battlegroundDirector.match(player.guid);
            if(!cmd.target || cmd.bid || cmd.buyout || cmd.durationMinutes || cmd.serviceNpcGuid ||
               transfer==battlegroundTransfers.end() || transfer->second.match!=cmd.target ||
               transfer->second.revision!=cmd.id || player.positionRevision!=cmd.id || !match ||
               match->id!=cmd.target || match->phase!=LocalBgPhase::Preparing ||
               std::any_of(match->players.begin(),match->players.end(),[&](const auto& member){return member.guid==player.guid && member.entered;}))
                return reject("Stale or foreign battleground entry failure");
            ok=battlegroundDirector.cancelMatch(cmd.target,roster);
        } else {
            if (!cmd.target || cmd.id > 1 || cmd.bid || cmd.buyout || cmd.durationMinutes || cmd.serviceNpcGuid)
                return reject("Malformed battleground invitation answer");
            ok = battlegroundDirector.answer(player.guid, cmd.target, cmd.id != 0, battlegroundNow(), roster, result);
        }
        syncBattlegrounds(); return ok;
    }
    void sendBattleground(Peer& peer) {
        const auto view = battlegroundOwnerView(peer.guid);
        Writer w; if (!++battlegroundTick) ++battlegroundTick; w.u32(battlegroundTick);
        if (writeLocalBgOwnerView(w, view)) send(Message::BattlegroundState, peer.session, w, peer.address);
        sendArenaScore(peer);
        sendWsgState(peer);
        sendArathiBasinState(peer);
        sendEyeOfTheStormState(peer); // 4.904
        sendAlteracValleyState(peer); // 4.910
        sendStrandOfTheAncientsState(peer); // 4.944
        sendIsleOfConquestState(peer); // 4.950
        sendOutdoorPvpState(peer); // 4.927
        sendBgSpirit(peer);
    }
    // the owner's outdoor PvP world states: the zone's and the slider of the capture point it stands in.
    void sendOutdoorPvpState(Peer& peer) {
        const auto states=gameplay.outdoorWorldStates(peer.guid);
        if(states.size()>64)return;
        Writer w;if(!++outdoorTick)++outdoorTick;w.u32(outdoorTick);w.u64(peer.guid);w.u8(uint8_t(states.size()));
        for(const auto& [key,value]:states){w.u32(key);w.u32(value);}
        send(Message::OutdoorPvpState,peer.session,w,peer.address);
    }
    void receiveOutdoorPvpState(Reader& r) {
        const auto seq=r.u32();if(!seq||!newer(seq,outdoorSequence))return;
        const auto owner=r.u64();const auto count=r.u8();if(owner!=self.guid||count>64)return;
        std::vector<std::pair<uint32_t,uint32_t>> states;
        for(unsigned i=0;i<count;++i){const auto key=r.u32();const auto value=r.u32();states.push_back({key,value});}
        if(!r.valid||!r.done())return;
        localOutdoor=std::move(states);outdoorSequence=seq;outdoorLastReceived=now;lastSeen=now;
    }
    LocalArenaScoreView arenaScoreViewFor(uint64_t owner) const {
        if(!authoritative())return {};
        const LocalRealmPlayer* viewer=nullptr;bool loading=true;
        if(owner==self.guid){viewer=&self;loading=worldLoading;}
        else {
            for(const auto& record:saved)if(record.player.guid==owner){viewer=&record.player;break;}
            for(const auto& peer:peers)if(peer.guid==owner){loading=peer.loading;break;}
        }
        if(!viewer||loading)return {};
        const auto bg=battlegroundOwnerView(owner);
        const auto slot=std::find_if(bg.slots.begin(),bg.slots.end(),[](const auto& s){return (s.arenaSize||s.map==489||s.map==kLocalArathiBasinMap||
            s.map==kLocalEyeOfTheStormMap||s.map==kLocalAlteracValleyMap||s.map==kLocalStrandOfTheAncientsMap||s.map==kLocalIsleOfConquestMap)&&(s.phase==4||s.phase==5);});
        if(slot==bg.slots.end())return {};
        const auto identities=arenaScoreIdentities.find(slot->match);const auto* counters=gameplay.pvpScores(slot->match);
        if(identities==arenaScoreIdentities.end()||!counters||identities->second.size()!=counters->size())return {};
        LocalArenaScoreView out;out.owner=owner;out.match=slot->match;out.directorRevision=bg.revision;
        out.profile=slot->profile;out.map=slot->map;out.instance=slot->instanceId;out.positionRevision=viewer->positionRevision;
        out.bracket=slot->bracket;out.arenaSize=slot->arenaSize;out.phase=slot->phase;out.winner=slot->winner;
        if(slot->rated) {
            const auto* match=battlegroundDirector.match(owner);
            if(!match||match->id!=slot->match||!match->key.rated||match->groups.size()!=2)return {};
            std::array<bool,2> captured{};
            for(const auto& group:match->groups) {
                if(!group.arenaTeam||group.arenaTeam>UINT32_MAX||group.members.size()!=slot->arenaSize)return {};
                int side=-1;
                for(const auto guid:group.members) {
                    const auto member=std::find_if(match->players.begin(),match->players.end(),[&](const auto& p){return p.guid==guid;});
                    if(member==match->players.end()||member->team>1||(side>=0&&side!=member->team))return {};
                    side=member->team;
                }
                if(side<0||captured[size_t(side)])return {};
                const auto* team=arenaTeams.team(uint32_t(group.arenaTeam));
                if(!team||team->type!=slot->arenaSize||team->members.size()<slot->arenaSize)return {};
                captured[size_t(side)]=true;out.teamNames[size_t(side)]=team->name;
                out.teamRatingBefore[size_t(side)]=team->rating;out.teamRatingAfter[size_t(side)]=team->rating;
            }
            if(!captured[0]||!captured[1])return {};
            out.rated=true;
            const auto result=std::find_if(arenaResultJournal.begin(),arenaResultJournal.end(),
                [&](const auto& row){return row.match==slot->match&&row.rated&&row.settled;});
            const auto changes=arenaScoreTeamRatingChanges.find(slot->match);
            if(result!=arenaResultJournal.end()&&changes!=arenaScoreTeamRatingChanges.end()) {
                for(size_t side=0;side<2;++side) {
                    const auto* team=arenaTeams.team(result->teamIds[side]);if(!team)return {};
                    const int64_t before=int64_t(team->rating)-changes->second[side];
                    if(before<0||before>5000)return {};
                    out.teamNames[side]=team->name;out.teamRatingBefore[side]=uint32_t(before);
                    out.teamRatingAfter[side]=team->rating;
                }
            }
        }
        for(const auto& identity:identities->second) {
            const auto counter=std::find_if(counters->begin(),counters->end(),[&](const auto& s){return s.guid==identity.guid;});
            if(counter==counters->end())return {};out.rows.push_back({identity,*counter});
        }
        return localArenaScoreCurrent(out,bg,owner,viewer->mapId,viewer->instanceId,viewer->positionRevision,loading)?out:LocalArenaScoreView{};
    }
    LocalWsgView wsgViewFor(uint64_t owner) const {
        if(!authoritative())return {};
        const LocalRealmPlayer* viewer=nullptr;bool loading=true;
        if(owner==self.guid){viewer=&self;loading=worldLoading;}
        else {
            for(const auto& record:saved)if(record.player.guid==owner){viewer=&record.player;break;}
            for(const auto& peer:peers)if(peer.guid==owner){loading=peer.loading;break;}
        }
        if(!viewer||loading)return {};
        const auto bg=battlegroundOwnerView(owner);
        const auto slot=std::find_if(bg.slots.begin(),bg.slots.end(),[](const auto& s){
            return s.map==489&&!s.arenaSize&&!s.rated&&s.phase>=3&&s.phase<=5;
        });
        if(slot==bg.slots.end())return {};
        const auto* state=gameplay.battlegroundObjectives(slot->match);
        if(!state||state->world!=slot->instanceId||!std::isfinite(state->elapsedMs)||state->elapsedMs<0)return {};
        LocalWsgView out;out.owner=owner;out.match=slot->match;out.directorRevision=bg.revision;
        out.profile=slot->profile;out.map=slot->map;out.instance=slot->instanceId;out.positionRevision=viewer->positionRevision;
        out.bracket=slot->bracket;out.phase=slot->phase;out.winner=slot->winner;
        out.remainingMs=uint32_t(std::ceil(std::clamp(double(kLocalWsgActiveLimitMs)-state->elapsedMs,0.0,double(kLocalWsgActiveLimitMs))));
        out.ownerPhaseMask=viewer->phaseMask;
        for(size_t side=0;side<2;++side) {
            if(state->captures[side]>kLocalWsgMaxCaptures)return {};
            out.captures[side]=uint8_t(state->captures[side]);out.flags[side]=uint8_t(state->flags[side].phase);
            out.carriers[side]=state->flags[side].carrier;
            if(out.phase==4&&!viewer->dead&&!viewer->ghost&&viewer->health&&
               state->flags[side].carrier==owner&&state->flags[side].carrierPositionRevision==viewer->positionRevision) {
                out.ownerAuraApplication=state->flags[side].carrierApplication;
                const auto cancelled=state->cancelledAssault.find(owner);
                out.assaultSpell=cancelled!=state->cancelledAssault.end()&&cancelled->second==state->assaultSpell?0:state->assaultSpell;
            }
        }
        if(out.phase==4&&!out.ownerAuraApplication&&!viewer->dead&&!viewer->ghost&&viewer->health) {
            const auto remaining=state->recentlyDropped.find(owner);
            const auto application=state->recentApplications.find(owner);
            const auto* row=localReviewedWsgSpellMetadata(gameplay.wsgSpellMetadata(),kLocalWsgRecentlyDroppedSpell);
            if(row&&remaining!=state->recentlyDropped.end()&&application!=state->recentApplications.end()&&
               std::isfinite(remaining->second)&&remaining->second>0&&remaining->second<=row->definition.durationMs) {
                out.recentRemainingMs=uint32_t(std::ceil(remaining->second));out.recentDurationMs=row->definition.durationMs;
                out.ownerAuraApplication=application->second;
            }
        }
        return localWsgCurrent(out,bg,owner,viewer->mapId,viewer->instanceId,viewer->positionRevision,loading,viewer->phaseMask)?out:LocalWsgView{};
    }
    void sendWsgState(Peer& peer) {
        const auto view=wsgViewFor(peer.guid);if(!view.match||!validLocalWsgView(view))return;
        Writer w;if(!++wsgTick)++wsgTick;w.u32(wsgTick);
        if(writeLocalWsgView(w,view)&&HeaderSize+w.bytes.size()<=MaxPacket)send(Message::WsgState,peer.session,w,peer.address);
    }
    void receiveWsgState(Reader& r) {
        const auto seq=r.u32();if(!seq||!newer(seq,wsgSequence))return;
        LocalWsgView view;
        if(!readLocalWsgView(r,view)||!localWsgCurrent(view,localBattleground,self.guid,self.mapId,self.instanceId,self.positionRevision,worldLoading,self.phaseMask))return;
        localWsg=std::move(view);wsgSequence=seq;wsgLastReceived=now;lastSeen=now;
    }
    LocalAbView arathiBasinViewFor(uint64_t owner) const {
        LocalAbView out;out.owner=owner;
        if(!authoritative()||!owner)return out;
        const LocalRealmPlayer* viewer=nullptr;bool loading=true;
        if(owner==self.guid){viewer=&self;loading=worldLoading;}
        else {
            for(const auto& record:saved)if(record.player.guid==owner){viewer=&record.player;break;}
            for(const auto& peer:peers)if(peer.guid==owner){loading=peer.loading;break;}
        }
        const auto bg=battlegroundOwnerView(owner);out.directorRevision=bg.revision;
        if(!viewer||loading||!validLocalBgOwnerView(bg))return out;
        const auto slot=std::find_if(bg.slots.begin(),bg.slots.end(),[](const auto& row){
            return row.map==kLocalArathiBasinMap&&!row.arenaSize&&!row.rated&&row.phase>=3&&row.phase<=5;
        });
        if(slot==bg.slots.end())return out;
        const auto* state=gameplay.arathiBasinObjectives(slot->match);
        if(!state||state->match()!=slot->match)return out;
        out.match=slot->match;out.profile=slot->profile;out.map=slot->map;out.instance=slot->instanceId;
        out.positionRevision=viewer->positionRevision;out.remainingMs=slot->remainingMs;
        out.bracket=slot->bracket;out.phase=slot->phase;out.winner=slot->winner;
        out.score={state->score(LocalAbTeam::Alliance),state->score(LocalAbTeam::Horde)};
        out.controlled={uint8_t(state->controlled(LocalAbTeam::Alliance)),uint8_t(state->controlled(LocalAbTeam::Horde))};
        for(size_t i=0;i<state->nodes().size();++i) {
            out.nodes[i]=state->nodes()[i].phase;
            if(state->nodes()[i].phase==LocalAbNodePhase::AllianceContested||
               state->nodes()[i].phase==LocalAbNodePhase::HordeContested)
                out.captureRemainingMs[i]=uint16_t(std::clamp(std::ceil(state->nodes()[i].captureRemainingMs),1.0,double(kLocalAbNodeCaptureMs)));
        }
        return localAbCurrent(out,bg,owner,viewer->mapId,viewer->instanceId,
            viewer->positionRevision,loading)?out:LocalAbView{owner,0,bg.revision};
    }
    void sendArathiBasinState(Peer& peer) {
        const auto view=arathiBasinViewFor(peer.guid);
        if(!view.match||!validLocalAbView(view))return;
        Writer w;if(!++abTick)++abTick;w.u32(abTick);
        if(writeLocalAbView(w,view)&&HeaderSize+w.bytes.size()<=MaxPacket)
            send(Message::ArathiBasinState,peer.session,w,peer.address);
    }
    void receiveArathiBasinState(Reader& r) {
        const auto seq=r.u32();if(!seq||!newer(seq,abSequence))return;
        LocalAbView view;
        if(!readLocalAbView(r,view)||view.owner!=self.guid||view.directorRevision<localBattleground.revision)return;
        if(view.match) {
            if(!localAbCurrent(view,localBattleground,self.guid,self.mapId,self.instanceId,
                self.positionRevision,worldLoading))return;
        } else if(std::any_of(localBattleground.slots.begin(),localBattleground.slots.end(),[](const auto& row){
            return row.map==kLocalArathiBasinMap&&row.phase>=3&&row.phase<=5;
        }))return;
        localAb=std::move(view);abSequence=seq;abLastReceived=now;lastSeen=now;
    }
    // the Eye of the Storm view of one owner, as arathiBasinViewFor.
    LocalEyView eyeOfTheStormViewFor(uint64_t owner) const {
        LocalEyView out=localEmptyEyView(owner,0);
        if(!authoritative()||!owner)return out;
        const LocalRealmPlayer* viewer=nullptr;bool loading=true;
        if(owner==self.guid){viewer=&self;loading=worldLoading;}
        else {
            for(const auto& record:saved)if(record.player.guid==owner){viewer=&record.player;break;}
            for(const auto& peer:peers)if(peer.guid==owner){loading=peer.loading;break;}
        }
        const auto bg=battlegroundOwnerView(owner);out.directorRevision=bg.revision;
        if(!viewer||loading||!validLocalBgOwnerView(bg))return out;
        const auto slot=std::find_if(bg.slots.begin(),bg.slots.end(),[](const auto& row){
            return row.map==kLocalEyeOfTheStormMap&&!row.arenaSize&&!row.rated&&row.phase>=3&&row.phase<=5;
        });
        if(slot==bg.slots.end())return out;
        const auto* state=gameplay.eyeOfTheStormObjectives(slot->match);
        if(!state||state->match()!=slot->match)return out;
        LocalEyView v;v.owner=owner;v.directorRevision=bg.revision;
        v.match=slot->match;v.profile=slot->profile;v.map=slot->map;v.instance=slot->instanceId;
        v.positionRevision=viewer->positionRevision;v.remainingMs=slot->remainingMs;
        v.bracket=slot->bracket;v.phase=slot->phase;v.winner=slot->winner;
        v.score={state->score(LocalEyTeam::Alliance),state->score(LocalEyTeam::Horde)};
        v.owned={state->owned(LocalEyTeam::Alliance),state->owned(LocalEyTeam::Horde)};
        for(size_t t=0;t<kLocalEyTowerCount;++t){v.towers[t]=state->towers()[t].owner;v.bars[t]=uint8_t(state->towers()[t].bar);}
        v.flagState=state->flagState();v.flagAtBase=state->flagAtBase();
        return localEyCurrent(v,bg,owner,viewer->mapId,viewer->instanceId,viewer->positionRevision,loading)?v:out;
    }
    void sendEyeOfTheStormState(Peer& peer) {
        const auto view=eyeOfTheStormViewFor(peer.guid);
        if(!view.match||!validLocalEyView(view))return;
        Writer w;if(!++eyTick)++eyTick;w.u32(eyTick);
        if(writeLocalEyView(w,view)&&HeaderSize+w.bytes.size()<=MaxPacket)
            send(Message::EyeOfTheStormState,peer.session,w,peer.address);
    }
    void receiveEyeOfTheStormState(Reader& r) {
        const auto seq=r.u32();if(!seq||!newer(seq,eySequence))return;
        LocalEyView view;
        if(!readLocalEyView(r,view)||view.owner!=self.guid||view.directorRevision<localBattleground.revision)return;
        if(!view.match||!localEyCurrent(view,localBattleground,self.guid,self.mapId,self.instanceId,self.positionRevision,worldLoading))return;
        localEy=std::move(view);eySequence=seq;eyLastReceived=now;lastSeen=now;
    }
    // the Alterac Valley view of one owner, as eyeOfTheStormViewFor.
    // the Strand of the Ancients view of one owner, as alteracValleyViewFor.
    LocalSaView strandOfTheAncientsViewFor(uint64_t owner) const {
        LocalSaView out=localEmptySaView(owner,0);
        if(!authoritative()||!owner)return out;
        const LocalRealmPlayer* viewer=nullptr;bool loading=true;
        if(owner==self.guid){viewer=&self;loading=worldLoading;}
        else {
            for(const auto& record:saved)if(record.player.guid==owner){viewer=&record.player;break;}
            for(const auto& peer:peers)if(peer.guid==owner){loading=peer.loading;break;}
        }
        const auto bg=battlegroundOwnerView(owner);out.directorRevision=bg.revision;
        if(!viewer||loading||!validLocalBgOwnerView(bg))return out;
        const auto slot=std::find_if(bg.slots.begin(),bg.slots.end(),[](const auto& row){
            return row.map==kLocalStrandOfTheAncientsMap&&!row.arenaSize&&!row.rated&&row.phase>=3&&row.phase<=5;
        });
        if(slot==bg.slots.end())return out;
        const auto* state=gameplay.strandOfTheAncientsObjectives(slot->match);
        if(!state||state->match()!=slot->match)return out;
        LocalSaView v;v.owner=owner;v.directorRevision=bg.revision;
        v.match=slot->match;v.profile=slot->profile;v.map=slot->map;v.instance=slot->instanceId;
        v.positionRevision=viewer->positionRevision;v.remainingMs=slot->remainingMs;
        v.bracket=slot->bracket;v.phase=slot->phase;v.winner=slot->winner;
        v.status=state->status();v.attackers=state->attackers();v.timerEnabled=state->timerEnabled();
        for(size_t i=0;i<kLocalSaGateCount;++i)v.gates[i]=state->gates()[i].state;
        v.graveyards=state->graveyards();
        if(state->status()==LocalSaStatus::RoundOne||state->status()==LocalSaStatus::RoundTwo) { // SendTime in a round
            const auto t=state->timer();for(size_t k=0;k<3;++k)v.timer[k]=uint8_t(std::min<uint32_t>(t[k],k?(k==1?5u:9u):10u));
        }
        return localSaCurrent(v,bg,owner,viewer->mapId,viewer->instanceId,viewer->positionRevision,loading)?v:out;
    }
    void sendStrandOfTheAncientsState(Peer& peer) {
        const auto view=strandOfTheAncientsViewFor(peer.guid);
        if(!view.match||!validLocalSaView(view))return;
        Writer w;if(!++saTick)++saTick;w.u32(saTick);
        if(writeLocalSaView(w,view)&&HeaderSize+w.bytes.size()<=MaxPacket)
            send(Message::StrandOfTheAncientsState,peer.session,w,peer.address);
    }
    void receiveStrandOfTheAncientsState(Reader& r) {
        const auto seq=r.u32();if(!seq||!newer(seq,saSequence))return;
        LocalSaView view;
        if(!readLocalSaView(r,view)||view.owner!=self.guid||view.directorRevision<localBattleground.revision)return;
        if(!view.match||!localSaCurrent(view,localBattleground,self.guid,self.mapId,self.instanceId,self.positionRevision,worldLoading))return;
        localSa=std::move(view);saSequence=seq;saLastReceived=now;lastSeen=now;
    }
    // the Isle of Conquest view of one owner, as strandOfTheAncientsViewFor.
    LocalIcView isleOfConquestViewFor(uint64_t owner) const {
        LocalIcView out=localEmptyIcView(owner,0);
        if(!authoritative()||!owner)return out;
        const LocalRealmPlayer* viewer=nullptr;bool loading=true;
        if(owner==self.guid){viewer=&self;loading=worldLoading;}
        else {
            for(const auto& record:saved)if(record.player.guid==owner){viewer=&record.player;break;}
            for(const auto& peer:peers)if(peer.guid==owner){loading=peer.loading;break;}
        }
        const auto bg=battlegroundOwnerView(owner);out.directorRevision=bg.revision;
        if(!viewer||loading||!validLocalBgOwnerView(bg))return out;
        const auto slot=std::find_if(bg.slots.begin(),bg.slots.end(),[](const auto& row){
            return row.map==kLocalIsleOfConquestMap&&!row.arenaSize&&!row.rated&&row.phase>=3&&row.phase<=5;
        });
        if(slot==bg.slots.end())return out;
        const auto* state=gameplay.isleOfConquestObjectives(slot->match);
        if(!state||state->match()!=slot->match)return out;
        LocalIcView v;v.owner=owner;v.directorRevision=bg.revision;
        v.match=slot->match;v.profile=slot->profile;v.map=slot->map;v.instance=slot->instanceId;
        v.positionRevision=viewer->positionRevision;v.remainingMs=slot->remainingMs;
        v.bracket=slot->bracket;v.phase=slot->phase;v.winner=slot->winner;
        v.status=state->status();v.doorsClosed=state->doorsClosed();v.bossesActive=state->bossesActive();
        v.reinforcements=state->reinforcements();
        for(size_t i=0;i<kLocalIcNodeCount;++i)v.nodes[i]=state->nodes()[i].state;
        for(size_t i=0;i<kLocalIcGateCount;++i)v.gates[i]=state->gates()[i].state;
        return localIcCurrent(v,bg,owner,viewer->mapId,viewer->instanceId,viewer->positionRevision,loading)?v:out;
    }
    void sendIsleOfConquestState(Peer& peer) {
        const auto view=isleOfConquestViewFor(peer.guid);
        if(!view.match||!validLocalIcView(view))return;
        Writer w;if(!++icTick)++icTick;w.u32(icTick);
        if(writeLocalIcView(w,view)&&HeaderSize+w.bytes.size()<=MaxPacket)
            send(Message::IsleOfConquestState,peer.session,w,peer.address);
    }
    void receiveIsleOfConquestState(Reader& r) {
        const auto seq=r.u32();if(!seq||!newer(seq,icSequence))return;
        LocalIcView view;
        if(!readLocalIcView(r,view)||view.owner!=self.guid||view.directorRevision<localBattleground.revision)return;
        if(!view.match||!localIcCurrent(view,localBattleground,self.guid,self.mapId,self.instanceId,self.positionRevision,worldLoading))return;
        localIc=std::move(view);icSequence=seq;icLastReceived=now;lastSeen=now;
    }
    LocalAvView alteracValleyViewFor(uint64_t owner) const {
        LocalAvView out=localEmptyAvView(owner,0);
        if(!authoritative()||!owner)return out;
        const LocalRealmPlayer* viewer=nullptr;bool loading=true;
        if(owner==self.guid){viewer=&self;loading=worldLoading;}
        else {
            for(const auto& record:saved)if(record.player.guid==owner){viewer=&record.player;break;}
            for(const auto& peer:peers)if(peer.guid==owner){loading=peer.loading;break;}
        }
        const auto bg=battlegroundOwnerView(owner);out.directorRevision=bg.revision;
        if(!viewer||loading||!validLocalBgOwnerView(bg))return out;
        const auto slot=std::find_if(bg.slots.begin(),bg.slots.end(),[](const auto& row){
            return row.map==kLocalAlteracValleyMap&&!row.arenaSize&&!row.rated&&row.phase>=3&&row.phase<=5;
        });
        if(slot==bg.slots.end())return out;
        const auto* state=gameplay.alteracValleyObjectives(slot->match);
        if(!state||state->match()!=slot->match)return out;
        LocalAvView v;v.owner=owner;v.directorRevision=bg.revision;
        v.match=slot->match;v.profile=slot->profile;v.map=slot->map;v.instance=slot->instanceId;
        v.positionRevision=viewer->positionRevision;v.remainingMs=slot->remainingMs;
        v.bracket=slot->bracket;v.phase=slot->phase;v.winner=slot->winner;
        v.score={state->score(LocalAvTeam::Alliance),state->score(LocalAvTeam::Horde)};
        for(size_t i=0;i<kLocalAvNodeCount;++i){v.owners[i]=state->nodes()[i].owner;v.states[i]=state->nodes()[i].state;}
        v.mines=state->mines();
        return localAvCurrent(v,bg,owner,viewer->mapId,viewer->instanceId,viewer->positionRevision,loading)?v:out;
    }
    void sendAlteracValleyState(Peer& peer) {
        const auto view=alteracValleyViewFor(peer.guid);
        if(!view.match||!validLocalAvView(view))return;
        Writer w;if(!++avTick)++avTick;w.u32(avTick);
        if(writeLocalAvView(w,view)&&HeaderSize+w.bytes.size()<=MaxPacket)
            send(Message::AlteracValleyState,peer.session,w,peer.address);
    }
    void receiveAlteracValleyState(Reader& r) {
        const auto seq=r.u32();if(!seq||!newer(seq,avSequence))return;
        LocalAvView view;
        if(!readLocalAvView(r,view)||view.owner!=self.guid||view.directorRevision<localBattleground.revision)return;
        if(!view.match||!localAvCurrent(view,localBattleground,self.guid,self.mapId,self.instanceId,self.positionRevision,worldLoading))return;
        localAv=std::move(view);avSequence=seq;avLastReceived=now;lastSeen=now;
    }
    bool applyBgSpiritRequest(uint64_t owner,const LocalBgSpiritRequest& request) {
        if(!authoritative()||!validLocalBgSpiritRequest(request))return false;
        auto* player=socialPlayer(owner);if(!player)return false;
        const auto bg=battlegroundOwnerView(owner);
        if(bg.revision!=request.directorRevision||player->mapId!=request.map||
           player->instanceId!=request.instance||player->positionRevision!=request.positionRevision)return false;
        const auto slot=std::find_if(bg.slots.begin(),bg.slots.end(),[&](const auto& s){return s.match==request.match;});
        if(slot==bg.slots.end()||slot->phase!=4||slot->arenaSize||slot->rated||
           slot->map!=request.map||slot->instanceId!=request.instance)return false;
        const auto status=gameplay.battlegroundResurrectionStatus(*player,request.guide);
        if(!status||status->match!=request.match)return false;
        if(request.queue&&!gameplay.queueBattlegroundResurrection(*player,request.guide,error))return false;
        bgSpiritSubscriptions[owner]=request;return true;
    }
    LocalBgSpiritView bgSpiritViewFor(uint64_t owner) const {
        if(!authoritative())return {};
        const auto sub=bgSpiritSubscriptions.find(owner);if(sub==bgSpiritSubscriptions.end())return {};
        const LocalRealmPlayer* player=nullptr;bool loading=true;
        if(owner==self.guid){player=&self;loading=worldLoading;}
        else for(const auto& peer:peers)if(peer.guid==owner) {
            for(const auto& record:saved)if(record.player.guid==owner){player=&record.player;break;}
            loading=peer.loading;break;
        }
        if(!player||loading||player->positionRevision!=sub->second.positionRevision)return {};
        const auto status=gameplay.battlegroundResurrectionStatus(*player,sub->second.guide);
        if(!status||status->match!=sub->second.match)return {};
        const auto bg=battlegroundOwnerView(owner);
        LocalBgSpiritView view{owner,status->match,status->guide,bg.revision,status->map,status->instance,
            status->positionRevision,status->remainingMs,status->queued,sub->second.requestId};
        return localBgSpiritCurrent(view,bg,owner,player->mapId,player->instanceId,player->positionRevision,
            loading,player->dead,player->ghost)?view:LocalBgSpiritView{};
    }
    void sendBgSpirit(Peer& peer) {
        if(!bgSpiritSubscriptions.count(peer.guid))return;
        auto view=bgSpiritViewFor(peer.guid);
        if(!view.match) {
            view.owner=peer.guid;view.directorRevision=std::max(uint64_t(1),battlegroundOwnerView(peer.guid).revision);
            view.requestId=bgSpiritSubscriptions.at(peer.guid).requestId;
            bgSpiritSubscriptions.erase(peer.guid);
        }
        Writer w;if(!++bgSpiritTick)++bgSpiritTick;w.u32(bgSpiritTick);
        if(writeLocalBgSpiritView(w,view)&&HeaderSize+w.bytes.size()<=MaxPacket)
            send(Message::BgSpiritState,peer.session,w,peer.address);
    }
    void receiveBgSpiritRequest(Peer& peer,Reader& r,uint32_t sequence) {
        if(!newer(sequence,peer.bgSpiritRequestSequence))return;
        LocalBgSpiritRequest request;
        if(!readLocalBgSpiritRequest(r,request)||!applyBgSpiritRequest(peer.guid,request))return;
        peer.bgSpiritRequestSequence=sequence;
        peer.lastSeen=now;sendBgSpirit(peer);
    }
    void receiveBgSpirit(Reader& r) {
        const auto sequence=r.u32();if(!sequence||!newer(sequence,bgSpiritSequence))return;
        LocalBgSpiritView view;
        if(!readLocalBgSpiritView(r,view)||view.owner!=self.guid||view.requestId!=localBgSpiritQuery.requestId)return;
        if(view.match&&(!localBgSpiritQuery.match||view.match!=localBgSpiritQuery.match||view.guide!=localBgSpiritQuery.guide||
           view.positionRevision!=localBgSpiritQuery.positionRevision||
           !localBgSpiritCurrent(view,localBattleground,self.guid,self.mapId,self.instanceId,self.positionRevision,
               worldLoading,self.dead,self.ghost)))return;
        localBgSpirit=std::move(view);bgSpiritSequence=sequence;lastSeen=now;bgSpiritLastReceived=now;
        if(!localBgSpirit.match||!localBgSpiritQuery.queue||localBgSpirit.queued)bgSpiritRequestPending=false;
    }
    bool requestBgSpirit(uint64_t guide,bool queue) {
        if(!guide||worldLoading||!self.dead||!self.ghost)return false;
        const auto bg=authoritative()?battlegroundOwnerView(self.guid):localBattleground;
        const auto slot=std::find_if(bg.slots.begin(),bg.slots.end(),[&](const auto& s){
            return s.phase==4&&!s.arenaSize&&!s.rated&&s.map==self.mapId&&s.instanceId==self.instanceId;
        });
        if(slot==bg.slots.end())return false;
        if(!++bgSpiritClientSerial)++bgSpiritClientSerial;
        LocalBgSpiritRequest request{slot->match,guide,bg.revision,self.mapId,self.instanceId,self.positionRevision,queue,bgSpiritClientSerial};
        if(!validLocalBgSpiritRequest(request))return false;
        if(authoritative())return applyBgSpiritRequest(self.guid,request);
        if(state!=LocalRealmState::Connected)return false;
        Writer w;if(!writeLocalBgSpiritRequest(w,request))return false;
        localBgSpiritQuery=request;
        bgSpiritRequestPending=true;bgSpiritRequestStarted=lastBgSpiritRequest=now;
        if(!queue)localBgSpirit={};
        send(Message::BgSpiritRequest,session,w,host);return true;
    }
    void retryBgSpiritRequest() {
        if(!bgSpiritRequestPending)return;
        const auto& request=localBgSpiritQuery;
        if(state!=LocalRealmState::Connected||worldLoading||!self.dead||!self.ghost||
           self.positionRevision!=request.positionRevision||self.mapId!=request.map||self.instanceId!=request.instance||
           localBattleground.revision!=request.directorRevision||now-bgSpiritRequestStarted>5) {
            bgSpiritRequestPending=false;return;
        }
        if(now-lastBgSpiritRequest<.5)return;
        Writer w;if(!writeLocalBgSpiritRequest(w,request)){bgSpiritRequestPending=false;return;}
        lastBgSpiritRequest=now;send(Message::BgSpiritRequest,session,w,host);
    }
    // the owner's achievement state - AchievementMgr's lists, PLAYER_EXPLORED_ZONES, the titles and the kill
    // counters - in ProgressChunkBytes pages whenever its digest changes (and every 30 s while unchanged).
    void sendAchievementState(Peer& peer) {
        peer.lastAchievementCheck=now;
        const auto* record=findSaved(peer.guid);if(!record)return;
        const auto& p=record->player;
        Writer body;body.u64(peer.guid);writeAchievements(body,p);writeExploredZones(body,p);
        for(const auto bits:p.knownTitles)body.u32(bits);body.u32(p.chosenTitle);
        body.u32(p.lifetimeHonorableKills);body.u32(p.honorKillDay);body.u16(p.todayHonorableKills);
        uint64_t digest=1469598103934665603ull;for(const auto b:body.bytes){digest^=b;digest*=1099511628211ull;}
        if(digest==peer.achievementDigest&&now-peer.lastAchievementSend<30)return;
        const size_t parts=(body.bytes.size()+ProgressChunkBytes-1)/ProgressChunkBytes;
        if(!parts||parts>255)return;
        if(!++achievementTick)++achievementTick;
        for(size_t part=0;part<parts;++part) {
            const size_t begin=part*ProgressChunkBytes,length=std::min(ProgressChunkBytes,body.bytes.size()-begin);
            Writer w;w.u32(achievementTick);w.u8(uint8_t(part));w.u8(uint8_t(parts));w.u32(uint32_t(body.bytes.size()));w.u16(uint16_t(length));
            w.bytes.insert(w.bytes.end(),body.bytes.begin()+begin,body.bytes.begin()+begin+length);
            send(Message::AchievementState,peer.session,w,peer.address);
        }
        peer.achievementDigest=digest;peer.lastAchievementSend=now;
    }
    void receiveAchievementState(Reader& r) {
        const auto tick=r.u32();const auto part=r.u8(),parts=r.u8();const auto total=r.u32();const auto length=r.u16();
        if(!r.valid||!tick||!parts||part>=parts||!total||total>size_t(255)*ProgressChunkBytes||parts!=(total+ProgressChunkBytes-1)/ProgressChunkBytes||
           length!=std::min<size_t>(ProgressChunkBytes,total-size_t(part)*ProgressChunkBytes)||r.size-r.offset!=length)return;
        if(tick==achievementSequence||(achievementSequence&&!newer(tick,achievementSequence)))return;
        if(tick!=achievementCollecting) {
            if(achievementCollecting&&!newer(tick,achievementCollecting))return;
            achievementCollecting=tick;achievementBytes.assign(total,0);achievementReceived.assign(parts,false);
        } else if(achievementBytes.size()!=total||achievementReceived.size()!=parts)return;
        std::copy(r.data+r.offset,r.data+r.size,achievementBytes.begin()+size_t(part)*ProgressChunkBytes);achievementReceived[part]=true;
        if(!std::all_of(achievementReceived.begin(),achievementReceived.end(),[](bool b){return b;}))return;
        Reader whole(achievementBytes.data(),achievementBytes.size());
        LocalRealmPlayer state;
        const auto guid=whole.u64();
        if(guid!=self.guid||!readAchievements(whole,state)||!readExploredZones(whole,state))return;
        for(auto& bits:state.knownTitles)bits=whole.u32();state.chosenTitle=whole.u32();
        state.lifetimeHonorableKills=whole.u32();state.honorKillDay=whole.u32();state.todayHonorableKills=whole.u16();
        if(!whole.valid||!whole.done())return;
        self.achievementsEarned=std::move(state.achievementsEarned);self.achievementProgress=std::move(state.achievementProgress);
        self.exploredZones=state.exploredZones;self.knownTitles=state.knownTitles;self.chosenTitle=state.chosenTitle;
        self.lifetimeHonorableKills=state.lifetimeHonorableKills;self.honorKillDay=state.honorKillDay;self.todayHonorableKills=state.todayHonorableKills;
        self.achievementsKnown=true;
        for(auto& other:players)if(other.guid==self.guid)other=self;
        achievementSequence=tick;achievementCollecting=0;achievementBytes.clear();achievementReceived.clear();lastSeen=now;
    }
    void sendArenaScore(Peer& peer) {
        const auto view=arenaScoreViewFor(peer.guid);if(!validLocalArenaScoreView(view))return;
        if(!++arenaScoreTick)++arenaScoreTick;
        const auto pageCount=(view.rows.size()+kLocalArenaScorePageRows-1)/kLocalArenaScorePageRows;
        for(size_t page=0;page<pageCount;++page) {
            Writer w;
            if(writeLocalArenaScorePage(w,view,arenaScoreTick,uint8_t(page))&&HeaderSize+w.bytes.size()<=MaxPacket)
                send(Message::ArenaScore,peer.session,w,peer.address);
        }
    }
    void receiveArenaScore(Reader& r) {
        LocalArenaScorePage page;
        if(!readLocalArenaScorePage(r,page))return;
        if(page.tick==arenaScoreSequence||!newer(page.tick,arenaScoreSequence))return;
        if(page.tick!=arenaScorePages.tick()) {
            if(arenaScorePages.tick()&&!newer(page.tick,arenaScorePages.tick()))return;
            if(!arenaScorePages.begin(page))return;
        } else if(!arenaScorePages.add(page))return;
        LocalArenaScoreView view;
        if(!arenaScorePages.complete(view))return;
        if(!localArenaScoreCurrent(view,localBattleground,self.guid,self.mapId,self.instanceId,self.positionRevision,worldLoading)) {
            arenaScorePages.reset();return;
        }
        localArenaScore=std::move(view);arenaScoreSequence=page.tick;arenaScorePages.reset();lastSeen=now;
    }
    void receiveBattleground(Reader& r) {
        const auto tick = r.u32();
        if (!tick || !newer(tick, battlegroundSequence)) return;
        LocalBgOwnerView view;
        if (!readLocalBgOwnerView(r, view) || view.owner != self.guid || view.revision < localBattleground.revision) return;
        for(const auto& slot:view.slots) {
            const auto& catalog=battlegroundDirector.profiles();
            const auto profile=std::find_if(catalog.begin(),catalog.end(),[&](const auto& p){return p.id==slot.profile;});
            if(profile==catalog.end() || slot.bracket>=profile->brackets.size() || profile->arena!=bool(slot.arenaSize))return;
            if(profile->pool.empty() || slot.phase==1) {if(slot.map!=profile->map)return;}
            else if(!std::any_of(profile->pool.begin(),profile->pool.end(),[&](const auto& choice){
                const auto venue=std::find_if(catalog.begin(),catalog.end(),[&](const auto& p){return p.id==choice.profile;});
                return venue!=catalog.end() && venue->map==slot.map;
            }))return;
        }
        localBattleground = std::move(view); battlegroundSequence = tick; lastSeen = now;
    }
    void sendPlayerAuras(Peer& peer) {
        // At most eight characters/two MTU-sized datagrams each per recipient.
        // Cycle the
        // admitted roster, including empty views so expiry/dispel clears it.
        for(size_t i=0;i<std::min(size_t(8),players.size());++i){
            const auto& p=players[peer.auraCursor++%players.size()];
            if(!validLocalHealingAuraViews(p)||!validLocalHarmfulAuraViews(p))continue;
            Writer w;writePublicAuraIdentity(w,p);
            if(p.dead||p.ghost||!p.health){w.u8(0);w.u8(0);}
            else writeCharacterAuraViews(w,p);
            if(HeaderSize+w.bytes.size()<=MaxPacket)send(Message::PlayerAuras,peer.session,w,peer.address);
            if(p.guid==peer.guid)continue; // Owner Progress is the owner's UI authority.
            Writer icons;writePublicAuraIdentity(icons,p);
            const auto objectiveRows=localWsgAuraRows(p,wsgViewFor(p.guid),gameplay.wsgSpellMetadata());
            const auto ordinary=p.dead||p.ghost||!p.health?size_t(0):localOwnerAuraCount(p);
            const auto count=ordinary+objectiveRows.size();
            if(count>kLocalMaxPublicAuraIcons)continue;
            icons.u8(uint8_t(count));
            for(size_t row=0;row<count;++row){const auto a=row<ordinary?localOwnerAuraAt(p,gameplay.content(),row):objectiveRows[row-ordinary];
                icons.u32(a.spellId);icons.u32(a.remainingMs);icons.u32(a.durationMs);icons.u64(a.casterGuid);icons.u8(a.stacks);icons.u8(a.flags);}
            if(HeaderSize+icons.bytes.size()<=MaxPacket)send(Message::PlayerAuraIcons,peer.session,icons,peer.address);
        }
    }
    static void writePublicAuraIdentity(Writer& w,const LocalRealmPlayer& p){
        w.u64(p.guid);w.u32(p.mapId);w.u32(p.instanceId);w.u32(p.positionRevision);w.u32(p.phaseMask);
    }
    static bool publicAuraWorld(const PublicCharacterAuras& a,const LocalRealmPlayer& p){
        return a.map==p.mapId&&a.instance==p.instanceId&&a.revision==p.positionRevision&&a.phase==p.phaseMask;
    }
    void admitPublicAuraCharacter(LocalRealmPlayer& p,uint32_t seq){
        auto [it,inserted]=publicCharacterAuras.try_emplace(p.guid);
        auto& a=it->second;
        if(inserted||!publicAuraWorld(a,p)){
            a={};a.sequence=a.iconsSequence=seq;a.map=p.mapId;a.instance=p.instanceId;a.revision=p.positionRevision;a.phase=p.phaseMask;
        }
        if(p.dead||p.ghost||!p.health){
            if(newer(seq,a.sequence))a.sequence=seq;
            if(newer(seq,a.iconsSequence))a.iconsSequence=seq;
            a.healing.clear();a.harmful.clear();a.icons.clear();a.stateReady=a.iconsReady=true;
        }
        projectPublicAuras(p);
    }
    void projectPublicAuras(LocalRealmPlayer& p) {
        if(p.dead||p.ghost||!p.health){p.healingAuras.clear();p.harmfulAuras.clear();p.publicAuraIcons.clear();}
        const auto found=publicCharacterAuras.find(p.guid);if(found==publicCharacterAuras.end())return;
        const auto& a=found->second;
        if(!publicAuraWorld(a,p)||p.dead||p.ghost||!p.health)return;
        if(a.stateReady&&(p.guid!=self.guid||newer(a.sequence,progressSequence))){p.healingAuras=a.healing;p.harmfulAuras=a.harmful;}
        if(p.guid!=self.guid&&a.iconsReady){p.publicAuraIcons=a.icons;p.publicAuraIconsReady=true;}
    }
    void receivePlayerAuras(Reader& r,uint32_t seq) {
        const auto guid=r.u64();const auto map=r.u32(),instance=r.u32(),revision=r.u32(),phase=r.u32();
        auto target=std::find_if(players.begin(),players.end(),[&](const auto& p){return p.guid==guid;});
        if(!seq||target==players.end()||target->mapId!=map||target->instanceId!=instance||target->positionRevision!=revision||target->phaseMask!=phase)return;
        if(guid==self.guid&&!newer(seq,progressSequence))return;
        const auto old=publicCharacterAuras.find(guid);
        if(old!=publicCharacterAuras.end()&&!newer(seq,old->second.sequence))return;
        LocalRealmPlayer decoded;
        if(!readCharacterAuraViews(r,decoded)||!r.done())return;
        if((target->dead||target->ghost||!target->health)&&(!decoded.healingAuras.empty()||!decoded.harmfulAuras.empty()))return;
        auto& state=publicCharacterAuras[guid];state.sequence=seq;state.map=map;state.instance=instance;state.revision=revision;state.phase=phase;state.stateReady=true;
        state.healing=std::move(decoded.healingAuras);state.harmful=std::move(decoded.harmfulAuras);
        projectPublicAuras(*target);
        if(guid==self.guid){self.healingAuras=target->healingAuras;self.harmfulAuras=target->harmfulAuras;}
        lastSeen=now;
    }
    void receivePlayerAuraIcons(Reader& r,uint32_t seq){
        const auto guid=r.u64();const auto map=r.u32(),instance=r.u32(),revision=r.u32(),phase=r.u32();
        auto target=std::find_if(players.begin(),players.end(),[&](const auto& p){return p.guid==guid;});
        if(!seq||guid==self.guid||target==players.end()||target->mapId!=map||target->instanceId!=instance||target->positionRevision!=revision||target->phaseMask!=phase)return;
        const auto old=publicCharacterAuras.find(guid);
        if(old!=publicCharacterAuras.end()&&!newer(seq,old->second.iconsSequence))return;
        const auto count=r.u8();if(count>kLocalMaxPublicAuraIcons||((target->dead||target->ghost||!target->health)&&count))return;
        std::vector<LocalOwnerAuraView> icons;icons.reserve(count);
        for(unsigned i=0;i<count;++i){LocalOwnerAuraView a;a.spellId=r.u32();a.remainingMs=r.u32();a.durationMs=r.u32();a.casterGuid=r.u64();a.stacks=r.u8();a.flags=r.u8();
            if(!a.spellId||!a.casterGuid||(a.flags&~0xbfu)||!(a.flags&8u)||
               ((a.flags&0x20u)&&(!a.remainingMs||!a.durationMs))||
               a.remainingMs>a.durationMs||a.durationMs>(a.spellId==63388u?10800000u:7200000u)/* P13 Shirt of Uber Aura's 3 h */)return;
            icons.push_back(a);}
        if(!r.done())return;
        auto& state=publicCharacterAuras[guid];state.iconsSequence=seq;state.map=map;state.instance=instance;state.revision=revision;state.phase=phase;
        state.icons=std::move(icons);state.iconsReady=true;projectPublicAuras(*target);lastSeen=now;
    }
    // P20 LAN267 PlayerCasts: the public casts of every other character where this guest stands, nineteen to a datagram
    // (rotating past nineteen), each with the public aura identity - what SMSG_SPELL_START / SMSG_SPELL_GO /
    // MSG_CHANNEL_START / SMSG_SPELL_DELAYED / SMSG_SPELL_FAILED_OTHER give every client in range of the caster.
    void sendPlayerCasts(Peer& peer) {
        const auto* record=findSaved(peer.guid);if(!record)return;
        const auto& viewer=record->player;
        std::vector<const LocalRealmPlayer*> seen;
        for(const auto& p:players)if(p.guid!=peer.guid&&p.mapId==viewer.mapId&&p.instanceId==viewer.instanceId)seen.push_back(&p);
        if(seen.empty())return;
        constexpr size_t PerPacket=19;
        const size_t n=std::min(PerPacket,seen.size()),start=seen.size()>PerPacket?peer.castCursor%seen.size():0;
        peer.castCursor+=n;
        if(!++playerCastTick)++playerCastTick;
        Writer w;w.u32(playerCastTick);w.u8(uint8_t(n));
        for(size_t i=0;i<n;++i){const auto& p=*seen[(start+i)%seen.size()];writePublicAuraIdentity(w,p);writePublicCast(w,p);}
        send(Message::PlayerCasts,peer.session,w,peer.address);
    }
    void receivePlayerCasts(Reader& r) {
        const auto tick=r.u32();const auto count=r.u8();
        if(!r.valid||!tick||!count||count>19||!newer(tick,playerCastSequence))return;
        std::vector<std::pair<uint64_t,PublicCast>> rows;rows.reserve(count);
        for(unsigned i=0;i<count;++i) {
            PublicCast c;const auto guid=r.u64();c.map=r.u32();c.instance=r.u32();c.revision=r.u32();c.phase=r.u32();
            LocalRealmPlayer d;if(!readPublicCast(r,d)||!guid||guid==self.guid||!c.phase)return;
            for(const auto& prior:rows)if(prior.first==guid)return;
            c.spell=d.castingSpellId;c.target=d.castTarget;c.remaining=d.castRemainingMs;c.total=d.castTotalMs;c.sequence=d.castSequence;
            c.pushback=d.castPushbackMs;c.status=d.castStatus;c.channel=d.castChanneling;c.castRevision=d.castRevision;
            c.lastSpell=d.lastCastSpellId;c.lastTarget=d.lastCastTarget;c.received=now;rows.emplace_back(guid,c);
        }
        if(!r.done())return;
        for(auto& [guid,c]:rows)publicCasts[guid]=c;
        playerCastSequence=tick;
        for(auto& p:players)projectPublicCast(p);
        lastSeen=now;
    }
    // A guest's copy of another character carries the cast its last PlayerCasts record says while that record is fresh; the
    // slot channel the network vitals also carry (as auraChannelSpell) then reads from the cast slot, as on the host.
    void projectPublicCast(LocalRealmPlayer& p) const {
        if(p.guid==self.guid||authoritative())return;
        const auto found=publicCasts.find(p.guid);
        const PublicCast* c=found!=publicCasts.end()?&found->second:nullptr;
        if(c&&(c->map!=p.mapId||c->instance!=p.instanceId||c->revision!=p.positionRevision||c->phase!=p.phaseMask||now-c->received>1.0))c=nullptr;
        p.castingSpellId=c?c->spell:0;p.castTarget=c?c->target:0;p.castRemainingMs=c?c->remaining:0;p.castTotalMs=c?c->total:0;
        p.castSequence=c?c->sequence:0;p.castPushbackMs=c?c->pushback:0;p.castStatus=c?c->status:LocalCastStatus::None;
        p.castChanneling=c&&c->channel;p.castRevision=c?c->castRevision:0;p.lastCastSpellId=c?c->lastSpell:0;p.lastCastTarget=c?c->lastTarget:0;
        if(p.castChanneling&&p.castingSpellId&&p.auraChannelSpell==p.castingSpellId){p.auraChannelSpell=0;p.auraChannelTarget=0;}
    }
    // P20 LAN267 WorldSession::HandleTextEmoteOpcode: a living character's text emote reaches every client around it as the
    // animation (Unit::HandleEmoteCommand's SMSG_EMOTE, or EMOTE_STATE_DANCE's UNIT_NPC_EMOTESTATE); "if (!IsAlive()) return".
    void recordPlayerEmote(const LocalRealmPlayer& player,uint32_t textEmote,uint64_t target) {
        if(player.dead||player.ghost||!player.health||!textEmote||textEmote>10000)return;
        if(!++emoteSerial)++emoteSerial;
        const LocalPlayerEmote e{emoteSerial,player.guid,player.mapId,player.instanceId,textEmote,target==player.guid?0u:target};
        emoteLog.push_back({e,now});while(emoteLog.size()>32)emoteLog.pop_front();
        if(player.guid!=self.guid&&emoteInbox.size()<64)emoteInbox.push_back(e);
    }
    void sendPlayerEmotes(Peer& peer) {
        while(!emoteLog.empty()&&now-emoteLog.front().at>2.0)emoteLog.pop_front();
        const auto* record=findSaved(peer.guid);if(!record||emoteLog.empty())return;
        Writer body;uint8_t n=0;
        for(const auto& e:emoteLog)if(n<MaxPlayerEmotesPerPacket&&e.emote.guid!=peer.guid&&e.emote.mapId==record->player.mapId&&
                                      e.emote.instanceId==record->player.instanceId){writePlayerEmote(body,e.emote);++n;}
        if(!n)return;
        Writer w;w.u8(n);w.bytes.insert(w.bytes.end(),body.bytes.begin(),body.bytes.end());
        send(Message::PlayerEmotes,peer.session,w,peer.address);
    }
    void receivePlayerEmotes(Reader& r) {
        const auto n=r.u8();if(!r.valid||!n||n>MaxPlayerEmotesPerPacket)return;
        std::vector<LocalPlayerEmote> rows(n);
        for(auto& e:rows)if(!readPlayerEmote(r,e))return;
        if(!r.done())return;
        for(const auto& e:rows) {
            if(emoteSerialSeen&&!newer(e.serial,emoteSerialSeen))continue;
            emoteSerialSeen=e.serial;
            if(e.guid!=self.guid&&e.mapId==self.mapId&&e.instanceId==self.instanceId&&emoteInbox.size()<64)emoteInbox.push_back(e);
        }
        lastSeen=now;
    }
    // P20 LAN267 WorldSession::HandleQuestPushResult: the answer goes to the character that shared the quest (the receiver's
    // divider), MSG_QUEST_PUSH_RESULT with the answering member's guid.
    void recordQuestPushResult(uint64_t sharer,uint64_t member,uint32_t quest,uint8_t message) {
        if(!sharer||!member||sharer==member||!quest)return;
        if(!++questPushSerial)++questPushSerial;
        const LocalQuestPushResult q{questPushSerial,sharer,member,quest,message};
        questPushLog.push_back({q,now});while(questPushLog.size()>32)questPushLog.pop_front();
        if(sharer==self.guid&&questPushInbox.size()<32)questPushInbox.push_back(q);
    }
    void sendQuestPushResults(Peer& peer) {
        while(!questPushLog.empty()&&now-questPushLog.front().at>2.0)questPushLog.pop_front();
        Writer body;uint8_t n=0;
        for(const auto& q:questPushLog)if(n<MaxQuestPushesPerPacket&&q.result.sharer==peer.guid){writeQuestPush(body,q.result);++n;}
        if(!n)return;
        Writer w;w.u8(n);w.bytes.insert(w.bytes.end(),body.bytes.begin(),body.bytes.end());
        send(Message::QuestPushResults,peer.session,w,peer.address);
    }
    void receiveQuestPushResults(Reader& r) {
        const auto n=r.u8();if(!r.valid||!n||n>MaxQuestPushesPerPacket)return;
        std::vector<LocalQuestPushResult> rows(n);
        for(auto& q:rows)if(!readQuestPush(r,q)||q.sharer!=self.guid)return;
        if(!r.done())return;
        for(const auto& q:rows) {
            if(questPushSerialSeen&&!newer(q.serial,questPushSerialSeen))continue;
            questPushSerialSeen=q.serial;if(questPushInbox.size()<32)questPushInbox.push_back(q);
        }
        lastSeen=now;
    }
    // P20 LAN267 WorldSession::HandleInspectOpcode: the inspected character in the viewer's map and phase within
    // INSPECT_DISTANCE (IsWithinDistInMap(player, 28, false): 2-D, the two object sizes added) and not a valid attack target;
    // CONFIG_TALENTS_INSPECTING is on by default, so Player::BuildPlayerTalentsInfoData follows.
    std::optional<LocalInspectView> inspectFor(const LocalRealmPlayer& viewer,uint64_t guid) const {
        const LocalRealmPlayer* target=guid==viewer.guid?&viewer:nullptr;
        if(!target)for(const auto& p:players)if(p.guid==guid){target=&p;break;}
        if(!target||target->mapId!=viewer.mapId||target->instanceId!=viewer.instanceId||!(target->phaseMask&viewer.phaseMask))return std::nullopt;
        constexpr float reach=28.f+2*0.389f; // INSPECT_DISTANCE + both DEFAULT_WORLD_OBJECT_SIZEs (WorldObject::_IsWithinDist)
        const float dx=target->x-viewer.x,dy=target->y-viewer.y;if(dx*dx+dy*dy>reach*reach)return std::nullopt;
        if(target->guid!=viewer.guid&&gameplay.playerCanAttack(viewer,*target))return std::nullopt;
        LocalInspectView v;v.guid=guid;v.unspentTalents=std::min(71u,localTalentPointsAvailable(*target));
        v.groupCount=uint8_t(std::clamp<unsigned>(target->talentGroupCount,1,2));v.activeGroup=uint8_t(std::min<unsigned>(target->activeTalentGroup,v.groupCount-1u));
        v.talents[v.activeGroup]=target->talents;v.glyphs[v.activeGroup]=target->glyphs;
        if(v.groupCount==2){v.talents[1-v.activeGroup]=target->inactiveTalents;v.glyphs[1-v.activeGroup]=target->inactiveGlyphs;}
        for(auto& group:v.talents){std::erase_if(group,[](const auto& t){return !t.first||!t.second||t.second>5;});if(group.size()>MaxInspectTalents)group.resize(MaxInspectTalents);}
        // MSG_INSPECT_HONOR_STATS: uint8(GetHonorPoints()), PLAYER_FIELD_KILLS (today low, yesterday high - Player::UpdateHonorFields
        // moves today's count up after one day and clears both after more), the lifetime kills. The authority keeps today's
        // count with its day only (4.887), so yesterday's is known while no kill of today replaced it; it keeps no honor-per-day
        // counters (PLAYER_FIELD_TODAY_CONTRIBUTION / _YESTERDAY_CONTRIBUTION), which stay zero here as on the host's own frame.
        const uint32_t day=uint32_t(std::time(nullptr)/86400);
        v.honorByte=uint8_t(target->honorPoints);v.lifetimeKills=target->lifetimeHonorableKills;
        if(target->honorKillDay==day)v.todayKills=target->todayHonorableKills;else if(target->honorKillDay+1==day)v.yesterdayKills=target->todayHonorableKills;
        // MSG_INSPECT_ARENA_TEAMS: ArenaTeam::Inspect for each slot's team the character is a member of.
        constexpr uint8_t sizes[3]={2,3,5};
        for(uint8_t slot=0;slot<3;++slot)if(const auto* team=arenaTeams.teamFor(guid,sizes[slot]))
            for(const auto& m:team->members)if(m.guid==guid){
                v.arenaTeams.push_back({slot,team->id,team->rating,team->seasonGames,team->seasonWins,m.seasonGames,m.personalRating});break;}
        return v;
    }
    void receiveInspectRequest(Peer& peer,Reader& r) {
        const auto request=r.u32();const auto guid=r.u64();
        if(!r.done()||!request||!guid)return;
        if(peer.lastInspect>=0&&now-peer.lastInspect<0.1)return; // bounded work; the guest retries
        const auto* record=findSaved(peer.guid);if(!record)return;
        peer.lastInspect=now;peer.lastSeen=now;
        const auto view=inspectFor(record->player,guid);
        Writer w;w.u32(request);w.u64(guid);w.u8(view?1:0);if(view)writeInspectView(w,*view);
        send(Message::InspectReply,peer.session,w,peer.address);
    }
    void receiveInspectReply(Reader& r) {
        const auto request=r.u32();const auto guid=r.u64();const auto allowed=r.u8();
        if(!r.valid||!inspectRequestGuid||request!=inspectRequestId||guid!=inspectRequestGuid||allowed>1)return;
        LocalInspectView v;if(allowed&&(!readInspectView(r,v)||v.guid!=guid))return;
        if(!r.done())return;
        inspectRequestGuid=0;
        if(allowed)inspectViews[guid]=std::move(v);else inspectViews.erase(guid);
        ++inspectViewRevision;lastSeen=now;
    }
    // P20 LAN267 UnitMovement. A character's view: the input flags its own client last reported with an accepted position
    // (the MSG_MOVE_* relays of WorldSession::HandleMovementOpcodes: direction, turn, pitch, walk, jump / fall, swim,
    // ascend / descend, fly), and what the authority decides - MOVEMENTFLAG_ROOT while a root or stun holds it (the
    // MSG_MOVE_ROOT / UNROOT HandleMoveRootAck relays), CAN_FLY with a flying mount where it may fly (flying is dropped
    // without it), FEATHER_FALL / HOVER / WATER_WALKING of its auras (HandleMoveFlagChangeOpcode's MSG_MOVE_FEATHER_FALL /
    // HOVER / WATER_WALK), and every speed (HandleForceSpeedChangeAck's MSG_MOVE_SET_*_SPEED with Unit::GetSpeed). A taxi
    // flight is the character's spline (SMSG_MONSTER_MOVE), a corpse moves not at all: both report nothing.
    LocalUnitMovement playerMovementView(const LocalRealmPlayer& p) const {
        LocalUnitMovement m;m.guid=p.guid;
        if(p.flight.active||(p.dead&&!p.ghost))return m;
        const auto& c=gameplay.content();
        float objectiveSpeed=0;uint8_t objectiveSlow=0;
        for(const auto& aura:localWsgAuraRows(p,wsgViewFor(p.guid),gameplay.wsgSpellMetadata(),true))
            if(const auto* source=localReviewedWsgSpellMetadata(gameplay.wsgSpellMetadata(),aura.spellId))
                for(const auto& effect:source->effects) {
                    if(effect.auraType==31)objectiveSpeed=std::max(objectiveSpeed,float(effect.amount));
                    if(effect.auraType==33)objectiveSlow=std::max(objectiveSlow,uint8_t(std::clamp(effect.amount,0,99)));
                }
        m.speeds=localPlayerMoveSpeeds(p,c,true,objectiveSpeed,objectiveSlow).speeds;
        uint32_t flags=p.moveFlags&kLocalMoveReportMask;
        const auto control=localPlayerControl(p,c);
        if(((control&3u)&&!(control&32u))||(control&64u))flags|=kLocalMoveRoot; // P4 64: possessed by a character
        if(p.mountCanFly)flags|=kLocalMoveCanFly;else flags&=~kLocalMoveFlying;
        const auto auras=localPlayerMovementAuras(p,c);
        if(auras&1u)flags|=kLocalMoveFeatherFall;
        if(auras&2u)flags|=kLocalMoveHover;
        if(auras&4u)flags|=kLocalMoveWaterWalking;
        if(flags&kLocalMoveFlying)flags&=~kLocalMoveSwimming;
        m.flags=flags;m.pitch=(flags&(kLocalMoveSwimming|kLocalMoveFlying))?std::clamp(p.movePitch,-1.57f,1.57f):0.f;
        m.jumpSerial=p.jumpSerial;
        return m;
    }
    // Every unit around the viewer whose state is not the default: the other characters on its map and instance, and the
    // creatures it sees within the presentation range (LocalGameplay::npcMovementView).
    std::vector<LocalUnitMovement> unitMovementFor(const LocalRealmPlayer& viewer) const {
        std::vector<LocalUnitMovement> out;
        const size_t limit=MaxUnitMovementPages*MaxUnitMovementsPerPage;
        for(const auto& p:players)if(p.guid!=viewer.guid&&p.mapId==viewer.mapId&&p.instanceId==viewer.instanceId&&out.size()<limit)
            if(auto m=playerMovementView(p);!m.isDefault())out.push_back(m);
        for(const auto& n:gameplay.npcs()) {
            if(out.size()>=limit)break;
            if(n.mapId!=viewer.mapId||n.instanceId!=viewer.instanceId)continue;
            const float dx=n.x-viewer.x,dy=n.y-viewer.y;
            if(dx*dx+dy*dy>float(UnitMovementRange*UnitMovementRange)||!gameplay.npcVisibleTo(viewer,n))continue;
            if(auto m=gameplay.npcMovementView(n);!m.isDefault())out.push_back(m);
        }
        return out;
    }
    void refreshOwnUnitMovement() {
        if(!authoritative()||(unitMovementRefreshed>=0&&now-unitMovementRefreshed<0.1))return;
        unitMovementRefreshed=now;
        std::unordered_map<uint64_t,LocalUnitMovement> next;
        for(auto& m:unitMovementFor(self))next.emplace(m.guid,m);
        if(next!=unitMovements){unitMovements=std::move(next);++unitMovementRevision;}
        unitMovementMap=self.mapId;unitMovementInstance=self.instanceId;unitMovementPosition=self.positionRevision;unitMovementReceived=now;
    }
    void sendUnitMovement(Peer& peer) {
        const auto* record=findSaved(peer.guid);if(!record)return;
        const auto& viewer=record->player;
        std::vector<Writer> bodies(1);std::vector<uint8_t> counts(1,0);
        for(const auto& m:unitMovementFor(viewer)) {
            Writer one;writeUnitMovement(one,m);
            if(bodies.back().bytes.size()+one.bytes.size()>UnitMovementPageBytes||counts.back()==MaxUnitMovementsPerPage) {
                if(bodies.size()==MaxUnitMovementPages)break;
                bodies.emplace_back();counts.push_back(0);
            }
            bodies.back().bytes.insert(bodies.back().bytes.end(),one.bytes.begin(),one.bytes.end());++counts.back();
        }
        if(!++unitMovementTick)++unitMovementTick;
        for(size_t i=0;i<bodies.size();++i) {
            Writer w;w.u32(unitMovementTick);w.u8(uint8_t(i));w.u8(uint8_t(bodies.size()));
            w.u32(viewer.mapId);w.u32(viewer.instanceId);w.u32(viewer.positionRevision);w.u8(counts[i]);
            w.bytes.insert(w.bytes.end(),bodies[i].bytes.begin(),bodies[i].bytes.end());
            send(Message::UnitMovement,peer.session,w,peer.address);
        }
    }
    // A guest commits a tick once every page arrived, for the place it stands now; a stale, replayed, foreign or malformed
    // page changes nothing.
    void receiveUnitMovement(Reader& r) {
        const auto tick=r.u32();const auto page=r.u8(),pages=r.u8();const auto map=r.u32(),instance=r.u32(),revision=r.u32();
        const auto count=r.u8();
        if(!r.valid||!tick||!pages||pages>MaxUnitMovementPages||page>=pages||count>MaxUnitMovementsPerPage)return;
        if(unitMovementSequence&&!newer(tick,unitMovementSequence))return;
        if(map!=self.mapId||instance!=self.instanceId||revision!=self.positionRevision)return;
        std::vector<LocalUnitMovement> rows;rows.reserve(count);
        for(unsigned i=0;i<count;++i){LocalUnitMovement m;if(!readUnitMovement(r,m)||m.guid==self.guid)return;rows.push_back(m);}
        if(!r.done())return;
        auto& a=unitMovementPending;
        if(a.tick!=tick) {
            if(a.tick&&!newer(tick,a.tick))return;
            a={};a.tick=tick;a.map=map;a.instance=instance;a.revision=revision;a.pages=pages;
        } else if(a.pages!=pages||a.map!=map||a.instance!=instance||a.revision!=revision||(a.received&(1u<<page)))return;
        a.received|=1u<<page;a.rows.insert(a.rows.end(),rows.begin(),rows.end());
        if(a.received!=(1u<<pages)-1u)return;
        std::unordered_map<uint64_t,LocalUnitMovement> next;
        for(const auto& m:a.rows)if(!next.emplace(m.guid,m).second){a={};return;}
        if(next!=unitMovements){unitMovements=std::move(next);++unitMovementRevision;}
        unitMovementSequence=tick;unitMovementMap=map;unitMovementInstance=instance;unitMovementPosition=revision;
        unitMovementReceived=now;a={};lastSeen=now;
    }
    // P20 LAN268 PlayerZones: SocialMgr::GetFriendInfo gives a friend's zone only while it is online and of the viewer's
    // team (WorldSession::HandleWhoOpcode lists the same team's zones); the host sends each guest those characters' zones.
    void sendPlayerZones(Peer& peer) {
        const auto* record=findSaved(peer.guid);if(!record)return;
        const auto team=localChatTeam(record->player.race);
        Writer body;uint8_t count=0;
        for(const auto& p:players)if(p.guid!=peer.guid&&p.zoneId&&localChatTeam(p.race)==team&&count<LocalRealm::MaxPlayers){body.u64(p.guid);body.u32(p.zoneId);++count;}
        if(!++playerZoneTick)++playerZoneTick;
        Writer w;w.u32(playerZoneTick);w.u8(count);w.bytes.insert(w.bytes.end(),body.bytes.begin(),body.bytes.end());
        send(Message::PlayerZones,peer.session,w,peer.address);
    }
    // A guest takes a newer tick whole: no row twice, never its own (its zone is its client's), a zone the realm accepts.
    void receivePlayerZones(Reader& r) {
        const auto tick=r.u32();const auto count=r.u8();
        if(!r.valid||!tick||count>LocalRealm::MaxPlayers||(playerZoneSequence&&!newer(tick,playerZoneSequence)))return;
        std::unordered_map<uint64_t,uint32_t> next;
        for(unsigned i=0;i<count;++i){const auto guid=r.u64();const auto zone=r.u32();
            if(!r.valid||!guid||guid==self.guid||!zone||zone>100000||!next.emplace(guid,zone).second)return;}
        if(!r.done())return;
        playerZones=std::move(next);playerZoneSequence=tick;lastSeen=now;
        for(auto& p:players)if(p.guid!=self.guid){const auto zone=playerZones.find(p.guid);p.zoneId=zone==playerZones.end()?0:zone->second;}
    }
    // P20 LAN268 ThreatLists. ThreatManager::SendThreatListToClients sends a creature's list to every client in range
    // (SendMessageToSet) whenever it changes, at most each THREAT_UPDATE_INTERVAL; SendRemoveToClients drops one entry and
    // SendClearAllThreatToClients the list. A viewer's view: every living creature it sees within the presentation range
    // that holds a list - the current victim (SMSG_HIGHEST_THREAT_UPDATE) and the entries, highest first. A removal or a
    // cleared list is the entry's or the record's absence in the next tick.
    static LocalNpcThreatList threatListOf(const LocalRealmNpc& n) {
        LocalNpcThreatList list;
        for(const auto& e:n.threat)if(e.guid&&list.entries.size()<kLocalMaxNpcThreat)list.entries.push_back(e);
        std::stable_sort(list.entries.begin(),list.entries.end(),[](const LocalNpcThreat& a,const LocalNpcThreat& b){return a.amount>b.amount;});
        if(std::any_of(list.entries.begin(),list.entries.end(),[&](const LocalNpcThreat& e){return e.guid==n.targetGuid;}))list.victim=n.targetGuid;
        return list;
    }
    std::vector<std::pair<uint64_t,LocalNpcThreatList>> threatListsFor(const LocalRealmPlayer& viewer) const {
        std::vector<std::pair<uint64_t,LocalNpcThreatList>> out;
        for(const auto& n:gameplay.npcs()) {
            if(n.dead||n.mapId!=viewer.mapId||n.instanceId!=viewer.instanceId)continue;
            const float dx=n.x-viewer.x,dy=n.y-viewer.y;
            if(dx*dx+dy*dy>float(UnitMovementRange*UnitMovementRange)||!gameplay.npcVisibleTo(viewer,n))continue;
            if(auto list=threatListOf(n);!list.entries.empty())out.emplace_back(n.guid,std::move(list));
        }
        return out;
    }
    void refreshOwnThreatLists() {
        if(!authoritative()||(threatListRefreshed>=0&&now-threatListRefreshed<0.1))return;
        threatListRefreshed=now;
        std::unordered_map<uint64_t,LocalNpcThreatList> next;
        for(auto& [npc,list]:threatListsFor(self))next.emplace(npc,std::move(list));
        if(next!=threatLists){threatLists=std::move(next);++threatListRevision;}
        threatListMap=self.mapId;threatListInstance=self.instanceId;threatListPosition=self.positionRevision;threatListReceived=now;
    }
    void sendThreatLists(Peer& peer) {
        const auto* record=findSaved(peer.guid);if(!record)return;
        const auto& viewer=record->player;
        std::vector<Writer> bodies(1);std::vector<uint8_t> counts(1,0);
        bool full=false;
        for(const auto& [npc,list]:threatListsFor(viewer)) {
            const auto keptBodies=bodies;const auto keptCounts=counts;
            for(size_t at=0;at<list.entries.size()&&!full;) {
                if(bodies.back().bytes.size()+ThreatRecordBytes+ThreatEntryBytes>ThreatListPageBytes||counts.back()==MaxThreatRecordsPerPage) {
                    if(bodies.size()==MaxThreatListPages){full=true;break;}
                    bodies.emplace_back();counts.push_back(0);
                }
                auto& w=bodies.back();
                const size_t n=std::min({(ThreatListPageBytes-w.bytes.size()-ThreatRecordBytes)/ThreatEntryBytes,list.entries.size()-at,size_t(255)});
                w.u64(npc);w.u64(list.victim);w.u8(uint8_t(n));
                for(size_t i=at;i<at+n;++i){w.u64(list.entries[i].guid);w.u64(list.entries[i].amount);}
                at+=n;++counts.back();
            }
            if(full){bodies=keptBodies;counts=keptCounts;break;} // a list is never cut short: what did not fit is not sent
        }
        if(!++threatListTick)++threatListTick;
        for(size_t i=0;i<bodies.size();++i) {
            Writer w;w.u32(threatListTick);w.u8(uint8_t(i));w.u8(uint8_t(bodies.size()));
            w.u32(viewer.mapId);w.u32(viewer.instanceId);w.u32(viewer.positionRevision);w.u8(counts[i]);
            w.bytes.insert(w.bytes.end(),bodies[i].bytes.begin(),bodies[i].bytes.end());
            send(Message::ThreatLists,peer.session,w,peer.address);
        }
    }
    // A guest commits a tick once every page arrived, for the place it stands now: a creature's records joined in page
    // order, contiguous, agreeing on one victim that is on the list (or none), no entry twice, at most kLocalMaxNpcThreat
    // entries. A stale, replayed, foreign or malformed page changes nothing.
    void receiveThreatLists(Reader& r) {
        const auto tick=r.u32();const auto page=r.u8(),pages=r.u8();const auto map=r.u32(),instance=r.u32(),revision=r.u32();
        const auto count=r.u8();
        if(!r.valid||!tick||!pages||pages>MaxThreatListPages||page>=pages||count>MaxThreatRecordsPerPage)return;
        if(threatListSequence&&!newer(tick,threatListSequence))return;
        if(map!=self.mapId||instance!=self.instanceId||revision!=self.positionRevision)return;
        std::vector<ThreatListPiece> rows;rows.reserve(count);
        for(unsigned i=0;i<count;++i) {
            ThreatListPiece row;row.page=page;row.npc=r.u64();row.list.victim=r.u64();const auto n=r.u8();
            if(!r.valid||!row.npc||!n||row.npc==self.guid)return;
            for(unsigned k=0;k<n;++k){LocalNpcThreat e;e.guid=r.u64();e.amount=r.u64();if(!r.valid||!e.guid||e.guid==row.npc)return;row.list.entries.push_back(e);}
            rows.push_back(std::move(row));
        }
        if(!r.done())return;
        auto& a=threatListPending;
        if(a.tick!=tick) {
            if(a.tick&&!newer(tick,a.tick))return;
            a={};a.tick=tick;a.map=map;a.instance=instance;a.revision=revision;a.pages=pages;
        } else if(a.pages!=pages||a.map!=map||a.instance!=instance||a.revision!=revision||(a.received&(1u<<page)))return;
        a.received|=1u<<page;
        for(auto& row:rows)a.rows.push_back(std::move(row));
        if(a.received!=(1u<<pages)-1u)return;
        std::stable_sort(a.rows.begin(),a.rows.end(),[](const ThreatListPiece& x,const ThreatListPiece& y){return x.page<y.page;});
        std::unordered_map<uint64_t,LocalNpcThreatList> next;uint64_t last=0;
        for(const auto& piece:a.rows) {
            auto [it,fresh]=next.try_emplace(piece.npc);
            if(!fresh&&(piece.npc!=last||it->second.victim!=piece.list.victim)){a={};return;}
            it->second.victim=piece.list.victim;
            it->second.entries.insert(it->second.entries.end(),piece.list.entries.begin(),piece.list.entries.end());
            if(it->second.entries.size()>kLocalMaxNpcThreat){a={};return;}
            last=piece.npc;
        }
        for(const auto& [npc,list]:next) {
            std::vector<uint64_t> guids;for(const auto& e:list.entries)guids.push_back(e.guid);
            std::sort(guids.begin(),guids.end());
            if(std::adjacent_find(guids.begin(),guids.end())!=guids.end()||
               (list.victim&&!std::binary_search(guids.begin(),guids.end(),list.victim))){a={};return;}
        }
        if(next!=threatLists){threatLists=std::move(next);++threatListRevision;}
        threatListSequence=tick;threatListMap=map;threatListInstance=instance;threatListPosition=revision;
        threatListReceived=now;a={};lastSeen=now;
    }
    // P20 LAN268 CombatLogs (local_combat_log_relay.hpp). The rows of the authority's combat history a viewer's client
    // receives: a log kind, on its map and instance, the striking or the struck unit within the visibility distance of
    // the place (a creature it can see), and not what its own melee views carry (LocalGameplay's meleeViews rule: the
    // viewer, its vehicle or the owner of the summon is source, target or reflector of a melee-view kind).
    std::vector<LocalCombatLogRow> combatLogRowsFor(const LocalRealmPlayer& viewer,const std::vector<LocalCombatEvent>& events,uint64_t after) const {
        std::vector<const LocalCombatEvent*> fresh;
        for(const auto& e:events)if(e.sequence>after&&((e.target&&localCombatLogKind(e.kind))||(localCastRowKind(e.kind)&&!e.actorIsPlayer&&e.source&&e.spell))&&
                                    e.mapId==viewer.mapId&&e.instanceId==viewer.instanceId)fresh.push_back(&e);
        std::vector<LocalCombatLogRow> out;
        if(fresh.empty())return out;
        struct Where { bool known=false; float x=0,y=0,z=0; uint64_t owner=0; uint8_t power=0; };
        std::unordered_map<uint64_t,Where> units;
        for(const auto* e:fresh){units.try_emplace(e->source);units.try_emplace(e->target);if(e->reflectionSource)units.try_emplace(e->reflectionSource);}
        const auto same=[&](uint32_t map,uint32_t instance){return map==viewer.mapId&&instance==viewer.instanceId;};
        for(const auto& n:gameplay.npcs())if(const auto it=units.find(n.guid);it!=units.end()&&same(n.mapId,n.instanceId)&&gameplay.npcVisibleTo(viewer,n)) {
            // P20 LAN272 a vehicle hull's power is its kit's (POWER_ENERGY 3 for an energy kit: a hull's energize log names it).
            const auto* kit=n.vehicleId?gameplay.content().vehicleKitFor(n.vehicleId,localVehicleBarEntry(n)):nullptr;
            it->second={true,n.x,n.y,n.z,0,uint8_t(kit&&kit->powerType==LocalVehiclePowerType::Energy?3:0)};
        }
        for(const auto& v:gameplay.pets())if(const auto it=units.find(v.guid);it!=units.end()&&same(v.mapId,v.instanceId))it->second={true,v.x,v.y,v.z,v.ownerGuid,0};
        for(const auto& p:players)if(const auto it=units.find(p.guid);it!=units.end()&&same(p.mapId,p.instanceId))it->second={true,p.x,p.y,p.z,0,uint8_t(p.resourceType)};
        const float range=localCombatLogRange(viewer.mapId,viewer.instanceId);
        const auto near=[&](uint64_t guid){const auto it=units.find(guid);if(!guid||it==units.end()||!it->second.known)return false;
            const float dx=it->second.x-viewer.x,dy=it->second.y-viewer.y,dz=it->second.z-viewer.z;return dx*dx+dy*dy+dz*dz<=range*range;};
        const auto ownerOf=[&](uint64_t guid)->uint64_t{const auto it=units.find(guid);return it==units.end()?0:it->second.owner;};
        std::unordered_set<uint64_t> creatures; // P20 LAN272 a cast row's source must be a creature of the viewer's place
        for(const auto& n:gameplay.npcs())if(units.count(n.guid)&&same(n.mapId,n.instanceId))creatures.insert(n.guid);
        for(const auto* e:fresh) {
            if(localCastRowKind(e->kind)) {
                if(!creatures.count(e->source)||!near(e->source))continue;
                LocalCombatLogRow row;row.sequence=e->sequence;row.kind=e->kind;row.source=e->source;row.target=e->target?e->target:e->source;row.spell=e->spell;
                if(validLocalCombatLogRow(row,viewer.guid))out.push_back(row);
                continue;
            }
            bool viewKind=localMeleeViewKind(e->kind);
            if(!viewKind&&e->kind==LocalCombatEventKind::ProcDamage&&e->auraSpell)if(const auto* s=gameplay.content().spell(e->auraSpell))viewKind=s->procCanCrit;
            if(viewKind) {
                const uint64_t petViewer=ownerOf(e->source)?ownerOf(e->source):ownerOf(e->target);
                if(viewer.guid==e->source||viewer.guid==e->target||viewer.guid==e->reflectionSource||viewer.guid==petViewer||
                   (viewer.vehicleGuid&&(viewer.vehicleGuid==e->source||viewer.vehicleGuid==e->target)))continue;
            }
            if(!near(e->source)&&!near(e->target)&&!near(e->reflectionSource))continue;
            LocalCombatLogRow row;row.sequence=e->sequence;row.kind=e->kind;row.source=e->reflectionSource?e->reflectionSource:e->source;row.target=e->target;
            row.spell=e->spell;row.amount=e->effective;row.absorbed=e->absorbed;row.resisted=e->resisted;row.blocked=e->blocked;
            row.outcome=e->reflectionSource?LocalMeleeOutcome::Reflect:e->outcome;row.flags=uint8_t((e->offHand?kLocalCombatLogOffHand:0)|(e->killed?kLocalCombatLogKilled:0));
            // Unit::SendEnergizeSpellLog's power: mana for a mana restore, else the receiving character's active power.
            if(e->kind==LocalCombatEventKind::ProcPower){const auto it=units.find(e->target);row.powerType=it==units.end()?0:it->second.power;}
            if(validLocalCombatLogRow(row,viewer.guid))out.push_back(row);
        }
        return out;
    }
    void refreshOwnCombatLogs() {
        if(!authoritative())return;
        // Per frame: nothing new (or empty) returns before copying the 128-row window; the checks below give the same.
        if(const uint64_t latest=gameplay.latestCombatEventSequence();!latest||latest==combatLogLatest)return;
        const auto events=gameplay.combatEvents();if(events.empty())return;
        if(events.back().sequence<combatLogLatest)combatLogLatest=0; // a new history (useContent)
        if(events.back().sequence==combatLogLatest)return;
        for(auto& row:combatLogRowsFor(self,events,combatLogLatest))combatLogInbox.push_back(row);
        combatLogLatest=events.back().sequence;
        if(combatLogInbox.size()>256)combatLogInbox.erase(combatLogInbox.begin(),combatLogInbox.end()-256);
    }
    void sendCombatLogs(Peer& peer){sendCombatLogs(peer,gameplay.combatEvents());}
    void sendCombatLogs(Peer& peer,const std::vector<LocalCombatEvent>& events) {
        const auto* record=findSaved(peer.guid);if(!record||events.empty())return;
        const auto& viewer=record->player;
        if(events.back().sequence<peer.combatLogSent)peer.combatLogSent=peer.combatLogPrevious=0;
        auto rows=combatLogRowsFor(viewer,events,peer.combatLogPrevious);
        peer.combatLogPrevious=peer.combatLogSent;peer.combatLogSent=events.back().sequence;
        if(rows.size()>MaxCombatLogRowsPerSend)rows.erase(rows.begin(),rows.end()-MaxCombatLogRowsPerSend);
        for(size_t at=0;at<rows.size();at+=MaxCombatLogRowsPerPacket) {
            const size_t n=std::min(MaxCombatLogRowsPerPacket,rows.size()-at);
            Writer w;w.u32(viewer.mapId);w.u32(viewer.instanceId);w.u32(viewer.positionRevision);w.u8(uint8_t(n));
            for(size_t i=at;i<at+n;++i)writeCombatLogRow(w,rows[i]);
            send(Message::CombatLogs,peer.session,w,peer.address);
        }
    }
    // A guest takes the rows of a page sent for the place it stands now, rising in sequence, each valid; it presents the
    // ones newer than any it took (each row arrives twice). A stale, foreign or malformed page changes nothing.
    void receiveCombatLogs(Reader& r) {
        const auto map=r.u32(),instance=r.u32(),revision=r.u32();const auto count=r.u8();
        if(!r.valid||!count||count>MaxCombatLogRowsPerPacket||map!=self.mapId||instance!=self.instanceId||revision!=self.positionRevision)return;
        std::vector<LocalCombatLogRow> rows;uint64_t last=0;
        for(unsigned i=0;i<count;++i){LocalCombatLogRow row;if(!readCombatLogRow(r,row,self.guid)||row.sequence<=last)return;last=row.sequence;rows.push_back(row);}
        if(!r.done())return;
        for(const auto& row:rows)if(row.sequence>combatLogLatest){combatLogInbox.push_back(row);combatLogLatest=row.sequence;}
        if(combatLogInbox.size()>256)combatLogInbox.erase(combatLogInbox.begin(),combatLogInbox.end()-256);
        lastSeen=now;
    }
    // P20 LAN268 UnitNotices. A viewer receives the notices addressed to its character, and of the broadcast ones those of
    // another unit within the visibility distance: SMSG_BREAK_TARGET (SendMessageToSet without the unit) to everyone,
    // SMSG_CLEAR_TARGET (MessageDistDelivererToHostile, the distance plus VISIBILITY_COMPENSATION) to its enemies.
    std::vector<LocalUnitNotice> noticesFor(const LocalRealmPlayer& viewer,const std::vector<LocalUnitNotice>& notices,uint64_t after) const {
        std::vector<LocalUnitNotice> out;
        for(const auto& n:notices) {
            if(n.sequence<=after||!validLocalUnitNotice(n)||n.mapId!=viewer.mapId||n.instanceId!=viewer.instanceId)continue;
            if(n.recipient){if(n.recipient==viewer.guid)out.push_back(n);continue;}
            if(n.subject==viewer.guid&&!localNoticeReachesSubject(n.kind))continue; // SendEnchantmentLog, the dispel logs: SendMessageToSet(self too)
            const float range=localCombatLogRange(n.mapId,n.instanceId)+(n.kind==kLocalNoticeClearTarget?kLocalVisibilityCompensation:0.f);
            const float dx=n.x-viewer.x,dy=n.y-viewer.y,dz=n.z-viewer.z;
            if(dx*dx+dy*dy+dz*dz>range*range)continue;
            if(n.kind==kLocalNoticeClearTarget) {
                const auto subject=std::find_if(players.begin(),players.end(),[&](const LocalRealmPlayer& p){return p.guid==n.subject;});
                if(subject==players.end()||(localChatTeam(subject->race)==localChatTeam(viewer.race)&&!gameplay.playerCanAttack(viewer,*subject)))continue;
            }
            out.push_back(n);
        }
        return out;
    }
    void refreshOwnNotices() {
        if(!authoritative())return;
        if(const uint64_t latest=gameplay.latestUnitNoticeSequence();!latest||latest==noticeLatest)return; // as refreshOwnCombatLogs
        const auto notices=gameplay.unitNotices();if(notices.empty())return;
        if(notices.back().sequence<noticeLatest)noticeLatest=0;
        if(notices.back().sequence==noticeLatest)return;
        for(auto& n:noticesFor(self,notices,noticeLatest))noticeInbox.push_back(n);
        noticeLatest=notices.back().sequence;
        if(noticeInbox.size()>64)noticeInbox.erase(noticeInbox.begin(),noticeInbox.end()-64);
    }
    void sendUnitNotices(Peer& peer){sendUnitNotices(peer,gameplay.unitNotices());}
    void sendUnitNotices(Peer& peer,const std::vector<LocalUnitNotice>& notices) {
        const auto* record=findSaved(peer.guid);if(!record||notices.empty())return;
        const auto& viewer=record->player;
        if(notices.back().sequence<peer.noticeSent)peer.noticeSent=peer.noticePrevious=0;
        auto rows=noticesFor(viewer,notices,peer.noticePrevious);
        peer.noticePrevious=peer.noticeSent;peer.noticeSent=notices.back().sequence;
        if(rows.empty())return;
        if(rows.size()>MaxUnitNoticesPerPacket)rows.erase(rows.begin(),rows.end()-MaxUnitNoticesPerPacket);
        Writer w;w.u32(viewer.mapId);w.u32(viewer.instanceId);w.u32(viewer.positionRevision);w.u8(uint8_t(rows.size()));
        for(const auto& n:rows){w.u64(n.sequence);w.u8(n.kind);w.u64(n.subject);w.u64(n.caster);w.u32(n.item);w.u32(n.enchant);}
        send(Message::UnitNotices,peer.session,w,peer.address);
    }
    // A guest takes a page for the place it stands now: rising sequences, a known kind, an addressed notice naming its own
    // character and a broadcast one another unit; it presents the ones newer than any it took.
    void receiveUnitNotices(Reader& r) {
        const auto map=r.u32(),instance=r.u32(),revision=r.u32();const auto count=r.u8();
        if(!r.valid||!count||count>MaxUnitNoticesPerPacket||map!=self.mapId||instance!=self.instanceId||revision!=self.positionRevision)return;
        std::vector<LocalUnitNotice> rows;uint64_t last=0;
        for(unsigned i=0;i<count;++i) {
            LocalUnitNotice n;n.sequence=r.u64();n.kind=r.u8();n.subject=r.u64();n.caster=r.u64();n.item=r.u32();n.enchant=r.u32();
            n.mapId=map;n.instanceId=instance;
            const bool broadcast=localBroadcastNotice(n.kind);
            n.recipient=broadcast?0:self.guid;
            if(!r.valid||n.sequence<=last||!validLocalUnitNotice(n)||
               (broadcast?(!localNoticeReachesSubject(n.kind)&&n.subject==self.guid):
                          n.kind==kLocalNoticeEncounterUnit?false: // LAN272 its unit or the character, as validLocalUnitNotice decides
                          localUnitSubjectNotice(n.kind)?n.subject==self.guid:n.subject!=self.guid))return; // LAN269 a group loot list: the corpse
            last=n.sequence;rows.push_back(n);
        }
        if(!r.done())return;
        for(const auto& n:rows)if(n.sequence>noticeLatest){noticeInbox.push_back(n);noticeLatest=n.sequence;}
        if(noticeInbox.size()>64)noticeInbox.erase(noticeInbox.begin(),noticeInbox.end()-64);
        lastSeen=now;
    }
    double lastInspectSend=-1;
    void retryInspectRequest() {
        if(!inspectRequestGuid||state!=LocalRealmState::Connected)return;
        if(now-inspectRequestAt>2.0){inspectRequestGuid=0;return;}
        if(lastInspectSend>=0&&now-lastInspectSend<0.5)return;
        Writer w;w.u32(inspectRequestId);w.u64(inspectRequestGuid);lastInspectSend=now;send(Message::InspectRequest,session,w,host);
    }
    // P20 LAN267 WorldSession::HandleQueryInspectAchievements: the inspect's gate (same map, INSPECT_DISTANCE, not a valid
    // attack target), then AchievementMgr::SendRespondInspectAchievements's lists - in ProgressChunkBytes pages.
    std::optional<LocalInspectAchievements> inspectAchievementsFor(const LocalRealmPlayer& viewer,uint64_t guid) const {
        if(!inspectFor(viewer,guid))return std::nullopt;
        const LocalRealmPlayer* target=guid==viewer.guid?&viewer:nullptr;
        if(!target)for(const auto& p:players)if(p.guid==guid){target=&p;break;}
        if(!target)return std::nullopt;
        for(const auto& record:saved)if(record.player.guid==guid){target=&record.player;break;} // the authority's lists, not a roster copy
        return LocalInspectAchievements{guid,target->achievementsEarned,target->achievementProgress};
    }
    void receiveInspectAchievementsRequest(Peer& peer,Reader& r) {
        const auto request=r.u32();const auto guid=r.u64();
        if(!r.done()||!request||!guid)return;
        if(peer.lastInspectAchievements>=0&&now-peer.lastInspectAchievements<0.1)return;
        const auto* record=findSaved(peer.guid);if(!record)return;
        peer.lastInspectAchievements=now;peer.lastSeen=now;
        const auto view=inspectAchievementsFor(record->player,guid);
        Writer body;if(view){LocalRealmPlayer lists;lists.achievementsEarned=view->earned;lists.achievementProgress=view->progress;writeAchievements(body,lists);}
        const size_t parts=std::max<size_t>(1,(body.bytes.size()+ProgressChunkBytes-1)/ProgressChunkBytes);
        if(parts>255)return;
        for(size_t part=0;part<parts;++part) {
            const size_t begin=part*ProgressChunkBytes,length=std::min(ProgressChunkBytes,body.bytes.size()-std::min(body.bytes.size(),begin));
            Writer w;w.u32(request);w.u64(guid);w.u8(view?1:0);w.u8(uint8_t(part));w.u8(uint8_t(parts));w.u32(uint32_t(body.bytes.size()));w.u16(uint16_t(length));
            w.bytes.insert(w.bytes.end(),body.bytes.begin()+ptrdiff_t(begin),body.bytes.begin()+ptrdiff_t(begin+length));
            send(Message::InspectAchievementsReply,peer.session,w,peer.address);
        }
    }
    void receiveInspectAchievementsReply(Reader& r) {
        const auto request=r.u32();const auto guid=r.u64();const auto allowed=r.u8();const auto part=r.u8(),parts=r.u8();
        const auto total=r.u32();const auto length=r.u16();
        if(!r.valid||!inspectAchievementGuid||request!=inspectAchievementRequestId||guid!=inspectAchievementGuid||allowed>1||!parts||part>=parts||
           total>size_t(255)*ProgressChunkBytes||parts!=std::max<size_t>(1,(total+ProgressChunkBytes-1)/ProgressChunkBytes)||(!allowed&&total)||
           length!=std::min<size_t>(ProgressChunkBytes,total-std::min<size_t>(total,size_t(part)*ProgressChunkBytes))||r.size-r.offset!=length)return;
        if(inspectAchievementBytes.size()!=total||inspectAchievementParts.size()!=parts){inspectAchievementBytes.assign(total,0);inspectAchievementParts.assign(parts,false);}
        std::copy(r.data+r.offset,r.data+r.size,inspectAchievementBytes.begin()+ptrdiff_t(size_t(part)*ProgressChunkBytes));inspectAchievementParts[part]=true;
        if(!std::all_of(inspectAchievementParts.begin(),inspectAchievementParts.end(),[](bool b){return b;}))return;
        LocalInspectAchievements view;view.guid=guid;
        if(allowed) {
            Reader whole(inspectAchievementBytes.data(),inspectAchievementBytes.size());LocalRealmPlayer lists;
            if(!readAchievements(whole,lists)||!whole.valid||!whole.done()){inspectAchievementBytes.clear();inspectAchievementParts.clear();return;}
            view.earned=std::move(lists.achievementsEarned);view.progress=std::move(lists.achievementProgress);
        }
        inspectAchievementBytes.clear();inspectAchievementParts.clear();inspectAchievementGuid=0;
        if(allowed)inspectAchievementViews[guid]=std::move(view);else inspectAchievementViews.erase(guid);
        ++inspectAchievementRevision;lastSeen=now;
    }
    void retryInspectAchievementsRequest() {
        if(!inspectAchievementGuid||state!=LocalRealmState::Connected)return;
        if(now-inspectAchievementAt>3.0){inspectAchievementGuid=0;return;}
        if(lastInspectAchievementSend>=0&&now-lastInspectAchievementSend<0.5)return;
        Writer w;w.u32(inspectAchievementRequestId);w.u64(inspectAchievementGuid);lastInspectAchievementSend=now;
        send(Message::InspectAchievementsRequest,session,w,host);
    }
    static LocalPartyMember partyMember(const LocalRealmPlayer& p) {
        return {p.guid,p.name,p.mapId,p.instanceId,p.health,p.maxHealth,p.mana,p.maxMana,
            p.x,p.y,p.z,p.race,p.classId,p.level,uint8_t(p.resourceType),p.dead};
    }
    LocalPartyView partyViewFor(uint64_t guid) const {
        LocalPartyView view;
        if (const auto* party=partyDirector.party(guid)) {
            view.partyId=party->id;
            for (size_t i=0;i<party->members.size();++i) if (const auto* p=partyPlayer(party->members[i])) {
                auto m=partyMember(*p);m.subgroup=i<party->subgroups.size()?party->subgroups[i]:0;m.flags=uint8_t((party->assistant(m.guid)?1:0)|(party->mainTank==m.guid?2:0)|(party->mainAssist==m.guid?4:0)); // 4.987
                view.members.push_back(std::move(m)); // 4.866
            }
            view.raid=party->raid;
            if (const auto icons=partyIcons.find(party->id); icons!=partyIcons.end()) view.icons=icons->second;
            view.lootMethod=party->lootMethod;view.lootThreshold=party->lootThreshold; // 4.862
            view.lootMaster=party->lootMethod==2?party->masterLooter:0; // 4.1492
        }
        if (const auto* invite=partyDirector.invitation(guid)) if (const auto* inviter=realPlayer(invite->from)) {
            view.inviteId=invite->id;view.inviter=invite->from;view.inviterName=inviter->name;
        }
        return view;
    }
    void commitParty(LocalPartyView view) {
        if (view==localParty) return;
        bool roster=view.partyId!=localParty.partyId || view.members.size()!=localParty.members.size();
        if (!roster) for(size_t i=0;i<view.members.size();++i)
            if(view.members[i].guid!=localParty.members[i].guid){roster=true;break;}
        if(roster)++partyRosterRevision;
        localParty=std::move(view);++partyRevision;
    }
    void syncParty(bool force=false) {
        if(!authoritative() || (!force && now-lastPartyRefresh<0.2))return;
        lastPartyRefresh=now;partyDirector.prune(now,partyActors());
        gameplay.setPartyMembership(partyDirector.parties());commitParty(partyViewFor(self.guid));
    }
    std::vector<LocalArenaTeamActor> arenaTeamActors() const {
        std::vector<LocalArenaTeamActor> actors;actors.reserve(peers.size()+1);
        if(self.guid)actors.push_back({self.guid});
        for(const auto& peer:peers)if(!peer.loading&&realPlayer(peer.guid))actors.push_back({peer.guid});
        return actors;
    }
    LocalArenaTeamView arenaTeamViewFor(uint64_t guid) const {
        LocalArenaTeamView view;view.owner=guid;
        for(const uint8_t type:{uint8_t(2),uint8_t(3),uint8_t(5)})
            if(const auto* team=arenaTeams.teamFor(guid,type))view.teams.push_back(*team);
        for(const auto& invite:arenaTeamDirector.invitations())if(invite.to==guid) {
            const auto* inviter=realPlayer(invite.from);if(!inviter)continue;
            view.invitations.push_back({invite.id,invite.teamId,invite.from,invite.type,inviter->name});
        }
        return view;
    }
    void commitArenaTeamView(LocalArenaTeamView view) {
        if(view==localArenaTeamView)return;
        localArenaTeamView=std::move(view);++arenaTeamRevision;
        if(localArenaTeamRosterView.teamId&&localArenaTeamRosterView.owner==localArenaTeamView.owner) {
            const auto current=std::find_if(localArenaTeamView.teams.begin(),localArenaTeamView.teams.end(),
                [&](const auto& team){return team.id==localArenaTeamRosterView.teamId;});
            bool sameRoster=current!=localArenaTeamView.teams.end()&&current->members.size()==localArenaTeamRosterView.members.size();
            if(sameRoster)for(size_t i=0;i<current->members.size();++i)
                if(current->members[i].guid!=localArenaTeamRosterView.members[i].guid){sameRoster=false;break;}
            if(authoritative()&&localArenaTeamRosterView.owner==self.guid) {
                auto refreshed=arenaTeamRosterViewFor(localArenaTeamRosterView.owner,localArenaTeamRosterView.teamId);
                if(!validLocalArenaTeamRosterView(refreshed,self.guid))refreshed={self.guid,0,{}};
                commitArenaTeamRoster(std::move(refreshed));
            } else if(!sameRoster)commitArenaTeamRoster({localArenaTeamView.owner,0,{}});
        }
    }
    void syncArenaTeams(bool force=false) {
        if(!authoritative()||(!force&&now-lastArenaTeamRefresh<0.2))return;
        lastArenaTeamRefresh=now;arenaTeamDirector.prune(arenaTeams,now,arenaTeamActors());
        commitArenaTeamView(arenaTeamViewFor(self.guid));
    }
    bool arenaTeamHasUnsettledResult(uint32_t teamId) const {
        if(!teamId)return false;
        for(const auto& result:arenaResultJournal)
            if(result.rated&&!result.settled&&
               (result.teamIds[0]==teamId||result.teamIds[1]==teamId))return true;
        return false;
    }
    bool arenaTeamHasRatedActivity(uint32_t teamId) const {
        if(!teamId)return false;
        for(const auto& queue:battlegroundDirector.queues())
            if(queue.key.rated&&queue.arenaTeam==teamId)return true;
        for(const auto& match:battlegroundDirector.matches())if(match.key.rated)
            for(const auto& group:match.groups)if(group.arenaTeam==teamId)return true;
        // Match instances expire before durable settlement necessarily succeeds.
        // Keep the roster available to an outstanding result even after that
        // presentation lease has ended; otherwise removing a member can make
        // the captured result permanently impossible to settle.
        return arenaTeamHasUnsettledResult(teamId);
    }
    bool executeArenaTeam(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        const auto action=cmd.action;
        const bool recognized=action>=LocalAction::ArenaTeamCreate&&action<=LocalAction::ArenaTeamDisband;
        if(!recognized)return false;
        LocalArenaTeamRequest request;
        request.action=LocalArenaTeamAction(uint8_t(action)-uint8_t(LocalAction::ArenaTeamCreate));
        if(cmd.bid||cmd.buyout||cmd.durationMinutes||cmd.serviceNpcGuid||cmd.bankSourceCount||cmd.bankDestinationCount||
           !cmd.mailRecipient.empty()||!cmd.mailSubject.empty()||!cmd.mailBody.empty()||!cmd.mailAttachments.empty()) {
            result="Invalid Arena team command";return false;
        }
        // no opcode founds an arena team without a charter: a team is created by turning in a signed arena
        // charter (HandleTurnInPetitionOpcode).
        if(action==LocalAction::ArenaTeamCreate)return result="Arena teams are founded with a signed arena team charter",false;
        {
            if(!cmd.arenaTeamName.empty())return result="Unexpected Arena team name",false;
            switch(action) {
            case LocalAction::ArenaTeamInvite:request.teamId=cmd.id;request.target=cmd.target;break;
            case LocalAction::ArenaTeamAccept:case LocalAction::ArenaTeamDecline:
                if(cmd.target){result="Invalid Arena invitation response";return false;}request.inviteId=cmd.id;break;
            case LocalAction::ArenaTeamLeave:case LocalAction::ArenaTeamDisband:
                if(cmd.target){result="Invalid Arena team command target";return false;}request.teamId=cmd.id;break;
            case LocalAction::ArenaTeamRemove:case LocalAction::ArenaTeamPromote:
                request.teamId=cmd.id;request.target=cmd.target;break;
            default:return result="Invalid Arena team command",false;
            }
        }
        uint32_t affectedTeam=request.teamId;
        if(request.action==LocalArenaTeamAction::Accept) {
            const auto invite=std::find_if(arenaTeamDirector.invitations().begin(),arenaTeamDirector.invitations().end(),
                [&](const auto& row){return row.id==request.inviteId&&row.to==player.guid;});
            if(invite!=arenaTeamDirector.invitations().end())affectedTeam=invite->teamId;
        }
        const bool mutatesMembership=request.action==LocalArenaTeamAction::Invite||
            request.action==LocalArenaTeamAction::Accept||request.action==LocalArenaTeamAction::Leave||
            request.action==LocalArenaTeamAction::Remove||request.action==LocalArenaTeamAction::Promote||
            request.action==LocalArenaTeamAction::Disband;
        if(mutatesMembership&&arenaTeamHasRatedActivity(affectedTeam)) {
            result="Arena team roster is locked while a rated queue, match or unsettled result is active";return false;
        }
        const auto beforeTeams=arenaTeams;const auto beforeDirector=arenaTeamDirector;
        const bool ok=arenaTeamDirector.execute(arenaTeams,request,player.guid,now,arenaTeamActors(),result);
        if(!ok)return false;
        const bool persistent=request.action==LocalArenaTeamAction::Create||request.action==LocalArenaTeamAction::Accept||
            request.action==LocalArenaTeamAction::Leave||request.action==LocalArenaTeamAction::Remove||
            request.action==LocalArenaTeamAction::Promote||request.action==LocalArenaTeamAction::Disband;
        if(persistent&&!saveRealm()) {
            arenaTeams=beforeTeams;arenaTeamDirector=beforeDirector;
            result="Arena team change was not saved; the previous roster was restored";return false;
        }
        dirty=dirty||persistent;syncArenaTeams(true);
        LOG_INFO("[LOCAL_ARENA_TEAM] player=",player.guid," action=",unsigned(request.action)," team=",request.teamId,
            " target=",request.target," invite=",request.inviteId," ok=1 result=",result);
        return true;
    }
    bool processArenaWeeklyReset(uint32_t period) {
        if(!authoritative()||!period||now<arenaWeekRetryAfter)return false;
        if(!arenaWeekPeriod) {
            // Save62 and earlier have no reliable period receipt. Seed this
            // host's local calendar without paying unknown historical weeks;
            // clear their unperioded counters in the same durable commit.
            auto rows=arenaTeams.teams();
            for(auto& team:rows) {
                team.weekGames=team.weekWins=0;
                for(auto& member:team.members)member.weekGames=member.weekWins=0;
            }
            LocalArenaTeamStore nextTeams;
            if(!nextTeams.restore(arenaTeams.nextId(),std::move(rows)))return false;
            const auto oldTeams=arenaTeams;const auto oldSaved=saved;const auto oldSelf=self;
            const auto oldPeriod=arenaWeekPeriod;
            arenaTeams=std::move(nextTeams);arenaWeekPeriod=period;dirty=true;
            if(!saveRealm()) {
                arenaTeams=oldTeams;saved=oldSaved;self=oldSelf;arenaWeekPeriod=oldPeriod;dirty=true;
                arenaWeekRetryAfter=now+SaveInterval;return false;
            }
            arenaWeekRetryAfter=0;syncArenaTeams(true);
            LOG_INFO("[LOCAL_ARENA] Initialized weekly points period without legacy payout period=",period);
            return true;
        }
        if(period<=arenaWeekPeriod)return false; // Clock rollback never replays a payout.
        LocalArenaPointsPolicy policy;
        if(policy.maximumCurrency>10000)return false; // Keep the Save61 character invariant.
        auto nextTeams=arenaTeams;
        std::vector<LocalArenaWeeklyAward> awards;
        if(!settleLocalArenaWeek(nextTeams,awards,policy))return false;
        auto nextSaved=saved;auto nextSelf=self;
        for(const auto& award:awards) {
            auto record=std::find_if(nextSaved.begin(),nextSaved.end(),[&](const auto& row){return row.player.guid==award.guid;});
            if(record==nextSaved.end()) {
                LOG_ERROR("[LOCAL_ARENA] Weekly points reset refused; team member character is missing guid=",award.guid);
                arenaWeekRetryAfter=now+SaveInterval;return false;
            }
            auto& points=award.guid==nextSelf.guid?nextSelf.arenaPoints:record->player.arenaPoints;
            if(points>policy.maximumCurrency) {arenaWeekRetryAfter=now+SaveInterval;return false;}
            points=uint32_t(std::min<uint64_t>(policy.maximumCurrency,uint64_t(points)+award.points));
            record->player.arenaPoints=points;
        }
        const auto oldTeams=arenaTeams;const auto oldSaved=saved;const auto oldSelf=self;
        const auto oldPeriod=arenaWeekPeriod;
        arenaTeams=std::move(nextTeams);saved=std::move(nextSaved);self=std::move(nextSelf);
        arenaWeekPeriod=period;dirty=true;
        if(!saveRealm()) {
            arenaTeams=oldTeams;saved=oldSaved;self=oldSelf;arenaWeekPeriod=oldPeriod;
            dirty=true;arenaWeekRetryAfter=now+SaveInterval;
            return false;
        }
        arenaWeekRetryAfter=0;syncArenaTeams(true);
        LOG_INFO("[LOCAL_ARENA] Weekly points settlement committed period=",period," eligibleCharacters=",awards.size());
        return true;
    }
    void sendArenaTeams(Peer& peer) {
        syncArenaTeams();const auto view=arenaTeamViewFor(peer.guid);if(!validLocalArenaTeamView(view,peer.guid))return;
        Writer w;if(!++arenaTeamTick)++arenaTeamTick;w.u32(arenaTeamTick);
        if(!writeLocalArenaTeamView(w,view,peer.guid))return;
        send(Message::ArenaTeams,peer.session,w,peer.address);peer.lastArenaTeamSnapshot=now;
    }
    void receiveArenaTeams(Reader& r) {
        const auto tick=r.u32();if(!tick||!newer(tick,arenaTeamSequence))return;
        LocalArenaTeamView view;if(!readLocalArenaTeamView(r,view,self.guid)||!r.done())return;
        arenaTeamSequence=tick;commitArenaTeamView(std::move(view));lastSeen=now;
    }
    LocalArenaTeamRosterView arenaTeamRosterViewFor(uint64_t owner,uint32_t teamId) const {
        LocalArenaTeamRosterView view;view.owner=owner;view.teamId=teamId;
        const auto* team=arenaTeams.team(teamId);
        if(!team||!LocalArenaTeamStore::member(*team,owner))return {owner,0,{}};
        view.members.reserve(team->members.size());
        for(const auto& source:team->members) {
            const auto record=std::find_if(saved.begin(),saved.end(),[&](const auto& row){return row.player.guid==source.guid;});
            if(record==saved.end()||!validName(record->player.name))return {owner,0,{}};
            const bool online=source.guid==self.guid||std::any_of(peers.begin(),peers.end(),[&](const auto& peer){return peer.guid==source.guid&&!peer.loading;});
            LocalArenaTeamRosterMemberView member;member.guid=source.guid;member.name=record->player.name;
            member.online=online;member.captain=source.guid==team->captain;
            member.level=record->player.level;member.classId=record->player.classId;
            member.weekGames=source.weekGames;member.weekWins=source.weekWins;
            member.seasonGames=source.seasonGames;member.seasonWins=source.seasonWins;
            member.personalRating=source.personalRating;view.members.push_back(std::move(member));
        }
        return validLocalArenaTeamRosterView(view,owner)?view:LocalArenaTeamRosterView{owner,0,{}};
    }
    void commitArenaTeamRoster(LocalArenaTeamRosterView view) {
        if(view==localArenaTeamRosterView)return;
        localArenaTeamRosterView=std::move(view);++arenaTeamRosterRevision;
    }
    bool executeArenaTeamRoster(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        if(cmd.target||cmd.bid||cmd.buyout||cmd.durationMinutes||cmd.serviceNpcGuid||cmd.bankSourceCount||
            cmd.bankDestinationCount||cmd.auctionCount!=1||!cmd.arenaTeamName.empty()||!cmd.mailRecipient.empty()||
            !cmd.mailSubject.empty()||!cmd.mailBody.empty()||!cmd.mailAttachments.empty()) {
            result="Invalid Arena roster request";return false;
        }
        if(cmd.id==0) {
            if(player.guid==self.guid)commitArenaTeamRoster({self.guid,0,{}});
            else for(auto& peer:peers)if(peer.guid==player.guid) {
                peer.requestedArenaTeamRoster=0;peer.lastArenaTeamRosterSnapshot=-1;break;
            }
            result="Arena roster subscription closed";return true;
        }
        syncArenaTeams();
        auto view=arenaTeamRosterViewFor(player.guid,cmd.id);
        if(view.teamId!=cmd.id||!validLocalArenaTeamRosterView(view,player.guid)) {
            result="Arena roster unavailable or caller is not a team member";return false;
        }
        if(player.guid==self.guid)commitArenaTeamRoster(std::move(view));
        else for(auto& peer:peers)if(peer.guid==player.guid&&!peer.loading) {
            peer.requestedArenaTeamRoster=cmd.id;peer.lastArenaTeamRosterSnapshot=-1;
            sendArenaTeamRoster(peer);break;
        }
        result="Arena team roster sent";return true;
    }
    void sendArenaTeamRoster(Peer& peer) {
        if(!peer.requestedArenaTeamRoster)return;
        const auto view=arenaTeamRosterViewFor(peer.guid,peer.requestedArenaTeamRoster);
        if(!validLocalArenaTeamRosterView(view,peer.guid))return;
        Writer w;if(!++peer.arenaTeamRosterTick)++peer.arenaTeamRosterTick;
        w.u32(peer.arenaTeamRosterTick);
        if(!writeLocalArenaTeamRosterView(w,view,peer.guid))return;
        send(Message::ArenaTeamRoster,peer.session,w,peer.address);
        peer.lastArenaTeamRosterSnapshot=now;
        if(!view.teamId)peer.requestedArenaTeamRoster=0;
    }
    void receiveArenaTeamRoster(Reader& r) {
        const auto tick=r.u32();if(!tick||!newer(tick,arenaTeamRosterSequence))return;
        LocalArenaTeamRosterView view;
        if(!readLocalArenaTeamRosterView(r,view,self.guid)||!r.done())return;
        arenaTeamRosterSequence=tick;commitArenaTeamRoster(std::move(view));lastSeen=now;
    }
    bool executeParty(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        const unsigned action=cmd.action>=LocalAction::RaidConvert?6+unsigned(cmd.action)-unsigned(LocalAction::RaidConvert):unsigned(cmd.action)-unsigned(LocalAction::PartyInvite);
        const uint64_t second=action==8?uint64_t(cmd.bid)|uint64_t(cmd.buyout)<<32:0; // 4.866 SwapSubGroup's other member
        if(action>9 || (action!=8&&(cmd.bid || cmd.buyout)) || cmd.durationMinutes || cmd.serviceNpcGuid || cmd.bankSourceCount || cmd.bankDestinationCount ||
            ((action==1 || action==2) ? cmd.target!=0 : (action==7||action==9) ? false : cmd.id!=0) || ((action==3||action==6) && cmd.target) ||
            (action==7&&cmd.id>=kLocalRaidSubgroups) || (action==9&&cmd.id>1) || ((action>=7)&&!cmd.target) || second>0x0000ffffffffffffULL) {
            result="Invalid party command";return false;
        }
        const bool ok=partyDirector.execute(LocalPartyAction(action),player.guid,cmd.target,cmd.id,now,partyActors(),result,second);
        syncParty(true);
        LOG_INFO("[LOCAL_PARTY] player=",player.guid," action=",action," target=",cmd.target," invite=",cmd.id," ok=",ok," result=",result);
        return ok;
    }
    // the rolls a player is in, newest last.
    std::vector<LocalLootRollView> lootRollViewFor(uint64_t guid) const {
        std::vector<LocalLootRollView> out;
        for(const auto& roll:gameplay.lootRolls()) {
            const auto slot=std::find(roll.players.begin(),roll.players.end(),guid);
            if(!guid||slot==roll.players.end())continue;
            LocalLootRollView v;v.id=roll.id;v.npc=roll.npc;v.itemId=roll.itemId;v.count=roll.count;v.remainingMs=roll.remainingMs;
            v.needBeforeGreed=roll.needBeforeGreed;v.done=roll.done;v.disenchant=roll.disenchant;v.myVote=roll.votes[size_t(slot-roll.players.begin())];
            v.winner=roll.winner;v.winType=roll.winType;v.winRoll=roll.winRoll;out.push_back(v);
        }
        if(out.size()>kLocalLootRollViewMax)out.erase(out.begin(),out.end()-kLocalLootRollViewMax);
        return out;
    }
    std::vector<LocalLootRollView> localLootRolls;uint64_t lootRollRevision=0;uint32_t lootRollSerial=0,lootRollReceived=0;
    void maintainLootRolls() {
        if(!authoritative())return;
        auto view=lootRollViewFor(self.guid);
        // the countdown alone does not make a new revision; a vote, a start or an end does
        auto key=[](std::vector<LocalLootRollView> v){for(auto& r:v)r.remainingMs=0;return v;};
        if(key(view)!=key(localLootRolls))++lootRollRevision;
        localLootRolls=std::move(view);
    }
    void sendLootRolls(Peer& peer) {
        static_assert(HeaderSize+4+1+kLocalLootRollViewMax*(4+8+4+2+4+1+1+8+1+1)<=MaxPacket,"The loot rolls fit one LAN datagram");
        const auto view=lootRollViewFor(peer.guid);
        if(view.empty()&&!peer.lootRollsShown)return;
        peer.lootRollsShown=!view.empty();
        Writer w;w.u32(++lootRollSerial);w.u8(uint8_t(view.size()));
        for(const auto& v:view){w.u32(v.id);w.u64(v.npc);w.u32(v.itemId);w.u16(v.count);w.u32(v.remainingMs);
            w.u8(uint8_t((v.needBeforeGreed?1:0)|(v.done?2:0)|(v.disenchant?4:0)));w.u8(v.myVote);w.u64(v.winner);w.u8(v.winType);w.u8(v.winRoll);}
        send(Message::LootRolls,peer.session,w,peer.address);peer.lastLootRolls=now;
    }
    void receiveLootRolls(Reader& r) {
        const auto tick=r.u32();if(!tick||!newer(tick,lootRollReceived))return;
        const auto count=r.u8();if(count>kLocalLootRollViewMax)return;
        std::vector<LocalLootRollView> view;
        for(unsigned i=0;i<count;++i){LocalLootRollView v;v.id=r.u32();v.npc=r.u64();v.itemId=r.u32();v.count=r.u16();v.remainingMs=r.u32();
            const auto flags=r.u8();v.needBeforeGreed=flags&1;v.done=flags&2;v.disenchant=flags&4;v.myVote=r.u8();v.winner=r.u64();v.winType=r.u8();v.winRoll=r.u8();
            if(!v.id||!v.itemId||!v.count||flags>7||(v.myVote>3&&v.myVote!=255)||v.remainingMs>kLocalLootRollMs||v.winType>3)return;
            view.push_back(v);}
        if(!r.done())return;
        lootRollReceived=tick;
        auto key=[](std::vector<LocalLootRollView> v){for(auto& x:v)x.remainingMs=0;return v;};
        if(key(view)!=key(localLootRolls))++lootRollRevision;
        localLootRolls=std::move(view);lastSeen=now;
    }
    // the master looter's held items and candidates (Group::MasterLoot, SMSG_LOOT_MASTER_LIST).
    LocalMasterLootView localMasterLoot;uint64_t masterLootRevision=0;uint32_t masterLootSerial=0,masterLootReceived=0;
    void maintainMasterLoot() {
        if(!authoritative())return;
        auto view=gameplay.masterLootView(self.guid);
        if(view!=localMasterLoot){++masterLootRevision;localMasterLoot=std::move(view);}
    }
    void sendMasterLoot(Peer& peer) {
        static_assert(HeaderSize+4+8+4+1+kLocalMasterLootViewMax*(4+4+2)+1+kLocalGroupMaxMembers*8<=MaxPacket,"The master loot fits one LAN datagram");
        const auto view=gameplay.masterLootView(peer.guid);
        if(!view.npc&&!peer.masterLootShown)return;
        peer.masterLootShown=view.npc!=0;
        if(!++masterLootSerial)++masterLootSerial;
        Writer w;w.u32(masterLootSerial);
        w.u64(view.npc);w.u32(view.openSerial);w.u8(uint8_t(view.items.size()));
        for(const auto& i:view.items){w.u32(i.id);w.u32(i.itemId);w.u16(i.count);}
        w.u8(uint8_t(view.candidates.size()));for(const auto guid:view.candidates)w.u64(guid);
        send(Message::MasterLoot,peer.session,w,peer.address);peer.lastMasterLoot=now;
    }
    void receiveMasterLoot(Reader& r) {
        const auto tick=r.u32();if(!tick||!newer(tick,masterLootReceived))return;
        LocalMasterLootView view;view.npc=r.u64();view.openSerial=r.u32();
        const auto count=r.u8();if(count>kLocalMasterLootViewMax||(count&&!view.npc))return;
        for(unsigned i=0;i<count;++i){LocalMasterLootSlot slot;slot.id=r.u32();slot.itemId=r.u32();slot.count=r.u16();
            if(!slot.id||!slot.itemId||!slot.count)return;view.items.push_back(slot);}
        const auto candidates=r.u8();if(candidates>kLocalGroupMaxMembers||(candidates&&!view.npc))return;
        for(unsigned i=0;i<candidates;++i){const auto guid=r.u64();if(!guid||guid>0x0000ffffffffffffULL)return;view.candidates.push_back(guid);}
        if(!r.done())return;
        masterLootReceived=tick;
        if(view!=localMasterLoot){++masterLootRevision;localMasterLoot=std::move(view);}
        lastSeen=now;
    }
    // P20 LAN269 the loot window each character has open (Player::SendLoot / LootView).
    LocalLootWindowView localLootWindow;uint64_t lootWindowRevision=0;uint32_t lootWindowTick=0,lootWindowReceived=0;
    void maintainLootWindow() {
        if(!authoritative())return;
        auto view=gameplay.lootWindowView(self.guid);
        if(view!=localLootWindow){++lootWindowRevision;localLootWindow=std::move(view);}
    }
    void sendLootWindow(Peer& peer) {
        static_assert(HeaderSize+4+8+4+4+1+1+kLocalLootWindowMax*(1+4+4)<=MaxPacket,"The loot window fits one LAN datagram");
        const auto view=gameplay.lootWindowView(peer.guid);
        if(!view.npc&&!peer.lootWindowShown)return;
        peer.lootWindowShown=view.npc!=0;
        if(!++lootWindowTick)++lootWindowTick;
        Writer w;w.u32(lootWindowTick);w.u64(view.npc);w.u32(view.openSerial);w.u32(view.money);w.u8(view.type);w.u8(uint8_t(view.slots.size())); // P20 LAN270 the LootType
        for(const auto& s:view.slots){w.u8(s.slot);w.u32(s.itemId);w.u32(s.count);}
        send(Message::LootWindow,peer.session,w,peer.address);peer.lastLootWindow=now;
    }
    // A guest takes a newer window: a closed one names nothing; an open one its loot (P20 LAN270 a creature, a GameObject or
    // an item - any guid with a high part - and a LootType SMSG_LOOT_RESPONSE sends: 1-4, 6-8), its serial, and rising loot
    // slots below the window's bound, each an item with a count. A stale or malformed window changes nothing.
    void receiveLootWindow(Reader& r) {
        const auto tick=r.u32();if(!tick||!newer(tick,lootWindowReceived))return;
        LocalLootWindowView view;view.npc=r.u64();view.openSerial=r.u32();view.money=r.u32();view.type=r.u8();
        const auto count=r.u8();
        if(!r.valid||count>kLocalLootWindowMax||(view.npc?(!view.openSerial||view.npc<=0x0000ffffffffffffULL||!view.type||view.type>8||view.type==5):
                                                 (view.openSerial||view.money||view.type||count)))return;
        int last=-1;
        for(unsigned i=0;i<count;++i){LocalLootWindowSlot s;s.slot=r.u8();s.itemId=r.u32();s.count=r.u32();
            if(!r.valid||int(s.slot)<=last||s.slot>=kLocalLootWindowMax||!s.itemId||!s.count)return;last=s.slot;view.slots.push_back(s);}
        if(!r.done())return;
        lootWindowReceived=tick;
        if(view!=localLootWindow){++lootWindowRevision;localLootWindow=std::move(view);}
        lastSeen=now;
    }
    void sendParty(Peer& peer) {
        syncParty();const auto view=partyViewFor(peer.guid);
        if(!++partyTick)++partyTick;
        // one snapshot as pages of the same tick: page, pages, the header, that page's members.
        const size_t pages=std::max<size_t>(1,(view.members.size()+PartyPageMembers-1)/PartyPageMembers);
        for(size_t page=0;page<pages;++page) {
            Writer w;w.u32(partyTick);w.u8(uint8_t(page));w.u8(uint8_t(pages));
            w.u32(view.partyId);w.u32(view.inviteId);w.u64(view.inviter);w.name(view.inviterName);
            w.u8(uint8_t(view.members.size()));
            const size_t first=page*PartyPageMembers,last=std::min(view.members.size(),first+PartyPageMembers);
            for(size_t i=first;i<last;++i){const auto& m=view.members[i];
                w.u64(m.guid);w.name(m.name);w.u32(m.mapId);w.u32(m.instanceId);
                w.u32(m.health);w.u32(m.maxHealth);w.u32(m.power);w.u32(m.maxPower);
                w.f32(m.x);w.f32(m.y);w.f32(m.z);
                w.u8(m.race);w.u8(m.classId);w.u8(m.level);w.u8(m.powerType);w.u8(m.dead?1:0);w.u8(m.subgroup);w.u8(m.flags);
            }
            for(const auto icon:view.icons)w.u64(icon); // LAN168
            w.u8(view.lootMethod);w.u8(view.lootThreshold); // 4.862
            w.u64(view.lootMaster); // 4.1492
            w.u8(view.raid?1:0); // 4.866
            send(Message::PartyState,peer.session,w,peer.address);
        }
        peer.lastPartySnapshot=now;
    }
    void receiveParty(Reader& r) {
        const auto tick=r.u32();if(!tick || !newer(tick,partySequence))return;
        const auto page=r.u8(),pages=r.u8();
        LocalPartyView view;view.partyId=r.u32();view.inviteId=r.u32();view.inviter=r.u64();view.inviterName=r.name();
        const auto count=r.u8();
        if(count>LocalPartyDirector::MaxMembers || (view.partyId ? count<2 : count!=0) ||
            !pages || pages>PartyMaxPages || page>=pages || pages!=std::max<size_t>(1,(count+PartyPageMembers-1)/PartyPageMembers) ||
            (view.inviteId ? view.partyId || !view.inviter || view.inviter==self.guid || view.inviter>0x0000ffffffffffffULL || !validName(view.inviterName) : view.inviter || !view.inviterName.empty()))return;
        // a page of a newer tick starts the assembly again; the members of every page complete it.
        if(partyPending.tick!=tick){partyPending={};partyPending.tick=tick;partyPending.members.assign(count,{});}
        else if(partyPending.members.size()!=count)return;
        const size_t first=size_t(page)*PartyPageMembers,last=std::min<size_t>(count,first+PartyPageMembers);
        for(size_t i=first;i<last;++i){
            LocalPartyMember m;m.guid=r.u64();m.name=r.name();m.mapId=r.u32();m.instanceId=r.u32();
            m.health=r.u32();m.maxHealth=r.u32();m.power=r.u32();m.maxPower=r.u32();
            m.x=r.f32();m.y=r.f32();m.z=r.f32();m.race=r.u8();m.classId=r.u8();m.level=r.u8();m.powerType=r.u8();
            const auto dead=r.u8();m.dead=dead!=0;m.subgroup=r.u8();m.flags=r.u8();
            if(!localGroupMemberGuid(m.guid) || !validName(m.name) || !validPosition(m.mapId,m.x,m.y,m.z,0) || // a character or a playerbot
                m.instanceId>65535 || !LocalGameplay::validCharacterOptions(m.race,m.classId,0) || !m.level || m.level>80 ||
                !m.maxHealth || m.maxHealth>1000000 || m.health>m.maxHealth || m.maxPower>1000000 || m.power>m.maxPower ||
                dead>1 || m.dead!=(m.health==0) || (m.powerType!=0 && m.powerType!=1 && m.powerType!=3 && m.powerType!=6) ||
                m.subgroup>=kLocalRaidSubgroups || m.flags>7)return; // 4.987 assistant, main tank, main assist
            partyPending.members[i]=std::move(m);
        }
        for(auto& icon:view.icons){icon=r.u64();if(icon&&!view.partyId)return;} // LAN168
        view.lootMethod=r.u8();view.lootThreshold=r.u8();if(view.lootMethod>4||view.lootThreshold>7)return; // 4.862
        view.lootMaster=r.u64();if(view.lootMaster&&(view.lootMethod!=2||!localGroupMemberGuid(view.lootMaster)))return; // 4.1492
        const auto raid=r.u8();if(raid>1||(raid&&!view.partyId))return;view.raid=raid!=0;
        if(!r.done())return;
        partyPending.received|=1u<<page;
        if(partyPending.received!=(1u<<pages)-1)return;
        bool own=false;
        for(const auto& m:partyPending.members){
            if(!m.guid||std::count_if(partyPending.members.begin(),partyPending.members.end(),[&](const auto& p){return p.guid==m.guid;})!=1||
               (!view.raid&&(m.subgroup||m.flags)))return;
            own=own||m.guid==self.guid;
        }
        if(count && !own)return;
        if(view.raid)for(uint8_t g=0;g<kLocalRaidSubgroups;++g)
            if(std::count_if(partyPending.members.begin(),partyPending.members.end(),[&](const auto& m){return m.subgroup==g;})>long(kLocalRaidSubgroupSize))return;
        view.members=std::move(partyPending.members);partyPending={};
        partySequence=tick;lastSeen=now;commitParty(std::move(view));
    }
    std::vector<LocalChatActor> chatActors() const {
        std::vector<LocalChatActor> actors;actors.reserve(peers.size()+1);
        auto append=[&](const LocalRealmPlayer& p,bool loading){
            const auto* party=partyDirector.party(p.guid);
            actors.push_back({p.guid,p.name,p.mapId,p.instanceId,party?party->id:0,p.race,p.x,p.y,p.z,loading,p.dead});
            for(const auto& g:guilds)if(const auto* m=g.member(p.guid)){actors.back().guild=g.id;actors.back().guildRank=m->rank;actors.back().guildRights=g.rankRights(m->rank);break;} // 4.853, 4.996
            if(party) { // 4.1003 the raid, the subgroup, the leader and the assistants
                auto& a=actors.back();a.raid=party->raid;a.leader=!party->members.empty()&&party->members.front()==p.guid;
                a.assistant=std::find(party->assistants.begin(),party->assistants.end(),p.guid)!=party->assistants.end();
                for(size_t i=0;i<party->members.size()&&i<party->subgroups.size();++i)if(party->members[i]==p.guid)a.subgroup=party->subgroups[i];
            }
            for(const auto& pvp:gameplay.pvpInstances())if(pvp.id==p.instanceId&&pvp.mapId==p.mapId)
                for(const auto& m:pvp.members)if(m.guid==p.guid&&!m.departed){actors.back().battleground=pvp.id;actors.back().bgTeam=m.team;}
        };
        append(self,worldLoading);
        for(const auto& peer:peers)for(const auto& savedPlayer:saved)if(savedPlayer.player.guid==peer.guid){append(savedPlayer.player,peer.loading);break;}
        return actors;
    }
    bool routeChat(uint64_t sender,LocalChatChannel channel,const std::string& text,const std::string& target,
            LocalChatRate& rate,std::string& result) {
        try {
            const auto actors=chatActors();
            if(channel==LocalChatChannel::Channel||channel==LocalChatChannel::ChannelJoin||channel==LocalChatChannel::ChannelLeave||localChannelCommand(channel))
                return routeChannel(actors,sender,channel,text,target,rate,result);
            const auto route=routeLocalChat(actors,sender,channel,text,target);
            if(!route.error.empty()){result=route.error;return false;}
            if(!rate.consume(now)){result="Chat is throttled; wait a moment";return false;}
            const auto from=std::find_if(actors.begin(),actors.end(),[&](const auto& a){return a.guid==sender;});
            LocalChatLine line{channel,sender,from->name,route.receiver,text};
            return deliverChat(std::move(line),route.recipients,result);
        } catch(const std::bad_alloc&) {result="Not enough memory to queue chat";return false;}
    }
    // Channel::JoinChannel / LeaveChannel / Say: membership by name (case-insensitive) within the sender's team,
    // a zone-dependent channel's members those who joined it in the sender's zone; a non-member's line is refused
    // (CHANNEL_NOTIFY NOT_MEMBER). The member's own client learns its join and leave from a line of that kind.
    // each channel's rights (LocalChannelRoom: owner, moderators, muted members, password, bans, announcements)
    // and Channel.cpp's commands over them; a refused command answers with its notice's wording as the result.
    static std::string channelRoomKey(uint8_t team,const std::string& name,uint32_t zone) {
        std::string key=std::to_string(team)+':';
        for(const unsigned char c:name)key+=char(std::tolower(c));
        if(localChannelZoneDependent(name))key+=':'+std::to_string(zone);
        return key;
    }
    LocalChannelRoom* channelRoom(uint8_t team,const std::string& name,uint32_t zone,bool create) {
        const auto key=channelRoomKey(team,name,zone);
        if(const auto it=channelRooms.find(key);it!=channelRooms.end())return &it->second;
        if(!create)return nullptr;
        if(channelRooms.size()>=kLocalChannelRoomLimit) { // an empty channel makes way (ChannelMgr's are not bounded)
            const auto empty=std::find_if(channelRooms.begin(),channelRooms.end(),[](const auto& r){return r.second.members.empty();});
            if(empty==channelRooms.end())return nullptr;
            channelRooms.erase(empty);
        }
        LocalChannelRoom room;room.constant=localChannelConstant(name);room.announce=!room.constant;
        return &channelRooms.emplace(key,std::move(room)).first->second;
    }
    // several lines at once (a channel command's notices): all are queued, or none.
    using ChatBatch=std::vector<std::pair<LocalChatLine,std::vector<uint64_t>>>;
    bool routeChannel(const std::vector<LocalChatActor>& actors,uint64_t sender,LocalChatChannel channel,const std::string& text,
            const std::string& name,LocalChatRate& rate,std::string& result) {
        const auto from=std::find_if(actors.begin(),actors.end(),[&](const auto& a){return a.guid==sender;});
        if(from==actors.end()||from->loading||!localChatTeam(from->race)){result="Chat is unavailable while the character is loading";return false;}
        if(!validLocalChannelName(name)){result="Invalid channel name";return false;}
        if(!validLocalChatText(text)){result="Chat needs 1-160 UTF-8 bytes without control characters";return false;}
        const uint8_t team=localChatTeam(from->race);
        // Members whose player is gone leave every channel (Player::CleanupChannels; ownership passes on unannounced).
        for(auto it=channelMembers.begin();it!=channelMembers.end();) {
            if(std::any_of(actors.begin(),actors.end(),[&](const auto& a){return a.guid==it->first;})){++it;continue;}
            for(auto& room:channelRooms)room.second.leave(it->first);
            it=channelMembers.erase(it);
        }
        auto& mine=channelMembers[sender];
        const auto joined=std::find_if(mine.begin(),mine.end(),[&](const auto& m){return localChatNameEqual(m.name,name);});
        if(channel!=LocalChatChannel::ChannelJoin&&joined==mine.end()){result="You are not on that channel";return false;}
        if(channel==LocalChatChannel::Channel) {
            const auto stored=joined->name;const auto zone=joined->zone;
            if(auto* room=channelRoom(team,stored,zone,false);room&&room->isMuted(sender)){result="You are muted in channel '"+stored+"'.";return false;}
            if(!rate.consume(now)){result="Chat is throttled; wait a moment";return false;}
            const bool zoned=localChannelZoneDependent(stored);
            std::vector<uint64_t> recipients;
            for(const auto& a:actors) {
                if(a.loading||localChatTeam(a.race)!=team)continue;
                const auto it=channelMembers.find(a.guid);if(it==channelMembers.end())continue;
                if(std::any_of(it->second.begin(),it->second.end(),[&](const auto& m){return localChatNameEqual(m.name,stored)&&(!zoned||m.zone==zone);}))
                    recipients.push_back(a.guid);
            }
            return deliverChat(LocalChatLine{channel,sender,from->name,stored,text},recipients,result);
        }
        // Every change below is undone when its lines cannot all be queued.
        const auto roomsBefore=channelRooms;const auto membersBefore=channelMembers;
        auto undo=[&]{channelRooms=roomsBefore;channelMembers=membersBefore;return false;};
        ChatBatch batch;
        auto present=[&](const LocalChannelRoom& room){
            std::vector<uint64_t> out;
            for(const auto& m:room.members)if(std::any_of(actors.begin(),actors.end(),[&](const auto& a){return a.guid==m.guid&&!a.loading;}))out.push_back(m.guid);
            return out;
        };
        auto nameOf=[&](uint64_t guid){
            const auto a=std::find_if(actors.begin(),actors.end(),[&](const auto& x){return x.guid==guid;});
            return a==actors.end()?std::string():a->name;
        };
        auto notice=[&](const std::string& channelName,LocalChannelNotice type,uint64_t actor,const std::string& extra,std::vector<uint64_t> to){
            if(to.empty())return;
            std::string line=std::to_string(unsigned(type));if(!extra.empty())line+=' '+extra;
            const auto actorName=nameOf(actor);
            // Each member's client knows the channel by the name it joined with.
            for(const auto id:to) {
                std::string spelled=channelName;
                if(const auto it=channelMembers.find(id);it!=channelMembers.end())
                    for(const auto& m:it->second)if(localChatNameEqual(m.name,channelName)){spelled=m.name;break;}
                batch.push_back({LocalChatLine{LocalChatChannel::ChannelNotice,actorName.empty()?sender:actor,actorName.empty()?from->name:actorName,spelled,line},{id}});
            }
        };
        auto modeChange=[&](LocalChannelRoom& room,const std::string& channelName,uint64_t guid,uint8_t before){
            const auto* m=room.member(guid);if(!m||m->flags==before)return;
            notice(channelName,LocalChannelNotice::ModeChange,guid,std::to_string(before)+' '+std::to_string(m->flags),present(room));
        };
        auto ownerChanged=[&](LocalChannelRoom& room,const std::string& channelName,uint64_t newOwner,uint8_t before){
            modeChange(room,channelName,newOwner,before);
            notice(channelName,LocalChannelNotice::OwnerChanged,newOwner,"",present(room));
        };
        if(channel==LocalChatChannel::ChannelJoin) {
            // "z<zone>", then a space and the password when one is given.
            const auto space=text.find(' ');
            const auto zoneText=text.substr(0,space);
            const std::string password=space==std::string::npos?std::string():text.substr(space+1);
            if(zoneText.size()<2||zoneText[0]!='z'||zoneText.size()>11||!std::all_of(zoneText.begin()+1,zoneText.end(),[](char c){return c>='0'&&c<='9';})||
               (space!=std::string::npos&&(password.empty()||!validLocalChannelPassword(password)))){result="Invalid channel request";return false;}
            const uint32_t zone=uint32_t(std::min<uint64_t>(std::stoull(zoneText.substr(1)),100000));
            if(joined!=mine.end()) { // a zone change's rejoin: a zone channel's membership moves to the new zone's
                if(joined->zone!=zone&&localChannelZoneDependent(joined->name)) {
                    if(auto* old=channelRoom(team,joined->name,joined->zone,false))old->leave(sender);
                    auto* room=channelRoom(team,joined->name,zone,true);if(!room){result="There are too many channels";return undo();}
                    room->join(sender);
                }
                joined->zone=zone;
                batch.push_back({LocalChatLine{channel,sender,from->name,joined->name,zoneText},{sender}});
                return deliverChatBatch(std::move(batch),result)||undo();
            }
            if(mine.size()>=kLocalChannelLimit){result="You have joined too many channels";return false;}
            auto* room=channelRoom(team,name,zone,true);if(!room){result="There are too many channels";return undo();}
            if(room->isBanned(sender,now)){result="You are banned from channel '"+name+"'.";return undo();}
            if(!room->password.empty()&&password!=room->password){result="Wrong password for channel '"+name+"'.";return undo();}
            if(room->announce)notice(name,LocalChannelNotice::PlayerJoined,sender,"",present(*room));
            mine.push_back({name,zone});
            batch.push_back({LocalChatLine{channel,sender,from->name,name,zoneText},{sender}});
            const uint64_t ownerBefore=room->owner;
            room->join(sender);
            if(!ownerBefore&&room->owner==sender)modeChange(*room,name,sender,0); // Channel::SetOwner(guid, false)
            return deliverChatBatch(std::move(batch),result)||undo();
        }
        const auto stored=joined->name;const auto zone=joined->zone;
        auto* room=channelRoom(team,stored,zone,true);if(!room){result="There are too many channels";return undo();}
        room->join(sender); // a member from before the room (a full table's evicted room) is on it again
        if(channel==LocalChatChannel::ChannelLeave) {
            mine.erase(joined);
            batch.push_back({LocalChatLine{channel,sender,from->name,stored,text},{sender}});
            uint8_t before=0;const auto newOwner=room->leave(sender,&before);
            if(room->announce)notice(stored,LocalChannelNotice::PlayerLeft,sender,"",present(*room));
            if(newOwner)ownerChanged(*room,stored,newOwner,before);
            return deliverChatBatch(std::move(batch),result)||undo();
        }
        if(!localChannelCommand(channel)){result="Invalid channel request";return undo();}
        if(!rate.consume(now)){result="Chat is throttled; wait a moment";return undo();}
        const bool moderator=room->isModerator(sender);
        auto notModerator=[&]{result="You are not a moderator of '"+stored+"'.";return undo();};
        auto notOwner=[&]{result="You are not the owner of '"+stored+"'.";return undo();};
        auto notFound=[&]{result="["+stored+"] Player "+text+" was not found.";return undo();};
        // Channel's FindPlayerByName: a connected player of the sender's team, by name.
        auto teammate=[&](const std::string& who)->const LocalChatActor*{
            const auto a=std::find_if(actors.begin(),actors.end(),[&](const auto& x){return localChatNameEqual(x.name,who)&&localChatTeam(x.race)==team;});
            return a==actors.end()?nullptr:&*a;
        };
        switch(channel) {
        case LocalChatChannel::ChannelPassword: { // Channel::Password
            if(!moderator)return notModerator();
            if(text[0]!='p'||!validLocalChannelPassword(text.substr(1))){result="Invalid channel password";return undo();}
            room->password=text.substr(1);
            notice(stored,LocalChannelNotice::PasswordChanged,sender,"",present(*room));
            break;
        }
        case LocalChatChannel::ChannelModerator: case LocalChatChannel::ChannelUnmoderator:
        case LocalChatChannel::ChannelMute: case LocalChatChannel::ChannelUnmute: { // Channel::SetMode
            if(!moderator)return notModerator();
            const bool mod=channel==LocalChatChannel::ChannelModerator||channel==LocalChatChannel::ChannelUnmoderator;
            const bool set=channel==LocalChatChannel::ChannelModerator||channel==LocalChatChannel::ChannelMute;
            if(sender==room->owner&&localChatNameEqual(text,from->name)&&mod){result="Chat accepted";return true;}
            const auto* victim=teammate(text);
            if(!victim||!room->isOn(victim->guid))return notFound();
            if(room->owner==victim->guid&&room->owner!=sender)return notOwner();
            auto* m=room->member(victim->guid);const uint8_t before=m->flags;
            const uint8_t flag=mod?kLocalChannelMemberModerator:kLocalChannelMemberMuted;
            m->flags=set?uint8_t(m->flags|flag):uint8_t(m->flags&~flag);
            modeChange(*room,stored,victim->guid,before);
            break;
        }
        case LocalChatChannel::ChannelSetOwner: { // Channel::SetOwner(player, name)
            if(!room->owner||sender!=room->owner)return notOwner();
            const auto* victim=teammate(text);
            if(!victim||!room->isOn(victim->guid))return notFound();
            const uint8_t before=room->member(victim->guid)->flags;
            room->setOwner(victim->guid);
            ownerChanged(*room,stored,victim->guid,before);
            break;
        }
        case LocalChatChannel::ChannelKick: case LocalChatChannel::ChannelBan: { // Channel::KickOrBan
            if(!moderator)return notModerator();
            const auto* victim=teammate(text);
            if(!victim||!room->isOn(victim->guid))return notFound();
            if(room->owner==victim->guid&&sender!=room->owner)return notOwner();
            const bool ban=channel==LocalChatChannel::ChannelBan;
            if(ban)room->ban(victim->guid,now);
            notice(stored,ban?LocalChannelNotice::PlayerBanned:LocalChannelNotice::PlayerKicked,sender,victim->name,present(*room));
            // The victim's client leaves the channel (Player::LeftChannel).
            // The victim's client knows the channel by the name it joined with.
            auto& theirs=channelMembers[victim->guid];
            const auto spelled=std::find_if(theirs.begin(),theirs.end(),[&](const auto& m){return localChatNameEqual(m.name,stored);});
            const std::string theirName=spelled==theirs.end()?stored:spelled->name;
            if(spelled!=theirs.end())theirs.erase(spelled);
            batch.push_back({LocalChatLine{LocalChatChannel::ChannelLeave,victim->guid,victim->name,theirName,"leave"},{victim->guid}});
            uint8_t before=0;
            if(const auto newOwner=room->leave(victim->guid,&before))ownerChanged(*room,stored,newOwner,before);
            break;
        }
        case LocalChatChannel::ChannelUnban: { // Channel::UnBan: any character of that name (sCharacterCache)
            if(!moderator)return notModerator();
            uint64_t victim=0;
            if(const auto* a=teammate(text))victim=a->guid;
            else for(const auto& s:saved)if(localChatNameEqual(s.player.name,text)){victim=s.player.guid;break;}
            if(!victim||!room->unban(victim,now))return notFound();
            notice(stored,LocalChannelNotice::PlayerUnbanned,sender,text,present(*room));
            break;
        }
        case LocalChatChannel::ChannelInvite: { // Channel::Invite
            const auto target=std::find_if(actors.begin(),actors.end(),[&](const auto& x){return localChatNameEqual(x.name,text);});
            if(target==actors.end()||target->loading)return notFound();
            if(room->isBanned(target->guid,now)){result="["+stored+"] "+target->name+" has been banned.";return undo();}
            if(localChatTeam(target->race)!=team){result="Target is in the wrong alliance for '"+stored+"'.";return undo();}
            if(room->isOn(target->guid)){result="Player "+target->name+" is already on the channel '"+stored+"'.";return undo();}
            notice(stored,LocalChannelNotice::Invite,sender,"",{target->guid});
            notice(stored,LocalChannelNotice::PlayerInvited,sender,target->name,{sender});
            break;
        }
        case LocalChatChannel::ChannelAnnounce: { // Channel::Announce
            if(!moderator)return notModerator();
            room->announce=!room->announce;
            notice(stored,room->announce?LocalChannelNotice::AnnouncementsOn:LocalChannelNotice::AnnouncementsOff,sender,"",present(*room));
            break;
        }
        case LocalChatChannel::ChannelOwnerQuery: { // Channel::SendWhoOwner / MakeChannelOwner
            const auto ownerName=room->constant||!room->owner?std::string():nameOf(room->owner);
            notice(stored,LocalChannelNotice::ChannelOwner,sender,ownerName.empty()?std::string("Nobody"):ownerName,{sender});
            break;
        }
        default: return undo();
        }
        if(batch.empty()){result="Chat accepted";return true;}
        return deliverChatBatch(std::move(batch),result)||undo();
    }
    // The staging of one line to its recipients: every fallible copy completes before any recipient owns it.
    bool deliverChat(LocalChatLine line,const std::vector<uint64_t>& recipients,std::string& result) {
        ChatBatch batch;
        try{batch.push_back({std::move(line),recipients});}catch(const std::bad_alloc&){result="Not enough memory to queue chat";return false;}
        return deliverChatBatch(std::move(batch),result);
    }
    bool deliverChatBatch(ChatBatch batch,std::string& result) {
        try {
            struct Pending {Peer* peer;std::vector<ChatDelivery> messages;uint32_t serial;};
            std::vector<Pending> staged;
            auto inbox=chatInbox;size_t total=0;
            for(auto& [line,recipients]:batch) {
                const auto sender=line.sender;const auto channel=line.channel;
                if(localBotGuid(sender)) continue;
                for(const auto id:recipients) {
                    auto delivery=line;++total;
                    if(channel==LocalChatChannel::Whisper && id==sender)delivery.channel=LocalChatChannel::WhisperInform;
                    if(id==self.guid) {
                        if(delivery.channel!=LocalChatChannel::WhisperInform && delivery.channel!=LocalChatChannel::ChannelNotice && ignored(delivery.senderName))continue;
                        if(inbox.size()>=128){result="A recipient chat queue is full; try again later";return false;}
                        inbox.push_back(std::move(delivery));continue;
                    }
                    auto st=std::find_if(staged.begin(),staged.end(),[&](const auto& s){return s.peer->guid==id;});
                    if(st==staged.end()) {
                        auto peer=std::find_if(peers.begin(),peers.end(),[&](const auto& p){return p.guid==id;});
                        if(peer==peers.end()){result="A recipient chat queue is full; try again later";return false;}
                        staged.push_back({&*peer,peer->chatOut,peer->chatSerial});st=staged.end()-1;
                    }
                    if(st->messages.size()>=32 || st->serial==UINT32_MAX){result="A recipient chat queue is full; try again later";return false;}
                    st->messages.push_back({st->serial+1,std::move(delivery),-1});++st->serial;
                }
            }
            // Every fallible copy completes before any recipient owns a line.
            result="Chat accepted";
            if(!batch.empty())LOG_INFO("[LOCAL_CHAT] accepted sender=",batch.front().first.sender," channel=",unsigned(batch.front().first.channel),
                " lines=",batch.size()," recipients=",total," bytes=",batch.front().first.text.size());
            chatInbox.swap(inbox);
            for(auto& item:staged){item.peer->chatOut.swap(item.messages);item.peer->chatSerial=item.serial;}
            return true;
        } catch(const std::bad_alloc&) {result="Not enough memory to queue chat";return false;}
    }
    void receiveChatRequest(Peer& peer,Reader& r) {
        const auto id=r.u32();const auto channel=LocalChatChannel(r.u8());const auto target=r.name();const auto text=r.text();
        if(!r.done() || !id)return;
        if(id==peer.lastChat) {
            Writer w;w.u32(id);w.u8(peer.lastChatSuccess?1:0);w.text(peer.lastChatStatus);send(Message::ChatResult,peer.session,w,peer.address);return;
        }
        if(peer.lastChat==UINT32_MAX || id!=peer.lastChat+1)return;
        peer.lastChatSuccess=routeChat(peer.guid,channel,text,target,peer.chatRate,peer.lastChatStatus);
        peer.lastChat=id;peer.lastSeen=now;
        Writer w;w.u32(id);w.u8(peer.lastChatSuccess?1:0);w.text(peer.lastChatStatus);send(Message::ChatResult,peer.session,w,peer.address);
    }
    void receiveChatDelivery(Reader& r) {
        const auto id=r.u32();LocalChatLine line;line.channel=LocalChatChannel(r.u8());line.sender=r.u64();
        line.senderName=r.name();line.receiverName=r.name();line.text=r.text();
        if(!r.done() || !id || !line.sender || !validName(line.senderName) || !validLocalChatText(line.text))return;
        if(line.channel!=LocalChatChannel::Say && line.channel!=LocalChatChannel::Party && line.channel!=LocalChatChannel::Yell &&
           line.channel!=LocalChatChannel::Whisper && line.channel!=LocalChatChannel::WhisperInform && line.channel!=LocalChatChannel::TextEmote &&
           line.channel!=LocalChatChannel::Guild && line.channel!=LocalChatChannel::Officer && line.channel!=LocalChatChannel::Emote && !localGroupChatChannel(line.channel) &&
           line.channel!=LocalChatChannel::Channel && line.channel!=LocalChatChannel::ChannelJoin && line.channel!=LocalChatChannel::ChannelLeave &&
           line.channel!=LocalChatChannel::ChannelNotice)return; // 4.1887
        const bool whisper=line.channel==LocalChatChannel::Whisper || line.channel==LocalChatChannel::WhisperInform;
        const bool named=line.channel==LocalChatChannel::Channel || line.channel==LocalChatChannel::ChannelJoin || line.channel==LocalChatChannel::ChannelLeave ||
                         line.channel==LocalChatChannel::ChannelNotice; // 4.857, 4.1887
        if((line.channel==LocalChatChannel::ChannelJoin || line.channel==LocalChatChannel::ChannelLeave) && line.sender!=self.guid)return;
        if(whisper && !validName(line.receiverName))return;
        if(named && !validLocalChannelName(line.receiverName))return;
        if(!whisper && !named && !line.receiverName.empty())return;
        if(line.channel==LocalChatChannel::Whisper && !localChatNameEqual(line.receiverName,self.name))return;
        if(line.channel==LocalChatChannel::WhisperInform && line.sender!=self.guid)return;
        if(id>chatReceived) {
            const bool always=line.channel==LocalChatChannel::WhisperInform || line.channel==LocalChatChannel::ChannelNotice; // 4.1887 notices pass ignores
            if(chatReceived==UINT32_MAX || id!=chatReceived+1 || (chatInbox.size()>=128 && (always || !ignored(line.senderName))))return;
            try{if(always || !ignored(line.senderName))chatInbox.push_back(std::move(line));}catch(const std::bad_alloc&){return;}
            chatReceived=id;
        }
        Writer w;w.u32(id);send(Message::ChatAck,session,w,host);lastSeen=now;
    }
    void pumpChat() {
        if(state==LocalRealmState::Connected && !chatPending.empty()) {
            auto& request=chatPending.front();
            if(now-request.lastSent>=0.5) {
                Writer w;w.u32(request.id);w.u8(uint8_t(request.channel));w.name(request.target);w.text(request.text);
                send(Message::ChatRequest,session,w,host);request.lastSent=now;
            }
        }
        if(state!=LocalRealmState::Hosting)return;
        const auto count=peers.size();size_t sent=0;
        for(size_t i=0;i<count && sent<4;++i) {
            chatCursor%=count;auto& peer=peers[chatCursor++];
            if(peer.chatOut.empty())continue;
            auto& delivery=peer.chatOut.front();if(now-delivery.lastSent<0.5)continue;
            Writer w;w.u32(delivery.id);w.u8(uint8_t(delivery.line.channel));w.u64(delivery.line.sender);
            w.name(delivery.line.senderName);w.name(delivery.line.receiverName);w.text(delivery.line.text);
            send(Message::ChatDelivery,peer.session,w,peer.address);delivery.lastSent=now;++sent;
        }
    }

    void retainConfiguration(const Impl& previous) {
        realmName = previous.realmName;
        entryFloorSampler = previous.entryFloorSampler;
        stableSlotPrices=previous.stableSlotPrices;
        botDirector.setEnabled(previous.botDirector.enabled());
        botDirector.setBotCount(previous.botDirector.botCount());
        botDirector.setFollowExtra(previous.botDirector.followExtra());
        gameplay.useContent(previous.gameplay.sharedContent());
        petSpellMetadataResolver=previous.petSpellMetadataResolver;
        gameplay.setPetSpellMetadataResolver(petSpellMetadataResolver);
        gameplay.setGroundSampler(previous.gameplay.groundSampler()); // 4.1652
        gameplay.setLiquidSampler(previous.gameplay.liquidSampler()); // P20
        gameplay.setLineOfSightSampler(previous.gameplay.lineOfSightSampler()); // 4.1659
        gameplay.setPathSampler(previous.gameplay.pathSampler()); // 4.1899
        gameplay.setObjectLineOfSightSampler(previous.gameplay.objectLineOfSightSampler()); // 4.1896
        areaResolver = previous.areaResolver; gameplay.setAreaResolver(areaResolver); // 4.1907
        std::string petMetadataError;
        gameplay.setPetSpellSourceCatalog(previous.gameplay.petSpellSourceCatalog(),petMetadataError);
        requestedRace = previous.requestedRace; requestedClass = previous.requestedClass; requestedGender = previous.requestedGender; characterSlot = previous.characterSlot;
        requestedSkin = previous.requestedSkin; requestedFace = previous.requestedFace; requestedHairStyle = previous.requestedHairStyle;
        requestedHairColor = previous.requestedHairColor; requestedFacialHair = previous.requestedFacialHair; requestedFemaleModel = previous.requestedFemaleModel;
        std::string ignored;
        gameplay.setHumanRatingRatios(previous.gameplay.humanRatingRatios(), ignored);
        gameplay.setAreaTriggers(previous.gameplay.areaTriggers(), ignored);
        gameplay.setFactionTemplates(previous.gameplay.factionTemplates(), previous.gameplay.raceFactionTemplates(), ignored);
        gameplay.setFactionReputationBases(previous.gameplay.factionReputationBases(), ignored);
        gameplay.setGraveyards(previous.gameplay.graveyards(), ignored);
        // Everything else the application reads out of the client's own DBCs
        // before a realm starts. Starting one replaces this Impl wholesale, so
        // anything not carried across here is silently lost - which is what had
        // been happening to the taxi network: it is installed once, before the
        // first start, and every flight master and transport disappeared with
        // it the moment the world opened.
        gameplay.useTravelNetwork(previous.gameplay.travel());
        gameplay.setClientMaps(previous.gameplay.clientMaps(), ignored);
        gameplay.setGameObjectDisplayBounds(previous.gameplay.gameObjectDisplayBounds(), ignored);
        gameplay.setWsgSpellMetadata(previous.gameplay.wsgSpellMetadata(), ignored);
        battlemasters = previous.battlemasters;
        if (!previous.battlegroundDirector.profiles().empty())
            battlegroundDirector.install(previous.battlegroundDirector.profiles(), ignored);
        // skillLines() answers with the built-in professions when the client's
        // own rows were never installed, so re-installing what it returns is
        // exactly what the previous realm was using either way.
        gameplay.setSkillLines(previous.gameplay.skillLines(), ignored);
    }
    void prepareHistory(Peer& peer, const LocalRealmPlayer& player) {
        // Completed history only grows during a session. Save migration happens
        // before peers exist, so count changes are an exact revision trigger.
        const auto count = uint32_t(player.completedQuestIds.size());
        if (peer.historyRevision && peer.historyCount == count) return;
        if (!++peer.historyRevision) ++peer.historyRevision;
        peer.historyCount = count; peer.historyCursor = 0;
        const size_t pages = std::max(size_t(1), (count + HistoryPageEntries - 1) / HistoryPageEntries);
        peer.historyAcked.assign(pages, false); peer.historySent.assign(pages, -1);
    }
    void history(Peer& peer) {
        const auto* record = findSaved(peer.guid); if (!record) return;
        prepareHistory(peer, record->player);
        const auto& ids = record->player.completedQuestIds;
        size_t sent = 0;
        for (size_t scanned = 0; scanned < peer.historyAcked.size() && sent < 4; ++scanned) {
            const size_t page = peer.historyCursor++ % peer.historyAcked.size();
            if (peer.historyAcked[page] || now - peer.historySent[page] < 0.3) continue;
            const size_t begin = page * HistoryPageEntries, end = std::min(begin + HistoryPageEntries, ids.size());
            Writer w; w.u64(peer.guid); w.u32(peer.historyRevision); w.u32(peer.historyCount);
            w.u16(uint16_t(page)); w.u16(uint16_t(end - begin));
            for (size_t i = begin; i < end; ++i) w.u32(ids[i]);
            send(Message::History, peer.session, w, peer.address);
            peer.historySent[page] = now; ++sent;
        }
    }
    // P20 LAN272 localRewardedRepeatableGateQuests of the loaded content, kept until the content changes.
    std::vector<uint32_t> markerRepeatableIds; const LocalWorldContent* markerRepeatableContent=nullptr; size_t markerRepeatableGates=0;
    const std::vector<uint32_t>& markerRepeatables() {
        const auto& content=gameplay.content();
        if(markerRepeatableContent!=&content||markerRepeatableGates!=content.questChainGates.size()) {
            markerRepeatableIds=localRewardedRepeatableGateQuests(content.questChainGates);
            markerRepeatableContent=&content;markerRepeatableGates=content.questChainGates.size();
        }
        return markerRepeatableIds;
    }
    void progress(Peer& peer) {
        const auto* record = findSaved(peer.guid); if (!record) return;
        prepareHistory(peer, record->player);
        Writer w; w.u64(peer.guid); w.u32(peer.historyRevision); w.u32(peer.historyCount);
        writePosition(w, record->player); writeProgress(w, record->player);writeRuneTypes(w,record->player);
        // LAN97: read occupancy before validating vehicle-sourced combat views.
        writeVehicle(w,record->player);writeCast(w, record->player);writeHealingViews(w,record->player);
        // The owner's own derived area aura applications, so its client can
        // draw the buff. Authority state that is never saved and never read
        // back off a guest; see writeAreaAuraViews.
        writeAreaAuraViews(w,record->player);
        writeGossip(w,record->player); // 2.40
        w.u8(record->player.introSeen ? 1 : 0);
        // LAN228 the timed quests' ends and the permanent binds (Raid Info).
        w.u8(uint8_t(std::min<size_t>(record->player.questTimers.size(), 25)));
        for (size_t t = 0; t < record->player.questTimers.size() && t < 25; ++t) { w.u32(record->player.questTimers[t].first); w.u32(record->player.questTimers[t].second); }
        const auto locks = localInstanceLockViews(gameplay.instances(), peer.guid);
        w.u8(uint8_t(locks.size()));
        for (const auto& l : locks) { w.u32(l.mapId); w.u32(l.resetDay); w.u8(l.difficulty); w.u8(l.extended ? 1 : 0); }
        writeLogout(w, record->player); // P20 LAN267
        writeKillLog(w, record->player); // P20 LAN268
        writeMarkerState(w, record->player, markerRepeatables()); // P20 LAN272
        if (w.bytes.size() > MaxOwnerProgressBytes) { LOG_ERROR("[LOCAL_PROGRESS] snapshot exceeds bound"); return; }
        const auto parts = uint8_t((w.bytes.size() + ProgressChunkBytes - 1) / ProgressChunkBytes);
        const uint32_t snapshot = sequence + parts;
        for (uint8_t part = 0; part < parts; ++part) {
            const size_t begin = part * ProgressChunkBytes, length = std::min(ProgressChunkBytes, w.bytes.size()-begin);
            Writer page; page.u32(snapshot); page.u8(part); page.u8(parts);
            page.u16(uint16_t(w.bytes.size())); page.u16(uint16_t(length));
            page.bytes.insert(page.bytes.end(),w.bytes.begin()+begin,w.bytes.begin()+begin+length);
            send(Message::Progress,peer.session,page,peer.address);
        }
    }
    void clearGameObjects() {
        goAnimationInbox.clear();
        instanceObjectsReady=false;remoteInstanceObjects.clear();remoteWorldObjects.clear();collectingInstanceObjects=0;instanceObjectParts=0;
        gameplay.setRemoteDespawnedWorldObjects({});
        gameObjectsReady=false;remoteGameObjects.clear();collectingGameObjects=0;gameObjectParts=0;
        gameObjectReceived.fill(false);for(auto& page:gameObjectChunks)page.clear();
    }
    void clearWorldEvents() {
        worldEventsReady=false;worldEvents.clear();worldEventMap=worldEventInstance=worldEventPositionRevision=0;
    }
    bool gameObjectContextReady() const {
        return gameObjectsReady && gameObjectMap==self.mapId && gameObjectInstance==self.instanceId &&
            gameObjectPositionRevision==self.positionRevision && gameObjectPhase==self.phaseMask;
    }
    void clearWorldForTravel(const LocalRealmPlayer& next) {
        if(next.mapId==self.mapId && next.instanceId==self.instanceId && next.positionRevision==self.positionRevision)return;
        clearStableTracking();
        self.healingAuras.clear();self.harmfulAuras.clear();self.publicAuraIcons.clear();self.publicAuraIconsReady=false;
        clearGameObjects();
        clearWorldEvents();
        gameplay.setRemoteVehicleProjectiles({});
        gameplay.setRemoteVehicleCasts({});
        vehicleCastsReady=false;vehicleCastMap=vehicleCastInstance=vehicleCastPositionRevision=vehicleCastPhase=0;
        gameplay.setRemoteScriptDialogues({});
        collectingDialogues=0;dialogueParts=dialogueTotal=0;dialoguesReady=false;
        dialogueMap=dialogueInstance=dialoguePositionRevision=0;
        dialogueReceived.fill(false);for(auto& page:dialogueChunks)page.clear();
        gameplay.setRemoteNpcs({});collectingWorld=0;worldParts=0;worldReceived.fill(false);
        for(auto& page:worldChunks)page.clear();
        gameplay.setRemotePets({});collectingPets=0;petParts=0;petReceived.fill(false);
        for(auto& page:petChunks)page.clear();
        LOG_INFO("[LOCAL_TRAVEL_SYNC] cleared NPC and pet views map=",next.mapId," instance=",next.instanceId," revision=",next.positionRevision);
    }
    void applyProgress(LocalRealmPlayer updated, uint32_t seq) {
        if (!newer(seq, progressSequence)) return;
        for (const auto& quest : updated.quests)
            if (std::binary_search(self.completedQuestIds.begin(), self.completedQuestIds.end(), quest.id)) return;
        // History pages are committed atomically, independent of unreliable
        // public snapshots and owner progress. Never restore an older copy.
        updated.completedQuestIds = self.completedQuestIds;
        if(newer(self.positionRevision,updated.positionRevision)) {
            clearLocalCombo(updated);updated.meleeViews={};updated.meleeSerial=0;
            updated.hasInstanceReturn=self.hasInstanceReturn;updated.returnMapId=self.returnMapId;updated.returnInstanceId=self.returnInstanceId;
            updated.returnX=self.returnX;updated.returnY=self.returnY;updated.returnZ=self.returnZ;updated.returnOrientation=self.returnOrientation;
            updated.flight=self.flight;updated.transportEntry=self.transportEntry;
            updated.transportOffsetX=self.transportOffsetX;updated.transportOffsetY=self.transportOffsetY;updated.transportOffsetZ=self.transportOffsetZ;
            updated.transportLastYaw=self.transportLastYaw;copyLocalVehicleState(updated,self);
            clearLocalPreparedCost(updated);updated.castingSpellId=0;updated.castTarget=0;updated.castRemainingMs=updated.castTotalMs=0;updated.castStatus=LocalCastStatus::Interrupted;updated.castPushbackMs=updated.castPushbackCount=0;
        }
        if ((!updated.vehicleGuid || updated.vehicleControl || !newer(seq,vitalsSequence)) &&
            (updated.positionRevision == self.positionRevision || !newer(updated.positionRevision, self.positionRevision))) {
            updated.mapId = self.mapId; updated.x = self.x; updated.y = self.y; updated.z = self.z;
            updated.orientation = self.orientation; updated.positionRevision = self.positionRevision;
            updated.instanceId = self.instanceId;
            if(updated.transportEntry && updated.transportEntry==self.transportEntry) {
                updated.transportOffsetX=self.transportOffsetX;updated.transportOffsetY=self.transportOffsetY;
                updated.transportOffsetZ=self.transportOffsetZ;updated.transportLastYaw=self.transportLastYaw;
            }
        }
        // the fields only the network vitals carry (LAN247 the Brewfest ram, LAN255 the inebriation): owner progress
        // has no copy of them, so a progress page newer than the last vitals must not reset them to zero until the next
        // snapshot (a ram pace flicker, a false "You feel sober again.").
        updated.brewfestRam=self.brewfestRam;updated.drunk=self.drunk;updated.overrideSpellsId=self.overrideSpellsId; // P16 LAN263
        updated.areaId=self.areaId; // P20 LAN272 the guest's own reported area (setLocalArea), not on the wire
        if (!newer(seq, vitalsSequence)) {
            updated.health = self.health; updated.maxHealth = self.maxHealth; updated.mana = self.mana;
            updated.runicPowerTenths=self.runicPowerTenths;
            updated.runeTypes=self.runeTypes;updated.runeCooldownMs=self.runeCooldownMs;
            updated.maxMana = self.maxMana; updated.dead = self.dead; copyDeathState(updated,self); updated.level = self.level;
            updated.equipment = self.equipment; updated.attackTarget = self.attackTarget;
            updated.resourceType = self.resourceType;
            updated.mountSpellId = self.mountSpellId; updated.brewfestRam = self.brewfestRam; updated.standState = self.standState; // LAN247
            updated.xpToLevel = uint32_t(updated.level) * uint32_t(updated.level) * 100 + 300;
        } else vitalsSequence = seq;
        if(updated.dead||!updated.health)clearLocalCombo(updated);
        updated.authorityInCombat=!updated.dead&&!updated.ghost&&updated.health&&
            updated.mapId==self.mapId&&updated.instanceId==self.instanceId&&self.authorityInCombat;
        if(updated.phaseMask!=self.phaseMask)clearGameObjects();
        clearWorldForTravel(updated);
        updated.vehicleRecoveryId=0;
        // the achievement state has its own message: never restore an older copy of it.
        updated.achievementsEarned=self.achievementsEarned;updated.achievementProgress=self.achievementProgress;
        updated.exploredZones=self.exploredZones;updated.knownTitles=self.knownTitles;updated.chosenTitle=self.chosenTitle;
        updated.lifetimeHonorableKills=self.lifetimeHonorableKills;updated.honorKillDay=self.honorKillDay;
        updated.todayHonorableKills=self.todayHonorableKills;updated.achievementsKnown=self.achievementsKnown;
        self = std::move(updated); progressSequence = seq; projectPublicAuras(self); lastSeen = now;
        for (auto& p : players) if (p.guid == self.guid) p = self;
    }
    void commitHistoryProgress() {
        if (!pendingProgress || pendingProgress->historyRevision != collectingHistory ||
            pendingProgress->historyCount != collectingHistoryCount || historyReceived.empty() ||
            !std::all_of(historyReceived.begin(), historyReceived.end(), [](bool value) { return value; }) ||
            !validHistory(historyIds) ||
            !std::includes(historyIds.begin(), historyIds.end(), self.completedQuestIds.begin(), self.completedQuestIds.end())) return;
        for (const auto& quest : pendingProgress->player.quests)
            if (std::binary_search(historyIds.begin(), historyIds.end(), quest.id)) return;
        self.completedQuestIds = std::move(historyIds); historyRevision = collectingHistory;
        collectingHistory = 0; historyReceived.clear();
        auto pending = std::move(*pendingProgress); pendingProgress.reset();
        applyProgress(std::move(pending.player), pending.sequence);
    }
    void receiveHistory(Reader& r) {
        const auto guid = r.u64(); const auto revision = r.u32(), count = r.u32();
        const auto page = r.u16(), entries = r.u16();
        const size_t pages = std::max(size_t(1), (size_t(count) + HistoryPageEntries - 1) / HistoryPageEntries);
        if (guid != self.guid || !revision || count > LocalGameplay::MaxCompletedQuests ||
            pages > MaxHistoryPages || page >= pages || entries > HistoryPageEntries ||
            size_t(entries) != std::min(HistoryPageEntries, size_t(count) - page * HistoryPageEntries)) return;
        std::vector<uint32_t> chunk; chunk.reserve(entries);
        for (unsigned i = 0; i < entries; ++i) chunk.push_back(r.u32());
        if (!r.done() || !validHistory(chunk)) return;
        if (revision == historyRevision) {
            // A lost ACK causes a retransmission after the completed buffer was
            // released. Verify it against the committed history before ACKing.
            if (count != self.completedQuestIds.size() ||
                !std::equal(chunk.begin(), chunk.end(), self.completedQuestIds.begin() + page * HistoryPageEntries)) return;
        } else {
            if (historyRevision && !newer(revision, historyRevision)) return;
            if (revision != collectingHistory) {
                if (collectingHistory && !newer(revision, collectingHistory)) return;
                collectingHistory = revision; collectingHistoryCount = count;
                historyIds.assign(count, 0); historyReceived.assign(pages, false);
            }
            if (count != collectingHistoryCount || pages != historyReceived.size()) return;
            const size_t begin = page * HistoryPageEntries;
            if (historyReceived[page] && !std::equal(chunk.begin(), chunk.end(), historyIds.begin() + begin)) return;
            std::copy(chunk.begin(), chunk.end(), historyIds.begin() + begin); historyReceived[page] = true;
            if (std::all_of(historyReceived.begin(), historyReceived.end(), [](bool value) { return value; })) {
                if (!validHistory(historyIds)) { historyReceived.assign(pages, false); return; }
                // Completion is monotonic; a new revision cannot remove IDs.
                if (!std::includes(historyIds.begin(), historyIds.end(), self.completedQuestIds.begin(), self.completedQuestIds.end())) return;
                // Keep fully received pages until the matching owner progress
                // is available; active log and completed history change together.
                commitHistoryProgress();
            }
        }
        Writer ack; ack.u32(revision); ack.u16(page); send(Message::HistoryAck, session, ack, host); lastSeen = now;
    }
    void world(const Peer& peer, uint32_t tick) {
        // Each independently checked datagram fits below Ethernet's usual MTU.
        // Bounded pages are assembled atomically by the client.
        std::vector<LocalRealmNpc> actors;
        const auto* player = findSaved(peer.guid); if (!player) return;
        for (const auto& npc : gameplay.npcs()) if (npc.mapId == player->player.mapId && npc.instanceId == player->player.instanceId &&
                                                      gameplay.npcVisibleTo(player->player, npc)) {
            auto copy = npc; copy.hostile = gameplay.canAttack(player->player, npc); copy.aggressive = gameplay.isAggressive(player->player, npc);
            copy.playerThreat=localThreatView(npc,player->player);
            copy.viewerVehicleCombat=player->player.vehicleGuid && localCombatWithNpc(player->player,npc);
            actors.push_back(std::move(copy));
        }
        const size_t parts = std::max(size_t(1), (actors.size() + NpcsPerPage - 1) / NpcsPerPage);
        for (size_t part = 0; part < parts; ++part) {
            Writer w; w.u32(tick); w.u8(uint8_t(part)); w.u8(uint8_t(parts));
            const size_t begin = part * NpcsPerPage, end = std::min(begin + NpcsPerPage, actors.size());
            w.u8(uint8_t(end - begin));
            w.u32(player->player.mapId);w.u32(player->player.instanceId);w.u32(player->player.positionRevision);
            for (size_t index = begin; index < end; ++index) writeNpc(w, actors[index]);
            send(Message::Npcs, peer.session, w, peer.address);
        }
    }
    /// The owned creatures standing where this guest is, paged like the NPC
    /// deck and sent from the same places at the same rate. Nothing here is a
    /// command: a guest renders what the authority owns and never summons,
    /// moves or retires one itself.
    void petDeck(const Peer& peer, uint32_t tick) {
        const auto* player = findSaved(peer.guid); if (!player) return;
        std::vector<const LocalRealmPet*> summons;
        for (const auto& summon : gameplay.pets())
            if (summon.mapId == player->player.mapId && summon.instanceId == player->player.instanceId)
                summons.push_back(&summon);
        const size_t parts = std::max(size_t(1), (summons.size() + PetsPerPage - 1) / PetsPerPage);
        for (size_t part = 0; part < parts; ++part) {
            Writer w; w.u32(tick); w.u8(uint8_t(part)); w.u8(uint8_t(parts));
            const size_t begin = part * PetsPerPage, end = std::min(begin + PetsPerPage, summons.size());
            w.u8(uint8_t(end - begin));
            w.u32(player->player.mapId);w.u32(player->player.instanceId);w.u32(player->player.positionRevision);
            for (size_t index = begin; index < end; ++index) writePet(w, *summons[index]);
            send(Message::Pets, peer.session, w, peer.address);
        }
    }
    void actionResult(const Peer& peer) {
        Writer w; w.u32(peer.lastCommand); w.u8(peer.lastCommandSuccess ? 1 : 0); w.text(peer.lastCommandStatus);
        send(Message::ActionResult, peer.session, w, peer.address);
    }
    void merchantState(Peer& peer) {
        const auto* record = findSaved(peer.guid);
        if (!record || !peer.merchantGuid || !peer.merchantRequest || now - peer.lastMerchantQuery > 3.0) return;
        const auto& player = record->player;
        const bool allowed = !player.dead && !player.flight.active &&
            gameplay.serviceNpc(player, kLocalNpcFlagAnyVendor, peer.merchantGuid);
        const auto stock = allowed ? gameplay.vendorStock(player, peer.merchantGuid) : std::vector<uint32_t>{};
        if (stock.size() > MerchantOffersPerPage * MaxMerchantPages) return;
        const size_t parts = std::max(size_t(1), (stock.size() + MerchantOffersPerPage - 1) / MerchantOffersPerPage);
        const uint32_t tick = ++merchantTick ? merchantTick : ++merchantTick;
        for (size_t part = 0; part < parts; ++part) {
            const auto begin = part * MerchantOffersPerPage, end = std::min(begin + MerchantOffersPerPage, stock.size());
            Writer w; w.u32(peer.merchantRequest); w.u64(peer.merchantGuid); w.u32(tick);
            w.u8(allowed ? 1 : 0); w.u8(uint8_t(part)); w.u8(uint8_t(parts)); w.u8(uint8_t(end - begin));
            writeBuyback(w, allowed ? player.buybackSerial : 0, allowed ? player.buyback : std::vector<LocalMerchantBuyback>{});
            for (size_t i = begin; i < end; ++i) {
                w.u32(stock[i]); w.u32(uint32_t(gameplay.vendorRemaining(player, stock[i], peer.merchantGuid)));
            }
            send(Message::MerchantState, peer.session, w, peer.address);
        }
        peer.lastMerchantSnapshot = now;
    }
    void receiveMerchantQuery(Peer& peer, Reader& r) {
        const auto request = r.u32(); const auto guid = r.u64();
        if (!r.done() || !request || (request != peer.merchantRequest && !newer(request, peer.merchantRequest)) ||
            (request == peer.merchantRequest && guid != peer.merchantGuid)) return;
        // Bound work even when a connected owner floods valid queries. A
        // changed selection will be retried by its normal one-second refresh.
        if (peer.lastMerchantQuery >= 0 && now - peer.lastMerchantQuery < 0.1) return;
        peer.merchantRequest = request; peer.merchantGuid = guid;
        peer.lastMerchantQuery = now; peer.lastSeen = now;
        merchantState(peer);
    }
    void receiveMerchantState(Reader& r) {
        const auto request = r.u32(); const auto guid = r.u64(); const auto tick = r.u32();
        const auto allowed = r.u8(), part = r.u8(), parts = r.u8(), count = r.u8();
        if (request != merchantRequest || !guid || guid != merchantGuid || !tick || !newer(tick, merchantSequence) ||
            allowed > 1 || !parts || parts > MaxMerchantPages || part >= parts || count > MerchantOffersPerPage ||
            (part + 1 < parts && count != MerchantOffersPerPage) || (parts > 1 && !count)) return;
        uint32_t serial = 0; std::vector<LocalMerchantBuyback> buyback;
        if (!readBuyback(r, serial, buyback) || (!allowed && (count || serial || !buyback.empty() || parts != 1))) return;
        for (const auto& row : buyback) if (!gameplay.content().item(row.itemId)) return;
        std::vector<MerchantOfferState> chunk;
        for (unsigned i = 0; i < count; ++i) {
            const auto item = r.u32(), value = r.u32();
            if (!item || !gameplay.content().item(item) || (value > INT32_MAX && value != UINT32_MAX)) return;
            chunk.push_back({item, value == UINT32_MAX ? -1 : int32_t(value)});
        }
        if (!r.done()) return;
        if (tick != collectingMerchant) {
            if (collectingMerchant && !newer(tick, collectingMerchant)) return;
            collectingMerchant = tick; merchantParts = parts; merchantReceived.fill(false);
            collectingMerchantAllowed = allowed != 0; collectingBuybackSerial = serial; collectingBuyback = buyback;
            for (auto& rows : merchantChunks) rows.clear();
        }
        if (parts != merchantParts || collectingMerchantAllowed != (allowed != 0) ||
            collectingBuybackSerial != serial || collectingBuyback != buyback) return;
        merchantChunks[part] = std::move(chunk); merchantReceived[part] = true;
        std::vector<MerchantOfferState> all;
        for (unsigned i = 0; i < parts; ++i) {
            if (!merchantReceived[i]) return;
            for (const auto& row : merchantChunks[i]) {
                for (const auto& previous : all) if (previous.itemId == row.itemId) return;
                all.push_back(row);
            }
        }
        remoteMerchant = std::move(all); remoteBuyback = std::move(buyback);
        merchantSequence = tick; lastSeen = now;
    }
    /// Push the auction board to one guest, paged. Sent from the same place the
    /// NPC list is, at the same rate: the board changes when a bot lists or a
    /// listing expires, both of which a browsing player needs to see.
    void auctionBoard(const Peer& peer, uint32_t tick) {
        const auto& board = botDirector.auctions();
        const size_t parts = std::max(size_t(1), (board.size() + AuctionsPerPage - 1) / AuctionsPerPage);
        for (size_t part = 0; part < parts; ++part) {
            Writer w; w.u32(tick); w.u8(uint8_t(part)); w.u8(uint8_t(parts));
            const size_t begin = part * AuctionsPerPage;
            const size_t end = std::min(begin + AuctionsPerPage, board.size());
            w.u8(uint8_t(end - begin));
            for (size_t index = begin; index < end; ++index) writeAuction(w, board[index]);
            send(Message::Auctions, peer.session, w, peer.address);
        }
    }
    void receiveAuctions(Reader& r) {
        const auto tick = r.u32(); const auto part = r.u8(), parts = r.u8(), count = r.u8();
        if (!tick || !parts || parts > MaxAuctionPages || part >= parts ||
            count > AuctionsPerPage || !newer(tick, auctionSequence)) return;
        std::vector<LocalAuction> chunk;
        for (unsigned index = 0; index < count; ++index) {
            auto a = readAuction(r, gameplay.content()); if (!r.valid) return; chunk.push_back(std::move(a));
        }
        if (!r.done()) return;
        if (tick != collectingAuctions) {
            if (collectingAuctions && !newer(tick, collectingAuctions)) return;
            collectingAuctions = tick; auctionParts = parts; auctionReceived.fill(false);
            for (auto& entries : auctionChunks) entries.clear();
        }
        if (parts != auctionParts) return;
        auctionChunks[part] = std::move(chunk); auctionReceived[part] = true;
        for (unsigned index = 0; index < parts; ++index) if (!auctionReceived[index]) return;
        std::vector<LocalAuction> all;
        for (unsigned index = 0; index < parts; ++index) for (auto& a : auctionChunks[index]) {
            // Ids identify a listing for the whole of its life; two with the
            // same id would make bid and buyout ambiguous.
            for (const auto& prior : all) if (prior.id == a.id) return;
            all.push_back(std::move(a));
        }
        if (all.size() > LocalBotDirector::MaxAuctions) return;
        remoteAuctions = std::move(all); auctionSequence = tick; lastSeen = now;
    }
    /// Run one command against the authority. Every action a client can send
    /// arrives here, whether it came over the wire from a guest or straight
    /// from the host's own interface, so the rules are applied once.
    ///
    /// The auction actions are separated out because the board is not part of
    /// the gameplay ruleset: it belongs to the bot director, which owns the
    /// listings and the gold that moves between them.
#include "local_mail_authority.inc"
#include "local_lfg_authority.inc" // 4.917
#include "local_calendar_authority.inc" // 4.920
#include "local_ticket_authority.inc" // P20
    bool projectStableOwnerFor(LocalRealmPlayer& player,uint64_t master,uint32_t requestId,
                              LocalStableOwnerView& out) {
        // Player reference must come from the active authority/session, not
        // a client-provided owner GUID or a copied saved/offline character.
        if(!authoritative()||socialPlayer(player.guid)!=&player||!requestId||
           stableOwnerViewSerial==UINT64_MAX)return false;
        LocalStableOwnerView context;context.owner=player.guid;
        context.requestId=requestId;context.revision=stableOwnerViewSerial+1;
        if(master) {
            if(player.dead||player.ghost||!player.health||player.flight.active||
               !stableMasterReachable(player,master))return false;
            const auto* record=findSaved(player.guid);if(!record)return false;
            context.master=master;context.map=player.mapId;context.instance=player.instanceId;
            context.positionRevision=player.positionRevision;
            if(!projectLocalStableOwnerView(record->petStable,stableSlotPrices,std::move(context),out))return false;
        } else {
            // A close carries no private pet, price or world data.
            if(!validLocalStableOwnerView(context))return false;
            out=std::move(context);
        }
        ++stableOwnerViewSerial;return true;
    }
    // WorldSession::CheckStableMaster: the player itself while it holds
    // SPELL_AURA_OPEN_STABLE (Call Stabled Pet), otherwise a stable master.
    bool stableMasterReachable(const LocalRealmPlayer& player,uint64_t master) {
        return master==player.guid?gameplay.hasOpenStableAura(player.guid):gameplay.serviceNpc(player,kLocalNpcFlagStableMaster,master)!=nullptr;
    }
#include "local_stable_authority.inc"
    bool admitPetBirth(LocalRealmPlayer& owner,LocalRealmPet& actor) {
        // A playerbot's pet: the same admission against its transient stable (botStables) and number range.
        const bool bot=authoritative()&&botOwner(owner);
        if(!authoritative()||(!bot&&socialPlayer(owner.guid)!=&owner)||actor.ownerGuid!=owner.guid||
           actor.kind!=LocalPetKind::Controlled||!validLocalPet(actor)||
           (!bot&&!validStableRecords(saved,nextStablePetNumber)))return false;
        auto* record=bot?nullptr:findSaved(owner.guid);if(!bot&&!record)return false;
        auto& stable=bot?botStables[owner.guid]:record->petStable;
        auto& counter=bot?nextBotPetNumber:nextStablePetNumber;
        auto staged=stable;
        // a hunter pet (HUNTER_PET) beside the warlock's SUMMON_PET.
        const bool hunter=actor.petType==1;
        const auto type=hunter?LocalStablePetType::Hunter:LocalStablePetType::Summon;
        if(actor.petNumber) {
            const auto selected=hunter?localPetInfoForLoad(staged,0,actor.petNumber,false):localPetInfoForLoad(staged,actor.entry,0,false);
            if(!selected.first||selected.first->petNumber!=actor.petNumber||
                selected.first->type!=type||
                actor.name!=selected.first->name||actor.displayId!=selected.first->displayId||
                uint8_t(actor.react)!=selected.first->reactState)return false;
            for(const auto& live:gameplay.pets())
                if(live.guid!=actor.guid&&live.petNumber==actor.petNumber)return false;
            if(!localPromoteStablePetForLoad(staged,actor.petNumber))return false;
            stable=std::move(staged);dirty=dirty||!bot;return true;
        }
        if(counter>UINT32_MAX)return false;
        // Source must LoadPetFromDB for a remembered same-entry pet, rather
        // than silently allocating a replacement identity. Loading is a
        // separate lifecycle block; do not fake that operation here.
        if(localPetInfoForLoad(staged,actor.entry,0,false).first)return false;
        // InitTamedPet: no current pet and no unslotted hunter pet.
        if(hunter&&(staged.currentPet||staged.unslottedHunterPet()))return false;
        const auto number=uint32_t(counter);
        for(const auto& live:gameplay.pets())if(live.petNumber==number)return false;
        LocalStablePetInfo info;
        info.petNumber=number;info.creatureId=actor.entry;info.displayId=actor.displayId;
        info.level=actor.level;info.reactState=uint8_t(actor.react);info.name=actor.name;
        info.health=actor.health;info.mana=actor.resourceType==0||hunter?actor.power:0;
        info.createdBySpellId=actor.summonSpellId;info.type=type;
        if(hunter){info.happiness=actor.petHappiness;info.experience=actor.petExperience;}
        const auto timestamp=std::time(nullptr);
        if(timestamp>=0&&uint64_t(timestamp)<=UINT32_MAX)info.lastSaveTime=uint32_t(timestamp);
        if(staged.currentPet)staged.unslottedPets.push_back(std::move(*staged.currentPet));
        staged.currentPet=std::move(info);
        if(!validLocalPetStable(staged))return false;
        // All allocations/validation precede this synchronous commit. No
        // client chooses the number; the public actor codec stays unchanged.
        stable=std::move(staged);actor.petNumber=number;
        ++counter;dirty=dirty||!bot;return true;
    }
    // WorldSession::HandlePetRename: the current hunter pet that still has UNIT_CAN_BE_RENAMED takes the name
    // (ObjectMgr::CheckPetName); the flag goes and the stable's current pet is saved with the name and `renamed`.
    // Player::ReportedAfkBy: a teammate in the same battleground in progress for 4 minutes (2 of preparation, 2 of
    // play), neither Idle nor Inactive, once per reporter, each reporter at most 15 times (CanReportAfkDueToLimit);
    // the third report casts Idle 43680.
    bool executeReportAfk(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        const auto* match=battlegroundDirector.match(player.guid);
        auto* target=cmd.target?battlegroundPlayer(cmd.target):nullptr;
        if(!match||!target||target->guid==player.guid||match->phase!=LocalBgPhase::Active||match->key.arenaSize){result="You can't report that player";return false;}
        const auto* targetMatch=battlegroundDirector.match(target->guid);
        const auto team=[&](uint64_t guid){for(const auto& m:match->players)if(m.guid==guid)return int(m.team);return -1;};
        if(!targetMatch||targetMatch->id!=match->id||team(player.guid)<0||team(player.guid)!=team(target->guid)){result="You can't report that player";return false;}
        if(battlegroundNow()<match->activeAt+120000){result="Report AFK";return true;}
        if(std::find(target->afkReporters.begin(),target->afkReporters.end(),player.guid)!=target->afkReporters.end()||target->afkIdleMs||target->afkInactiveMs){result="Report AFK";return true;}
        if(player.afkReportsMade++>=15){result="Report AFK";return true;}
        target->afkReporters.push_back(player.guid);
        if(target->afkReporters.size()>=3){target->afkIdleMs=60000;target->afkReporters.clear();LOG_INFO("[LOCAL_BATTLEGROUND] idle player=",target->guid);}
        result="Report AFK";return true;
    }
    bool executePetRename(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        if(!authoritative()||socialPlayer(player.guid)!=&player){result="Your pet cannot be renamed";return false;}
        auto* record=findSaved(player.guid);
        if(!record||!validLocalPetStable(record->petStable)||!record->petStable.currentPet){result="Your pet cannot be renamed";return false;}
        const auto beforeStable=record->petStable;
        std::string why;const auto number=gameplay.renamePet(player.guid,cmd.target,cmd.guildText,why);
        if(!number){result=why;return false;}
        auto& current=*record->petStable.currentPet;
        if(current.petNumber==number){current.name=cmd.guildText;current.wasRenamed=true;dirty=true;}
        result="Pet renamed";return true;
    }
    // WorldSession::HandleStablePet: the summoned (alive) hunter pet, or the one healthy unsummoned one, into
    // the first free purchased slot.
    bool executeStablePet(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        auto fail=[&]{result="You can't stable your pet right now";return false;};
        if(!authoritative()||socialPlayer(player.guid)!=&player||cmd.id||player.dead||!player.health||
           !stableMasterReachable(player,cmd.target))return fail();
        auto* record=findSaved(player.guid);
        if(!record||!validLocalPetStable(record->petStable))return fail();
        const auto* live=gameplay.controlledPet(player.guid);
        uint32_t number=0;
        if(live) {
            if(live->dead||!live->health||live->petType!=1||!live->petNumber)return fail();
            number=live->petNumber;
        } else {
            const auto& unslotted=record->petStable.unslottedPets;
            if(unslotted.size()!=1||!unslotted[0].health||unslotted[0].type!=LocalStablePetType::Hunter)return fail();
            number=unslotted[0].petNumber;
        }
        size_t slot=0;
        while(slot<record->petStable.maxStabledPets&&record->petStable.stabledPets[slot])++slot;
        if(slot>=record->petStable.maxStabledPets){result="You do not have a free stable slot";return false;}
        if(live) { // RemovePet: NOT_IN_SLOT first, then into the stable slot
            std::string why;LocalRealmCommand dismiss{LocalAction::DismissPet,live->guid,0};
            if(!executeCommand(player,dismiss,why))return fail();
            record=findSaved(player.guid);if(!record)return fail();
        }
        auto staged=record->petStable;
        const auto it=std::find_if(staged.unslottedPets.begin(),staged.unslottedPets.end(),[&](const auto& pet){return pet.petNumber==number;});
        if(it==staged.unslottedPets.end())return fail();
        staged.stabledPets[slot]=std::move(*it);staged.unslottedPets.erase(it);
        if(!validLocalPetStable(staged))return fail();
        record->petStable=std::move(staged);dirty=true;
        result="Pet stabled";return true;
    }
    // WorldSession::HandleUnstablePet: the stabled pet becomes the current one and is summoned; a summoned
    // or unsummoned hunter pet takes its slot.
    bool executeUnstablePet(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        auto fail=[&]{result="You can't take that pet out right now";return false;};
        if(!authoritative()||socialPlayer(player.guid)!=&player||!cmd.id||!stableMasterReachable(player,cmd.target))return fail();
        auto* record=findSaved(player.guid);
        if(!record||!validLocalPetStable(record->petStable))return fail();
        const auto stabled=std::find_if(record->petStable.stabledPets.begin(),record->petStable.stabledPets.end(),
            [&](const auto& pet){return pet&&pet->petNumber==cmd.id;});
        if(stabled==record->petStable.stabledPets.end())return fail();
        const auto* tameable=localTameableCreature((*stabled)->creatureId);
        if(!tameable)return fail();
        if(tameable->exotic&&!localPlayerHasSpell(player,kLocalBeastMasterySpell)){result="You cannot control exotic pets";return false;} // STABLE_ERR_EXOTIC
        uint32_t previous=0;
        if(const auto* live=gameplay.controlledPet(player.guid)) {
            if(live->dead||!live->health||live->petType!=1||!live->petNumber)return fail();
            previous=live->petNumber;
            std::string why;LocalRealmCommand dismiss{LocalAction::DismissPet,live->guid,0};
            if(!executeCommand(player,dismiss,why))return fail();
            record=findSaved(player.guid);if(!record)return fail();
        } else if(record->petStable.unslottedPets.size()==1) {
            const auto& pet=record->petStable.unslottedPets[0];
            if(record->petStable.currentPet||!pet.health||pet.type!=LocalStablePetType::Hunter)return fail();
            previous=pet.petNumber;
        } else if(record->petStable.currentPet||!record->petStable.unslottedPets.empty())return fail();
        auto staged=record->petStable;
        if(previous) { // the previous pet goes in as current so that the load swaps it into the slot
            const auto it=std::find_if(staged.unslottedPets.begin(),staged.unslottedPets.end(),[&](const auto& pet){return pet.petNumber==previous;});
            if(it==staged.unslottedPets.end()||staged.currentPet)return fail();
            staged.currentPet=std::move(*it);staged.unslottedPets.erase(it);
        }
        if(!localPromoteStablePetForLoad(staged,cmd.id))return fail();
        record->petStable=std::move(staged);dirty=true;
        if(!gameplay.summonStablePet(player,activePlayers())) {
            // LoadPetFromDB failed: the current pet goes back out of the slot.
            record=findSaved(player.guid);
            if(record&&record->petStable.currentPet){auto back=record->petStable;back.unslottedPets.push_back(std::move(*back.currentPet));back.currentPet.reset();
                if(validLocalPetStable(back))record->petStable=std::move(back);}
            return fail();
        }
        result="Pet unstabled";return true;
    }
    bool executeStableSlotPurchase(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        // Actual command carries only the NPC GUID, never a quoted price or
        // slot count. Session identity selects the private durable stable.
        if(!authoritative()||socialPlayer(player.guid)!=&player||!cmd.target||
           cmd.id||cmd.bid||cmd.buyout||cmd.durationMinutes||cmd.serviceNpcGuid||
           cmd.bankSourceCount||cmd.bankDestinationCount||cmd.auctionCount!=1||!cmd.arenaTeamName.empty()||
           !cmd.mailRecipient.empty()||!cmd.mailSubject.empty()||!cmd.mailBody.empty()||
           !cmd.mailAttachments.empty()||cmd.vehicleAimYaw||cmd.vehicleAimPitch) {
            result="Invalid stable slot purchase";return false;
        }
        if(player.dead||player.ghost||!player.health||player.flight.active||
           !stableMasterReachable(player,cmd.target)) {
            result="Stable master is unavailable";return false;
        }
        auto* record=findSaved(player.guid);
        if(!record||!validLocalPetStable(record->petStable)) {
            result="Invalid durable pet stable";return false;
        }
        const auto price=stableSlotPrices.nextPrice(record->petStable.maxStabledPets);
        if(!price) {result="Stable slot price unavailable or all four slots purchased";return false;}
        if(player.money<*price) {result="Stable failed: not enough money.";return false;}
        const auto beforePlayer=player;const auto beforeStable=record->petStable;
        const auto* localRecord=findSaved(self.guid);
        const auto beforeSavedSelf=localRecord?localRecord->player:LocalRealmPlayer{};
        const bool beforeDirty=dirty;
        player.money-=*price;++record->petStable.maxStabledPets;
        if(!saveRealm()) {
            player=beforePlayer;record->petStable=beforeStable;
            // saveRealm refreshes the saved host player before validation.
            if(auto* local=findSaved(self.guid))local->player=beforeSavedSelf;
            dirty=beforeDirty;
            result="Stable slot purchase was not saved; money and slots restored";return false;
        }
        result="Stable slot purchased.";
        LOG_INFO("[LOCAL_STABLE] purchased owner=",player.guid," npc=",cmd.target,
                 " slots=",record->petStable.maxStabledPets," copper=",*price);
        return true;
    }
    // P20 WorldSession::HandleLogoutRequestOpcode: Instant when resting out of combat or on a taxi (RBAC_PERM_INSTANT_LOGOUT
    // is a GM's; no one holds it on a LAN realm); LogoutResult 1 in combat unless resting, 3 jumping or falling, 2 dueling
    // (the AFK prevention configs default off; the GM freeze aura 9454 has no LAN command that casts it). A refusal ends
    // there; an instant logout is LogoutPlayer at once; otherwise a character that CanFreeMove sits down (when standing),
    // is rooted and stunned, and ShouldLogOut takes it out twenty seconds later. HandleLogoutCancelOpcode: the timer
    // cleared, LogoutCancelAck, and a held character stands up and is freed. A repeated request restarts the timer.
    bool executeLogout(LocalRealmPlayer& player, const LocalRealmCommand& cmd, std::string& result) {
        if(cmd.target||cmd.id||cmd.bid){result="Invalid logout";return false;}
        const auto standTo=[&](uint8_t state){std::string why;LocalRealmCommand stand{LocalAction::StandStateChange,0,state,0};
            if(!gameplay.execute(player,stand,activePlayers(),why))LOG_WARNING("[LOCAL_LOGOUT] stand state ",unsigned(state),": ",why);};
        const bool wasHeld=player.logoutPhase==kLocalLogoutCounting&&(player.logoutFlags&kLocalLogoutHeld);
        if(!++player.logoutSerial)++player.logoutSerial;
        player.logoutResult=0;player.logoutFlags=0;player.logoutStartedAt=0;
        if(cmd.action==LocalAction::LogoutCancel) {
            player.logoutPhase=kLocalLogoutCancelled;
            if(wasHeld)standTo(kLocalStandStateStand); // RemoveUnitFlag(UNIT_FLAG_STUNNED), SetRooted(false), SetStandState(STAND)
            result="Logout cancelled";return true;
        }
        const bool combat=gameplay.combatActive(player),resting=player.restFlags!=0;
        const bool instant=(resting&&!combat)||player.flight.active;
        uint8_t reason=0;
        if(combat&&!resting)reason=1;
        else if(player.moveFlags&(kLocalMoveFalling|kLocalMoveFallingFar))reason=3;
        else if(std::any_of(duels.begin(),duels.end(),[&](const auto& d){return d.live()&&d.side(player.guid)>=0;}))reason=2;
        player.logoutResult=reason;player.logoutFlags=instant?kLocalLogoutInstant:0;
        if(reason){player.logoutPhase=kLocalLogoutRefused;result="You can't log out now";return true;}
        if(instant){player.logoutPhase=kLocalLogoutComplete;lfgLogout(player);result="Logging out";return true;} // P20 LAN268 OnPlayerLogout
        player.logoutPhase=kLocalLogoutCounting;player.logoutStartedAt=now;
        // Player::CanFreeMove: no stun, root, fear or confusion, no taxi, no charmer (a held character keeps its state).
        const auto control=localPlayerControl(player,gameplay.content());
        if(wasHeld||(!control&&!player.flight.active&&!player.dead)) {
            player.logoutFlags|=kLocalLogoutHeld;
            if(player.standState==kLocalStandStateStand)standTo(1); // UNIT_STAND_STATE_SIT
        }
        result="Logging out in 20 seconds";return true;
    }
    // WorldSession::ShouldLogOut (_logoutTime + 20 s) for every online character: LogoutPlayer - the owner's client sees
    // SMSG_LOGOUT_COMPLETE in its progress and leaves the world (a guest's Leave, the host's own return to the menu).
    void maintainLogouts() {
        if(!authoritative())return;
        const auto tick=[&](LocalRealmPlayer* p){
            if(p&&p->logoutPhase==kLocalLogoutCounting&&now-p->logoutStartedAt>=kLocalLogoutSeconds){p->logoutPhase=kLocalLogoutComplete;p->logoutFlags=0;p->logoutStartedAt=0;lfgLogout(*p);}}; // LogoutPlayer: the hold ends with the session (P20 LAN268 OnPlayerLogout)
        tick(socialPlayer(self.guid));
        for(const auto& peer:peers)tick(socialPlayer(peer.guid));
    }
    bool answeringQuestShare=false; // P20 LAN267
    bool runCommand(LocalRealmPlayer& player, const LocalRealmCommand& cmd, std::string& result) {
        if(cmd.action==LocalAction::LogoutRequest||cmd.action==LocalAction::LogoutCancel)return executeLogout(player,cmd,result); // P20
        if(cmd.action==LocalAction::TextEmote)recordPlayerEmote(player,cmd.id,cmd.target); // P20 LAN267 before the creature's RECEIVE_EMOTE
        // P20 LAN267 the answer to a shared quest (4.1005 QuestShareAnswer) is relayed to its sharer once the realm took it:
        // a decline always, an accept when the quest was added (a refused accept leaves the share open, as it was).
        if(cmd.action==LocalAction::QuestShareAnswer&&player.questShareId&&player.questShareId==cmd.id&&!answeringQuestShare) {
            const uint64_t sharer=player.questShareFrom;answeringQuestShare=true;
            const bool ok=runCommand(player,cmd,result);answeringQuestShare=false;
            if(ok)recordQuestPushResult(sharer,player.guid,cmd.id,cmd.bid?2:3);
            return ok;
        }
        if((cmd.action>=LocalAction::ReadyStart && cmd.action<=LocalAction::TradeCancel)||cmd.action==LocalAction::TradeEnchant)return executeSocial(player,cmd,result); // 4.1045
        if(cmd.action>=LocalAction::DuelRequest && cmd.action<=LocalAction::DuelCancel)return executeDuel(player,cmd,result); // 4.850
        if(localGuildAction(cmd.action))return executeGuild(player,cmd,result); // 4.852
        if(cmd.action==LocalAction::PetRename)return executePetRename(player,cmd,result); // 4.1020
        if(cmd.action==LocalAction::StablePet)return executeStablePet(player,cmd,result); // 4.1037
        if(cmd.action==LocalAction::UnstablePet)return executeUnstablePet(player,cmd,result); // 4.1037
        if(cmd.action==LocalAction::ReportPvpAfk)return executeReportAfk(player,cmd,result); // 4.1028
        if(localPetitionAction(cmd.action))return executePetition(player,cmd,result); // 4.962
        if(localLfgAction(cmd.action))return executeLfg(player,cmd,result); // 4.917
        if(cmd.action==LocalAction::PartyRemove&&lfg.isLfgGroup(lfgGroupOf(player.guid)))return lfgKickVote(player,cmd.target,result);
        if(cmd.action==LocalAction::RandomRoll)return executeRoll(player,cmd,result); // 4.854
        // the leader's loot method; a member's roll vote.
        if(cmd.action==LocalAction::LootMethod){partyDirector.prune(now,partyActors());const bool ok=partyDirector.setLootRules(player.guid,uint8_t(std::min<uint32_t>(cmd.id,255)),uint8_t(std::min<uint32_t>(cmd.bid,255)),cmd.target /* 4.1492 the master looter */,result);
            if(ok){syncParty(true);for(auto& recipient:peers)sendParty(recipient);commitParty(partyViewFor(self.guid));}return ok;}
        if(cmd.action==LocalAction::LootRollVote){const bool ok=gameplay.voteLootRoll(player.guid,cmd.id,uint8_t(std::min<uint32_t>(cmd.bid,255)),activePlayers(),result);
            if(ok){++lootRollRevision;maintainLootRolls();}return ok;}
        // CMSG_LOOT_MASTER_GIVE: saved as a transaction (the receiver's bags and the held item roll back together).
        if(cmd.action==LocalAction::MasterLootGive){const bool ok=gameplay.giveMasterLoot(player.guid,cmd.id,cmd.target,activePlayers(),result);
            if(ok)maintainMasterLoot();return ok;}
        if(cmd.action==LocalAction::RaidMark){const bool ok=executeRaidMark(player,cmd,result);if(ok){syncParty(true);for(auto& recipient:peers)sendParty(recipient);commitParty(partyViewFor(self.guid));}return ok;} // 4.855
        maintainSocial();
        if(cmd.action==LocalAction::ArenaTeamRoster)return executeArenaTeamRoster(player,cmd,result);
        if(activeTrade(player.guid) && cmd.action!=LocalAction::StopAttack && cmd.action!=LocalAction::CancelCast){result="Finish or cancel the trade first";return false;}
        if(cmd.action==LocalAction::BuyStableSlot)return executeStableSlotPurchase(player,cmd,result);
        if(cmd.action>=LocalAction::ArenaTeamCreate&&cmd.action<=LocalAction::ArenaTeamDisband)return executeArenaTeam(player,cmd,result);
        if(mailActionKind(cmd.action))return executeMail(player,cmd,result);
        if(battlegroundTransfers.count(player.guid)) {
            if(cmd.action==LocalAction::LeaveInstance)return leaveCurrentBattleground(player,cmd,result);
            if(cmd.action==LocalAction::ReturnHome||cmd.action==LocalAction::HearthAndResurrect||cmd.action==LocalAction::EnterPortal||
               cmd.action==LocalAction::ResetInstances||cmd.action==LocalAction::BoardTransport) {
                result="Leave the battlefield through its departure action";return false;
            }
        }
        if(cmd.action==LocalAction::RepairEquipment&&cmd.id==200)return executeGuildRepair(player,cmd,result); // 4.997
        const bool portal=(cmd.action==LocalAction::EnterPortal && !localScriptedPortal(cmd.id)) || cmd.action==LocalAction::LeaveInstance ||
            cmd.action==LocalAction::ResetInstances ||
            cmd.action==LocalAction::Respawn || cmd.action==LocalAction::ReclaimCorpse || cmd.action==LocalAction::SpiritResurrect || cmd.action==LocalAction::ResurrectResponse || cmd.action==LocalAction::SelfRes ||
            cmd.action==LocalAction::ReturnHome || cmd.action==LocalAction::HearthAndResurrect /* 4.1665 */ || cmd.action==LocalAction::SetHome ||
            cmd.action==LocalAction::BoardTransport || cmd.action==LocalAction::LeaveTransport;
        const bool merchant=cmd.action==LocalAction::SellToVendor || cmd.action==LocalAction::BuyFromVendor || cmd.action==LocalAction::BuybackItem || cmd.action==LocalAction::RepairEquipment /* 4.872 */;
        const bool auction=cmd.action==LocalAction::ListAuction || cmd.action==LocalAction::CancelAuction ||
            cmd.action==LocalAction::BidAuction || cmd.action==LocalAction::BuyoutAuction;
        const auto* mountItem=cmd.action==LocalAction::UseItem?localAuctionMetadata(cmd.id):nullptr;
        const bool mountLearning=mountItem && mountItem->mountSpell;
        const bool companionLearning=cmd.action==LocalAction::UseItem&&localCompanionItem(cmd.id); // 4.1209 a companion item, spent as it teaches
        const auto* formCast=cmd.action==LocalAction::CastSpell?gameplay.content().spell(cmd.id):nullptr;
        const bool formAction=cmd.action==LocalAction::CancelForm||(formCast&&formCast->formId);
        const bool financial=cmd.action==LocalAction::AcceptQuest || cmd.action==LocalAction::SocketGems /* 4.863 */ || cmd.action==LocalAction::WrapItem /* P13 */ || cmd.action==LocalAction::MasterLootGive /* 4.1492 */ || cmd.action==LocalAction::AbandonQuest || cmd.action==LocalAction::UseGameObject || formAction||cmd.action==LocalAction::LearnTalent || cmd.action==LocalAction::ResetTalents || cmd.action==LocalAction::TrainRiding || cmd.action==LocalAction::DiscoverTaxi || cmd.action==LocalAction::TakeFlight || cmd.action==LocalAction::BankDepositFromSlot || cmd.action==LocalAction::BackpackMove || cmd.action==LocalAction::DestroyItem /* 4.976 */ || cmd.action==LocalAction::EquipBag || cmd.action==LocalAction::UnequipBag /* 4.1004 */ || cmd.action==LocalAction::QuestShareAnswer /* 4.1005 */ || cmd.action==LocalAction::BuyBankSlot || cmd.action==LocalAction::EquipBankBag || cmd.action==LocalAction::UnequipBankBag /* 4.1006 */ || cmd.action==LocalAction::BankWithdrawSlot || cmd.action==LocalAction::EquipItem || cmd.action==LocalAction::UnequipItem || mountLearning || companionLearning || cmd.action==LocalAction::Loot || cmd.action==LocalAction::LootItem || cmd.action==LocalAction::LootMoney /* P20 LAN269 */ || cmd.action==LocalAction::LootRelease /* P20 LAN270 a looted container is destroyed */ || cmd.action==LocalAction::SkinCreature || cmd.action==LocalAction::TurnInQuest || merchant || auction || cmd.action==LocalAction::BankDeposit || cmd.action==LocalAction::BankWithdraw || cmd.action==LocalAction::BankMove || cmd.action==LocalAction::BankDepositSlot ||
            cmd.action==LocalAction::CraftItem || cmd.action==LocalAction::SalvageItem /* 4.868 */ || cmd.action==LocalAction::UnlearnProfession ||
            cmd.action==LocalAction::LearnRecipe || cmd.action==LocalAction::LearnProfession ||
            cmd.action==LocalAction::TrainProfessionRank || cmd.action==LocalAction::LearnSpell ||
            // 2.89: a priced gossip option (Dual Talent Specialization) and a
            // glyph taken out of its socket.
            cmd.action==LocalAction::RemoveGlyph ||
            (cmd.action==LocalAction::GossipSelect && player.gossip.menuId==cmd.bid &&
             std::any_of(player.gossip.options.begin(),player.gossip.options.end(),[&](const auto& o){return o.id==cmd.id&&o.boxMoney;}));
        if(!financial && !portal)return executeCommand(player,cmd,result);
        ++arenaCommitDepth;
        struct ArenaCommitScope {
            Impl& realm;
            ~ArenaCommitScope(){if(!--realm.arenaCommitDepth)realm.observeArenaLifecycle();}
        } arenaCommitScope{*this};
        // Persist ownership, escrow and bags as one save before acknowledging a
        // successful transaction. Roll back RAM too when the atomic write fails.
        const auto priorPlayer=player;
        auto priorScriptActions=gameplay.scriptActionCheckpoint();
        const bool objectDialogueCommand=(localGameObjectIdOfGuid(cmd.target)||
            (cmd.target>>32)==(localTransientObjectGuid(0)>>32))&&
            (cmd.action==LocalAction::Interact||cmd.action==LocalAction::GossipSelect||
             cmd.action==LocalAction::AcceptQuest||cmd.action==LocalAction::TurnInQuest);
        std::vector<std::pair<LocalRealmPlayer*,LocalRealmPlayer>> priorObjectPlayers;
        if(objectDialogueCommand||cmd.action==LocalAction::MasterLootGive /* 4.1492 the receiver */)for(auto* member:activePlayers())
            if(member&&member!=&player)priorObjectPlayers.emplace_back(member,*member);
        std::optional<std::vector<LocalMasterLootItem>> priorMasterLoot; // 4.1492
        if(cmd.action==LocalAction::MasterLootGive||cmd.action==LocalAction::Loot /* the items it holds */)priorMasterLoot.emplace(gameplay.masterLootSnapshot());
        std::optional<std::vector<LocalGameObjectState>> priorGameObjects;
        if(cmd.action==LocalAction::UseGameObject||objectDialogueCommand)priorGameObjects.emplace(gameplay.gameObjectStates());
        // A talent reset can remove this caster's Earth Shield from an offline
        // saved recipient too. Restore every touched aura list if saving fails.
        std::vector<std::pair<LocalRealmPlayer*,std::vector<LocalStatAura>>> priorTalentAuras;
        if(cmd.action==LocalAction::ResetTalents)for(auto* owner:allAuraOwners())priorTalentAuras.emplace_back(owner,owner->statAuras);
        std::optional<std::vector<LocalInstanceState>> priorInstances;
        std::optional<std::vector<LocalInstanceRespawnState>> priorInstanceRespawns;
        std::optional<std::vector<LocalInstanceObjectState>> priorInstanceObjects;
        std::optional<std::vector<LocalInstanceEntryTime>> priorInstanceEntries;
        if(portal || cmd.action==LocalAction::UseGameObject||objectDialogueCommand) {
            priorInstances.emplace(gameplay.instances());
            priorInstanceObjects.emplace(gameplay.instanceObjectStates());
        }
        if(portal){priorInstanceRespawns.emplace(gameplay.instanceRespawns());priorInstanceEntries.emplace(gameplay.instanceEntryTimes());}
        // Loot may credit several wallets. Capture just their copper values,
        // not copies of every inventory/quest history in the active realm.
        std::vector<std::pair<LocalRealmPlayer*,uint32_t>> priorLootMoney;
        if(cmd.action==LocalAction::Loot||cmd.action==LocalAction::LootMoney)for(auto* member:activePlayers())
            priorLootMoney.emplace_back(member,member->money);
        const auto priorLootStores=gameplay.lootStoresState(); // P20 LAN270 every other source's Loot and the open windows
        std::optional<LocalCorpseLootState> priorCorpseLoot; // P20 LAN269 the corpse's slots, coin and lootable state
        if(cmd.action==LocalAction::Loot||cmd.action==LocalAction::LootItem||cmd.action==LocalAction::LootMoney)priorCorpseLoot.emplace(gameplay.corpseLootState(cmd.target));
        std::optional<LocalBotDirector> priorDirector;
        if(auction)priorDirector.emplace(botDirector);
        std::optional<LocalVendorInventory> priorStock;
        if(cmd.action==LocalAction::BuyFromVendor)priorStock.emplace(gameplay.vendorInventorySnapshot());
        const auto* localRecord=findSaved(self.guid);
        const auto priorSavedSelf=localRecord?localRecord->player:LocalRealmPlayer{};
        const bool bankAction=cmd.action==LocalAction::BankMove || cmd.action==LocalAction::BankDepositSlot || cmd.action==LocalAction::BankDeposit || cmd.action==LocalAction::BankWithdraw;
        if(!executeCommand(player,cmd,result)) {
            gameplay.restoreScriptActionCheckpoint(std::move(priorScriptActions));
            if(objectDialogueCommand) {
                player=priorPlayer;
                for(auto& [member,previous]:priorObjectPlayers)*member=std::move(previous);
            }
            if(bankAction)LOG_INFO("[LOCAL_BANK] rejected player=",player.guid," action=",int(cmd.action),
                " source=",cmd.id," quantity=",cmd.target," result=",result);
            return false;
        }
        if(saveRealm()) {
            if(cmd.action==LocalAction::TrainRiding || cmd.action==LocalAction::DiscoverTaxi || cmd.action==LocalAction::TakeFlight)
                LOG_INFO("[LOCAL_TRAVEL_TRANSACTION] saved player=",player.guid," action=",int(cmd.action)," riding=",player.ridingSkill," nodes=",player.knownTaxiNodes.size()," flight=",player.flight.pathId);
            if(mountLearning)LOG_INFO("[LOCAL_MOUNT_LEARN] saved player=",player.guid," item=",cmd.id," spell=",mountItem->mountSpell);
            if(companionLearning)LOG_INFO("[LOCAL_COMPANION_LEARN] saved player=",player.guid," item=",cmd.id);
            if(portal)LOG_INFO("[LOCAL_PARTY_INSTANCE] saved player=",player.guid," map=",player.mapId," instance=",player.instanceId);
            if(cmd.action==LocalAction::Loot)LOG_INFO("[LOCAL_GROUP_MONEY] saved npc=",cmd.target," collector=",player.guid);
            if(auction)LOG_INFO("[LOCAL_AUCTION] saved player=",player.guid," action=",int(cmd.action)," id=",cmd.id," next=",botDirector.nextAuctionId()," pending=",botDirector.deliveries().size());
            if(bankAction)LOG_INFO("[LOCAL_BANK] saved player=",player.guid," action=",int(cmd.action),
                " source=",cmd.id," destination=",(cmd.action==LocalAction::BankMove || cmd.action==LocalAction::BankDepositSlot)?cmd.buyout:0," quantity=",cmd.target);
            return true;
        }
        player=priorPlayer;
        for(auto& [member,previous]:priorObjectPlayers)*member=std::move(previous);
        gameplay.restoreScriptActionCheckpoint(std::move(priorScriptActions));
        if(priorGameObjects&&!gameplay.restoreGameObjectStates(*priorGameObjects))
            LOG_ERROR("[LOCAL_OBJECT_TRANSACTION] rollback failed");
        for(auto& [owner,auras]:priorTalentAuras)owner->statAuras=std::move(auras);
        if(priorInstances) {
            std::string restoreError;
            if(!gameplay.restoreInstances(*priorInstances,restoreError)||
               (priorInstanceRespawns&&!gameplay.restoreInstanceRespawns(*priorInstanceRespawns,restoreError))||
               (priorInstanceObjects&&!gameplay.restoreInstanceObjectStates(*priorInstanceObjects,restoreError))||
               (priorInstanceEntries&&!gameplay.restoreInstanceEntryTimes(*priorInstanceEntries,restoreError)))
                LOG_ERROR("[LOCAL_PARTY_INSTANCE] rollback failed: ",restoreError);
        }
        for(const auto& [member,money]:priorLootMoney)member->money=money;
        if(priorCorpseLoot)gameplay.restoreCorpseLoot(*priorCorpseLoot);
        gameplay.restoreLootStores(priorLootStores); // P20 LAN270
        if(priorMasterLoot){gameplay.restoreMasterLoot(std::move(*priorMasterLoot));maintainMasterLoot();} // 4.1492
        if(priorDirector)botDirector=std::move(*priorDirector);
        if(priorStock)gameplay.restoreVendorInventory(std::move(*priorStock));
        if(auto* restored=findSaved(self.guid))restored->player=priorSavedSelf;
        result=(cmd.action==LocalAction::AcceptQuest || cmd.action==LocalAction::AbandonQuest) ? "Quest change was not saved; previous progress restored" : cmd.action==LocalAction::UseGameObject ? "Object use was not saved; your previous progress was restored" : formAction ? "Form change was not saved; the previous form and resources were restored" : portal ? "Travel was not saved; you remain at your previous location" : "Transaction was not saved; no items or money were changed";
        LOG_ERROR("[LOCAL_TRANSACTION] rolled back: ",error);
        return false;
    }
    bool executeCommand(LocalRealmPlayer& player, const LocalRealmCommand& cmd, std::string& result) {
        if (cmd.action >= LocalAction::BattlegroundJoin && cmd.action <= LocalAction::BattlegroundEntryFailed)
            return executeBattleground(player, cmd, result);
        if(cmd.action==LocalAction::EnterPortal)syncParty(true);
        if(localPartyAction(cmd.action))
            return executeParty(player,cmd,result);
        const bool auctionAction = cmd.action == LocalAction::BuyoutAuction || cmd.action == LocalAction::BidAuction ||
            cmd.action == LocalAction::ListAuction || cmd.action == LocalAction::CancelAuction;
        uint8_t house = kLocalAuctionHouseNeutral;
        if (auctionAction) {
            // Service access is relative to this player's faction, including
            // LAN guests whose race differs from the host's.
            const auto* auctioneer = gameplay.serviceNpc(player,kLocalNpcFlagAuctioneer,cmd.serviceNpcGuid);
            if (!auctioneer || player.dead || player.flight.active) {
                result="Stand at a friendly auctioneer"; return false;
            }
            // AuctionHouseMgr::GetAuctionsMap(creature->GetFaction()): every auction handler acts on the
            // auctioneer's own house only.
            house = gameplay.auctionHouseFor(*auctioneer);
        }
        switch (cmd.action) {
        case LocalAction::CancelAuction:
            return botDirector.cancelAuction(cmd.id, player, result, house);
        case LocalAction::BuyoutAuction:
            return botDirector.buyout(cmd.id, player, gameplay.content(), result, house);
        case LocalAction::BidAuction:
            // A bid above 32 bits is not a bid, it is a malformed packet.
            if (cmd.target > 0xffffffffULL) { result = "Bid out of range"; return false; }
            return botDirector.placeBid(cmd.id, player, uint32_t(cmd.target), result, house);
        case LocalAction::ListAuction:
            if (!cmd.target || cmd.target > 0xffffULL) { result = "Invalid stack size"; return false; }
            return cmd.durationMinutes ? botDirector.listStacksPriced(player, cmd.id, uint16_t(cmd.target), cmd.auctionCount,
                cmd.bid, cmd.buyout, cmd.durationMinutes, gameplay.content(), result, house)
                : botDirector.listItem(player, cmd.id, uint16_t(cmd.target), gameplay.content(), result, house);
        default:
            // Everything else - including the merchant, repair, trainer and
            // innkeeper actions - is a ruleset action: it needs the world, the
            // NPC the player is standing at and the character's own bags, all
            // of which live in LocalGameplay rather than here.
            if (cmd.action == LocalAction::Respawn)
                return localReleaseSpirit(player,[&]{ return gameplay.execute(player,cmd,activePlayers(),result); });
            return gameplay.execute(player, cmd, activePlayers(), result);
        }
    }
    void receiveCommand(Peer& peer, Reader& r) {
        const auto id = r.u32(); LocalRealmCommand cmd;
        cmd.action = LocalAction(r.u8()); cmd.target = r.u64(); cmd.id = r.u32();
        cmd.bid = r.u32(); cmd.buyout = r.u32(); cmd.durationMinutes = r.u32();
        if (cmd.action == LocalAction::ListAuction) cmd.auctionCount = r.u16();
        if (cmd.action == LocalAction::BankMove || cmd.action == LocalAction::BankDepositSlot || cmd.action==LocalAction::BackpackMove || cmd.action==LocalAction::BankWithdrawSlot) { cmd.bankSourceCount = r.u16(); cmd.bankDestinationCount = r.u16(); }
        cmd.serviceNpcGuid = r.u64();
        if(cmd.action==LocalAction::VehicleAim){cmd.vehicleAimYaw=r.f32();cmd.vehicleAimPitch=r.f32();}
        if(cmd.action==LocalAction::PossessMove){cmd.hasDest=true;cmd.destX=r.f32();cmd.destY=r.f32();cmd.destZ=r.f32();cmd.vehicleAimYaw=r.f32();
            if(!std::isfinite(cmd.destX)||!std::isfinite(cmd.destY)||!std::isfinite(cmd.destZ)||!std::isfinite(cmd.vehicleAimYaw))return;} // LAN161
        if(cmd.action==LocalAction::CastSpell||cmd.action==LocalAction::VehicleAbility){cmd.hasDest=r.u8()!=0;if(cmd.hasDest){cmd.destX=r.f32();cmd.destY=r.f32();cmd.destZ=r.f32();
            if(!std::isfinite(cmd.destX)||!std::isfinite(cmd.destY)||!std::isfinite(cmd.destZ))return;}} // LAN159; LAN243 a vehicle destination ability's point
        if(cmd.action==LocalAction::MailSend){
            cmd.mailRecipient=r.name();cmd.mailSubject=r.text();cmd.mailBody=r.text();
            const auto count=r.u8();if(count>12)return;
            for(unsigned i=0;i<count;++i){LocalTradeItem item;item.item=r.u32();item.count=r.u16();item.sourceCount=r.u16();item.bag=r.u8();cmd.mailAttachments.push_back(item);}
        }
        if(cmd.action==LocalAction::ArenaTeamCreate)cmd.arenaTeamName=r.text();
        if(localGuildAction(cmd.action)||localPetitionAction(cmd.action)||cmd.action==LocalAction::LfgJoin||cmd.action==LocalAction::PetRename)cmd.guildText=r.text(); // LAN165, 4.917, 4.962
        if (!r.done() || !id || uint8_t(cmd.action) < 1 || uint8_t(cmd.action) > uint8_t(kLocalActionMax)) return;
        if (id == peer.lastCommand) { peer.lastSeen = now; actionResult(peer); return; }
        // Only one client command is in flight, so gaps are not executable.
        if (id != peer.lastCommand + 1) return;
        auto* record = findSaved(peer.guid); if (!record) return;
        const auto priorTransientRevision=gameplay.transientObjectsRevision();
        peer.lastCommandSuccess = runCommand(record->player, cmd, peer.lastCommandStatus);
        peer.lastCommand = id; peer.lastSeen = now;
        const bool castWsgChanged=peer.lastCommandSuccess&&cmd.action==LocalAction::CastSpell&&
            gameplay.transientObjectsRevision()!=priorTransientRevision&&wsgViewFor(peer.guid).match;
        if(peer.lastCommandSuccess&&(cmd.action==LocalAction::UseBattlegroundFlag||cmd.action==LocalAction::CancelBattlegroundAura||castWsgChanged))reconcileBattlegroundTransfers();
        dirty = dirty || (peer.lastCommandSuccess&&cmd.action!=LocalAction::ArenaTeamRoster);
        LOG_INFO("[local_realm] Action peer=", peer.guid, " id=", id, " kind=", int(cmd.action), " ok=", peer.lastCommandSuccess, " result=", peer.lastCommandStatus);
        actionResult(peer); progress(peer); merchantState(peer); refreshPlayers();maintainSocial();
        if((cmd.action>=LocalAction::ReadyStart && cmd.action<=LocalAction::TradeCancel)||cmd.action==LocalAction::TradeEnchant||(cmd.action>=LocalAction::DuelRequest && cmd.action<=LocalAction::DuelCancel))for(auto& recipient:peers)sendSocial(recipient);
        if(localGuildAction(cmd.action))for(auto& recipient:peers)sendGuild(recipient); // 4.852
        if(localPetitionAction(cmd.action)||localGuildAction(cmd.action))for(auto& recipient:peers)sendPetitions(recipient); // 4.962
        if(localPartyAction(cmd.action))sendParty(peer);
        // P20 LAN269 a loot command changes the windows of everyone looking at the corpse (SMSG_LOOT_REMOVED to each looter).
        // P20 LAN270 and every source that opens a Loot in a window (a chest or node, a container, a salvaged item, a
        // fishing bobber, Pick Pocket, Skinning).
        if(cmd.action==LocalAction::Loot||(cmd.action>=LocalAction::LootOpen&&cmd.action<=LocalAction::LootRelease)||
           cmd.action==LocalAction::UseGameObject||cmd.action==LocalAction::UseItem||cmd.action==LocalAction::SkinCreature||
           cmd.action==LocalAction::SalvageItem||cmd.action==LocalAction::CastSpell){maintainLootWindow();for(auto& recipient:peers)sendLootWindow(recipient);}
        if(cmd.action>=LocalAction::ArenaTeamCreate&&cmd.action<=LocalAction::ArenaTeamDisband)
            for(auto& recipient:peers)sendArenaTeams(recipient);
        if(cmd.action>=LocalAction::BattlegroundJoin && cmd.action<=LocalAction::BattlegroundEntryFailed)
            for(auto& recipient:peers)sendBattleground(recipient);
        if(cmd.action==LocalAction::UseBattlegroundFlag||cmd.action==LocalAction::CancelBattlegroundAura||cmd.action==LocalAction::UseBattlegroundNode||castWsgChanged)for(auto& recipient:peers) {
            sendBattleground(recipient);sendWsgState(recipient);transientObjectDeck(recipient,++transientTick);
        }
        // A retired summon must leave the owner's screen with the acknowledgement,
        // not at whatever point the round-robin reaches this guest again.
        if(cmd.action==LocalAction::DismissPet||cmd.action==LocalAction::PetAbandon||cmd.action==LocalAction::DestroyTotem)petDeck(peer,++petTick);
        if(cmd.action==LocalAction::UseGameObject) {
            // 2.97: a refused instance door still refreshes the actor's deck.
            const auto* object=gameplay.content().gameObject(cmd.id);
            if(peer.lastCommandSuccess||(object&&object->instanceObject))publishGameObjectChange(cmd.id,peer.guid);
            else gameObjectDeck(peer,++gameObjectTick);
        }
    }
    void receiveWorld(Reader& r) {
        const auto tick = r.u32(); const auto part = r.u8(), parts = r.u8(), count = r.u8();
        const auto map=r.u32(),instance=r.u32(),revision=r.u32();
        if (!r.valid || map!=self.mapId || instance!=self.instanceId || revision!=self.positionRevision ||
            !tick || !parts || parts > MaxNpcPages || part >= parts || count > NpcsPerPage || !newer(tick, worldSequence) ||
            (part+1<parts && count!=NpcsPerPage) || (parts>1 && !count) || size_t(part)*NpcsPerPage+count>LocalGameplay::MaxNpcs) return;
        std::vector<LocalRealmNpc> chunk;
        for (unsigned index = 0; index < count; ++index) {
            auto n = readNpc(r, gameplay.content()); if (!r.valid || n.mapId!=map || n.instanceId!=instance || n.playerThreat.viewerGuid!=self.guid) return; chunk.push_back(std::move(n));
        }
        if (!r.done()) return;
        if (tick != collectingWorld) {
            if (collectingWorld && !newer(tick, collectingWorld)) return;
            collectingWorld = tick; worldParts = parts; worldReceived.fill(false);
            for (auto& entries : worldChunks) entries.clear();
        }
        if (parts != worldParts) return;
        if(worldReceived[part])return;
        worldChunks[part] = std::move(chunk); worldReceived[part] = true;
        for (unsigned index = 0; index < parts; ++index) if (!worldReceived[index]) return;
        std::vector<LocalRealmNpc> all;
        for (unsigned index = 0; index < parts; ++index) for (auto& n : worldChunks[index]) {
            for (const auto& prior : all) if (prior.guid == n.guid) return;
            all.push_back(std::move(n));
        }
        gameplay.setRemoteNpcs(std::move(all)); worldSequence = tick; lastSeen = now;
    }
    std::vector<LocalGameObjectState> gameObjectsFor(const LocalRealmPlayer& viewer) const {
        std::vector<LocalGameObjectState> out;
        for(const auto& state:gameplay.gameObjectStates()) {
            const auto* object=gameplay.content().gameObject(state.id);
            if(object && localGameObjectStateful(object->kind) && localGameObjectVisible(*object,viewer))out.push_back(state);
        }
        return out;
    }
    void gameObjectDeck(const Peer& peer,uint32_t tick) {
        const auto* record=findSaved(peer.guid);if(!record)return;
        const auto& viewer=record->player;const auto objects=gameObjectsFor(viewer);
        if(objects.size()>kLocalMaxGameObjects)return;
        const size_t parts=std::max(size_t(1),(objects.size()+GameObjectsPerPage-1)/GameObjectsPerPage);
        for(size_t part=0;part<parts;++part) {
            const size_t begin=part*GameObjectsPerPage,end=std::min(begin+GameObjectsPerPage,objects.size());
            Writer w;w.u32(tick);w.u32(viewer.mapId);w.u32(viewer.instanceId);w.u32(viewer.positionRevision);w.u32(viewer.phaseMask);
            w.u8(uint8_t(part));w.u8(uint8_t(parts));w.u8(uint8_t(end-begin));
            for(size_t index=begin;index<end;++index)writeGameObjectState(w,objects[index]);
            send(Message::GameObjects,peer.session,w,peer.address);
        }
    }
    // LAN110: the summoned objects of the viewer's map and instance.
    // `all` is gameplay.transientObjects() when the caller already built it this frame (one build per send pass).
    std::vector<LocalTransientObjectView> transientObjectsFor(const LocalRealmPlayer& viewer,
                                                              const std::vector<LocalTransientObjectView>* all=nullptr) const {
        std::vector<LocalTransientObjectView> out;
        if(!authoritative()&&(!transientObjectsReady||worldLoading||
            transientMap!=viewer.mapId||transientInstance!=viewer.instanceId||
            transientPositionRevision!=viewer.positionRevision||transientPhase!=viewer.phaseMask||
            now-transientLastReceived>5))return out;
        std::vector<LocalTransientObjectView> built;
        if(!all){built=gameplay.transientObjects();all=&built;}
        for(const auto& o:*all)
            if(o.mapId==viewer.mapId&&o.instanceId==viewer.instanceId&&
               (!authoritative()||gameplay.battlegroundObjectVisible(o.guid,viewer.phaseMask)))out.push_back(o);
        if(out.size()>kLocalMaxTransientObjects)out.resize(kLocalMaxTransientObjects);
        return out;
    }
    void transientObjectDeck(const Peer& peer,uint32_t tick,const std::vector<LocalTransientObjectView>* all=nullptr) {
        const auto* record=findSaved(peer.guid);if(!record)return;
        const auto& viewer=record->player;const auto objects=transientObjectsFor(viewer,all);
        const size_t parts=std::max(size_t(1),(objects.size()+TransientObjectsPerPage-1)/TransientObjectsPerPage);
        for(size_t part=0;part<parts;++part) {
            const size_t begin=part*TransientObjectsPerPage,end=std::min(begin+TransientObjectsPerPage,objects.size());
            Writer w;w.u32(tick);w.u32(viewer.mapId);w.u32(viewer.instanceId);w.u32(viewer.positionRevision);w.u32(viewer.phaseMask);
            w.u8(uint8_t(part));w.u8(uint8_t(parts));w.u8(uint8_t(end-begin));
            for(size_t index=begin;index<end;++index)writeTransientObjectView(w,objects[index]);
            send(Message::TransientObjects,peer.session,w,peer.address);
        }
    }
    bool goAnimationVisible(const LocalGameObjectAnimation& cue,const LocalRealmPlayer& viewer,
                            const std::vector<LocalTransientObjectView>& objects) const {
        if(!cue.objectId||cue.mapId!=viewer.mapId||cue.instanceId!=viewer.instanceId)return false;
        const auto withinViewRange=[&](float x,float y,float z){return std::hypot(x-viewer.x,y-viewer.y)<=120.f&&std::abs(z-viewer.z)<=120.f;};
        if(cue.objectId<=UINT32_MAX) {
            const auto* object=gameplay.content().gameObject(uint32_t(cue.objectId));
            // an instance object in the phase its script set (InSamePhase with the object's current mask).
            const uint32_t phase=object&&object->instanceObject?gameplay.instanceObjectState(viewer.instanceId,object->id).phaseMask:0u;
            return object&&localGameObjectVisible(*object,viewer,phase)&&withinViewRange(object->x,object->y,object->z);
        }
        for(const auto& object:objects)if(object.guid==cue.objectId)
            return object.mapId==cue.mapId&&object.instanceId==cue.instanceId&&withinViewRange(object.x,object.y,object.z)&&
                (!authoritative()||gameplay.battlegroundObjectVisible(object.guid,viewer.phaseMask));
        return false;
    }
    void collectGameObjectAnimations() {
        if(!authoritative())return;
        const auto cues=gameplay.takeGameObjectAnimations();if(cues.empty())return;
        const auto objects=gameplay.transientObjects();
        for(const auto& cue:cues) {
            if(!worldLoading&&goAnimationVisible(cue,self,objects)) {
                if(!++goAnimationSerial)++goAnimationSerial;
                goAnimationInbox.receive({goAnimationSerial,localGoAnimationContext(self),cue},localGoAnimationContext(self),now);
            }
            if(state!=LocalRealmState::Hosting)continue;
            for(auto& peer:peers)if(!peer.loading)if(const auto* record=findSaved(peer.guid))
                if(goAnimationVisible(cue,record->player,objects)&&
                   !peer.goAnimations.enqueue(localGoAnimationContext(record->player),cue,now))
                    LOG_WARNING("[LOCAL_GO_ANIMATION] queue full peer=",peer.guid," object=",cue.objectId);
        }
    }
    void receiveGameObjectAnimation(Reader& r) {
        LocalGoAnimationDelivery row;row.sequence=r.u32();
        row.context={r.u32(),r.u32(),r.u32(),r.u32()};
        row.cue={row.context.map,row.context.instance,r.u64(),r.u32(),r.u32()};
        if(!r.done()||worldLoading||row.context!=localGoAnimationContext(self)||!row.cue.objectId)return;
        if(row.cue.objectId>UINT32_MAX) {
            if((row.cue.objectId>>32)!=(localTransientObjectGuid(0)>>32)||!uint32_t(row.cue.objectId))return;
        } else if(!goAnimationVisible(row.cue,self,{}))return;
        if(!goAnimationInbox.receive(row,localGoAnimationContext(self),now))return;
        Writer ack;ack.u32(row.sequence);ack.u32(row.context.map);ack.u32(row.context.instance);
        ack.u32(row.context.revision);ack.u32(row.context.phase);
        send(Message::GameObjectAnimationAck,session,ack,host);lastSeen=now;
    }
    void pumpGameObjectAnimations() {
        collectGameObjectAnimations();
        goAnimationInbox.prune(localGoAnimationContext(self),now);
        if(state!=LocalRealmState::Hosting)return;
        if(std::none_of(peers.begin(),peers.end(),[](const auto& peer){return peer.goAnimations.size()!=0;}))return;
        const auto objects=gameplay.transientObjects();const auto count=peers.size();size_t sent=0;
        for(size_t checked=0;checked<count&&sent<4;++checked) {
            goAnimationCursor%=count;auto& peer=peers[goAnimationCursor++];
            if(peer.loading){peer.goAnimations.clear();continue;}
            const auto* record=findSaved(peer.guid);if(!record){peer.goAnimations.clear();continue;}
            auto* row=peer.goAnimations.front(localGoAnimationContext(record->player),now);
            if(!row)continue;
            // Decks and events are independently delivered UDP packets. A
            // guest retains a full-GUID event until its matching deck commits.
            if(!goAnimationVisible(row->cue,record->player,objects)) {
                peer.goAnimations.discardFront();continue;
            }
            if(row->lastSent>=0&&now-row->lastSent<kLocalGoAnimationRetry)continue;
            if(row->cue.objectId>UINT32_MAX)transientObjectDeck(peer,++transientTick);
            Writer w;w.u32(row->sequence);w.u32(row->context.map);w.u32(row->context.instance);
            w.u32(row->context.revision);w.u32(row->context.phase);w.u64(row->cue.objectId);w.u32(row->cue.animationId);
            w.u32(uint32_t(std::min(5000.0,std::ceil((row->expires-now)*1000))));
            send(Message::GameObjectAnimation,peer.session,w,peer.address);row->lastSent=now;++sent;
        }
    }
    // 2.97 (LAN114): the changed doors and buttons of the viewer's instance.
    std::vector<LocalInstanceObjectState> instanceObjectsFor(const LocalRealmPlayer& viewer) const {
        std::vector<LocalInstanceObjectState> out;
        if(!viewer.instanceId) {
            // 3.08: in the open world the deck (instance 0) carries the map's
            // quest objects an object script despawned: activated, with the
            // time until each returns.
            for(const auto& [id,ms]:gameplay.despawnedWorldObjects(viewer.mapId)) {
                LocalInstanceObjectState s;s.id=id;s.activated=true;s.remainingMs=std::min<uint32_t>(ms,86400000u);out.push_back(s);
            }
            // and the map's changed open-world script objects (an instance-object id).
            for(const auto& s:gameplay.instanceObjectStatesFor(0)) {
                const auto* object=gameplay.content().gameObject(s.id);
                if(object&&object->mapId==viewer.mapId)out.push_back(s);
            }
            if(out.size()>MaxInstanceObjectPages*InstanceObjectsPerPage)out.resize(MaxInstanceObjectPages*InstanceObjectsPerPage);
            return out;
        }
        for(const auto& s:gameplay.instanceObjectStatesFor(viewer.instanceId)) {
            const auto* object=gameplay.content().gameObject(s.id);
            if(object&&object->mapId==viewer.mapId)out.push_back(s);
        }
        if(out.size()>MaxInstanceObjectPages*InstanceObjectsPerPage)out.resize(MaxInstanceObjectPages*InstanceObjectsPerPage);
        return out;
    }
    // P16 the motion transports of the viewer's instance (the Icecrown gunships): each hull's whole MotionTransport state,
    // which the guest advances itself between decks (LocalTravelNetwork::updateMotionTransport is deterministic).
    static constexpr size_t MaxMotionTransports=8;
    void motionTransportDeck(const Peer& peer,uint32_t tick) {
        const auto* record=findSaved(peer.guid);if(!record)return;
        const auto& viewer=record->player;
        std::vector<const LocalMotionTransport*> rows;
        for(const auto& t:gameplay.motionTransports())
            if(viewer.instanceId&&t.instanceId==viewer.instanceId&&t.mapId==viewer.mapId&&rows.size()<MaxMotionTransports)rows.push_back(&t);
        Writer w;w.u32(tick);w.u32(viewer.mapId);w.u32(viewer.instanceId);w.u8(uint8_t(rows.size()));
        for(const auto* t:rows) {
            w.u32(t->entry);w.u32(t->pathProgress);w.u16(uint16_t(t->currentFrame));w.u16(uint16_t(t->nextFrame));
            w.u8(uint8_t((t->triggeredArrival?1:0)|(t->triggeredDeparture?2:0)|(t->pendingStop?4:0)|(t->moving?8:0)));w.u8(t->goState);
            w.f32(t->x);w.f32(t->y);w.f32(t->z);w.f32(t->orientation);
        }
        send(Message::MotionTransports,peer.session,w,peer.address);
    }
    void receiveMotionTransports(Reader& r) {
        const auto tick=r.u32(),map=r.u32(),instance=r.u32();const auto count=r.u8();
        if(!r.valid||!tick||!newer(tick,motionTransportSequence)||count>MaxMotionTransports)return;
        std::vector<LocalMotionTransport> hulls;
        for(unsigned i=0;i<count;++i) {
            LocalMotionTransport t;t.mapId=map;t.instanceId=instance;t.entry=r.u32();t.pathProgress=r.u32();
            t.currentFrame=r.u16();t.nextFrame=r.u16();const auto flags=r.u8();t.goState=r.u8();
            t.x=r.f32();t.y=r.f32();t.z=r.f32();t.orientation=r.f32();
            if(!r.valid||flags>15||t.goState>1||!instance)return;
            t.triggeredArrival=flags&1;t.triggeredDeparture=flags&2;t.pendingStop=flags&4;t.moving=flags&8;
            hulls.push_back(t);
        }
        if(!r.done())return;
        if(map!=self.mapId||instance!=self.instanceId)hulls.clear();
        motionTransportSequence=tick;lastSeen=now;
        gameplay.setRemoteMotionTransports(std::move(hulls));
    }
    void instanceObjectDeck(const Peer& peer,uint32_t tick) {
        const auto* record=findSaved(peer.guid);if(!record)return;
        const auto& viewer=record->player;const auto rows=instanceObjectsFor(viewer);
        const size_t parts=std::max(size_t(1),(rows.size()+InstanceObjectsPerPage-1)/InstanceObjectsPerPage);
        for(size_t part=0;part<parts;++part) {
            const size_t begin=part*InstanceObjectsPerPage,end=std::min(begin+InstanceObjectsPerPage,rows.size());
            Writer w;w.u32(tick);w.u32(viewer.mapId);w.u32(viewer.instanceId);w.u32(viewer.positionRevision);w.u32(viewer.phaseMask);
            w.u8(uint8_t(part));w.u8(uint8_t(parts));w.u8(uint8_t(end-begin));
            for(size_t index=begin;index<end;++index){const auto& o=rows[index];
                w.u32(o.id);w.u32(o.revision);w.u8(o.open?1:0);w.u8(o.activated?1:0);w.u32(o.flags);w.u32(o.remainingMs);w.u32(o.phaseMask);}
            send(Message::InstanceObjects,peer.session,w,peer.address);
        }
    }
    void receiveInstanceObjects(Reader& r) {
        const auto tick=r.u32(),map=r.u32(),instance=r.u32(),revision=r.u32(),phase=r.u32();
        const auto part=r.u8(),parts=r.u8(),count=r.u8();
        if(!r.valid || !tick || !newer(tick,instanceObjectSequence) || map!=self.mapId || instance!=self.instanceId ||
           revision!=self.positionRevision || phase!=self.phaseMask || !parts || parts>MaxInstanceObjectPages || part>=parts ||
           count>InstanceObjectsPerPage || (part+1<parts && count!=InstanceObjectsPerPage) || (parts>1 && !count))return;
        std::vector<LocalInstanceObjectState> chunk;chunk.reserve(count);
        for(unsigned i=0;i<count;++i) {
            LocalInstanceObjectState o;o.instanceId=instance;o.id=r.u32();o.revision=r.u32();
            const auto open=r.u8(),activated=r.u8();o.flags=r.u32();o.remainingMs=r.u32();o.phaseMask=r.u32(); // 4.1793
            if(!r.valid||open>1||activated>1)return;
            o.open=open!=0;o.activated=activated!=0;
            const auto* object=gameplay.content().gameObject(o.id);
            // the open world's deck carries its script objects' states too.
            const bool worldScript=!instance&&object&&object->worldObject&&o.revision&&o.remainingMs<=86400000u;
            if(!object||object->mapId!=map||(instance?(!object->instanceObject||object->worldObject):worldScript?false:
                (!object->catalogObject||object->instanceObject||object->kind!=LocalGameObjectKind::QuestGiver||o.open||!o.activated||o.flags||o.phaseMask||o.remainingMs>86400000u))||
               std::any_of(chunk.begin(),chunk.end(),[&](const auto& prior){return prior.id==o.id;}))return;
            chunk.push_back(o);
        }
        if(!r.done() || (instance && !gameplay.validInstanceObjectStates(chunk,false)))return;
        if(tick!=collectingInstanceObjects) {
            if(collectingInstanceObjects&&!newer(tick,collectingInstanceObjects))return;
            collectingInstanceObjects=tick;instanceObjectParts=parts;instanceObjectReceived.fill(false);
            for(auto& page:instanceObjectChunks)page.clear();
        }
        if(parts!=instanceObjectParts || instanceObjectReceived[part])return;
        instanceObjectChunks[part]=std::move(chunk);instanceObjectReceived[part]=true;
        for(unsigned index=0;index<parts;++index)if(!instanceObjectReceived[index])return;
        std::vector<LocalInstanceObjectState> all;
        for(unsigned index=0;index<parts;++index)for(const auto& o:instanceObjectChunks[index]) {
            if(std::any_of(all.begin(),all.end(),[&](const auto& prior){return prior.id==o.id;}))return;
            all.push_back(o);
        }
        instanceObjectSequence=tick;lastSeen=now;
        if(!instance) {
            // 3.08: the open world's despawned quest objects
            std::vector<uint32_t> ids;ids.reserve(all.size());
            std::vector<LocalInstanceObjectState> world;
            for(const auto& o:all) {
                // an open-world script object's state, by its instance-object id.
                if(const auto* object=gameplay.content().gameObject(o.id);object&&object->worldObject){world.push_back(o);continue;}
                ids.push_back(o.id);
            }
            gameplay.setRemoteDespawnedWorldObjects(std::move(ids));
            remoteWorldObjects=std::move(world);
            return;
        }
        remoteInstanceObjects=std::move(all);instanceObjectsReady=true;
        instanceObjectMap=map;instanceObjectInstance=instance;
    }
    void receiveTransientObjects(Reader& r) {
        if(worldLoading)return;
        const auto tick=r.u32(),map=r.u32(),instance=r.u32(),revision=r.u32(),phase=r.u32();
        const auto part=r.u8(),parts=r.u8(),count=r.u8();
        if(!r.valid || !tick || !newer(tick,transientSequence) || map!=self.mapId || instance!=self.instanceId ||
           revision!=self.positionRevision || phase!=self.phaseMask || !parts || parts>MaxTransientObjectPages || part>=parts ||
           count>TransientObjectsPerPage || (part+1<parts && count!=TransientObjectsPerPage) || (parts>1 && !count) ||
           size_t(part)*TransientObjectsPerPage+count>kLocalMaxTransientObjects)return;
        std::vector<LocalTransientObjectView> chunk;chunk.reserve(count);
        for(unsigned i=0;i<count;++i) {
            LocalTransientObjectView o;
            if(!readTransientObjectView(r,o) || o.mapId!=map || o.instanceId!=instance ||
               std::any_of(chunk.begin(),chunk.end(),[&](const auto& prior){return prior.guid==o.guid;}))return;
            chunk.push_back(o);
        }
        if(!r.done())return;
        if(tick!=collectingTransient) {
            if(collectingTransient&&!newer(tick,collectingTransient))return;
            collectingTransient=tick;transientParts=parts;transientReceived.fill(false);
            collectingTransientMap=map;collectingTransientInstance=instance;
            collectingTransientRevision=revision;collectingTransientPhase=phase;
            for(auto& page:transientChunks)page.clear();
        }
        if(map!=collectingTransientMap||instance!=collectingTransientInstance||
           revision!=collectingTransientRevision||phase!=collectingTransientPhase)return;
        if(parts!=transientParts || transientReceived[part])return;
        transientChunks[part]=std::move(chunk);transientReceived[part]=true;
        for(unsigned index=0;index<parts;++index)if(!transientReceived[index])return;
        std::vector<LocalTransientObjectView> all;
        for(unsigned index=0;index<parts;++index)for(const auto& o:transientChunks[index]) {
            if(std::any_of(all.begin(),all.end(),[&](const auto& prior){return prior.guid==o.guid;}))return;
            all.push_back(o);
        }
        gameplay.setRemoteTransientObjects(std::move(all));transientSequence=tick;lastSeen=now;
        transientObjectsReady=true;transientMap=map;transientInstance=instance;
        transientPositionRevision=revision;transientPhase=phase;transientLastReceived=now;
    }
    void publishGameObjectChange(uint32_t id,uint64_t actor) {
        const auto* object=gameplay.content().gameObject(id);
        // 2.97: an instance object's deck goes to the actor and everyone in its instance.
        if(object&&object->instanceObject) {
            const auto* acting=findSaved(actor);
            const uint32_t instance=actor==self.guid?self.instanceId:acting?acting->player.instanceId:0;
            for(const auto& peer:peers)if(const auto* record=findSaved(peer.guid);record&&(peer.guid==actor||(instance&&record->player.instanceId==instance)))
                instanceObjectDeck(peer,++instanceObjectTick);
            return;
        }
        for(const auto& peer:peers) {
            const auto* record=findSaved(peer.guid);
            // 2.71: a catalog quest chest has no shared state to publish.
            if(record && (peer.guid==actor || (object && !object->catalogObject && localGameObjectStateful(object->kind) &&
                localGameObjectVisible(*object,record->player))))gameObjectDeck(peer,++gameObjectTick);
        }
    }
    void receiveGameObjects(Reader& r) {
        const auto tick=r.u32(),map=r.u32(),instance=r.u32(),revision=r.u32(),phase=r.u32();
        const auto part=r.u8(),parts=r.u8(),count=r.u8();
        if(!r.valid || !tick || !newer(tick,gameObjectSequence) || map!=self.mapId || instance!=self.instanceId ||
           revision!=self.positionRevision || phase!=self.phaseMask || !parts || parts>MaxGameObjectPages || part>=parts ||
           count>GameObjectsPerPage || (part+1<parts && count!=GameObjectsPerPage) || (parts>1 && !count) ||
           size_t(part)*GameObjectsPerPage+count>kLocalMaxGameObjects)return;
        std::vector<LocalGameObjectState> chunk;chunk.reserve(count);
        for(unsigned i=0;i<count;++i) {
            auto state=readGameObjectState(r);const auto* object=gameplay.content().gameObject(state.id);
            if(!r.valid || !object || !localGameObjectStateful(object->kind) || !localGameObjectVisible(*object,self))return;
            chunk.push_back(state);
        }
        if(!r.done() || !gameplay.validateGameObjectStates(chunk))return;
        if(tick!=collectingGameObjects) {
            if(collectingGameObjects&&!newer(tick,collectingGameObjects))return;
            collectingGameObjects=tick;gameObjectParts=parts;gameObjectReceived.fill(false);
            for(auto& page:gameObjectChunks)page.clear();
        }
        if(parts!=gameObjectParts || gameObjectReceived[part])return;
        gameObjectChunks[part]=std::move(chunk);gameObjectReceived[part]=true;
        for(unsigned index=0;index<parts;++index)if(!gameObjectReceived[index])return;
        std::vector<LocalGameObjectState> all;
        for(unsigned index=0;index<parts;++index)for(const auto& object:gameObjectChunks[index])all.push_back(object);
        if(!gameplay.validateGameObjectStates(all))return;
        // Every visible shared definition must appear exactly once. A valid
        // prefix or a page which silently omitted a depleted chest is no deck.
        size_t expected=0;
        for(const auto& object:gameplay.content().gameObjects)if(localGameObjectStateful(object.kind) && localGameObjectVisible(object,self)) {
            ++expected;
            if(std::none_of(all.begin(),all.end(),[&](const auto& row){return row.id==object.id;}))return;
        }
        if(expected!=all.size())return;
        remoteGameObjects=std::move(all);gameObjectSequence=tick;gameObjectsReady=true;
        gameObjectMap=map;gameObjectInstance=instance;gameObjectPositionRevision=revision;gameObjectPhase=phase;lastSeen=now;
    }
    std::vector<LocalWorldEventState> worldEventsFor(const LocalRealmPlayer& viewer) const {
        std::vector<LocalWorldEventState> result;
        for(const auto& state:worldEvents) {
            const auto* schedule=gameplay.content().worldEvent(state.id);
            if(schedule&&schedule->mapId==viewer.mapId&&schedule->instanceId==viewer.instanceId)result.push_back(state);
        }
        return result;
    }
    void worldEventDeck(const Peer& peer,uint32_t tick) {
        const auto* record=findSaved(peer.guid);if(!record)return;
        const auto& viewer=record->player;const auto events=worldEventsFor(viewer);
        if(events.size()>kLocalMaxWorldEvents)return;
        Writer w;w.u32(tick);w.u32(viewer.mapId);w.u32(viewer.instanceId);w.u32(viewer.positionRevision);w.u8(uint8_t(events.size()));
        for(const auto& event:events)writeWorldEventState(w,event);
        send(Message::WorldEvents,peer.session,w,peer.address);
    }
    void receiveWorldEvents(Reader& r) {
        const auto tick=r.u32(),map=r.u32(),instance=r.u32(),revision=r.u32();const auto count=r.u8();
        if(!r.valid||!tick||!newer(tick,worldEventSequence)||map!=self.mapId||instance!=self.instanceId||
           revision!=self.positionRevision||count>kLocalMaxWorldEvents)return;
        std::vector<LocalWorldEventState> incoming;incoming.reserve(count);
        for(unsigned i=0;i<count;++i) {
            auto state=readWorldEventState(r);const auto* schedule=gameplay.content().worldEvent(state.id);
            if(!r.valid||!schedule||schedule->mapId!=map||schedule->instanceId!=instance||
               !validLocalWorldEventState(state,schedule)||(i&&incoming.back().id>=state.id))return;
            incoming.push_back(state);
        }
        if(!r.done())return;
        size_t expected=0;
        for(const auto& schedule:gameplay.content().worldEvents)
            if(schedule.mapId==map&&schedule.instanceId==instance)++expected;
        if(expected!=incoming.size())return;
        worldEvents=std::move(incoming);worldEventSequence=tick;worldEventsReady=true;
        worldEventMap=map;worldEventInstance=instance;worldEventPositionRevision=revision;lastSeen=now;
    }
    std::vector<LocalVehicleProjectile> projectilesFor(const LocalRealmPlayer& viewer) const {
        std::vector<LocalVehicleProjectile> out;
        for(const auto& p:gameplay.vehicleProjectiles())if(p.remainingMs && p.mapId==viewer.mapId && p.instanceId==viewer.instanceId && p.phaseMask==viewer.phaseMask)
            out.push_back(p);
        return out;
    }
    void projectileDeck(const Peer& peer,uint32_t tick) {
        const auto* record=findSaved(peer.guid);if(!record)return;
        const auto& viewer=record->player;const auto shots=projectilesFor(viewer);if(shots.size()>kLocalMaxVehicleProjectiles)return;
        Writer w;w.u32(tick);w.u32(viewer.mapId);w.u32(viewer.instanceId);w.u32(viewer.positionRevision);w.u32(viewer.phaseMask);w.u8(uint8_t(shots.size()));
        for(const auto& shot:shots)writeVehicleProjectile(w,shot);
        send(Message::VehicleProjectiles,peer.session,w,peer.address);
    }
    void receiveVehicleProjectiles(Reader& r) {
        const auto tick=r.u32(),map=r.u32(),instance=r.u32(),revision=r.u32(),phase=r.u32();const auto count=r.u8();
        if(!r.valid || !tick || !newer(tick,projectileSequence) || map!=self.mapId || instance!=self.instanceId ||
           revision!=self.positionRevision || phase!=self.phaseMask || count>kLocalMaxVehicleProjectiles)return;
        std::vector<LocalVehicleProjectile> shots;shots.reserve(count);
        for(unsigned i=0;i<count;++i) {
            auto shot=readVehicleProjectile(r,map,instance,gameplay.content());
            if(!r.valid || shot.phaseMask!=phase || std::any_of(shots.begin(),shots.end(),[&](const auto& prior){return prior.id==shot.id;}))return;
            shots.push_back(shot);
        }
        if(!r.done())return;
        gameplay.setRemoteVehicleProjectiles(std::move(shots));projectileSequence=tick;lastSeen=now;
    }
    std::vector<LocalVehicleCast> vehicleCastsFor(const LocalRealmPlayer& viewer) const {
        std::vector<LocalVehicleCast> result;
        for(const auto& cast:gameplay.vehicleCasts())if(cast.mapId==viewer.mapId&&cast.instanceId==viewer.instanceId&&cast.phaseMask==viewer.phaseMask)
            result.push_back(cast);
        return result;
    }
    void vehicleCastDeck(const Peer& peer,uint32_t tick) {
        const auto* record=findSaved(peer.guid);if(!record)return;
        const auto& viewer=record->player;const auto casts=vehicleCastsFor(viewer);if(casts.size()>kLocalMaxVehicleCasts)return;
        Writer w;w.u32(tick);w.u32(viewer.mapId);w.u32(viewer.instanceId);w.u32(viewer.positionRevision);w.u32(viewer.phaseMask);w.u8(uint8_t(casts.size()));
        for(const auto& cast:casts)writeVehicleCast(w,cast);
        send(Message::VehicleCasts,peer.session,w,peer.address);
    }
    void receiveVehicleCasts(Reader& r) {
        const auto tick=r.u32(),map=r.u32(),instance=r.u32(),revision=r.u32(),phase=r.u32();const auto count=r.u8();
        if(!r.valid||!tick||!newer(tick,vehicleCastSequence)||map!=self.mapId||instance!=self.instanceId||
           revision!=self.positionRevision||phase!=self.phaseMask||count>kLocalMaxVehicleCasts)return;
        std::vector<LocalVehicleCast> casts;casts.reserve(count);
        for(unsigned i=0;i<count;++i) {
            auto cast=readVehicleCast(r,gameplay.content());
            if(!r.valid||cast.mapId!=map||cast.instanceId!=instance||cast.phaseMask!=phase||
               std::any_of(casts.begin(),casts.end(),[&](const auto& prior){return prior.sourceGuid==cast.sourceGuid||prior.ownerGuid==cast.ownerGuid;}))return;
            casts.push_back(cast);
        }
        if(!r.done())return;
        gameplay.setRemoteVehicleCasts(std::move(casts));vehicleCastSequence=tick;vehicleCastsReady=true;
        vehicleCastMap=map;vehicleCastInstance=instance;vehicleCastPositionRevision=revision;vehicleCastPhase=phase;lastSeen=now;
    }
    std::vector<LocalScriptDialogue> dialoguesFor(const LocalRealmPlayer& viewer) const {
        std::vector<LocalScriptDialogue> result;
        for(const auto& dialogue:gameplay.scriptDialogues())if(dialogue.mapId==viewer.mapId&&dialogue.instanceId==viewer.instanceId&&
            (!dialogue.viewerGuid||dialogue.viewerGuid==viewer.guid))result.push_back(dialogue);
        if(result.size()>16)result.erase(result.begin(),result.end()-16);
        return result;
    }
    void dialogueDeck(const Peer& peer,uint32_t tick) {
        const auto* record=findSaved(peer.guid);if(!record)return;
        const auto& viewer=record->player;const auto rows=dialoguesFor(viewer);
        const auto parts=uint8_t(std::max(size_t(1),(rows.size()+ScriptDialoguesPerPage-1)/ScriptDialoguesPerPage));
        for(uint8_t part=0;part<parts;++part) {
            const size_t begin=part*ScriptDialoguesPerPage,end=std::min(begin+ScriptDialoguesPerPage,rows.size());
            Writer w;w.u32(tick);w.u32(viewer.mapId);w.u32(viewer.instanceId);w.u32(viewer.positionRevision);
            w.u8(part);w.u8(parts);w.u8(uint8_t(rows.size()));w.u8(uint8_t(end-begin));
            for(size_t i=begin;i<end;++i){w.u64(rows[i].revision);w.u64(rows[i].speakerGuid);w.u8(rows[i].chatType);w.u32(rows[i].soundId);w.u32(rows[i].emoteId);w.text255(rows[i].text);} // LAN231 the sound, LAN232 the emote
            send(Message::ScriptDialogues,peer.session,w,peer.address);
        }
    }
    void receiveDialogues(Reader& r) {
        const auto tick=r.u32(),map=r.u32(),instance=r.u32(),revision=r.u32();
        const auto part=r.u8(),parts=r.u8(),total=r.u8(),count=r.u8();
        const auto expectedParts=uint8_t(std::max(size_t(1),(size_t(total)+ScriptDialoguesPerPage-1)/ScriptDialoguesPerPage));
        if(!r.valid||!tick||!newer(tick,dialogueSequence)||map!=self.mapId||instance!=self.instanceId||
           revision!=self.positionRevision||total>16||!parts||parts>MaxScriptDialoguePages||parts!=expectedParts||part>=parts||
           count!=std::min(ScriptDialoguesPerPage,size_t(total)-size_t(part)*ScriptDialoguesPerPage))return;
        std::vector<LocalScriptDialogue> chunk;chunk.reserve(count);
        for(unsigned i=0;i<count;++i) {
            LocalScriptDialogue dialogue;dialogue.revision=r.u64();dialogue.speakerGuid=r.u64();dialogue.chatType=r.u8();dialogue.soundId=r.u32();dialogue.emoteId=r.u32();
            dialogue.viewerGuid=self.guid;dialogue.mapId=map;dialogue.instanceId=instance;dialogue.text=r.text255();
            if(!r.valid||!dialogue.revision||!dialogue.speakerGuid||(dialogue.text.empty()&&!(dialogue.chatType==kLocalDialogueSoundOnly&&(dialogue.soundId||dialogue.emoteId))&&!(dialogue.chatType==kLocalDialogueZoneUnderAttack&&dialogue.soundId)&&!(dialogue.chatType==kLocalDialogueMusic&&dialogue.soundId))||dialogue.text.find('\0')!=std::string::npos||
               (i&&chunk.back().revision>=dialogue.revision))return;
            chunk.push_back(std::move(dialogue));
        }
        if(!r.done())return;
        if(tick!=collectingDialogues) {
            if(collectingDialogues&&!newer(tick,collectingDialogues))return;
            collectingDialogues=tick;dialogueParts=parts;dialogueTotal=total;dialogueReceived.fill(false);for(auto& page:dialogueChunks)page.clear();
        }
        if(parts!=dialogueParts||total!=dialogueTotal||dialogueReceived[part])return;
        dialogueChunks[part]=std::move(chunk);dialogueReceived[part]=true;
        for(unsigned i=0;i<parts;++i)if(!dialogueReceived[i])return;
        std::vector<LocalScriptDialogue> all;all.reserve(total);
        for(unsigned i=0;i<parts;++i)for(auto& dialogue:dialogueChunks[i]) {
            if(!all.empty()&&all.back().revision>=dialogue.revision)return;
            all.push_back(std::move(dialogue));
        }
        if(all.size()!=total)return;
        if(!gameplay.setRemoteScriptDialogues(std::move(all)))return;
        dialogueSequence=tick;dialoguesReady=true;dialogueMap=map;dialogueInstance=instance;
        dialoguePositionRevision=revision;lastSeen=now;
    }
    void receivePets(Reader& r) {
        const auto tick = r.u32(); const auto part = r.u8(), parts = r.u8(), count = r.u8();
        const auto map=r.u32(),instance=r.u32(),revision=r.u32();
        if (!r.valid || map!=self.mapId || instance!=self.instanceId || revision!=self.positionRevision ||
            !tick || !parts || parts > MaxPetPages || part >= parts || count > PetsPerPage || !newer(tick, petSequence) ||
            (part+1<parts && count!=PetsPerPage) || (parts>1 && !count) || size_t(part)*PetsPerPage+count>kLocalMaxOwnedCreatures) return;
        std::vector<LocalRealmPet> chunk;
        for (unsigned index = 0; index < count; ++index) {
            auto summon = readPet(r); if (!r.valid || summon.mapId!=map || summon.instanceId!=instance) return; chunk.push_back(std::move(summon));
        }
        if (!r.done()) return;
        if (tick != collectingPets) {
            if (collectingPets && !newer(tick, collectingPets)) return;
            collectingPets = tick; petParts = parts; petReceived.fill(false);
            for (auto& entries : petChunks) entries.clear();
        }
        if (parts != petParts) return;
        if (petReceived[part]) return;
        petChunks[part] = std::move(chunk); petReceived[part] = true;
        for (unsigned index = 0; index < parts; ++index) if (!petReceived[index]) return;
        std::vector<LocalRealmPet> all;
        for (unsigned index = 0; index < parts; ++index) for (auto& summon : petChunks[index]) all.push_back(std::move(summon));
        // Duplicates and the per-owner caps are the roster's own rules; a deck
        // that breaks them replaces nothing.
        if (!validLocalPets(all)) return;
        gameplay.setRemotePets(std::move(all)); petSequence = tick; lastSeen = now;
    }
    void refreshPlayers() {
        // These are presentation copies, rebuilt several times per frame.
        // Reassign existing rows so their names, quest vectors and inventory
        // buffers retain capacity. clear()+push_back() freed every nested
        // allocation and then recreated it, even with an unchanged roster.
        size_t npcCount = 0;
        for (const auto& npc : gameplay.npcs()) if (npc.mapId == self.mapId && npc.instanceId == self.instanceId &&
                                                      gameplay.npcVisibleTo(self, npc)) {
            if (npcCount == npcView.size()) npcView.emplace_back();
            auto& copy = npcView[npcCount++];
            copy = npc;copy.playerThreat=localThreatView(npc,self);
            copy.viewerVehicleCombat=self.vehicleGuid && localCombatWithNpc(self,npc);
            const auto disposition = gameplay.npcDisposition(self, npc);
            copy.hostile = disposition.attackable;
            copy.aggressive = disposition.aggressive;
        }
        npcView.resize(npcCount);
        size_t petCount = 0;
        for (const auto& summon : gameplay.pets()) if (summon.mapId == self.mapId && summon.instanceId == self.instanceId) {
            if (petCount == petView.size()) petView.emplace_back();
            petView[petCount++] = summon;
        }
        petView.resize(petCount);
        size_t playerCount = 0;
        const auto append = [&](const LocalRealmPlayer& player) {
            if (playerCount == players.size()) players.emplace_back();
            players[playerCount++] = player;
            players[playerCount-1].authorityInCombat=gameplay.combatActive(player);players[playerCount-1].summonOfferGuid=gameplay.summonOfferFor(player.guid); // 4.368
            players[playerCount-1].mountCanFly=gameplay.mountCanFly(player); // 4.373
            gameplay.projectPetTalents(players[playerCount-1]); // 4.382
        };
        append(self);
        for (const auto& peer : peers)
            if (const auto* p = findSaved(peer.guid)) append(p->player);
        // Appended after the real ones, so a guest sees them as ordinary
        // players and renders them as characters without a second path.
        for (const auto& bot : botPlayers) append(bot);
        players.resize(playerCount);
        syncParty();
    }
    void expirePeers() {
        if (state != LocalRealmState::Hosting) return;
        const auto oldCount = peers.size();
        peers.erase(std::remove_if(peers.begin(), peers.end(), [&](const Peer& peer) {
            if (now - peer.lastSeen <= PeerTimeout ||
                (peer.loading && now - peer.loadingSince <= LoadingTimeout)) return false;
            LOG_WARNING("[local_realm] Guest timeout guid=", peer.guid);
            rememberCancelled(peer.identity,peer.joinNonce);resetSavedSession(peer.guid);return true;
        }), peers.end());
        if (oldCount != peers.size()) {
            // Do this before gameplay and before publishing another party view.
            syncParty(true);refreshPlayers();refreshStatus();dirty=true;saveRealm();
        }
    }
    void refreshStatus() {
        if (state == LocalRealmState::Hosting)
            status = realmName + ": " + std::to_string(peers.size()+1) + "/" + std::to_string(playerLimit) + " consoles";
        else if (state == LocalRealmState::Connected)
            status = "LAN connected: " + std::to_string(std::count_if(players.begin(),players.end(),[&](const auto& p){return !botDirector.isBot(p.guid);})) + "/" + std::to_string(playerLimit) + " consoles";
        else if (state == LocalRealmState::SinglePlayer) status = "Singleplayer local realm (saved locally)";
    }
    bool openSocket(uint16_t requestedPort) {
        net::ensureInit();
        const auto socketFailure = [&](const char* operation, const std::string& reason) {
            // Save errno before logging or closing the descriptor changes it.
            const int code = net::lastError();
            LOG_ERROR("[local_realm] UDP setup failed operation=", operation,
                      " fd=", socket, " requested_port=", requestedPort,
                      " errno=", code, " (", net::errorString(code), ")");
            return fail(reason + " (errno " + std::to_string(code) + ": " + net::errorString(code) + ")");
        };
        socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (socket == INVALID_SOCK) return socketFailure("socket", "Could not create local realm UDP socket");
        if (!net::configureDatagramNonBlocking(socket))
            return socketFailure("nonblocking", "Could not make local realm socket nonblocking");
        sockaddr_in address{};
        initAddress(address); address.sin_addr.s_addr = htonl(INADDR_ANY);
        address.sin_port = htons(requestedPort);
        if (::bind(socket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0)
            return socketFailure("bind", "Could not bind local realm UDP port " + std::to_string(requestedPort));
        socklen_t size = sizeof(address);
        if (::getsockname(socket, reinterpret_cast<sockaddr*>(&address), &size) != 0)
            return socketFailure("getsockname", "Could not read local realm UDP port");
        port = ntohs(address.sin_port);
        if (size != sizeof(address) || address.sin_family != AF_INET || !port)
            return fail("Invalid local realm UDP socket address");
#ifdef WOWEE_PS4
        LOG_INFO("[local_realm] UDP ready fd=", socket, " port=", port,
                 " nonblocking=per_call_BSD_MSG_DONTWAIT transport=kernel_socket");
#else
        LOG_INFO("[local_realm] UDP ready fd=", socket, " port=", port, " nonblocking=1");
#endif
        return true;
    }
    void send(Message type, uint64_t token, const Writer& payload, const sockaddr_in& address, uint8_t wireVersion = WireByte) {
        if (socket == INVALID_SOCK) return;
        if (payload.bytes.size() + HeaderSize > MaxPacket) {
            LOG_ERROR("[local_realm] Refused oversized LAN message type=", int(type), " bytes=", payload.bytes.size() + HeaderSize);
            return;
        }
        Writer w; w.u32(WireMagic); w.u8(wireVersion); w.u8(uint8_t(type));
        w.u16(uint16_t(HeaderSize + payload.bytes.size())); w.u32(++sequence); w.u64(token);
        w.bytes.insert(w.bytes.end(), payload.bytes.begin(), payload.bytes.end());
        const auto result = ::sendto(socket, reinterpret_cast<const char*>(w.bytes.data()),
                                    int(w.bytes.size()), net::datagramFlags(), reinterpret_cast<const sockaddr*>(&address), sizeof(address));
        if (result < 0) {
            const int code = net::lastError();
            if (!net::isWouldBlock(code))
                LOG_WARNING("[local_realm] UDP send failed fd=", socket, " errno=", code,
                            " (", net::errorString(code), ")");
        }
    }
    void clock(const Peer& peer) {
        Writer w; w.f32(dayClock.hours(now)); w.u64(uint64_t(gameplay.transportTime()*1000.0));
        send(Message::Clock, peer.session, w, peer.address);
    }
    std::vector<Writer> snapshotPages() {
        const auto tick = ++playerTick;
        // LAN276. A pet can carry 32 talent spells, another 32 book spells
        // and 16 cooldowns. Split on actual encoded bytes before send() drops
        // an oversized datagram. Normal three-row pages keep the same layout.
        std::vector<Writer> pages;
        pages.reserve((players.size() + PlayersPerPage - 1) / PlayersPerPage);
        Writer row;
        row.bytes.reserve(PublicPlayerBytes);
        for (const auto& player : players) {
            row.bytes.clear();
            writePlayer(row,player); writeNetworkVitals(row,player); writeAppearance(row,player);
            if (row.bytes.size() > PublicPlayerBytes) {
                LOG_ERROR("[LOCAL_REALM] Player snapshot exceeded codec limit ",row.bytes.size());
                return {};
            }
            if (pages.empty() || pages.back().bytes[8] == PlayersPerPage ||
                HeaderSize + pages.back().bytes.size() + row.bytes.size() > MaxPacket) {
                const auto part = uint8_t(pages.size());
                auto& page = pages.emplace_back();
                page.bytes.reserve(MaxPacket - HeaderSize);
                page.u32(tick); page.u8(part); page.u8(0); // final page count below
                page.u8(uint8_t(players.size())); page.u8(uint8_t(playerLimit)); page.u8(0);
            }
            auto& bytes = pages.back().bytes;
            bytes.insert(bytes.end(),row.bytes.begin(),row.bytes.end());
            ++bytes[8];
        }
        for (auto& page : pages) page.bytes[5] = uint8_t(pages.size());
        return pages;
    }
    void welcome(Peer& peer) {
        refreshPlayers();
        auto* record = findSaved(peer.guid); if (!record) return;
        record->player.authorityInCombat=gameplay.combatActive(record->player);record->player.summonOfferGuid=gameplay.summonOfferFor(record->player.guid);record->player.mountCanFly=gameplay.mountCanFly(record->player);gameplay.projectPetTalents(record->player);
        Writer w; w.u16(Version); /* 4.1665 LAN256 */ w.u64(peer.joinNonce); w.u64(realmId); w.u64(peer.guid); w.u8(uint8_t(playerLimit));
        w.u8(1); writePlayer(w, record->player); writeNetworkVitals(w, record->player); writeAppearance(w, record->player);
        writeCast(w, record->player); w.u8(record->player.introSeen ? 1 : 0);
        send(Message::Welcome, peer.session, w, peer.address);
        clock(peer); progress(peer); history(peer); world(peer, ++worldTick); petDeck(peer, ++petTick); projectileDeck(peer,++projectileTick);vehicleCastDeck(peer,++vehicleCastTick);gameObjectDeck(peer,++gameObjectTick);worldEventDeck(peer,++worldEventTick);dialogueDeck(peer,++dialogueTick);transientObjectDeck(peer,++transientTick);instanceObjectDeck(peer,++instanceObjectTick);
        auctionBoard(peer, ++auctionTick);
        // The complete roster follows through the budgeted snapshot path.
        peer.lastSnapshot = -1;
    }
    void reject(const sockaddr_in& address, uint64_t nonce, uint8_t reason) {
        Writer w; w.u8(reason); send(Message::Reject, nonce, w, address);
    }
    // HandleCharCustomizeCallback / HandleCharFactionOrRaceChangeCallback on a saved, offline character: the
    // callback's own queries from this realm's state, the change, and the save (undone when it fails, `savedOk` false).
    // shared by the character screen's offline change and a LAN guest's request on the host.
    uint8_t changeCharacter(SavedPlayer& record, const LocalCharacterChange& change, const LocalAreaResolver& areaAt, bool& savedOk) {
        savedOk = true;
        const uint64_t guid = record.player.guid;
        LocalCharacterChangeContext ctx;
        ctx.nameValid = validName(change.name);
        ctx.nameTaken = std::any_of(saved.begin(), saved.end(), [&](const auto& r) {
            return r.player.guid != guid && localChatNameEqual(r.player.name, change.name); });
        ctx.inGuild = guildOf(guid) != nullptr;
        ctx.arenaCaptain = std::any_of(arenaTeams.teams().begin(), arenaTeams.teams().end(), [&](const auto& t) { return t.captain == guid; });
        ctx.hasMail = mailbox.count(guid) != 0;
        ctx.hasAuctions = std::any_of(botDirector.auctions().begin(), botDirector.auctions().end(),
            [&](const auto& a) { return a.seller == guid || a.highestBidder == guid; });
        // the flight-path rebuild's Map::GetZoneId, from the client's map data when there is some.
        if (areaAt) ctx.zoneAt = [&areaAt](uint32_t m, float x, float y, float z) -> uint32_t {
            const auto spot = areaAt(m, x, y, z); return spot ? spot->zone : 0u; };
        auto player = record.player;
        uint16_t atLogin = player.atLoginFlags;
        const uint8_t result = localApplyCharacterChange(player, atLogin, change, ctx);
        if (result != kLocalCharResponseSuccess) return result;
        player.atLoginFlags = atLogin;
        const auto before = record.player;
        record.player = player;
        dirty = true;
        if (!saveRealm()) { record.player = before; savedOk = false; return kLocalCharCreateError; }
        LOG_INFO("[local_realm] character change guid=", guid, " kind=", int(change.kind), " race=", int(player.race));
        return kLocalCharResponseSuccess;
    }
    void sendLobbyRequest(uint8_t operation, uint8_t slot, const LocalRealmPlayer& character = {}) {
        lobbyOperation = operation; lobbySlot = slot; lobbyNonce = uniqueId();
        lobbyPending = true; lobbyStarted = now; lobbySent = -1;
        lobbyPayload.bytes.clear();
        lobbyPayload.u8(operation); lobbyPayload.u8(slot);
        const auto id = lobbyIdentities[slot];
        lobbyPayload.u64(id.a); lobbyPayload.u64(id.b);
        lobbyPayload.u64(expectedRealmId); lobbyPayload.u32(networkContentFingerprint());
        if (operation == 1) {
            lobbyPayload.name(character.name); lobbyPayload.u8(character.race);
            lobbyPayload.u8(character.classId); lobbyPayload.u8(character.gender);
            writeAppearance(lobbyPayload, character);
        } else if (operation == 2) lobbyPayload.u64(character.guid);
        else if (operation == 3) {   // 4.1907 CMSG_CHAR_CUSTOMIZE / _FACTION_CHANGE / _RACE_CHANGE, relayed to the host
            lobbyPayload.u64(character.guid); lobbyPayload.u8(uint8_t(lobbyChange.kind)); lobbyPayload.name(lobbyChange.name);
            lobbyPayload.u8(lobbyChange.gender); lobbyPayload.u8(lobbyChange.skin); lobbyPayload.u8(lobbyChange.face);
            lobbyPayload.u8(lobbyChange.hairStyle); lobbyPayload.u8(lobbyChange.hairColor); lobbyPayload.u8(lobbyChange.facialHair);
            lobbyPayload.u8(lobbyChange.race);
        }
    }
    void restartRoster() {
        rosterReady = false; remoteCharacters.clear();
        status = "Reading characters from " + realmName + "...";
        sendLobbyRequest(0, 0);
    }
    void handleCharacterRequest(Reader& r, const sockaddr_in& address, uint64_t nonce) {
        const auto operation = r.u8(), slot = r.u8();
        Identity id{r.u64(), r.u64()};
        const auto expected = r.u64(); const auto fingerprint = r.u32();
        LocalRealmPlayer incoming;
        if (operation == 1) {
            incoming.name = r.name(); incoming.race = r.u8(); incoming.classId = r.u8(); incoming.gender = r.u8();
            if (!readAppearance(r, incoming) || !validName(incoming.name) ||
                !LocalGameplay::validCharacterOptions(incoming.race, incoming.classId, incoming.gender)) return;
        } else if (operation == 2) incoming.guid = r.u64();
        LocalCharacterChange change;
        if (operation == 3) {
            incoming.guid = r.u64(); const uint8_t kind = r.u8(); change.name = r.name();
            change.gender = r.u8(); change.skin = r.u8(); change.face = r.u8(); change.hairStyle = r.u8();
            change.hairColor = r.u8(); change.facialHair = r.u8(); change.race = r.u8();
            if (kind > uint8_t(LocalCharacterChange::Kind::Race)) return;
            change.kind = LocalCharacterChange::Kind(kind);
        }
        if (!r.done() || !nonce || !id.a || !id.b || operation > 3 || slot >= LocalRealm::MaxCharacterSlots) return;
        while (!lobbyReplies.empty() && now - lobbyReplies.front().time > 120.0) lobbyReplies.pop_front();
        for (const auto& cached : lobbyReplies) {
            if (cached.nonce == nonce && cached.identity == id && sameAddress(cached.address, address)) {
                send(Message::CharacterReply, nonce, cached.reply, address); return;
            }
        }
        if (!helloBudget) return;
        --helloBudget;
        uint8_t result = 0; // 1=content/realm mismatch, 2=busy/ownership, 3=capacity, 4=disk, 5=stale selection
        if ((expected && expected != realmId) || fingerprint != networkContentFingerprint()) result = 1;
        auto* record = findIdentity(id);
        bool online = id == identity,ownsSession=online;
        for(const auto& peer:peers)if(peer.identity==id){
            ownsSession=true;online=online || now-peer.lastSeen<ReconnectSilence;
        }
        if(!result && operation!=0 && ownsSession)result=2;
        if (!result && operation == 1) {
            if (record) {
                // A lost reply can be retried; never overwrite an existing character.
                if (record->player.name != incoming.name || record->player.race != incoming.race ||
                    record->player.classId != incoming.classId || record->player.gender != incoming.gender) result = 5;
            } else {
                record = createPlayer(id, incoming.name, incoming.race, incoming.classId, incoming.gender);
                if (!record) result = 3;
                else {
                    record->player.skin = incoming.skin; record->player.face = incoming.face;
                    record->player.hairStyle = incoming.hairStyle; record->player.hairColor = incoming.hairColor;
                    record->player.facialHair = incoming.facialHair; record->player.useFemaleModel = incoming.useFemaleModel;
                    dirty = true;
                    if (!saveRealm()) { saved.pop_back(); record = nullptr; result = 4; }
                    else LOG_INFO("[LAN_LOBBY] character created on host slot=", int(slot), " guid=", record->player.guid);
                }
            }
        } else if (!result && operation == 2) {
            if (!record || record->player.guid != incoming.guid) result = 5;
            else if(hasMailAssets(record->player.guid))result=2;
            else {
                const auto index = size_t(record - saved.data());
                SavedPlayer removed = saved[index];
                saved.erase(saved.begin() + index); record = nullptr; dirty = true;
                if (!saveRealm()) { saved.insert(saved.begin() + index, std::move(removed)); result = 4; }
                else LOG_INFO("[LAN_LOBBY] character deleted on host slot=", int(slot));
            }
        }
        uint8_t response = kLocalCharCreateError;
        if (!result && operation == 3) {   // 4.1907 the guest's character service, applied by the host to its save
            if (!record || record->player.guid != incoming.guid) result = 5;
            else {
                bool savedOk = true;
                response = changeCharacter(*record, change, areaResolver, savedOk);
                if (!savedOk) result = 4;
                else LOG_INFO("[LAN_LOBBY] character change on host slot=", int(slot), " kind=", int(change.kind), " response=", int(response));
            }
        }
        // Failed requests disclose no player state; ownership is established by
        // the unguessable per-slot credential, not by a display name or GUID.
        Writer reply; reply.u8(operation); reply.u8(slot); reply.u8(result); reply.u64(realmId);
        const bool occupied = !result && record;
        reply.u8(occupied ? 1 : 0); reply.u8(online ? 1 : 0);
        if (occupied) { writePlayer(reply, record->player); writeNetworkVitals(reply, record->player); writeAppearance(reply, record->player);
                        reply.u16(record->player.atLoginFlags); } // 4.1907 LAN261: the character list's customize flags
        if (operation == 3) reply.u8(response);
        if (lobbyReplies.size() >= 64) lobbyReplies.pop_front();
        lobbyReplies.push_back({id, nonce, address, reply, now});
        send(Message::CharacterReply, nonce, reply, address);
    }
    void handleCharacterReply(Reader& r, const sockaddr_in& address, uint64_t nonce) {
        if (state != LocalRealmState::Browsing || !lobbyPending || nonce != lobbyNonce || !sameAddress(address, host)) return;
        const auto operation = r.u8(), slot = r.u8(), result = r.u8(); const auto rid = r.u64();
        const auto occupied = r.u8(), online = r.u8();
        LocalSavedCharacter character; character.slot = slot; character.online = online != 0;
        if (occupied == 1) {
            character.player = readPlayer(r); readNetworkVitals(r, character.player);
            if (!readAppearance(r, character.player)) return;
            character.player.atLoginFlags = r.u16();
            if (character.player.atLoginFlags & ~(kLocalAtLoginServices | kLocalAtLoginResurrect)) return;
        }
        const uint8_t response = operation == 3 ? r.u8() : 0;
        if (!r.done() || operation != lobbyOperation || slot != lobbySlot || result > 5 || occupied > 1 || online > 1 || !rid) return;
        lobbyPending = false;
        if (result || (expectedRealmId && expectedRealmId != rid)) {
            static const char* errors[] = {"Realm changed; refresh the realm list", "Realm or game data differs; refresh and use the same build/data",
                "Character is already in use", "The host character limit has been reached", "Host could not save; no success was committed",
                "Character selection changed; refresh the character list"};
            error = errors[result]; status = error; ++rosterRevision; return;
        }
        expectedRealmId = rid; error.clear();
        if (operation == 3) {
            lobbyChangeResponse = response;
            if (response != kLocalCharResponseSuccess) {
                error = std::string("The change was refused: ") + localCharResponseText(response); status = error; ++rosterRevision; return;
            }
        }
        if (operation) { restartRoster(); return; }
        if (occupied) remoteCharacters.push_back(std::move(character));
        if (slot + 1 < LocalRealm::MaxCharacterSlots) sendLobbyRequest(0, uint8_t(slot + 1));
        else {
            rosterReady = true; ++rosterRevision;
            status = remoteCharacters.empty() ? "No characters on this realm. Create a character." : "Choose a character, then Enter World.";
            LOG_INFO("[LAN_LOBBY] host roster ready characters=", remoteCharacters.size(), " realm=", rid, " world_connected=0");
        }
    }
    void handleHello(Reader& r, const sockaddr_in& address, uint64_t nonce) {
        // LAN256: the 16-bit version leads the HELLO; another post-255 build is rejected as before (6).
        if (r.u16() != Version) { if (nonce) reject(address, nonce, 6); return; }
        Identity id{r.u64(), r.u64()}; const std::string name = r.name();
        const auto race = r.u8(), classId = r.u8(), gender = r.u8(); const uint32_t contentHash = r.u32();
        LocalRealmPlayer appearance; if (!readAppearance(r, appearance)) return;
        const uint64_t requestedGuid = r.u64();
        if (!r.done() || !nonce || !id.a || !id.b || !validName(name) || !LocalGameplay::validCharacterOptions(race, classId, gender)) return;
        if (contentHash != networkContentFingerprint()) { reject(address, nonce, 5); return; }
        if (id == identity) { reject(address, nonce, 2); return; }
        if(joinCancelled(id,nonce))return; // cancelled attempts cannot spawn later
        for(auto it=peers.begin();it!=peers.end();++it){
            if(!(it->identity==id))continue;
            if(sameAddress(it->address,address) && it->joinNonce==nonce){
                it->lastSeen=now;welcome(*it);return;
            }
            // A second live session still cannot take over. An owner with the
            // same secret identity can reclaim a silent loading/failed session.
            if(now-it->lastSeen<ReconnectSilence){reject(address,nonce,2);return;}
            const auto* record=findIdentity(id);
            if(!record || (requestedGuid && requestedGuid!=it->guid)){reject(address,nonce,3);return;}
            LOG_INFO("[LAN_RECOVERY] replacing silent owner session guid=",it->guid," silence=",now-it->lastSeen);
            rememberCancelled(it->identity,it->joinNonce);resetSavedSession(it->guid);
            peers.erase(it);syncParty(true);refreshPlayers();break;
        }
        if (peers.size() + 1 >= playerLimit) { reject(address, nonce, 1); return; }
        if (!helloBudget) return; // HELLO retries; bound synchronous saves/joins per pump.
        --helloBudget;
        auto* record = findIdentity(id);
        if (requestedGuid && (!record || record->player.guid != requestedGuid)) { reject(address, nonce, 3); return; }
        if (!record) {
            record = createPlayer(id, name, race, classId, gender);
            if (!record) { reject(address, nonce, 3); return; }
            record->player.skin = appearance.skin; record->player.face = appearance.face; record->player.hairStyle = appearance.hairStyle;
            record->player.hairColor = appearance.hairColor; record->player.facialHair = appearance.facialHair;
            record->player.useFemaleModel = appearance.useFemaleModel;
        }
        // Entry recovery on the host: the guest enters at the host's corrected position (the floor from the host's data).
        if (const auto notice = entryNotice; recoverForEntry(record->player, true)) {
            dirty = true; LOG_WARNING("[ENTRY_RECOVERY] LAN guest guid=", record->player.guid, " corrected: ", entryNotice.substr(notice.size()));
            entryNotice = notice;
        }
        // The host owns character state; HELLO never supplies position or level.
        // A new owner session starts without replayable casts from the previous
        // connection. Duplicate HELLOs above retain the existing live session.
        record->player.castingSpellId = record->player.castRemainingMs = record->player.castTotalMs = 0;clearLocalPreparedCost(record->player);
        record->player.castTarget = 0; record->player.globalCooldownMs = 0;
        clearLocalCombo(record->player);record->player.meleeViews={};record->player.meleeSerial=0;
        record->player.attackTarget=0;record->player.attackTimer=record->player.offHandTimer=0;
        record->player.castSequence=record->player.castPushbackMs=record->player.castPushbackCount=0;
        record->player.castStatus = LocalCastStatus::None;
        record->player.castRevision = record->player.lastCastSpellId = 0;
        record->player.lastCastTarget = 0;
        // P20 a new session holds no logout (WorldSession's _logoutTime starts at zero); the serial keeps counting.
        record->player.logoutPhase = record->player.logoutResult = record->player.logoutFlags = 0; record->player.logoutStartedAt = 0;
        const uint64_t guid = record->player.guid;
        dirty = true;
        if (!saveRealm()) { reject(address, nonce, 4); return; }
        Peer peer; peer.address = address; peer.identity = id; peer.guid = guid;
        peer.session = uniqueId(); peer.joinNonce = nonce; peer.lastSeen = now; peer.loadingSince = now;
        peers.push_back(peer); welcome(peers.back()); refreshStatus();
        LOG_INFO("[local_realm] Guest joined guid=", guid, " players=", players.size());
    }
    void handleHost(Message type, Reader& r, const sockaddr_in& address, uint64_t token, uint32_t seq) {
        if(type==Message::AbortJoin){
            Identity id{r.u64(),r.u64()};
            if(!r.done() || !token || !id.a || !id.b || !helloBudget)return;
            --helloBudget;
            const auto it=std::find_if(peers.begin(),peers.end(),[&](const Peer& peer){
                return peer.identity==id && peer.joinNonce==token && sameAddress(peer.address,address);
            });
            // Remember before erasing: an in-flight HELLO may follow the abort.
            // Unknown identities cannot reserve records or world slots here.
            rememberCancelled(id,token);
            if(it!=peers.end()){
                LOG_INFO("[LAN_RECOVERY] cancelled incomplete join guid=",it->guid);
                resetSavedSession(it->guid);peers.erase(it);syncParty(true);saveRealm();refreshPlayers();refreshStatus();
            }
            return;
        }
        if (type == Message::CharacterRequest) { handleCharacterRequest(r, address, token); return; }
        if (type == Message::Hello) { handleHello(r, address, token); return; }
        auto peer = std::find_if(peers.begin(), peers.end(), [&](const Peer& p) {
            return p.session == token && sameAddress(p.address, address);
        });
        if (peer == peers.end()) return;
        if(type==Message::GameObjectAnimationAck) {
            const auto id=r.u32();const LocalGoAnimationContext context{r.u32(),r.u32(),r.u32(),r.u32()};
            if(r.done()&&peer->goAnimations.acknowledge(id,context))peer->lastSeen=now;
            return;
        }
        if (type == Message::ChatRequest) { receiveChatRequest(*peer,r);return; }
        if (type == Message::CalendarRequest) { receiveCalendarRequest(*peer,r);return; } // 4.920
        if (type == Message::TicketRequest) { receiveTicketRequest(*peer,r);return; } // P20
        if(type==Message::StableQuery){receiveStableQuery(*peer,r);return;}
        if(type==Message::StableAck){receiveStableAck(*peer,r);return;}
        if (type == Message::ChatAck) {
            const auto id=r.u32();
            if(r.done() && !peer->chatOut.empty() && peer->chatOut.front().id==id && peer->chatOut.front().lastSent>=0){peer->chatOut.erase(peer->chatOut.begin());peer->lastSeen=now;}
            return;
        }
        if (type == Message::Command) { receiveCommand(*peer, r); return; }
        if (type == Message::BgSpiritRequest) { receiveBgSpiritRequest(*peer,r,seq);return; }
        if (type == Message::MerchantQuery) { receiveMerchantQuery(*peer, r); return; }
        if (type == Message::InspectRequest) { receiveInspectRequest(*peer, r); return; } // P20 LAN267
        if (type == Message::InspectAchievementsRequest) { receiveInspectAchievementsRequest(*peer, r); return; }
        if (type == Message::MailQuery) { receiveMailQuery(*peer,r);return; }
        if (type == Message::HistoryAck) {
            const auto revision = r.u32(); const auto page = r.u16();
            if (r.done() && revision == peer->historyRevision && page < peer->historyAcked.size() && peer->historySent[page] >= 0) {
                peer->historyAcked[page] = true; peer->lastSeen = now;
            }
            return;
        }
        // P20 LAN267 MovementReport: the client's MovementInfo input flags, pitch and jump count beside its Position (relayed to
        // the others in UnitMovement). Taken only for the place the host holds the character at (map, instance, position
        // revision) and not during a load, a taxi flight or as a corpse; an authority bit (root, can-fly, the auras' flags),
        // an impossible pitch or a stale datagram changes nothing.
        if (type == Message::MovementReport) {
            const auto revision=r.u32(),map=r.u32(),instance=r.u32(),flags=r.u32();const float pitch=r.f32();const auto jumps=r.u8();
            if(!r.done()||!newer(seq,peer->movementReportSequence)||(flags&~kLocalMoveReportMask)||!std::isfinite(pitch)||std::abs(pitch)>1.58f)return;
            peer->movementReportSequence=seq;
            auto* record=findSaved(peer->guid);
            if(!record||peer->loading||record->player.flight.active||(record->player.dead&&!record->player.ghost)||record->player.mapId!=map||
               record->player.instanceId!=instance||record->player.positionRevision!=revision)return;
            record->player.moveFlags=flags;record->player.movePitch=pitch;record->player.jumpSerial=jumps;peer->lastSeen=now;
            return;
        }
        const bool freshPosition=newer(seq,peer->sequence);
        if(!freshPosition && type!=Message::Leave)return;
        if (type == Message::Position || type == Message::Leave) {
            LocalRealmPlayer incoming; readPosition(r, incoming); const auto positionRevision = r.u32(); const auto instanceId = r.u32();
            const auto loading = type == Message::Position ? r.u8() : 0;
            // How the guest says it is moving, so the host can measure its fall.
            // Refused outright rather than masked when it carries a bit this
            // build has no meaning for: an unknown flag is a version the
            // handshake should already have rejected.
            const auto movement = type == Message::Position ? r.u8() : 0;
            const uint32_t deck=type==Message::Position?r.u32():0;
            const float ox=type==Message::Position?r.f32():0, oy=type==Message::Position?r.f32():0, oz=type==Message::Position?r.f32():0;
            if(!std::isfinite(ox)||!std::isfinite(oy)||!std::isfinite(oz)||std::abs(ox)>100||std::abs(oy)>100||std::abs(oz)>100)return;
            if (!r.done() || loading > 1 || (movement & ~unsigned(kLocalMovementMask)) != 0 ||
                !validPosition(incoming.mapId, incoming.x, incoming.y, incoming.z, incoming.orientation)) return;
            if (loading && !peer->loading) peer->loadingSince = now;
            peer->loading = loading != 0;
            auto* record = findSaved(peer->guid);
            if (!record) return;
            if (freshPosition && !loading && (!record->player.dead || record->player.ghost) && !record->player.flight.active && incoming.mapId==record->player.mapId &&
                positionRevision == record->player.positionRevision && instanceId == record->player.instanceId) {
                const auto control=localPlayerControl(record->player,gameplay.content());
                const bool charmed=(control&32u)!=0; // 4.1080 the charm's AI moves and turns the character
                // P4 64: a character another possesses - its charmer moves it (LocalAction::PossessMove), never its own client.
                const bool controlMoved=(((control&3u)&&!charmed)||(control&64u))&&(record->player.x!=incoming.x||record->player.y!=incoming.y||record->player.z!=incoming.z);
                const bool stunTurned=(((control&1u)&&!charmed)||(control&64u))&&record->player.orientation!=incoming.orientation;
                const bool resultMoved=battlegroundMovementBlocked(record->player)&&
                    (record->player.x!=incoming.x||record->player.y!=incoming.y||record->player.z!=incoming.z||
                     record->player.orientation!=incoming.orientation||movement);
                if(resultMoved||(!record->player.ghost&&(controlMoved||stunTurned))) {
                    // UI root flags are not authority. An authenticated owner
                    // still cannot move/turn a character held by the host aura.
                    // A new revision corrects rejected client prediction.
                    if(!++record->player.positionRevision)++record->player.positionRevision;
                    dirty=true;progress(*peer);
                } else if(record->player.vehicleGuid) {
                    if(!gameplay.moveVehicle(record->player,incoming.mapId,incoming.x,incoming.y,incoming.z,incoming.orientation,uint8_t(movement))) {
                        if(record->player.vehicleControl)++record->player.positionRevision;
                    }
                    dirty=true;
                } else {
                dirty = dirty || record->player.mapId != incoming.mapId || record->player.x != incoming.x ||
                        record->player.y != incoming.y || record->player.z != incoming.z || record->player.orientation != incoming.orientation;
                record->player.mapId = incoming.mapId; record->player.x = incoming.x;
                record->player.y = incoming.y; record->player.z = incoming.z;
                record->player.orientation = incoming.orientation;
                if(deck && deck==record->player.transportEntry) {
                    record->player.transportOffsetX=ox;record->player.transportOffsetY=oy;record->player.transportOffsetZ=oz;
                }
                // Only with a position the host accepted. A report the guard
                // above rejected is stale - the host has moved this character
                // since - and adopting its movement bits alone would end a fall
                // the character is no longer having.
                record->player.movementState = uint8_t(movement);
                }
                acknowledgeBattlegroundEntry(peer->guid,incoming.mapId,instanceId,positionRevision);
            }
            peer->sequence = seq; peer->lastSeen = now;
            if (type == Message::Leave) {
                LOG_INFO("[local_realm] Guest left guid=", peer->guid);
                rememberCancelled(peer->identity,peer->joinNonce);resetSavedSession(peer->guid);
                peers.erase(peer); syncParty(true); saveRealm(); refreshPlayers(); refreshStatus();
            }
        }
    }
    bool readSnapshot(Reader& r, uint64_t guid, std::vector<LocalRealmPlayer>& out) {
        const uint8_t count = r.u8();
        if (!count || count > LocalRealm::MaxPlayers) return false;
        bool containsSelf = false;
        for (uint8_t i = 0; i < count; ++i) {
            auto p = readPlayer(r, true); readNetworkVitals(r, p);
            if (!readAppearance(r, p)) return false;
            for (const auto& previous : out) if (previous.guid == p.guid) return false;
            if (p.guid == guid) {
                containsSelf = true;
                if (!readCast(r, p)) return false;
                const auto seen = r.u8(); if (seen > 1) return false;
                p.introSeen = seen != 0;
            }
            out.push_back(std::move(p));
        }
        return r.done() && containsSelf;
    }
    bool readPlayerPage(Reader& r, uint32_t seq, std::vector<LocalRealmPlayer>& out) {
        const auto tick = r.u32(); const auto part = r.u8(), parts = r.u8(), total = r.u8(), capacity = r.u8(), count = r.u8();
        // The host's playerbots ride the snapshot beside the consoles (refreshPlayers appends them): the roster and the
        // `.bot add` companions on top of the console slots.
        if (!tick || !newer(tick, playerSequence) || capacity != playerLimit || !total ||
            total > std::min<size_t>(LocalRealm::MaxPlayers, size_t(capacity) + LocalBotDirector::MaxBots + LocalBotDirector::MaxCompanions) ||
            !parts || parts > MaxPlayerPages || parts > total || part >= parts ||
            !count || count > PlayersPerPage || total < count + (parts-1) ||
            total > count + (parts-1) * PlayersPerPage) return false;
        std::vector<LocalRealmPlayer> chunk; chunk.reserve(count);
        for (unsigned i = 0; i < count; ++i) {
            auto p = readPlayer(r, true); readNetworkVitals(r, p); if (!readAppearance(r, p)) return false;
            chunk.push_back(std::move(p));
        }
        if (!r.done()) return false;
        if (collectingPlayers != tick) {
            if (collectingPlayers && !newer(tick, collectingPlayers)) return false;
            collectingPlayers = tick; playerParts = parts; playerTotal = total; playerReceived.fill(false);
            collectingPlayerSequence = seq;
            for (auto& page : playerChunks) page.clear();
        }
        if (playerParts != parts || playerTotal != total) return false;
        if (newer(seq, collectingPlayerSequence)) collectingPlayerSequence = seq;
        playerChunks[part] = std::move(chunk); playerReceived[part] = true;
        for (unsigned i = 0; i < parts; ++i) if (!playerReceived[i]) return false;
        size_t assembled = 0;
        for (unsigned i = 0; i < parts; ++i) assembled += playerChunks[i].size();
        if (assembled != total) return false;
        bool own = false; out.reserve(total);
        for (unsigned i = 0; i < parts; ++i) for (const auto& p : playerChunks[i]) {
            for (const auto& prior : out) if (prior.guid == p.guid) { out.clear(); return false; }
            own = own || p.guid == self.guid; out.push_back(p);
        }
        if (!own || out.size() != total) { out.clear(); return false; }
        playerSequence = tick;
        return true;
    }
    void commitPlayers(std::vector<LocalRealmPlayer> list, uint32_t seq) {
            for (auto& p : list) if (p.guid == self.guid) {
                // Only the server can relocate a character (revive). Ordinary
                // snapshots keep local movement prediction, never old stats.
                if (newer(p.positionRevision, self.positionRevision) ||
                    (p.positionRevision==self.positionRevision && p.vehicleGuid && !p.vehicleControl && newer(seq,vitalsSequence))) {
                    clearLocalCombo(self);self.meleeViews={};self.meleeSerial=0;
                    clearWorldForTravel(p);
                    self.mapId = p.mapId; self.x = p.x; self.y = p.y; self.z = p.z;
                    self.orientation = p.orientation; self.positionRevision = p.positionRevision; self.instanceId = p.instanceId;
                    copyLocalVehicleState(self,p);
                }
                if (newer(seq, vitalsSequence)) {
                    if(p.positionRevision==self.positionRevision)copyLocalVehicleState(self,p);
                    vitalsSequence = seq;
                    if(newer(seq,progressSequence)&&p.phaseMask!=self.phaseMask){
                        self.healingAuras.clear();self.harmfulAuras.clear();self.publicAuraIcons.clear();self.publicAuraIconsReady=false;
                        self.phaseMask=p.phaseMask;
                    }
                    self.health = p.health; self.maxHealth = p.maxHealth; self.mana = p.mana; self.maxMana = p.maxMana;
                    self.runicPowerTenths=p.runicPowerTenths;
                    self.breathMs=p.breathMs;self.breathMaxMs=p.breathMaxMs;self.breathScale=p.breathScale; // LAN180
                    self.fatigueMs=p.fatigueMs;self.fatigueScale=p.fatigueScale; // LAN204
                    self.questShareId=p.questShareId;self.questShareFrom=p.questShareFrom;self.questShareConfirm=p.questShareConfirm; // LAN210, P20 LAN267
                    self.authorityInCombat=p.authorityInCombat;self.summonOfferGuid=p.summonOfferGuid;self.mountCanFly=p.mountCanFly;self.petTalentTree=p.petTalentTree;self.petTalentPointsMax=p.petTalentPointsMax;self.petTalentSpells=p.petTalentSpells;self.petBarSpells=p.petBarSpells;self.petBookSpells=p.petBookSpells;self.petCooldowns=p.petCooldowns; // LAN158, LAN160, LAN162, LAN163, LAN241
                    self.runeTypes=p.runeTypes;self.runeCooldownMs=p.runeCooldownMs;
                    self.mountSpellId=p.mountSpellId;self.brewfestRam=p.brewfestRam; /* LAN247 */self.drunk=p.drunk; /* LAN255 */self.overrideSpellsId=p.overrideSpellsId; /* P16 LAN263 */self.standState=p.standState;self.dead = p.dead;copyDeathState(self,p); self.level = p.level; self.equipment = p.equipment; self.attackTarget = p.attackTarget; self.resourceType = p.resourceType;
                    if(self.dead||!self.health)clearLocalCombo(self);
                }
                p = self;
            }
            for(auto& p:list)admitPublicAuraCharacter(p,seq);
            for(auto& p:list)projectPublicCast(p); // P20 LAN267
            std::erase_if(publicCasts,[&](const auto& row){return std::none_of(list.begin(),list.end(),[&](const auto& p){return p.guid==row.first;});});
            for(auto it=publicCharacterAuras.begin();it!=publicCharacterAuras.end();){
                if(std::none_of(list.begin(),list.end(),[&](const auto& p){return p.guid==it->first;}))it=publicCharacterAuras.erase(it);
                else ++it;
            }
            for(const auto& p:list)if(p.guid==self.guid){self.healingAuras=p.healingAuras;self.harmfulAuras=p.harmfulAuras;}
            for(auto& p:list)if(p.guid!=self.guid){const auto zone=playerZones.find(p.guid);p.zoneId=zone==playerZones.end()?0:zone->second;} // P20 LAN268
            players = std::move(list); incomingSequence = seq; lastSeen = now; refreshStatus();
    }
    void handleClient(Message type, Reader& r, const sockaddr_in& address, uint64_t token, uint32_t seq) {
        if (!sameAddress(address, host)) return;
        if (state == LocalRealmState::Connecting && type == Message::Reject && token == joinNonce) {
            uint8_t reason = r.u8();
            if (!r.done()) return;
            if (reason == 1) fail("LAN realm is full (host-selected player limit)");
            else if (reason == 2 && reconnectUntil && now < reconnectUntil) return; // 4.969 the host still holds the lost session
            else if (reason == 2) fail("This console identity is already connected to the realm");
            else if (reason == 3) fail("Character selection is stale or the realm has no free character slot; refresh the roster");
            else if (reason == 6) fail("LAN protocol version differs; install the same game build on every console");
            else if (reason == 5) fail("LAN world content differs; install the same content on every console");
            else fail("LAN host could not save the joining character");
            return;
        }
        if (state == LocalRealmState::Connecting && type == Message::Welcome && token) {
            if (r.u16() != Version) { fail("LAN protocol version differs; install the same game build on every console"); return; } // 4.1665 LAN256
            const uint64_t nonce = r.u64(), receivedRealm = r.u64(), guid = r.u64();
            const auto capacity = r.u8();
            std::vector<LocalRealmPlayer> list;
            if (capacity < LocalRealm::MinPlayers || capacity > LocalRealm::MaxPlayers) return;
            if (nonce != joinNonce || !receivedRealm || (expectedRealmId && receivedRealm!=expectedRealmId) ||
                (selectedGuid && guid!=selectedGuid) || !readSnapshot(r, guid, list)) return;
            auto local = std::find_if(list.begin(), list.end(), [&](const LocalRealmPlayer& p) { return p.guid == guid; });
            playerLimit = capacity; self = *local; players = std::move(list); session = token; realmId = receivedRealm;
            self.achievementsKnown=false;achievementSequence=achievementCollecting=0;achievementBytes.clear();achievementReceived.clear(); // 4.889
            localArenaScore={};arenaScoreTick=arenaScoreSequence=0;arenaScorePages.reset();
            localArenaTeamView={};arenaTeamTick=arenaTeamSequence=0;++arenaTeamRevision;
            localArenaTeamRosterView={};arenaTeamRosterTick=arenaTeamRosterSequence=0;++arenaTeamRosterRevision;
            clearWsgTracking();
            clearAbTracking();
            clearBgSpiritTracking();
            clearStableTracking();
            clearTransientObjectTracking();
            publicCasts.clear();playerCastSequence=0;emoteSerialSeen=0;emoteInbox.clear();questPushSerialSeen=0;questPushInbox.clear();inspectViews.clear();inspectRequestGuid=0;inspectAchievementViews.clear();inspectAchievementGuid=0;unitMovements.clear();unitMovementPending={};unitMovementSequence=0;unitMovementReceived=-1; // P20 LAN267
            threatLists.clear();threatListPending={};threatListSequence=0;threatListReceived=-1;playerZones.clear();playerZoneSequence=0; // P20 LAN268
            combatLogInbox.clear();combatLogLatest=0;noticeInbox.clear();noticeLatest=0;
            incomingSequence = seq; vitalsSequence = seq; lastSeen = now; lastSend = -1;
            state = LocalRealmState::Connected; error.clear(); refreshStatus();
            if (reconnectUntil) { reconnectUntil = 0; actionStatus = "Reconnected to the host"; ++actionStatusRevision; } // 4.969
            LOG_INFO("[local_realm] Connected realm=", realmId, " guid=", self.guid);
        } else if (state == LocalRealmState::Connected && token == session) {
            if(type==Message::GameObjectAnimation){receiveGameObjectAnimation(r);return;}
            if (type == Message::ChatDelivery) {receiveChatDelivery(r);return;}
            if (type == Message::ChatResult) {
                const auto id=r.u32();const auto success=r.u8();const auto result=r.text();
                if(!r.done() || success>1 || chatPending.empty() || chatPending.front().id!=id)return;
                if(!success){actionStatus=result;++actionStatusRevision;}
                chatPending.pop_front();lastSeen=now;return;
            }
            if (type == Message::ActionResult) {
                const auto id = r.u32(); const auto success = r.u8(); const auto result = r.text();
                if (!r.done() || success > 1 || pendingCommands.empty() || pendingCommands.front().id != id) return;
                actionStatus = result; ++actionStatusRevision;
                if(mailActionKind(pendingCommands.front().command.action)){mailResultSuccess=success;++mailResultRevision;}
                pendingCommands.pop_front(); lastSeen = now;
                LOG_INFO("[local_realm] Action response id=", id, " ok=", int(success), " result=", result);
                return;
            }
            if (type == Message::Npcs) { receiveWorld(r); return; }
            if(type==Message::StableState){receiveStableState(r);return;}
            if (type == Message::Pets) { receivePets(r); return; }
            if(type==Message::VehicleProjectiles){receiveVehicleProjectiles(r);return;}
            if(type==Message::TransientObjects){receiveTransientObjects(r);return;}
            if(type==Message::InstanceObjects){receiveInstanceObjects(r);return;}
            if(type==Message::MotionTransports){receiveMotionTransports(r);return;} // P16
            if(type==Message::GameObjects){receiveGameObjects(r);return;}
            if(type==Message::WorldEvents){receiveWorldEvents(r);return;}
            if(type==Message::ScriptDialogues){receiveDialogues(r);return;}
            if(type==Message::VehicleCasts){receiveVehicleCasts(r);return;}
            if (type == Message::Auctions) { receiveAuctions(r); return; }
            if (type == Message::MerchantState) { receiveMerchantState(r); return; }
            if (type == Message::MailState) { receiveMailState(r);return; }
            if (type == Message::PartyState) { receiveParty(r); return; }
            if (type == Message::ArenaTeams) { receiveArenaTeams(r); return; }
            if (type == Message::ArenaTeamRoster) { receiveArenaTeamRoster(r); return; }
            if (type == Message::BattlegroundState) { receiveBattleground(r); return; }
            if (type == Message::ArenaScore) { receiveArenaScore(r); return; }
            if (type == Message::WsgState) { receiveWsgState(r); return; }
            if (type == Message::ArathiBasinState) { receiveArathiBasinState(r); return; }
            if (type == Message::EyeOfTheStormState) { receiveEyeOfTheStormState(r); return; } // 4.904
            if (type == Message::AlteracValleyState) { receiveAlteracValleyState(r); return; } // 4.910
            if (type == Message::StrandOfTheAncientsState) { receiveStrandOfTheAncientsState(r); return; } // 4.944
            if (type == Message::IsleOfConquestState) { receiveIsleOfConquestState(r); return; } // 4.950
            if (type == Message::OutdoorPvpState) { receiveOutdoorPvpState(r); return; } // 4.927
            if (type == Message::LfgPacket) { receiveLfgPacket(r); return; } // 4.917
            if (type == Message::CalendarPacket) { receiveCalendarPacket(r); return; } // 4.920
            if (type == Message::CalendarAck) { receiveCalendarAck(r); return; } // 4.920
            if (type == Message::TicketPacket) { receiveTicketPacket(r); return; } // P20
            if (type == Message::BgSpiritState) { receiveBgSpirit(r);return; }
            if (type == Message::PlayerAuras) { receivePlayerAuras(r,seq); return; }
            if (type == Message::PlayerAuraIcons) { receivePlayerAuraIcons(r,seq); return; }
            if (type == Message::PlayerCasts) { receivePlayerCasts(r); return; } // P20 LAN267
            if (type == Message::PlayerEmotes) { receivePlayerEmotes(r); return; }
            if (type == Message::UnitMovement) { receiveUnitMovement(r); return; }
            if (type == Message::ThreatLists) { receiveThreatLists(r); return; } // P20 LAN268
            if (type == Message::PlayerZones) { receivePlayerZones(r); return; }
            if (type == Message::CombatLogs) { receiveCombatLogs(r); return; } // P20 LAN268
            if (type == Message::UnitNotices) { receiveUnitNotices(r); return; }
            if (type == Message::InspectReply) { receiveInspectReply(r); return; }
            if (type == Message::InspectAchievementsReply) { receiveInspectAchievementsReply(r); return; }
            if (type == Message::QuestPushResults) { receiveQuestPushResults(r); return; }
            if (type == Message::SocialState) { receiveSocial(r); return; }
            if (type == Message::GuildState) { receiveGuild(r); return; } // 4.852
            if (type == Message::GuildNotes) { receiveGuildNotes(r); return; } // 4.858
            if (type == Message::PetitionState) { receivePetitions(r); return; } // 4.962
            if (type == Message::GuildBank) { receiveGuildBank(r); return; } // 4.860
            if (type == Message::GuildBankItems) { receiveGuildBankItems(r); return; } // 4.861
            if (type == Message::GuildRanks) { receiveGuildRanks(r); return; } // 4.996
            if (type == Message::GuildLog) { receiveGuildLog(r); return; } // 4.998
            if (type == Message::GuildTexts) { receiveGuildTexts(r); return; } // 4.999
            if (type == Message::LootRolls) { receiveLootRolls(r); return; } // 4.862
            if (type == Message::MasterLoot) { receiveMasterLoot(r); return; } // 4.1492
            if (type == Message::LootWindow) { receiveLootWindow(r); return; } // P20 LAN269
            if (type == Message::AchievementState) { receiveAchievementState(r); return; } // 4.889
            if (type == Message::History) { receiveHistory(r); return; }
            if (type == Message::Progress) {
                const auto snapshot = r.u32(); const auto part = r.u8(), parts = r.u8();
                const auto total = r.u16(), length = r.u16();
                if (!r.valid || !total || total > MaxOwnerProgressBytes || !parts || parts > MaxProgressChunks ||
                    parts != (total+ProgressChunkBytes-1)/ProgressChunkBytes || part >= parts ||
                    length != std::min(ProgressChunkBytes,size_t(total)-part*ProgressChunkBytes) ||
                    r.size-r.offset != length || !newer(snapshot,progressSequence) ||
                    (pendingProgress && !newer(snapshot,pendingProgress->sequence))) return;
                if (snapshot != collectingProgress) {
                    if (collectingProgress && !newer(snapshot,collectingProgress)) return;
                    collectingProgress=snapshot;progressTotal=total;progressReceived.fill(false);
                }
                if (progressTotal != total) return;
                const auto begin=part*ProgressChunkBytes;
                if (progressReceived[part] && !std::equal(r.data+r.offset,r.data+r.size,progressBytes.begin()+begin)) return;
                std::copy(r.data+r.offset,r.data+r.size,progressBytes.begin()+begin);progressReceived[part]=true;
                if (!std::all_of(progressReceived.begin(),progressReceived.begin()+parts,[](bool b){return b;})) return;
                Reader complete(progressBytes.data(),total); r=complete;seq=snapshot;
                if (!newer(seq, progressSequence) || (pendingProgress && !newer(seq, pendingProgress->sequence))) return;
                const auto guid = r.u64(); const auto revision = r.u32(), count = r.u32();
                LocalRealmPlayer updated = self; readPosition(r, updated);
                if (guid != self.guid || !revision || count > LocalGameplay::MaxCompletedQuests ||
                    !readProgress(r, updated) || !readRuneTypes(r,updated) || !readVehicle(r,updated) || !readCast(r, updated) || !readHealingViews(r,updated) ||
                    !readAreaAuraViews(r,updated) || !readGossip(r,updated) ||
                    !validPosition(updated.mapId, updated.x, updated.y, updated.z, updated.orientation)) return;
                gameplay.resolveGossipOptions(updated.gossip); // the option texts from the guest's own catalog
                const auto seen = r.u8(); if (seen > 1) return;
                updated.introSeen = seen != 0;
                updated.questTimers.clear(); updated.lockViews.clear();
                const auto timers = r.u8(); if (timers > 25) return;
                for (unsigned t = 0; t < timers; ++t) { const auto quest = r.u32(), end = r.u32(); if (!quest) return; updated.questTimers.emplace_back(quest, end); }
                const auto locks = r.u8(); if (locks > 32) return;
                for (unsigned l = 0; l < locks; ++l) {
                    LocalInstanceLockView view; view.mapId = r.u32(); view.resetDay = r.u32(); view.difficulty = r.u8(); const auto extended = r.u8();
                    if (view.difficulty > 3 || extended > 1) return;
                    view.extended = extended != 0; updated.lockViews.push_back(view);
                }
                if (!readLogout(r, updated) || !readKillLog(r, updated) || !readMarkerState(r, updated, markerRepeatables()) || !r.done()) return; // P20 LAN267, LAN268, LAN272
                if (revision == historyRevision && count == self.completedQuestIds.size()) {
                    for (const auto& quest : updated.quests)
                        if (std::binary_search(self.completedQuestIds.begin(), self.completedQuestIds.end(), quest.id)) return;
                    applyProgress(std::move(updated), seq);
                } else if ((!historyRevision || newer(revision, historyRevision)) && count >= self.completedQuestIds.size()) {
                    pendingProgress = PendingProgress{std::move(updated), seq, revision, count};
                    commitHistoryProgress(); lastSeen = now;
                }
                return;
            }
            // Independent sequence: clock packets must not suppress player snapshots
            // arriving out of order. Older clients simply ignore this optional message.
            if (type == Message::Clock) {
                const float hours = r.f32();
                const double travelTime=double(r.u64())/1000.0;
                if (travelTime>31557600000.0) return;
                if (r.done() && newer(seq, clockSequence) && dayClock.synchronize(hours, now)) {
                    gameplay.setTransportTime(travelTime);
                    clockSequence = seq; lastSeen = now;
                }
                return;
            }
            if (type != Message::Snapshot && !newer(seq, incomingSequence)) return;
            if (type == Message::Leave && r.done()) {
                // decision on the host quitting: a clean end, no host migration. LocalRealm::stop saves the
                // realm (every guest character is a record in the host's save) before sendDeparture's three Leave
                // datagrams; a guest holds only render state and no save of its own, so no guest can take authority
                // over the world without inventing it. A lost Leave falls back to the silence path (ReconnectWindow,
                // then the same end); the character continues when the guest rejoins that host.
                fail("LAN host closed the realm; character is saved on the host"); return;
            }
            if (type != Message::Snapshot) return;
            std::vector<LocalRealmPlayer> list;
            if (!readPlayerPage(r, seq, list)) return;
            commitPlayers(std::move(list), collectingPlayerSequence);
        }
    }

    void receive() {
        // One over the protocol limit detects truncation instead of accepting a
        // valid prefix from a larger datagram. Per-frame work is strictly bounded.
        helloBudget = 4;
        std::array<uint8_t, MaxPacket + 1> buffer{};
        for (size_t count = 0; count < 64 && socket != INVALID_SOCK; ++count) {
            sockaddr_in address{}; socklen_t length = sizeof(address);
            const auto received = ::recvfrom(socket, reinterpret_cast<char*>(buffer.data()), int(buffer.size()), net::datagramFlags(),
                                             reinterpret_cast<sockaddr*>(&address), &length);
            if (received < 0) {
                const int code = net::lastError();
                if (net::isWouldBlock(code)) break;
                LOG_WARNING("[local_realm] UDP receive failed fd=", socket, " errno=", code,
                            " (", net::errorString(code), ")"); break;
            }
            uint64_t discoveryNonce = 0;
            if (state == LocalRealmState::Hosting && length == sizeof(address) &&
                address.sin_family == AF_INET && lan::readQuery(buffer.data(), size_t(received), discoveryNonce)) {
                // A bounded responder shares the existing UDP socket. Discovery never
                // changes realm/player state and cannot delay gameplay without bound.
                if (now - discoveryWindow >= 0.1) { discoveryWindow = now; discoveryReplies = 0; }
                if (discoveryReplies++ < 8) {
                    lan::Advertisement info; info.realmId=realmId; info.port=port;
                    info.players=uint16_t(peers.size()+1); info.capacity=uint16_t(playerLimit); info.name=realmName;
                    const auto response=lan::reply(discoveryNonce,info);
                    ::sendto(socket,reinterpret_cast<const char*>(response.data()),int(response.size()),net::datagramFlags(),
                             reinterpret_cast<const sockaddr*>(&address),sizeof(address));
                }
                continue;
            }
            if (received < int(HeaderSize) || received > int(MaxPacket) || length != sizeof(address)) continue;
            Reader r(buffer.data(), size_t(received));
            if (r.u32() != WireMagic) continue;
            const auto wireVersion = r.u8();
            const Message type = Message(r.u8());
            if (r.u16() != received) continue;
            const uint32_t seq = r.u32(); const uint64_t token = r.u64();
            if (wireVersion != WireByte) {
                if (state == LocalRealmState::Connecting && sameAddress(address, host) && wireVersion == 3 && legacyProbeNonce) {
                    // B10 discards an unknown HELLO version. Its known v3
                    // fingerprint-reject response identifies it without
                    // waiting for the normal unreachable-host timeout.
                    if (type == Message::Reject && token == legacyProbeNonce) {
                        const auto reason = r.u8();
                        if (r.done() && reason != 6) fail("LAN protocol version differs; install the same game build on every console");
                        continue; // A current host rejects the probe with 6.
                    }
                    if (type == Message::Welcome && token && r.u64() == legacyProbeNonce) {
                        fail("LAN protocol version differs; install the same game build on every console"); continue;
                    }
                }
                if (state == LocalRealmState::Hosting && type == Message::Hello && token) {
                    // The common header/reject layout is stable. Reply in the
                    // caller's version so old peers can receive the rejection.
                    Writer reason; reason.u8(6); send(Message::Reject, token, reason, address, wireVersion);
                } else if (sameAddress(address, host) &&
                           ((state == LocalRealmState::Connecting && token == joinNonce && type == Message::Reject) ||
                            (state == LocalRealmState::Connected && token == session)))
                    fail("LAN protocol version differs; install the same game build on every console");
                continue;
            }
            if (state == LocalRealmState::Hosting) handleHost(type, r, address, token, seq);
            else if (type == Message::CharacterReply) handleCharacterReply(r, address, token);
            else handleClient(type, r, address, token, seq);
        }
    }
    bool prepare(const std::string& path, const std::string& name) {
        if (!validName(name)) return fail("Player name must contain 1-16 letters, numbers, '_' or '-'");
        if (!ensureDirectory(path)) return fail("Cannot create local realm save directory");
        singleElapsed = 0;
        directory = path; self.name = name;
        if (gameplay.content().sourcePath.empty()) {
            for (const auto& candidate : {std::string("/data/wow_ps/realm/world.json"), std::string("/app0/assets/local_realm/world.json"), std::string("assets/local_realm/world.json")}) {
                std::error_code ec;
                if (std::filesystem::exists(candidate, ec)) {
                    if (!gameplay.loadContent(candidate, error)) return fail(error);
                    LOG_INFO("[local_realm] Loaded world ", candidate, " NPC spawns=", gameplay.content().spawns.size(), " quests=", gameplay.content().quests.size());
                    break;
                }
            }
        }
        return loadIdentity();
    }
    /// Create the ten level-80 test characters, one per slot, and save them.
    ///
    /// This is the ordinary creation path with a level handed to it: the same
    /// prepare/loadRealm, the same per-slot identity file the character screen
    /// scans, the same createPlayer and the same initializePlayer that a
    /// character made on the create screen goes through, followed by the same
    /// validatePlayer and saveRealm. Nothing here writes a player field by
    /// hand, so the spellbook, the stats, the resource type and the start
    /// position are whatever the shipped rules derive for level 80.
    ///
    /// A slot that already owns a character is left exactly as it is; this
    /// never overwrites somebody's save.
    size_t seedTestCharacters(const std::string& path, const std::vector<LocalTestCharacterSpec>& specs) try {
        if (specs.empty() || specs.size() > LocalRealm::MaxCharacterSlots) { fail("Invalid test character request"); return 0; }
        if (!prepare(path, specs.front().name) || !loadRealm()) return 0;
        if (!gameplay.restoreInstances(restoredInstances, error) || !gameplay.restoreInstanceRespawns(restoredInstanceRespawns, error) ||
            !gameplay.restoreInstanceObjectStates(restoredInstanceObjects, error) || !gameplay.restoreInstanceEntryTimes(restoredInstanceEntries, error)) { fail(error); return 0; }
        size_t created = 0, occupied = 0;
        for (const auto& spec : specs) {
            if (spec.slot >= LocalRealm::MaxCharacterSlots || !spec.level ||
                !LocalGameplay::validCharacterOptions(spec.race, spec.classId, spec.gender) || !validName(spec.name)) {
                fail("Invalid test character profile"); return created;
            }
            characterSlot = spec.slot;
            if (!loadIdentity()) return created;
            if (findIdentity(identity)) { ++occupied; continue; }
            if (!createPlayer(identity, spec.name, spec.race, spec.classId, spec.gender, spec.level)) {
                fail("Local realm saved-character capacity reached"); return created;
            }
            ++created;
            LOG_INFO("[LOCAL_SESSION] test character slot=", int(spec.slot), " name=", spec.name,
                     " race=", int(spec.race), " class=", int(spec.classId), " level=", int(spec.level),
                     " map=", saved.back().player.mapId, " spells=", saved.back().player.knownSpells.size(),
                     " health=", saved.back().player.maxHealth, " mana=", saved.back().player.maxMana);
        }
        if (occupied) LOG_INFO("[LOCAL_SESSION] ", occupied, " character slot(s) already occupied and left untouched");
        // The same acceptance the next start applies: a seeded character that
        // would be refused on login is not written at all.
        for (const auto& record : saved) if (!gameplay.validatePlayer(record.player, error)) { fail(error); return 0; }
        if (!created) return 0;
        // saveRealm writes only for an authority; this Impl never runs one.
        state = LocalRealmState::SinglePlayer;
        const bool ok = saveRealm();
        state = LocalRealmState::Stopped;
        if (!ok) return 0;
        return created;
    } catch (const std::exception& exception) {
        fail(std::string("Test character seeding failed: ") + exception.what());
        return 0;
    }
    bool startAuthority(const std::string& path, const std::string& name, bool networked, uint16_t requestedPort) try {
        if (!prepare(path, name) || !loadRealm()) return false;
        if (!gameplay.restoreInstances(restoredInstances, error) || !gameplay.restoreInstanceRespawns(restoredInstanceRespawns, error) ||
            !gameplay.restoreInstanceObjectStates(restoredInstanceObjects, error) || !gameplay.restoreInstanceEntryTimes(restoredInstanceEntries, error)) return fail(error);
        auto* record = findIdentity(identity);
        if (!record) record = createPlayer(identity, name);
        if (!record) return fail("Local realm saved-character capacity reached");
        // Player::LoadFromDB never refuses a character for outdated rows or a position it cannot enter (entry recovery).
        const auto& prior=record->player;
        const bool rescueVoid = !networked && localBodyBelowWorld(prior);
        bool recovered = rescueVoid;
        for (auto& savedPlayer : saved) {
            const bool own = &savedPlayer == record;
            const auto notice = entryNotice;
            if (recoverForEntry(savedPlayer.player, own)) recovered = true;
            if (!own) entryNotice = notice; // another console's character: logged, not announced here
        }
        // Old exported presets may have been created with an earlier import
        // catalog. Derive a separate reference book using the installed files.
        auto& selected=record->player;
        if (!networked && gameplay.content().clientStarterSpells &&
            isLevelCapPreset(characterSlot,selected.race,selected.classId,selected.level,selected.name)) {
            auto fresh=std::make_unique<LocalRealmPlayer>();
            fresh->race=selected.race;fresh->classId=selected.classId;fresh->gender=selected.gender;
            fresh->guid=selected.guid;fresh->name=selected.name;
            gameplay.initializePlayer(*fresh,true,selected.level);
            const auto& catalog=gameplay.content();
            auto merged=selected.knownSpells;
            restorePresetBook(merged,fresh->knownSpells,LocalGameplay::MaxSpells,
                [&](uint32_t id) {
                    const auto* d=catalog.spell(id);
                    return d && d->firstRankSpell ? d->firstRankSpell : id;
                }, [&](uint32_t id) {
                    const auto* d=catalog.spell(id);
                    if (!d || d->npcOnly || d->triggeredOnly || d->talentId || !d->unsupportedReason.empty()) return false;
                    const auto* root=catalog.spell(d->firstRankSpell);
                    if (root && root->talentId) return false;
                    const auto level=localClassTrainerLevel(id,selected.classId);
                    return level && level<=selected.level;
                });
            if (merged.size()!=selected.knownSpells.size()) {
                const auto old=selected.knownSpells.size();
                selected.knownSpells.swap(merged);
                std::string reason;
                if (!gameplay.validatePlayer(selected,reason)) selected.knownSpells.swap(merged);
                else {
                    LOG_INFO("[LOCAL_BOOK] restored preset spells=",selected.knownSpells.size()-old);
                    recovered=true;
                }
            }
        }
        if (recovered && !backupBeforeRecovery("character data recovered at login"))
            return fail("Could not back up the character save");
        for (const auto& savedPlayer : saved) if (!gameplay.validatePlayer(savedPlayer.player, error)) return fail(error);
        for (auto& savedPlayer : saved) gameplay.initializePlayer(savedPlayer.player, false);
        self = record->player;
        if (rescueVoid && self.dead) {
            if (!self.ghost) self.outOfBounds = true;
            std::string reason;
            if (!localRecoverVoidBody(self,[&]{
                    return gameplay.execute(self, {LocalAction::Respawn}, {&self}, reason);
                })) {
                self = record->player;
                LOG_WARNING("[LOCAL_VOID] saved body release failed: ", reason);
            } else {
                record->player = self;
                LOG_INFO("[LOCAL_VOID] recovered saved body guid=", self.guid, " map=", self.mapId,
                         " xyz=", self.x, ",", self.y, ",", self.z);
            }
        }
        if (!entryNotice.empty()) { actionStatus = entryNotice; ++actionStatusRevision; } // the in-world notice line
        if (networked && !openSocket(requestedPort)) return false;
        state = networked ? LocalRealmState::Hosting : LocalRealmState::SinglePlayer;
        if(!restoreWorldEventActions())return fail(error);
        refreshPlayers(); refreshStatus(); dirty = true;
        dirty=tickWorldEvents(0)||dirty;gameplay.tick(0, activePlayers());
        dirty=reconcileWorldEventPhases()||dirty;refreshPlayers();
        if (!saveRealm()) return fail(error);
        LOG_INFO("[local_realm] Started ", networked ? "host" : "singleplayer", " realm=", realmId,
                 " map=", self.mapId, " xyz=", self.x, ",", self.y, ",", self.z, " port=", port);
        return true;
    } catch (const std::exception& exception) {
        LOG_ERROR("[local_realm] Realm start failed: ", exception.what());
        return fail("Could not load the local realm; original save files were preserved");
    }
};

LocalRealm::LocalRealm() : impl_(std::make_unique<Impl>()) {}
LocalRealm::~LocalRealm() { stop(); }
bool LocalRealm::loadContent(const std::string& path) {
    if (ready() || state() == LocalRealmState::Connecting) { impl_->error = "Stop the realm before changing world content"; return false; }
    if (!impl_->gameplay.loadContent(path, impl_->error)) return false;
    LOG_INFO("[local_realm] Content loaded path=", path, " spawns=", content().spawns.size(), " quests=", content().quests.size());
    return true;
}
bool LocalRealm::loadCatalog(const std::string& directory) {
    if (ready() || state() == LocalRealmState::Connecting) { impl_->error = "Stop the realm before changing the catalog"; return false; }
    if (impl_->gameplay.content().catalog) return true;
    return impl_->gameplay.loadCatalog(directory, impl_->error);
}
bool LocalRealm::setAreaTriggers(const std::vector<LocalAreaTriggerVolume>& volumes) {
    return impl_->gameplay.setAreaTriggers(volumes, impl_->error);
}
bool LocalRealm::setStarterSpells(const std::vector<LocalSpellDefinition>& spells, const std::string& diagnostic) {
    if (ready() || state() == LocalRealmState::Connecting) { impl_->error = "Stop the realm before changing starter spells"; return false; }
    return impl_->gameplay.setStarterSpells(spells, diagnostic, impl_->error);
}
bool LocalRealm::setGlyphContent(const LocalGlyphContent& glyphs) {
    if (ready() || state() == LocalRealmState::Connecting) { impl_->error = "Stop the realm before changing glyph content"; return false; }
    return impl_->gameplay.setGlyphContent(glyphs, impl_->error);
}
bool LocalRealm::setPetSpellMetadataResolver(std::function<std::optional<bool>(uint32_t)> resolver) {
    if(ready()||state()==LocalRealmState::Connecting){impl_->error="Stop the realm before changing pet spell metadata";return false;}
    impl_->petSpellMetadataResolver=std::move(resolver);
    impl_->gameplay.setPetSpellMetadataResolver(impl_->petSpellMetadataResolver);return true;
}
void LocalRealm::setGroundSampler(LocalGroundSampler sampler) { impl_->gameplay.setGroundSampler(std::move(sampler)); } // 4.1652
void LocalRealm::setLiquidSampler(LocalLiquidSampler sampler) { impl_->gameplay.setLiquidSampler(std::move(sampler)); } // P20
void LocalRealm::setEntryFloorSampler(LocalGroundSampler sampler) { impl_->entryFloorSampler = std::move(sampler); }
std::string LocalRealm::takeEntryNotice() { std::string out; out.swap(impl_->entryNotice); return out; }
bool LocalRealm::recoverLocalPosition(const LocalEntryPlaceFilter& acceptable, const std::string& reason) {
    auto& p = *impl_;
    if (p.state != LocalRealmState::SinglePlayer && p.state != LocalRealmState::Hosting) return false;
    LOG_WARNING("[ENTRY_RECOVERY] world entry failed (", reason, ") guid=", p.self.guid, " map=", p.self.mapId,
                " xyz=", p.self.x, ",", p.self.y, ",", p.self.z);
    const auto previous = p.self;
    const auto to = p.gameplay.relocatePlayerToSafety(p.self, acceptable);
    if (to.empty()) return false;
    if (!p.backupBeforeRecovery("map preflight relocation")) {
        p.self=previous;
        return false;
    }
    auto* own = p.findSaved(p.self.guid);
    if (own) own->player = p.self;
    p.dirty = true;
    if (!p.saveRealm()) {
        p.self = previous;
        if (own) own->player = previous;
        LOG_ERROR("[ENTRY_RECOVERY] could not persist fallback: ",p.error);
        return false;
    }
    p.entryNotice = localEntryRelocationText(p.self.name, to);
    p.actionStatus = p.entryNotice; ++p.actionStatusRevision;
    return true;
}
void LocalRealm::setAreaResolver(LocalAreaResolver resolver) { impl_->areaResolver = resolver; impl_->gameplay.setAreaResolver(std::move(resolver)); } // 4.1863
float LocalRealm::groundZ(uint32_t mapId, float x, float y, float z) const { return impl_->gameplay.groundZ(mapId, x, y, z); }
void LocalRealm::setLineOfSightSampler(LocalLineOfSightSampler sampler) { impl_->gameplay.setLineOfSightSampler(std::move(sampler)); } // 4.1659
void LocalRealm::setPathSampler(LocalPathSampler sampler) { impl_->gameplay.setPathSampler(std::move(sampler)); } // 4.1899
void LocalRealm::setObjectLineOfSightSampler(LocalObjectLineOfSightSampler sampler) { impl_->gameplay.setObjectLineOfSightSampler(std::move(sampler)); } // 4.1896
bool LocalRealm::setPetSpellSourceCatalog(const std::vector<LocalPetSpellSourceInfo>& rows) {
    if(ready()||state()==LocalRealmState::Connecting){impl_->error="Stop the realm before changing pet spell source metadata";return false;}
    return impl_->gameplay.setPetSpellSourceCatalog(rows,impl_->error);
}
bool LocalRealm::setItemLimitCategories(const std::vector<LocalItemLimitCategory>& rows) {
    if (ready() || state() == LocalRealmState::Connecting) { impl_->error = "Stop the realm before changing item limit categories"; return false; }
    return impl_->gameplay.setItemLimitCategories(rows, impl_->error);
}
bool LocalRealm::setTotemCategories(const std::vector<LocalTotemCategory>& rows) {
    if (ready() || state() == LocalRealmState::Connecting) { impl_->error = "Stop the realm before changing totem categories"; return false; }
    return impl_->gameplay.setTotemCategories(rows, impl_->error);
}
bool LocalRealm::setItemExtendedCosts(const std::vector<LocalItemExtendedCost>& rows) {
    if (ready() || state() == LocalRealmState::Connecting) { impl_->error = "Stop the realm before changing item extended costs"; return false; }
    return impl_->gameplay.setItemExtendedCosts(rows, impl_->error);
}
std::optional<LocalItemExtendedCost> LocalRealm::vendorExtendedCost(uint32_t itemId, uint64_t npcGuid, bool* goldToo) const {
    if (goldToo) *goldToo = true;
    if (!ready()) return std::nullopt;
    const auto* row = impl_->gameplay.vendorExtendedCost(impl_->self, itemId, npcGuid, goldToo);
    return row ? std::optional<LocalItemExtendedCost>(*row) : std::nullopt;
}
bool LocalRealm::setStableSlotPrices(const LocalStableSlotPrices& prices) {
    if(ready()||state()==LocalRealmState::Connecting) {
        impl_->error="Stop the realm before changing stable slot prices";return false;
    }
    if(!prices.complete()) {
        impl_->error="Missing StableSlotPrices.dbc purchasable slot ID 1..4";return false;
    }
    impl_->stableSlotPrices=prices;impl_->error.clear();return true;
}
std::optional<uint32_t> LocalRealm::stableSlotPrice(uint32_t purchasedSlots) const {
    return impl_->stableSlotPrices.nextPrice(purchasedSlots);
}
bool LocalRealm::buyStableSlot(uint64_t stableMasterGuid) {
    return command({LocalAction::BuyStableSlot,stableMasterGuid});
}
bool LocalRealm::stableOwnerView(uint64_t stableMasterGuid,uint32_t requestId,LocalStableOwnerView& out) {
    return impl_->projectStableOwnerFor(impl_->self,stableMasterGuid,requestId,out);
}
bool LocalRealm::requestStableOwner(uint64_t stableMasterGuid) {return impl_->requestStableOwner(stableMasterGuid);}
const LocalStableOwnerView& LocalRealm::stableOwnerSnapshot() const {return impl_->localStableOwner;}
uint64_t LocalRealm::stableOwnerRevision() const {return impl_->stableUiRevision;}
bool LocalRealm::setFactionTemplates(const std::vector<LocalFactionTemplate>& rows, const std::array<uint32_t, 12>& races) {
    return impl_->gameplay.setFactionTemplates(rows, races, impl_->error);
}
bool LocalRealm::setFactionReputationBases(const std::vector<LocalFactionReputationBase>& rows) {
    return impl_->gameplay.setFactionReputationBases(rows, impl_->error);
}
bool LocalRealm::setHolidayCalendar(std::vector<LocalHolidayDefinition> holidays) {
    if(ready()||state()==LocalRealmState::Connecting){impl_->error="Stop the realm before changing the holiday calendar";return false;}
    if(holidays.size()>4096){impl_->error="Holiday calendar limit exceeded";return false;}
    std::sort(holidays.begin(),holidays.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    uint32_t previous=0;
    for(const auto& holiday:holidays) {
        if(!validLocalHolidayDefinition(holiday)||holiday.id==previous){impl_->error="Invalid or duplicate Holidays.dbc row";return false;}
        previous=holiday.id;
    }
    impl_->holidayCalendar=std::move(holidays);impl_->error.clear();return true;
}
bool LocalRealm::setQuestFactionRewards(const std::array<int32_t,10>& gains,
                                           const std::array<int32_t,10>& losses) {
    return impl_->gameplay.setQuestFactionRewards(gains, losses);
}
bool LocalRealm::setCharacterSlot(uint8_t slot) {
    if (ready() || state() == LocalRealmState::Connecting || slot > 9) return false;
    impl_->characterSlot = slot; return true;
}
bool LocalRealm::setCharacterOptions(uint8_t race, uint8_t classId, uint8_t gender) {
    if (ready() || state() == LocalRealmState::Connecting || !LocalGameplay::validCharacterOptions(race, classId, gender)) return false;
    impl_->requestedRace = race; impl_->requestedClass = classId; impl_->requestedGender = gender;
    return true;
}
bool LocalRealm::setCharacterAppearance(uint8_t skin, uint8_t face, uint8_t hairStyle, uint8_t hairColor,
                                        uint8_t facialHair, bool useFemaleModel) {
    if (ready() || state() == LocalRealmState::Connecting) return false;
    impl_->requestedSkin = skin; impl_->requestedFace = face; impl_->requestedHairStyle = hairStyle;
    impl_->requestedHairColor = hairColor; impl_->requestedFacialHair = facialHair; impl_->requestedFemaleModel = useFemaleModel;
    return true;
}
namespace {
std::string identityFileFor(const std::string& dir, uint8_t slot) {
    return dir + (slot ? "/console_slot_" + std::to_string(slot) + ".identity" : "/console.identity");
}
}
std::vector<LocalSavedCharacter> LocalRealm::savedCharacters(const std::string& dir) {
    std::vector<LocalSavedCharacter> out;
    std::error_code ec;
    // A scanning Impl: reads the save and the identity files, writes nothing
    // (loadIdentity only creates an identity when the file is missing, and
    // only slots whose file exists are asked).
    Impl scan; scan.directory = dir;
    const std::string path = dir + "/realm.wprs";
    const bool loaded = (std::filesystem::exists(path, ec) && scan.parseSave(path)) ||
                        (std::filesystem::exists(path + ".bak", ec) && scan.parseSave(path + ".bak"));
    if (!loaded) {
        if (std::filesystem::exists(path, ec) || std::filesystem::exists(path + ".bak", ec))
            LOG_WARNING("[local_realm] Character roster scan could not parse realm save; preserving files and returning no characters");
        return out;
    }
    for (unsigned slot = 0; slot < MaxCharacterSlots; ++slot) {
        if (!std::filesystem::exists(identityFileFor(dir, uint8_t(slot)), ec)) continue;
        scan.characterSlot = uint8_t(slot);
        if (!scan.loadIdentity()) continue;
        if (const auto* record = scan.findIdentity(scan.identity)) out.push_back({uint8_t(slot), record->player});
    }
    return out;
}
int LocalRealm::freeCharacterSlot(const std::string& dir) {
    const auto used = savedCharacters(dir);
    for (unsigned slot = 0; slot < MaxCharacterSlots; ++slot) {
        bool taken = false;
        for (const auto& c : used) if (c.slot == slot) { taken = true; break; }
        if (!taken) return int(slot);
    }
    return -1;
}
bool LocalRealm::deleteSavedCharacter(const std::string& dir, uint8_t slot) {
    std::error_code ec;
    const std::string identityFile = identityFileFor(dir, slot);
    if (slot >= MaxCharacterSlots || !std::filesystem::exists(identityFile, ec)) return false;
    Impl scan; scan.directory = dir; scan.characterSlot = slot;
    if (!scan.loadIdentity() || !scan.loadRealm()) return false;
    if (!scan.gameplay.restoreInstances(scan.restoredInstances, scan.error)) return false;
    auto it = std::find_if(scan.saved.begin(), scan.saved.end(),
                           [&](const Impl::SavedPlayer& r) { return r.identity == scan.identity; });
    if (it != scan.saved.end()) {
        if(scan.hasMailAssets(it->player.guid))return false;
        scan.saved.erase(it);
        if (scan.saved.empty()) {
            // An empty save is not a valid save; the next start makes a fresh realm.
            std::filesystem::remove(dir + "/realm.wprs", ec);
            std::filesystem::remove(dir + "/realm.wprs.bak", ec);
        } else {
            scan.state = LocalRealmState::SinglePlayer;   // saveRealm writes only for an authority
            const bool ok = scan.saveRealm();
            scan.state = LocalRealmState::Stopped;
            if (!ok) return false;
        }
    }
    std::filesystem::remove(identityFile, ec);
    LOG_INFO("[local_realm] Deleted saved character slot=", int(slot));
    return true;
}
// HandleCharCustomizeCallback / HandleCharFactionOrRaceChangeCallback on a saved character, between sessions
// (the character screen answers before the world loads, as the 3.3.5a client does). Returns the ResponseCode.
uint8_t LocalRealm::changeSavedCharacter(const std::string& dir, uint8_t slot, const LocalCharacterChange& change,
                                         const LocalAreaResolver& areaAt) {
    std::error_code ec;
    const std::string identityFile = identityFileFor(dir, slot);
    if (slot >= MaxCharacterSlots || !std::filesystem::exists(identityFile, ec)) return kLocalCharCreateError;
    Impl scan; scan.directory = dir; scan.characterSlot = slot;
    if (!scan.loadIdentity() || !scan.loadRealm()) return kLocalCharCreateError;
    if (!scan.gameplay.restoreInstances(scan.restoredInstances, scan.error)) return kLocalCharCreateError;
    auto it = std::find_if(scan.saved.begin(), scan.saved.end(), [&](const Impl::SavedPlayer& r) { return r.identity == scan.identity; });
    if (it == scan.saved.end()) return kLocalCharCreateError;
    scan.state = LocalRealmState::SinglePlayer;   // saveRealm writes only for an authority
    bool savedOk = true;
    const uint8_t result = scan.changeCharacter(*it, change, areaAt, savedOk);
    scan.state = LocalRealmState::Stopped;
    return savedOk ? result : kLocalCharCreateError;
}
bool LocalRealm::setRealmName(const std::string& name) {
    if (!lan::validName(name) || ready() || state()==LocalRealmState::Connecting) return false;
    impl_->realmName=name; return true;
}
size_t LocalRealm::seedTestCharacters(const std::string& dir, const std::vector<LocalTestCharacterSpec>& specs) {
    if (ready() || state() == LocalRealmState::Connecting) { impl_->error = "Stop the realm before seeding characters"; return 0; }
    // A fresh Impl carrying the configured content/catalog/spells, exactly as
    // startSinglePlayer builds one, so seeding cannot inherit session state.
    auto next = std::make_unique<Impl>(); next->retainConfiguration(*impl_); impl_ = std::move(next);
    return impl_->seedTestCharacters(dir, specs);
}
bool LocalRealm::startSinglePlayer(const std::string& dir, const std::string& name) {
    stop(); auto next = std::make_unique<Impl>(); next->retainConfiguration(*impl_); impl_ = std::move(next); return impl_->startAuthority(dir, name, false, 0);
}
bool LocalRealm::startHost(const std::string& dir, const std::string& name, uint16_t port, size_t playerLimit) {
    if (playerLimit < MinPlayers || playerLimit > MaxPlayers) return false;
    stop(); auto next = std::make_unique<Impl>(); next->retainConfiguration(*impl_); impl_ = std::move(next);
    impl_->playerLimit = playerLimit;
    return impl_->startAuthority(dir, name, true, port);
}
bool LocalRealm::joinHost(const std::string& ipv4, const std::string& dir, const std::string& name, uint16_t port) {
    stop(); auto next = std::make_unique<Impl>(); next->retainConfiguration(*impl_); impl_ = std::move(next); auto& p = *impl_;
    if (!port) return p.fail("Invalid LAN port");
    if (!p.prepare(dir, name)) return false;
    initAddress(p.host); p.host.sin_port = htons(port);
    if (::inet_pton(AF_INET, ipv4.c_str(), &p.host.sin_addr) != 1 ||
        p.host.sin_addr.s_addr == htonl(INADDR_ANY) || p.host.sin_addr.s_addr == htonl(INADDR_BROADCAST))
        return p.fail("The selected realm address is unavailable. Refresh the realm list.");
    if (!p.openSocket(0)) return false;
    p.joinNonce = uniqueId(); p.legacyProbeNonce = uniqueId(); p.state = LocalRealmState::Connecting;
    p.status = "Connecting to " + p.realmName + "...";
    LOG_INFO("[local_realm] Connecting to selected realm; network address hidden");
    update(0.0f); return true;
}
bool LocalRealm::browseHost(const std::string& ipv4, const std::string& dir, uint16_t port, uint64_t expected) {
    // Reuse the validated socket/address and credential setup, without sending HELLO.
    stop(); auto next = std::make_unique<Impl>(); next->retainConfiguration(*impl_); impl_ = std::move(next); auto& p = *impl_;
    if (!port || !p.prepare(dir, "Lobby")) return false;
    initAddress(p.host); p.host.sin_port = htons(port);
    if (::inet_pton(AF_INET, ipv4.c_str(), &p.host.sin_addr) != 1 ||
        p.host.sin_addr.s_addr == htonl(INADDR_ANY) || p.host.sin_addr.s_addr == htonl(INADDR_BROADCAST))
        return p.fail("Selected realm is unavailable; refresh the realm list");
    for (uint8_t slot = 0; slot < MaxCharacterSlots; ++slot) {
        p.characterSlot = slot; if (!p.loadIdentity()) return false;
        p.lobbyIdentities[slot] = p.identity;
    }
    p.characterSlot = 0; p.identity = p.lobbyIdentities[0];
    if (!p.openSocket(0)) return false;
    p.expectedRealmId = expected; p.state = LocalRealmState::Browsing; p.restartRoster();
    LOG_INFO("[LAN_LOBBY] reading host roster; address hidden; local files contain credentials only");
    return true;
}
const std::vector<LocalSavedCharacter>& LocalRealm::remoteCharacters() const { return impl_->remoteCharacters; }
bool LocalRealm::characterListReady() const { return impl_->rosterReady; }
bool LocalRealm::characterOperationPending() const { return impl_->lobbyPending; }
uint64_t LocalRealm::characterListRevision() const { return impl_->rosterRevision; }
bool LocalRealm::refreshRemoteCharacters() {
    if (state() != LocalRealmState::Browsing || impl_->lobbyPending) return false;
    impl_->error.clear(); impl_->restartRoster(); return true;
}
bool LocalRealm::createRemoteCharacter(uint8_t slot, const std::string& name) {
    auto& p = *impl_;
    if (state() != LocalRealmState::Browsing || !p.rosterReady || p.lobbyPending || slot >= MaxCharacterSlots || !validName(name)) return false;
    for (const auto& ch : p.remoteCharacters) if (ch.slot == slot) return false;
    LocalRealmPlayer ch; ch.name = name; ch.race = p.requestedRace; ch.classId = p.requestedClass; ch.gender = p.requestedGender;
    ch.skin = p.requestedSkin; ch.face = p.requestedFace; ch.hairStyle = p.requestedHairStyle; ch.hairColor = p.requestedHairColor;
    ch.facialHair = p.requestedFacialHair; ch.useFemaleModel = p.requestedFemaleModel;
    p.status = "Creating character on host..."; p.sendLobbyRequest(1, slot, ch); return true;
}
bool LocalRealm::deleteRemoteCharacter(uint8_t slot, uint64_t guid) {
    auto& p = *impl_;
    if (state() != LocalRealmState::Browsing || !p.rosterReady || p.lobbyPending || slot >= MaxCharacterSlots) return false;
    for (const auto& ch : p.remoteCharacters) if (ch.slot == slot && ch.player.guid == guid && !ch.online) {
        p.status = "Deleting character on host..."; p.sendLobbyRequest(2, slot, ch.player); return true;
    }
    return false;
}
// a LAN guest's character service: relayed to the host, which applies it to its save (Impl::changeCharacter).
bool LocalRealm::changeRemoteCharacter(uint8_t slot, uint64_t guid, const LocalCharacterChange& change) {
    auto& p = *impl_;
    if (state() != LocalRealmState::Browsing || !p.rosterReady || p.lobbyPending || slot >= MaxCharacterSlots) return false;
    for (const auto& ch : p.remoteCharacters) if (ch.slot == slot && ch.player.guid == guid && !ch.online) {
        p.lobbyChange = change; p.lobbyChangeResponse.reset();
        p.status = "Changing character on host..."; p.sendLobbyRequest(3, slot, ch.player); return true;
    }
    return false;
}
std::optional<uint8_t> LocalRealm::takeCharacterChangeResponse() {
    auto out = impl_->lobbyChangeResponse; impl_->lobbyChangeResponse.reset(); return out;
}
bool LocalRealm::connectCharacter(uint8_t slot) {
    auto& p = *impl_;
    if (state() != LocalRealmState::Browsing || !p.rosterReady || p.lobbyPending) return false;
    for (const auto& ch : p.remoteCharacters) if (ch.slot == slot && !ch.online) {
        p.self = ch.player; p.identity = p.lobbyIdentities[slot]; p.characterSlot = slot; p.selectedGuid = ch.player.guid;
        p.requestedRace = ch.player.race; p.requestedClass = ch.player.classId; p.requestedGender = ch.player.gender;
        p.joinNonce = uniqueId(); p.legacyProbeNonce = uniqueId(); p.joinStarted = p.now;
        p.lastHello = -1; p.lastSeen = p.now; p.worldLoading = true; p.state = LocalRealmState::Connecting; p.reportedZone = p.reportedArea = 0;
        p.status = "Connecting to " + p.realmName + "...";
        LOG_INFO("[LAN_LOBBY] Enter World selected slot=", int(slot), " guid=", p.selectedGuid); return true;
    }
    p.error = "Character unavailable or already online"; p.status = p.error; return false;
}
void LocalRealm::setWorldLoading(bool loading) {
    impl_->worldLoading=loading;
    if(loading)impl_->clearStableTracking();
    if(loading)impl_->goAnimationInbox.clear();
}
bool LocalRealm::confirmWorldEntry(uint32_t map,uint32_t instance,uint32_t revision) {
    auto& p=*impl_;
    if(!ready() || p.worldLoading || map!=p.self.mapId || instance!=p.self.instanceId || revision!=p.self.positionRevision)return false;
    if(p.authoritative()) {
        const bool entered=p.acknowledgeBattlegroundEntry(p.self.guid,map,instance,revision);
        if(entered)p.syncBattlegrounds();
        return entered;
    }
    return p.state==LocalRealmState::Connected; // authenticated Position confirms it at the host
}
bool LocalRealm::failBattlegroundEntry() {
    auto& p=*impl_;
    if(p.authoritative()) {
        const auto found=p.battlegroundTransfers.find(p.self.guid);
        if(found==p.battlegroundTransfers.end())return false;
        return command({LocalAction::BattlegroundEntryFailed,found->second.match,p.self.positionRevision});
    }
    for(const auto& slot:p.localBattleground.slots)if(slot.match && p.self.instanceId)
        return command({LocalAction::BattlegroundEntryFailed,slot.match,p.self.positionRevision});
    return false;
}
void LocalRealm::update(float deltaTime) {
    auto& p = *impl_;
    p.consumePetAutosaveSuccess();
    if (p.autosave.takeFailure()) {
        p.dirty = true;
        p.error = "Autosave failed; previous save preserved. Will retry.";
        LOG_ERROR("[local_realm] ", p.error);
    }
    if (!std::isfinite(deltaTime) || deltaTime < 0) deltaTime = 0;
    const auto wallNow = std::chrono::steady_clock::now();
    const double elapsed = std::chrono::duration<double>(wallNow - p.lastPump).count();
    p.lastPump = wallNow;
    // Loading callbacks pump with dt=0: real elapsed time still sends heartbeats
    // and expires dead peers while synthetic dt keeps loopback tests deterministic.
    const double clockStep=std::max(double(deltaTime),elapsed);
    p.now += clockStep;
    const float previousDayHours = p.dayClock.hours(p.now);
    const auto wallResult = p.wallClock.poll(p.authoritative(),
        std::chrono::duration<double>(wallNow.time_since_epoch()).count(), p.now,
        p.dayClock, readLocalClockHours);
    if (wallResult == LocalWallClockFollower::Result::Synchronized) {
        LOG_INFO("[LOCAL_CLOCK] resynchronized previousHours=", previousDayHours,
                 " localHours=", p.dayClock.hours(p.now), " mode=",
                 p.state == LocalRealmState::Hosting ? "host" : "offline",
                 " source=local-system-clock gameplayTimersUnchanged=1");
        // Publish a clock edit promptly; guests continue to follow host time.
        if (p.state == LocalRealmState::Hosting) for (const auto& peer : p.peers) p.clock(peer);
    }
    if (wallResult == LocalWallClockFollower::Result::ReadFailed && !p.wallClockReadFailed)
        LOG_WARNING("[LOCAL_CLOCK] local system clock read failed; retaining interpolated day/night time");
    if (wallResult != LocalWallClockFollower::Result::Idle)
        p.wallClockReadFailed = wallResult == LocalWallClockFollower::Result::ReadFailed;
    if(p.authoritative() || p.state==LocalRealmState::Connected) p.gameplay.advanceTransportTime(std::max(0.0,elapsed));
    p.expirePeers(); // Expired sessions cannot participate in queued commands either.
    if (p.socket != INVALID_SOCK) p.receive();
#ifdef WOWEE_PS4
    // Only batch the offline authority. Camera, input, commands, clock and
    // position reporting still run per frame. Keep the total elapsed time.
    if (p.state == LocalRealmState::SinglePlayer && deltaTime > 0.f) {
        p.singleElapsed += std::min(deltaTime,.25f);
        if (p.singleElapsed + 1e-6f < .05f && p.self.z >= kLocalVoidMinHeight) return;
        deltaTime = std::min(p.singleElapsed,.25f);
        p.singleElapsed -= deltaTime;
    }
#endif
    p.maintainSocial();p.pumpChat();p.syncArenaTeams();
    if (p.state == LocalRealmState::Browsing) {
        if (p.lobbyPending) {
            if (p.now - p.lobbyStarted > JoinTimeout) {
                p.lobbyPending = false; p.rosterReady = false; ++p.rosterRevision;
                p.error = "Host did not answer. Refresh the character list or go back."; p.status = p.error;
            } else if (p.now - p.lobbySent >= HelloInterval) {
                p.send(Message::CharacterRequest, p.lobbyNonce, p.lobbyPayload, p.host); p.lobbySent = p.now;
            }
        }
    } else if (p.state == LocalRealmState::Connecting) {
        if (p.now - p.joinStarted >= JoinTimeout) {
            if (p.reconnectUntil && p.now < p.reconnectUntil) p.joinStarted = p.now; // 4.969 keep knocking
            else { p.fail(p.reconnectUntil ? "LAN host did not come back within 60 seconds" : "LAN host did not answer within 10 seconds"); return; }
        }
        if (p.now - p.lastHello >= HelloInterval) {
            Writer w; w.u16(Version); /* 4.1665 LAN256 */ w.u64(p.identity.a); w.u64(p.identity.b); w.name(p.self.name);
            w.u8(p.requestedRace); w.u8(p.requestedClass); w.u8(p.requestedGender); w.u32(p.networkContentFingerprint());
            LocalRealmPlayer appearance; appearance.skin = p.requestedSkin; appearance.face = p.requestedFace;
            appearance.hairStyle = p.requestedHairStyle; appearance.hairColor = p.requestedHairColor;
            appearance.facialHair = p.requestedFacialHair; appearance.useFemaleModel = p.requestedFemaleModel;
            writeAppearance(w, appearance); w.u64(p.selectedGuid);
            p.send(Message::Hello, p.joinNonce, w, p.host);
            if (p.now >= HelloInterval) {
                Writer probe; probe.u64(p.identity.a); probe.u64(p.identity.b); probe.name(p.self.name);
                probe.u8(p.requestedRace); probe.u8(p.requestedClass); probe.u8(p.requestedGender);
                probe.u32(p.networkContentFingerprint() ^ 0xffffffffU);
                p.send(Message::Hello, p.legacyProbeNonce, probe, p.host, 3);
            }
            p.lastHello = p.now;
        }
    } else if (p.state == LocalRealmState::Connected) {
        p.retryBgSpiritRequest();
        p.retryInspectRequest();p.retryInspectAchievementsRequest(); // P20 LAN267
        if (p.now - p.lastSeen > (p.worldLoading ? LoadingTimeout : PeerTimeout)) {
            if (!p.worldLoading) { p.beginReconnect(); return; } // 4.969
            p.fail("LAN host connection timed out"); return;
        }
        if (p.now - p.lastSend >= SendInterval) {
            Writer w; writePosition(w, p.self); w.u32(p.self.positionRevision); w.u32(p.self.instanceId); w.u8(p.worldLoading ? 1 : 0); w.u8(p.self.movementState); w.u32(p.self.transportEntry);w.f32(p.self.transportOffsetX);w.f32(p.self.transportOffsetY);w.f32(p.self.transportOffsetZ); p.send(Message::Position, p.session, w, p.host); p.lastSend = p.now;
            {Writer m;m.u32(p.self.positionRevision);m.u32(p.self.mapId);m.u32(p.self.instanceId);m.u32(p.reportedMoveFlags);m.f32(p.reportedPitch);m.u8(p.reportedJump);p.send(Message::MovementReport,p.session,m,p.host);} // P20 LAN267
        }
        if (!p.pendingCommands.empty()) {
            auto& action = p.pendingCommands.front();
            // the host still talks but has not answered this action for 10 s: its command order and ours have
            // parted (a lost command the host will never accept out of order). Rather than ending the session, the
            // guest re-synchronizes the same way a lost connection does: a new session with fresh ids, the action
            // reported as not done. The ReconnectWindow still ends it if the host never welcomes us back.
            if (p.now - action.enqueued > 10) { p.beginReconnect("LAN action not acknowledged - re-synchronizing with the host..."); return; }
            if (p.now - action.lastSent >= 0.2) {
                Writer w; w.u32(action.id); w.u8(uint8_t(action.command.action)); w.u64(action.command.target); w.u32(action.command.id);
                w.u32(action.command.bid); w.u32(action.command.buyout); w.u32(action.command.durationMinutes);
                if (action.command.action == LocalAction::ListAuction) w.u16(action.command.auctionCount);
                if (action.command.action == LocalAction::BankMove || action.command.action == LocalAction::BankDepositSlot || action.command.action==LocalAction::BackpackMove || action.command.action==LocalAction::BankWithdrawSlot) { w.u16(action.command.bankSourceCount); w.u16(action.command.bankDestinationCount); }
                w.u64(action.command.serviceNpcGuid);
                if(action.command.action==LocalAction::VehicleAim){w.f32(action.command.vehicleAimYaw);w.f32(action.command.vehicleAimPitch);}
                if(action.command.action==LocalAction::PossessMove){w.f32(action.command.destX);w.f32(action.command.destY);w.f32(action.command.destZ);w.f32(action.command.vehicleAimYaw);} // LAN161
                if(action.command.action==LocalAction::CastSpell||action.command.action==LocalAction::VehicleAbility){w.u8(action.command.hasDest?1:0); // LAN159; LAN243
                    if(action.command.hasDest){w.f32(action.command.destX);w.f32(action.command.destY);w.f32(action.command.destZ);}}
                if(action.command.action==LocalAction::MailSend){
                    w.name(action.command.mailRecipient);w.text(action.command.mailSubject);w.text(action.command.mailBody);
                    w.u8(uint8_t(action.command.mailAttachments.size()));
                    for(const auto& item:action.command.mailAttachments){w.u32(item.item);w.u16(item.count);w.u16(item.sourceCount);w.u8(item.bag);}
                }
                if(action.command.action==LocalAction::ArenaTeamCreate)w.text(action.command.arenaTeamName);
                if(localGuildAction(action.command.action)||localPetitionAction(action.command.action)||action.command.action==LocalAction::LfgJoin||action.command.action==LocalAction::PetRename)w.text(action.command.guildText); // LAN165, 4.917, 4.962
                p.send(Message::Command, p.session, w, p.host); action.lastSent = p.now;
            }
        }
    } else if (p.authoritative()) {
        p.syncParty();
        const float step = std::min(deltaTime, 0.25f);
        p.dirty=p.tickAuthoritySimulation(step)||p.dirty;
        if (p.state == LocalRealmState::SinglePlayer && localBodyBelowWorld(p.self) &&
            !p.self.instanceId) {
            std::string why;
            if (localRecoverVoidBody(p.self,[&]{
                    return p.gameplay.execute(p.self,{LocalAction::Respawn},p.activePlayers(),why);
                })) {
                p.dirty = true;
                LOG_INFO("[LOCAL_VOID] recovered guid=",p.self.guid," map=",p.self.mapId,
                         " xyz=",p.self.x,",",p.self.y,",",p.self.z);
            }
        }
        // A script/portal action may have moved an actor after this frame's
        // event boundary. Reconcile the exclusive overlay in the new scope.
        p.dirty=p.reconcileWorldEventPhases()||p.dirty;
        // Populate here rather than in setPlayerbots, because the host screen
        // calls that before the realm starts: at that moment the state is still
        // Stopped, so authoritative() is false, realmId is zero and `self` is
        // not a character yet. populate() was therefore skipped every single
        // time, the flag read as enabled, and the world had no bots in it - the
        // checkbox appeared to do nothing at all.
        //
        // Doing it on the first authoritative tick also covers the realm being
        // reloaded from a save, which no start path passes through.
        if (!p.botDirector.enabled() && !p.botsReported) {
            p.botsReported = true;
            LOG_INFO("[LOCAL_BOTS] not populating: playerbots are switched off for this realm");
        }
        if (p.botDirector.enabled() && p.botDirector.botCount() && !p.botDirector.rosterSize() &&
            !p.self.instanceId && !p.self.flight.active && !p.self.dead) {
            p.botsReported = true;
            p.botDirector.setSeed(static_cast<uint32_t>(p.realmId ^ (p.realmId >> 32)));
            p.botDirector.setGround(&p.gameplay.groundSampler());
            p.botDirector.populate(p.gameplay.content(), p.self, p.botPlayers);
            for (auto& bot : p.botPlayers) p.gameplay.initializePlayer(bot, false);
            p.refreshPlayers();
            p.dirty = true;
            LOG_INFO("[LOCAL_BOTS] populated count=", p.botPlayers.size(),
                     " seed=", p.realmId, " around map=", p.self.mapId,
                     " xyz=", p.self.x, ",", p.self.y, ",", p.self.z);
        }
        // After the world, so a bot reacts to the state the world just left it
        // in rather than to the previous frame's.
        p.dirty = p.tickBots(step) || p.dirty;
        p.dirty = p.migrateAuctionMail() || p.dirty;
        p.dirty = p.deliverPendingSystemMail() || p.dirty; // 4.1004
        p.dirty = p.deliverQuestMails() || p.dirty;
        for(const auto guid:p.gameplay.takeAfkEjections())if(auto* ejected=p.battlegroundPlayer(guid)) { // 4.1028 Inactive's expiry
            std::string why;LocalRealmCommand leave{LocalAction::LeaveInstance};
            if(p.leaveCurrentBattleground(*ejected,leave,why))p.dirty=true;else LOG_WARNING("[LOCAL_BATTLEGROUND] inactive ejection failed: ",why);
        }
        p.dirty = p.expireMail() || p.dirty; // 4.980
        p.maintainSocial();
        // Publish once after gameplay, bots, mail and social maintenance.
        p.syncBattlegrounds();
        // Hosting previously copied the entire NPC/player roster twice here.
        p.refreshPlayers();
        p.refreshOwnUnitMovement(); // P20 LAN267 the host's own console presents the same view
        p.refreshOwnThreatLists(); // P20 LAN268
        p.refreshOwnCombatLogs(); p.refreshOwnNotices(); // P20 LAN268
        if (p.state == LocalRealmState::Hosting) {
            p.refreshStatus();
            // At most four recipients per frame. Each full roster is at most
            // 15 small packets, not a fragmented 16KB datagram. Small realms
            // retain 10Hz updates; large realms trade update rate for bounded work.
            std::vector<Writer> pages;
            // The combat-log and notice windows are copied once per frame for every peer served (sending reads them only).
            std::optional<std::vector<LocalCombatEvent>> combatWindow; std::optional<std::vector<LocalUnitNotice>> noticeWindow;
            std::optional<std::vector<LocalTransientObjectView>> transientWindow; // built once for the pass, as the windows above
            const size_t count = p.peers.size();
            size_t sent = 0;
            for (size_t checked = 0; checked < count && sent < 4; ++checked) {
                p.sendCursor %= count; auto& peer = p.peers[p.sendCursor++];
                if (p.now - peer.lastSnapshot < SendInterval) continue;
                if (pages.empty()) pages = p.snapshotPages();
                for (const auto& page : pages) p.send(Message::Snapshot, peer.session, page, peer.address);
                p.sendPlayerAuras(peer);
                p.sendPlayerCasts(peer);p.sendPlayerEmotes(peer);p.sendUnitMovement(peer);p.sendQuestPushResults(peer); // P20 LAN267
                p.sendThreatLists(peer); if (!combatWindow) { combatWindow = p.gameplay.combatEvents(); noticeWindow = p.gameplay.unitNotices(); }
                p.sendCombatLogs(peer, *combatWindow); p.sendUnitNotices(peer, *noticeWindow); // P20 LAN268
                if (p.now - peer.lastClock >= 1.0) { p.clock(peer); peer.lastClock = p.now; }
                p.progress(peer); p.history(peer); p.world(peer, ++p.worldTick); p.petDeck(peer, ++p.petTick); p.projectileDeck(peer,++p.projectileTick);p.vehicleCastDeck(peer,++p.vehicleCastTick);p.gameObjectDeck(peer,++p.gameObjectTick);p.worldEventDeck(peer,++p.worldEventTick);p.dialogueDeck(peer,++p.dialogueTick);if(!transientWindow&&p.authoritative())transientWindow=p.gameplay.transientObjects();
                p.transientObjectDeck(peer,++p.transientTick,transientWindow?&*transientWindow:nullptr);p.instanceObjectDeck(peer,++p.instanceObjectTick);p.motionTransportDeck(peer,++p.motionTransportTick);
                p.auctionBoard(peer, ++p.auctionTick);
                if(p.now-peer.lastMerchantSnapshot>=0.5)p.merchantState(peer);
                if(p.now-peer.lastPartySnapshot>=0.5)p.sendParty(peer);
                if(p.now-peer.lastArenaTeamSnapshot>=0.5)p.sendArenaTeams(peer);
                if(peer.requestedArenaTeamRoster&&p.now-peer.lastArenaTeamRosterSnapshot>=0.5)p.sendArenaTeamRoster(peer);
                p.sendBattleground(peer);
                if(p.now-peer.lastSocialSnapshot>=0.2)p.sendSocial(peer);
                if(p.now-peer.lastGuildSnapshot>=1.0){p.sendGuild(peer);p.sendPetitions(peer);p.sendPlayerZones(peer);} // 4.852, 4.962, P20 LAN268
                if(p.now-peer.lastLootRolls>=0.5)p.sendLootRolls(peer); // 4.862
                if(p.now-peer.lastMasterLoot>=0.25)p.sendMasterLoot(peer); // 4.1492
                if(p.now-peer.lastLootWindow>=0.25)p.sendLootWindow(peer); // P20 LAN269
                if(p.now-peer.lastAchievementCheck>=2.0)p.sendAchievementState(peer); // 4.889
                peer.lastSnapshot = p.now; ++sent;
            }
        }
        if (p.dirty && p.now - p.lastSave >= AutosaveInterval) {
            // A failed disk must not trigger a synchronous save on every frame.
            p.lastSave = p.now; p.saveRealm(true);
        }
    }
    p.pumpGameObjectAnimations();
    p.pumpStableOwners();
    p.pumpMountedDuels(); // 4.1669
    p.maintainDuels(); // 4.850
    p.pumpItemScriptEmotes(); // 4.1222
    p.maintainLfg(); // 4.917
    p.maintainCalendar(); // 4.920
    p.maintainTickets(); // P20
    p.maintainLogouts(); // P20
    p.maintainGuilds(); // 4.852
    p.maintainPetitions(); // 4.962
    p.maintainLootRolls(); // 4.862
    p.maintainMasterLoot(); // 4.1492
    p.maintainLootWindow(); // P20 LAN269
    p.accruePlayed(); // 4.859
}
bool LocalRealm::setLocalTransportOffset(uint32_t entry,float x,float y,float z,float heading) {
    auto& p=*impl_;
    if(!entry || p.self.transportEntry!=entry || p.worldLoading ||
       !std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||!std::isfinite(heading)||
       std::abs(x)>100||std::abs(y)>100||std::abs(z)>100)return false;
    p.self.transportOffsetX=x;p.self.transportOffsetY=y;p.self.transportOffsetZ=z;p.self.transportLastYaw=heading;
    if(p.authoritative()) {if(auto* r=p.findSaved(p.self.guid))r->player=p.self;p.dirty=true;}
    return true;
}

bool LocalRealm::setLocalPosition(uint32_t map, float x, float y, float z, float o, uint8_t movement) {
    auto& p = *impl_;
    if(p.battlegroundMovementBlocked(p.self))return false;
    if (!ready() || (p.self.dead && !p.self.ghost) || (p.self.ghost && map!=p.self.mapId) || (p.self.instanceId && map != p.self.mapId) || !validPosition(map, x, y, z, o)) return false;
    if (p.worldLoading || p.self.flight.active || (p.self.transportEntry && map != p.self.mapId)) return false;
    const auto control=localPlayerControl(p.self,p.gameplay.content());
    if(!p.self.ghost&&!(control&32u)&&(((control&3u)&&(p.self.x!=x||p.self.y!=y||p.self.z!=z))|| // 4.1080 charmed: the AI moves it
       ((control&1u)&&p.self.orientation!=o)))return false;
    if(!p.self.ghost&&(control&64u)&&(p.self.x!=x||p.self.y!=y||p.self.z!=z||p.self.orientation!=o))return false; // P4 possessed: its charmer moves it
    if(p.self.vehicleGuid) {
        if(!p.self.vehicleControl || map!=p.self.mapId)return false;
        if(p.authoritative()) {
            if(!p.gameplay.moveVehicle(p.self,map,x,y,z,o,movement)) {
                ++p.self.positionRevision;
                if(auto* record=p.findSaved(p.self.guid))record->player=p.self;
                p.dirty=true;return false;
            }
            if(auto* record=p.findSaved(p.self.guid))record->player=p.self;
            p.dirty=true;p.refreshPlayers();return true;
        }
    }
    if (p.self.transportEntry) for (const auto& hull : p.gameplay.transports()) {
        if (hull.entry != p.self.transportEntry || hull.mapId != map) continue;
        const float c = std::cos(hull.orientation), s = std::sin(hull.orientation);
        const float dx = x - hull.x, dy = y - hull.y;
        p.self.transportOffsetX = c * dx + s * dy;
        p.self.transportOffsetY = -s * dx + c * dy;
        p.self.transportOffsetZ = z - hull.z;
        p.self.transportLastYaw = hull.orientation;
        break;
    }
    // The movement bits are part of the report even when the character has not
    // moved a millimetre: landing is a change of state rather than of place, and
    // the tick that sees the falling bit drop is the one that has to charge for
    // the fall. Returning early on an unchanged position used to swallow it.
    const uint8_t state = uint8_t(movement & kLocalMovementMask);
    if (p.self.mapId == map && p.self.x == x && p.self.y == y && p.self.z == z &&
        p.self.orientation == o && p.self.movementState == state) return true;
    p.self.movementState = state;
    p.self.mapId = map; p.self.x = x; p.self.y = y; p.self.z = z;
    p.self.orientation = std::fmod(o, 6.28318530718f);
    if (p.self.orientation < 0) p.self.orientation += 6.28318530718f;
    if (p.authoritative()) {
        if (auto* record = p.findSaved(p.self.guid)) record->player = p.self;
        p.dirty = true;
        // a move only changes the character's own place: its view row
        // takes the new position, and the frame's update rebuilds the whole
        // roster as before. refreshPlayers() here copied every visible
        // creature and player a second time on every frame of movement.
        bool selfRow = false;
        for (auto& player : p.players) if (player.guid == p.self.guid) {
            player.mapId = p.self.mapId; player.x = p.self.x; player.y = p.self.y; player.z = p.self.z;
            player.orientation = p.self.orientation; player.movementState = p.self.movementState;
            player.transportOffsetX = p.self.transportOffsetX; player.transportOffsetY = p.self.transportOffsetY;
            player.transportOffsetZ = p.self.transportOffsetZ; player.transportLastYaw = p.self.transportLastYaw;
            selfRow = true; break;
        }
        if (!selfRow) p.refreshPlayers();
    } else for (auto& player : p.players) if (player.guid == p.self.guid) player = p.self;
    return true;
}
bool LocalRealm::command(const LocalRealmCommand& cmd) {
    auto& p = *impl_;
    ++p.actionStatusRevision;
    if(cmd.action==LocalAction::MailSend && (cmd.mailRecipient.size()>16 || !localMailTextValid(cmd.mailSubject,64) || !localMailTextValid(cmd.mailBody,160) || cmd.mailAttachments.size()>12)){p.actionStatus="Local mail supports 64 subject bytes, 160 body bytes and 12 attachments";return false;}
    if (!ready()) { p.actionStatus = "Local realm is not ready"; return false; }
    if (p.authoritative()) {
        const auto priorTransientRevision=p.gameplay.transientObjectsRevision();
        const bool ok = p.runCommand(p.self, cmd, p.actionStatus);
        const bool castWsgChanged=ok&&cmd.action==LocalAction::CastSpell&&
            p.gameplay.transientObjectsRevision()!=priorTransientRevision&&p.wsgViewFor(p.self.guid).match;
        if(ok&&(cmd.action==LocalAction::UseBattlegroundFlag||cmd.action==LocalAction::CancelBattlegroundAura||cmd.action==LocalAction::UseBattlegroundNode||castWsgChanged)) {
            p.reconcileBattlegroundTransfers();
            for(auto& recipient:p.peers){p.sendBattleground(recipient);p.sendWsgState(recipient);p.transientObjectDeck(recipient,++p.transientTick);}
        }
        if(ok&&cmd.action>=LocalAction::ArenaTeamCreate&&cmd.action<=LocalAction::ArenaTeamDisband)
            for(auto& recipient:p.peers)p.sendArenaTeams(recipient);
        if(mailActionKind(cmd.action)){p.mailResultSuccess=ok;++p.mailResultRevision;}
        p.dirty = p.dirty || (ok && cmd.action != LocalAction::ArenaTeamRoster); p.refreshPlayers();
        if(ok && cmd.action==LocalAction::UseGameObject)p.publishGameObjectChange(cmd.id,p.self.guid);
        LOG_INFO("[local_realm] Local action kind=", int(cmd.action), " ok=", ok, " result=", p.actionStatus);
        return ok;
    }
    if(cmd.action==LocalAction::UseGameObject) {
        const auto* object=p.gameplay.content().gameObject(cmd.id);
        if(object && !object->catalogObject && !object->instanceObject && localGameObjectStateful(object->kind) && !gameObjectState(cmd.id)) {
            p.actionStatus="Waiting for shared object state";return false;
        }
    }
    if (p.pendingCommands.size() >= 16) { p.actionStatus = "Wait for pending LAN actions"; return false; }
    p.pendingCommands.push_back({++p.nextCommand, cmd, -1, p.now});
    p.actionStatus = "Waiting for host";
    return true;
}
bool LocalRealm::startReadyCheck(){return command({LocalAction::ReadyStart});}
bool LocalRealm::answerReadyCheck(uint32_t id,bool ready){return command({LocalAction::ReadyAnswer,ready?1u:0u,id});}
const LocalReadyCheck& LocalRealm::readyCheck()const{return impl_->localReady;}
double LocalRealm::readyTimeLeft()const{return impl_->localReady.state==1?std::clamp(impl_->localReady.deadline-impl_->now,0.0,30.0):0;}
const LocalTrade& LocalRealm::tradeView()const{return impl_->localTrade;}
const LocalDuel& LocalRealm::duelView()const{return impl_->localDuel;}
const LocalGuildView& LocalRealm::guildView()const{return impl_->localGuild;}
uint64_t LocalRealm::guildRevision()const{return impl_->guildRevision;}
const LocalPetitionView& LocalRealm::petitionView()const{return impl_->localPetitions;} // 4.962
uint64_t LocalRealm::petitionRevision()const{return impl_->petitionRevision;}
bool LocalRealm::petitionCommand(LocalAction action,uint64_t target,uint32_t id,const std::string& text){
    if(!localPetitionAction(action)||text.size()>24)return false;
    LocalRealmCommand cmd{action,target,id};cmd.guildText=text;return command(cmd);
}
bool LocalRealm::raidMark(uint64_t target,uint8_t icon){LocalRealmCommand cmd{LocalAction::RaidMark,target,icon};return command(cmd);}
bool LocalRealm::randomRoll(uint32_t low,uint32_t high){LocalRealmCommand cmd{LocalAction::RandomRoll,0,low,high};return command(cmd);}
const std::vector<LocalLootRollView>& LocalRealm::lootRolls()const{return impl_->localLootRolls;}
uint64_t LocalRealm::lootRollRevision()const{return impl_->lootRollRevision;}
const std::vector<LocalEquipmentSet>& LocalRealm::equipmentSets()const{return impl_->equipmentSets;}
uint64_t LocalRealm::equipmentSetRevision()const{return impl_->equipmentSetRevision;}
// WorldSession::HandleEquipmentSetSave: the worn items as they are now into set `index` (a new one past the end).
bool LocalRealm::saveEquipmentSet(uint32_t index,const std::string& name,const std::string& icon,uint32_t ignoreMask){
    auto& p=*impl_;auto reject=[&](const char* text){p.actionStatus=text;++p.actionStatusRevision;return false;};
    if(!ready()||!validLocalEquipmentSetText(name,16)||!validLocalEquipmentSetText(icon,64)||(ignoreMask>>19))return reject("Invalid equipment set");
    auto rows=p.equipmentSets;
    for(size_t i=0;i<rows.size();++i)if(i!=index&&rows[i].name==name)return reject("An equipment set of that name already exists");
    if(index>rows.size()||(index==rows.size()&&rows.size()>=kLocalEquipmentSetLimit))return reject("You can save at most ten equipment sets");
    LocalEquipmentSet set;set.name=name;set.icon=icon;set.ignoreMask=ignoreMask;
    for(size_t slot=0;slot<set.items.size()&&slot<p.self.equipment.size();++slot)if(!(ignoreMask&(1u<<slot)))set.items[slot]=p.self.equipment[slot];
    if(index==rows.size())rows.push_back(std::move(set));else rows[index]=std::move(set);
    if(!p.saveEquipmentSets(rows))return reject("The equipment sets were not saved");
    p.equipmentSets=std::move(rows);++p.equipmentSetRevision;p.actionStatus="Equipment set saved";++p.actionStatusRevision;return true;
}
bool LocalRealm::deleteEquipmentSet(uint32_t index){
    auto& p=*impl_;if(index>=p.equipmentSets.size())return false;
    auto rows=p.equipmentSets;rows.erase(rows.begin()+index);
    if(!p.saveEquipmentSets(rows)){p.actionStatus="The equipment sets were not saved";++p.actionStatusRevision;return false;}
    p.equipmentSets=std::move(rows);++p.equipmentSetRevision;return true;
}
// WorldSession::HandleEquipmentSetUse: each slot's item from the bags into its slot (an ignored slot, an item already
// worn there or one not carried is left), by the same equip request as a click.
bool LocalRealm::useEquipmentSet(uint32_t index){
    auto& p=*impl_;if(!ready()||index>=p.equipmentSets.size())return false;
    const auto set=p.equipmentSets[index];bool any=false;
    for(size_t slot=0;slot<set.items.size()&&slot<p.self.equipment.size();++slot) {
        const auto item=set.items[slot];
        if((set.ignoreMask&(1u<<slot))||!item||p.self.equipment[slot]==item)continue;
        const auto carried=std::count_if(p.self.inventory.begin(),p.self.inventory.end(),[&](const auto& s){return s.itemId==item&&s.count;});
        const auto worn=std::count(p.self.equipment.begin(),p.self.equipment.end(),item);
        if(carried<=worn)continue;
        any=equipItem(item,uint8_t(slot))||any;
    }
    return any;
}
bool LocalRealm::socketGems(uint32_t equipSlot,const std::array<uint32_t,3>& gems){LocalRealmCommand cmd{LocalAction::SocketGems,0,equipSlot,gems[0],gems[1],gems[2]};return command(cmd);} // 4.863
bool LocalRealm::wrapItem(uint32_t paper,uint32_t item){LocalRealmCommand cmd{LocalAction::WrapItem,0,paper};cmd.bid=item;return command(cmd);} // P13 CMSG_WRAP_ITEM
bool LocalRealm::lootRollVote(uint32_t roll,uint8_t vote){LocalRealmCommand cmd{LocalAction::LootRollVote,0,roll,vote};return command(cmd);}
bool LocalRealm::setFactionFlag(uint32_t faction,uint16_t flag,bool on){LocalRealmCommand cmd{LocalAction::SetFactionFlag,0,faction,flag};cmd.buyout=on?1u:0u;return command(cmd);} // 4.1001
bool LocalRealm::setLootMethod(uint8_t method,uint8_t threshold,uint64_t master){LocalRealmCommand cmd{LocalAction::LootMethod,master,method,threshold};return command(cmd);}
// MASTER_LOOT
const LocalMasterLootView& LocalRealm::masterLoot()const{return impl_->localMasterLoot;}
uint64_t LocalRealm::masterLootRevision()const{return impl_->masterLootRevision;}
bool LocalRealm::giveMasterLoot(uint32_t id,uint64_t target){LocalRealmCommand cmd{LocalAction::MasterLootGive,target,id,0};return command(cmd);}
bool LocalRealm::battlefieldAnswer(LocalAction action,uint32_t battleId,bool accept){ // P20 LAN269
    if(action<LocalAction::BfQueueInviteResponse||action>LocalAction::BfExitRequest)return false;
    return command({action,0,battleId,action==LocalAction::BfExitRequest?0u:(accept?1u:0u)});}
// P20 LAN269 the loot window: CMSG_LOOT, CMSG_AUTOSTORE_LOOT_ITEM, CMSG_LOOT_MONEY, CMSG_LOOT_RELEASE of the window open.
const LocalLootWindowView& LocalRealm::lootWindow()const{return impl_->localLootWindow;}
uint64_t LocalRealm::lootWindowRevision()const{return impl_->lootWindowRevision;}
bool LocalRealm::setLootWindows(bool on){return command({LocalAction::LootWindows,0,on?1u:0u,0});} // P20 LAN270
bool LocalRealm::openLoot(uint64_t npc){const bool ok=command({LocalAction::LootOpen,npc,0,0});impl_->maintainLootWindow();return ok;}
bool LocalRealm::lootSlot(uint8_t slot){
    if(!impl_->localLootWindow.npc){impl_->actionStatus="No loot window is open";return false;}
    const bool ok=command({LocalAction::LootItem,impl_->localLootWindow.npc,slot,0});impl_->maintainLootWindow();return ok;}
bool LocalRealm::lootMoney(){
    if(!impl_->localLootWindow.npc){impl_->actionStatus="No loot window is open";return false;}
    const bool ok=command({LocalAction::LootMoney,impl_->localLootWindow.npc,0,0});impl_->maintainLootWindow();return ok;}
bool LocalRealm::releaseLoot(){
    if(!impl_->localLootWindow.npc){impl_->actionStatus="No loot window is open";return false;}
    const bool ok=command({LocalAction::LootRelease,impl_->localLootWindow.npc,0,0});impl_->maintainLootWindow();return ok;}
bool LocalRealm::guildBankItem(LocalAction action,uint64_t vault,uint32_t item,uint32_t cell,uint32_t tabSlot,uint32_t count){
    if((action!=LocalAction::GuildBankDepositItem&&action!=LocalAction::GuildBankWithdrawItem)||!vault||!item)return false;
    LocalRealmCommand cmd{action,vault,item,cell,tabSlot,count};return command(cmd);
}
bool LocalRealm::guildBankCommand(LocalAction action,uint64_t vault,uint32_t amount,const std::string& text){
    if(action<LocalAction::GuildBankBuyTab||action>LocalAction::GuildBankTabInfo||!vault||text.size()>160)return false;
    LocalRealmCommand cmd{action,vault,amount};cmd.guildText=text;return command(cmd);
}
bool LocalRealm::guildCommand(LocalAction action,const std::string& text){
    if(!localGuildAction(action)||text.size()>160)return false;
    LocalRealmCommand cmd{action};cmd.guildText=text;return command(cmd);
}
bool LocalRealm::saveGuildEmblem(uint64_t designer,const std::array<uint8_t,5>& emblem){ // 4.1071
    if(!validLocalGuildEmblem(emblem))return false;
    LocalRealmCommand cmd{LocalAction::SaveGuildEmblem,designer};
    for(size_t i=0;i<emblem.size();++i)cmd.guildText+=(i?" ":"")+std::to_string(emblem[i]);
    return command(cmd);
}
bool LocalRealm::duelOpponent(uint64_t guid)const{const auto& d=impl_->localDuel;return d.state==3&&guid&&guid!=impl_->self.guid&&d.side(guid)>=0;}
bool LocalRealm::rewardArenaSeason(uint8_t season,const std::vector<uint8_t>& brackets,std::string& error){ // 4.1900
    return impl_->rewardArenaSeason(season,brackets,error);
}
bool LocalRealm::lfgAction(LocalAction action,uint64_t target,uint32_t id,const std::string& dungeons){ // 4.917
    if(!localLfgAction(action)||dungeons.size()>160)return false;
    LocalRealmCommand cmd{action,target,id};cmd.guildText=dungeons;return command(cmd);
}
std::vector<LocalLfgPacketRecordView> LocalRealm::lfgPackets(uint32_t after)const{return impl_->lfgRecordsForSelf(after);}
unsigned LocalRealm::dungeonReturnSeconds() const {return impl_->returnSeconds(impl_->self);}
bool LocalRealm::calendarRequest(uint8_t kind,const std::vector<uint8_t>& body){return impl_->calendarRequest(kind,body);} // 4.920
std::vector<LocalCalendarPacketRecordView> LocalRealm::calendarPackets()const{return impl_->calendarRecordsForSelf();}
bool LocalRealm::ticketRequest(uint8_t kind,const std::vector<uint8_t>& body){return impl_->ticketRequest(kind,body);} // P20
std::vector<LocalCalendarPacketRecordView> LocalRealm::ticketPackets()const{return impl_->ticketRecordsForSelf();}
bool LocalRealm::duelAction(LocalAction action,uint32_t duel,uint64_t target){
    if(action<LocalAction::DuelRequest || action>LocalAction::DuelCancel)return false;
    LocalRealmCommand cmd{action,target,duel};return command(cmd);
}
uint64_t LocalRealm::socialRevision()const{return impl_->socialRevision;}
bool LocalRealm::tradeAction(LocalAction action,uint32_t trade,uint32_t revision,uint64_t value,uint32_t bag,uint32_t slot,uint32_t expectedItem,uint16_t expectedCount){
    if((action<LocalAction::TradeRequest || action>LocalAction::TradeCancel)&&action!=LocalAction::TradeEnchant)return false;
    LocalRealmCommand cmd{action,value,trade,revision,bag,slot};cmd.serviceNpcGuid=(uint64_t(expectedItem)<<32)|expectedCount;return command(cmd);
}
const std::vector<std::string>& LocalRealm::ignoredNames()const{return impl_->ignoreNames;}
const std::vector<LocalFriend>& LocalRealm::friendList()const{return impl_->friends;}
bool LocalRealm::changeFriend(const std::string& name,bool add,const std::string& note) {
    auto& p=*impl_;auto reject=[&](const char* text){p.actionStatus=text;++p.actionStatusRevision;return false;};
    if(!ready() || !validName(name) || localChatNameEqual(name,p.self.name))return reject("Choose another valid player name");
    if(!validLocalFriendNote(note))return reject("Friend notes hold at most 48 characters");
    if(!p.friendsWritable)return reject("Friends list could not be read; its file was preserved");
    auto rows=p.friends;auto it=std::find_if(rows.begin(),rows.end(),[&](const auto& old){return localChatNameEqual(old.name,name);});
    if(add){if(it!=rows.end())return reject("Player is already your friend");if(rows.size()>=kLocalFriendLimit)return reject("Your friends list is full");rows.push_back({name,note});}
    else {if(it==rows.end())return reject("Player not found");rows.erase(it);}
    if(!p.saveFriends(rows))return reject("Friends list was not saved; nothing changed");
    p.friends.swap(rows);++p.socialRevision;++p.actionStatusRevision;p.actionStatus=add?name+" added to friends":name+" removed from friends";return true;
}
bool LocalRealm::setFriendNote(const std::string& name,const std::string& note) {
    auto& p=*impl_;auto reject=[&](const char* text){p.actionStatus=text;++p.actionStatusRevision;return false;};
    if(!ready() || !validLocalFriendNote(note))return reject("Friend notes hold at most 48 characters");
    if(!p.friendsWritable)return reject("Friends list could not be read; its file was preserved");
    auto rows=p.friends;auto it=std::find_if(rows.begin(),rows.end(),[&](const auto& old){return localChatNameEqual(old.name,name);});
    if(it==rows.end())return reject("Player not found");
    it->note=note;if(!p.saveFriends(rows))return reject("Friends list was not saved; nothing changed");
    p.friends.swap(rows);++p.socialRevision;return true;
}
const LocalRealmPlayer* LocalRealm::onlinePlayerNamed(const std::string& name)const {
    if(impl_->self.guid&&localChatNameEqual(impl_->self.name,name))return &impl_->self;
    for(const auto& player:players())if(localChatNameEqual(player.name,name))return &player;
    return nullptr;
}
LocalFriendInfo LocalRealm::friendInfo(const std::string& name)const{return localFriendInfo(impl_->self.race,onlinePlayerNamed(name));}
bool LocalRealm::isIgnored(const std::string& name)const{return impl_->ignored(name);}
bool LocalRealm::changeIgnore(const std::string& name,bool add) {
    auto& p=*impl_;auto reject=[&](const char* text){p.actionStatus=text;++p.actionStatusRevision;return false;};
    if(!ready() || !validName(name) || localChatNameEqual(name,p.self.name))return reject("Choose another valid player name");
    if(!p.ignoreWritable)return reject("Ignore list could not be read; its file was preserved");
    auto names=p.ignoreNames;auto it=std::find_if(names.begin(),names.end(),[&](const auto& old){return localChatNameEqual(old,name);});
    if(add){if(it!=names.end())return true;if(names.size()>=50)return reject("Ignore list is full");names.push_back(name);}
    else {if(it==names.end())return true;names.erase(it);}
    Writer w;w.u32(0x57494731);w.u64(p.identity.a);w.u64(p.identity.b);w.u8(uint8_t(names.size()));for(const auto& row:names)w.name(row);w.u32(checksum(w.bytes.data(),w.bytes.size()));
    if(!atomicWrite(p.ignorePath(),w.bytes,false))return reject("Ignore list was not saved; no setting changed");
    p.ignoreNames.swap(names);if(add)std::erase_if(p.chatInbox,[&](const auto& line){return line.channel!=LocalChatChannel::WhisperInform && p.ignored(line.senderName);});
    ++p.socialRevision;++p.actionStatusRevision;p.actionStatus=add?"Player ignored":"Player removed from ignore list";return true;
}
bool LocalRealm::sendChat(LocalChatChannel channel,const std::string& message,const std::string& target) {
    auto& p=*impl_;
    // a join names the zone it is made in (a zone-dependent channel's), a leave carries a fixed word.
    // a join's message is its password (empty for none), sent after the zone.
    const std::string text=channel==LocalChatChannel::ChannelJoin?"z"+std::to_string(p.self.zoneId)+(message.empty()?std::string():" "+message):
        channel==LocalChatChannel::ChannelLeave?std::string("leave"):message;
    auto reject=[&](const char* reason){p.actionStatus=reason;++p.actionStatusRevision;return false;};
    if(!ready())return reject("The local chat session is not connected");
    // Solo-Balance's `.danger` (not an AzerothCore command): flips the dangerous overworld option of a single-player
    // realm. Never chat, and nothing at all in a LAN session, whose rules stay AzerothCore's.
    if(channel==LocalChatChannel::Say&&(message==".danger"||message.rfind(".danger ",0)==0)) {
        auto status=[&](const std::string& s){p.actionStatus=s;++p.actionStatusRevision;};
        if(p.state!=LocalRealmState::SinglePlayer){status("Solo-Balance runs only on a single-player realm; LAN sessions keep the normal rules.");return false;}
        p.soloBalanceOptions.dangerousOverworld=!p.soloBalanceOptions.dangerousOverworld;p.pushSoloBalance();
        status(std::string("Dangerous overworld ")+(p.soloBalanceOptions.dangerousOverworld?"on":"off")+
               (p.soloBalanceOptions.enabled?".":" (Solo-Balance itself is off: enable it in the gameplay settings)."));
        LOG_INFO("[LOCAL_SOLO] .danger -> ",p.soloBalanceOptions.dangerousOverworld);
        return true;
    }
    // `.bot ...` (party companions, not an AzerothCore command): the realm that runs the bots - single-player or the LAN
    // host - takes it; never a chat line.
    if(channel==LocalChatChannel::Say&&(message==".bot"||message.rfind(".bot ",0)==0)) {
        std::string result;const bool ok=p.botChatCommand(message,result);p.chatSelection=0;
        p.actionStatus=result;++p.actionStatusRevision;
        LOG_INFO("[LOCAL_BOTS] ",message," -> ",ok?"ok":"refused",": ",result);
        return ok;
    }
    // the realm host's `.arena season reward $brackets` (cs_arena.cpp HandleArenaSeasonRewardCommand), for the
    // current season (active_arena_season). A host-only GM command: it never reaches the chat, and a guest's is chat.
    if(channel==LocalChatChannel::Say&&p.authoritative()&&message.rfind(".arena season reward",0)==0) {
        auto status=[&](const std::string& s){p.actionStatus=s;++p.actionStatusRevision;};
        std::string filter=message.substr(std::string(".arena season reward").size());
        filter.erase(0,filter.find_first_not_of(' '));
        for(auto& c:filter)c=char(std::tolower(static_cast<unsigned char>(c)));
        // ArenaTeamFilterFactoryByUserInput: "all", or bracket sizes separated by commas.
        std::vector<uint8_t> brackets;bool valid=filter=="all";
        if(!valid){
            size_t at=0;
            while(at<=filter.size()){
                const auto end=filter.find(',',at);const auto token=filter.substr(at,end==std::string::npos?std::string::npos:end-at);
                if(!token.empty()&&token.size()<=3&&std::all_of(token.begin(),token.end(),[](char c){return c>='0'&&c<='9';}))brackets.push_back(uint8_t(std::stoi(token)));
                if(end==std::string::npos)break;at=end+1;
            }
            valid=!brackets.empty();
        }
        if(!valid){status("Invalid filter. Please check your input.");return false;}
        std::string error;
        if(!p.rewardArenaSeason(kLocalArenaCurrentSeason,brackets,error)){status(error);return false;}
        status("Distributing rewards for arena teams (types: "+filter+")...");
        return true;
    }
    // the realm host's `.character customize / changefaction / changerace [$name]` (cs_character.cpp
    // HandleCharacterCustomizeCommand / ChangeFactionCommand / ChangeRaceCommand): the character's at-login flag, which
    // its next visit to the character screen honours. Without a name, the host's own character.
    if(channel==LocalChatChannel::Say&&p.authoritative()&&message.rfind(".character ",0)==0) {
        auto status=[&](const std::string& s){p.actionStatus=s;++p.actionStatusRevision;};
        std::istringstream words(message.substr(std::string(".character ").size()));
        std::string verb,who;words>>verb>>who;
        for(auto& c:verb)c=char(std::tolower(static_cast<unsigned char>(c)));
        const uint16_t flag=verb=="customize"?kLocalAtLoginCustomize:verb=="changefaction"?kLocalAtLoginChangeFaction:
                            verb=="changerace"?kLocalAtLoginChangeRace:0;
        if(!flag){status("Syntax: .character customize|changefaction|changerace [$name]");return false;}
        auto record=std::find_if(p.saved.begin(),p.saved.end(),[&](const auto& s){
            return who.empty()?s.player.guid==p.self.guid:localChatNameEqual(s.player.name,who);});
        if(record==p.saved.end()){status("Player not found.");return false;}
        const auto savedBefore=p.saved;const auto selfBefore=p.self;
        record->player.atLoginFlags|=flag;
        if(record->player.guid==p.self.guid)p.self.atLoginFlags|=flag;
        if(!p.saveRealm()){p.saved=savedBefore;p.self=selfBefore;status("The character was not changed: the realm could not be saved.");return false;}
        const std::string name=record->player.name;
        // LANG_CUSTOMIZE_PLAYER / LANG_CUSTOMIZE_PLAYER_GUID and their faction / race forms.
        status(flag==kLocalAtLoginCustomize?"Player "+name+" will be able to customize his character.":
               flag==kLocalAtLoginChangeFaction?"Player "+name+" will be able to change his faction.":
               "Player "+name+" will be able to change his race.");
        return true;
    }
    if(channel==LocalChatChannel::ChannelJoin&&!validLocalChannelPassword(message))return reject("Invalid channel password");
    if(!validLocalChatText(text) || target.size()>16)return reject("Chat needs 1-160 UTF-8 bytes and a valid target name");
    if(channel!=LocalChatChannel::Say && channel!=LocalChatChannel::Party && channel!=LocalChatChannel::Yell && channel!=LocalChatChannel::Whisper &&
       channel!=LocalChatChannel::TextEmote && channel!=LocalChatChannel::Guild && channel!=LocalChatChannel::Officer &&
       channel!=LocalChatChannel::Emote && !localGroupChatChannel(channel) && // 4.1003
       channel!=LocalChatChannel::Channel && channel!=LocalChatChannel::ChannelJoin && channel!=LocalChatChannel::ChannelLeave &&
       !localChannelCommand(channel)) // 4.1887
        return reject("This chat channel is not available in a local realm");
    if((channel==LocalChatChannel::Channel||channel==LocalChatChannel::ChannelJoin||channel==LocalChatChannel::ChannelLeave||localChannelCommand(channel))&&
       !validLocalChannelName(target))
        return reject("Invalid channel name");
    if(p.authoritative()) {
        p.expirePeers();p.syncParty(true);
        std::string result;
        const bool accepted=p.routeChat(p.self.guid,channel,text,target,p.localChatRate,result);
        // 2.41: an emote line with nobody near is routed to nobody, not refused.
        if(!accepted&&channel!=LocalChatChannel::TextEmote){p.actionStatus=result;++p.actionStatusRevision;}
        return accepted;
    }
    if(p.chatPending.size()>=8 || p.chatRequestSerial==UINT32_MAX)return reject("Chat queue is full; wait for confirmation");
    try{p.chatPending.push_back({p.chatRequestSerial+1,channel,text,target,-1,p.now});++p.chatRequestSerial;}
    catch(const std::bad_alloc&){return reject("Not enough memory to queue chat");}
    return true;
}
std::vector<LocalChatLine> LocalRealm::takeChatMessages(){
    std::vector<LocalChatLine> out;out.swap(impl_->chatInbox);
    // the channels this client is on, for the rejoin at a zone change.
    auto& own=impl_->ownChannels;
    for(const auto& line:out) {
        if(line.channel==LocalChatChannel::ChannelJoin&&std::none_of(own.begin(),own.end(),[&](const auto& n){return localChatNameEqual(n,line.receiverName);}))own.push_back(line.receiverName);
        if(line.channel==LocalChatChannel::ChannelLeave)std::erase_if(own,[&](const auto& n){return localChatNameEqual(n,line.receiverName);});
    }
    return out;
}
bool LocalRealm::partyCommand(LocalPartyAction action,uint64_t target,uint32_t inviteId,uint64_t second) {
    if(unsigned(action)>unsigned(LocalPartyAction::Assistant))return false;
    LocalRealmCommand cmd{unsigned(action)>=6?LocalAction(unsigned(LocalAction::RaidConvert)+unsigned(action)-6):LocalAction(unsigned(LocalAction::PartyInvite)+unsigned(action)),target,inviteId};
    if(action==LocalPartyAction::SwapSubGroup){cmd.bid=uint32_t(second);cmd.buyout=uint32_t(second>>32);}
    return command(cmd);
}
bool LocalRealm::arenaTeamCommand(const LocalArenaTeamRequest& request) {
    if(uint8_t(request.action)>uint8_t(LocalArenaTeamAction::Disband))return false;
    LocalRealmCommand cmd;cmd.action=LocalAction(uint8_t(LocalAction::ArenaTeamCreate)+uint8_t(request.action));
    if(request.action==LocalArenaTeamAction::Create){
        if(request.teamId||request.inviteId||request.target||request.name.size()>24||!localArenaTeamNameValid(request.name))return false;
        cmd.id=request.type;cmd.arenaTeamName=request.name;
    } else {
        if(request.type||!request.name.empty())return false;
        if(request.action==LocalArenaTeamAction::Invite){if(request.inviteId||!request.teamId||!request.target)return false;cmd.id=request.teamId;cmd.target=request.target;}
        else if(request.action==LocalArenaTeamAction::Accept||request.action==LocalArenaTeamAction::Decline){if(request.teamId||request.target||!request.inviteId)return false;cmd.id=request.inviteId;}
        else if(request.action==LocalArenaTeamAction::Leave||request.action==LocalArenaTeamAction::Disband){if(request.inviteId||request.target||!request.teamId)return false;cmd.id=request.teamId;}
        else {if(request.inviteId||!request.teamId||!request.target)return false;cmd.id=request.teamId;cmd.target=request.target;}
    }
    return command(cmd);
}
const LocalArenaTeamView& LocalRealm::arenaTeamView() const {return impl_->localArenaTeamView;}
uint64_t LocalRealm::arenaTeamRevision() const {return impl_->arenaTeamRevision;}
bool LocalRealm::requestArenaTeamRoster(uint32_t teamId) {
    const bool ok=command({LocalAction::ArenaTeamRoster,0,teamId});
    if(ok&&!teamId&&!impl_->authoritative())impl_->commitArenaTeamRoster({impl_->self.guid,0,{}});
    return ok;
}
const LocalArenaTeamRosterView& LocalRealm::arenaTeamRosterView() const {return impl_->localArenaTeamRosterView;}
uint64_t LocalRealm::arenaTeamRosterRevision() const {return impl_->arenaTeamRosterRevision;}
uint64_t LocalRealm::partyPlayerByName(const std::string& name) const {
    const auto lower=[](std::string v){for(auto& c:v)if(c>='A'&&c<='Z')c=char(c-'A'+'a');return v;};
    const auto key=lower(name);uint64_t found=0;
    // Group management must keep working when a member leaves the nearby-player
    // snapshot (another map or instance). Deduplicate the same GUID in both lists.
    for(const auto& p:impl_->localParty.members)if(lower(p.name)==key){if(found && found!=p.guid)return 0;found=p.guid;}
    for(const auto& p:impl_->players)if(lower(p.name)==key){if(found && found!=p.guid)return 0;found=p.guid;}
    return found;
}
const LocalPartyView& LocalRealm::partyView() const {return impl_->localParty;}
uint64_t LocalRealm::partyRevision() const {return impl_->partyRevision;}
uint64_t LocalRealm::partyRosterRevision() const {return impl_->partyRosterRevision;}
bool LocalRealm::attack(uint64_t guid) { return command({LocalAction::Attack, guid, 0}); }
bool LocalRealm::stopAttack() { return command({LocalAction::StopAttack, 0, 0}); }
bool LocalRealm::cancelStatAura(uint32_t spell) {
    if(std::find(kLocalWsgObjectiveSpellIds.begin(),kLocalWsgObjectiveSpellIds.end(),spell)!=kLocalWsgObjectiveSpellIds.end()) {
        const auto view=battlegroundObjectiveView();
        if(!view.match||!view.ownerAuraApplication)return false;
        LocalRealmCommand request{LocalAction::CancelBattlegroundAura,view.ownerAuraApplication,spell};
        request.bid=view.positionRevision;request.serviceNpcGuid=view.match;return command(request);
    }
    return command({LocalAction::CancelStatAura,0,spell});
}
bool LocalRealm::cancelForm(uint32_t expectedSpell){return command({LocalAction::CancelForm,0,expectedSpell});}
bool LocalRealm::dismissPet(uint64_t expectedPet){return command({LocalAction::DismissPet,expectedPet,0});}
bool LocalRealm::sendPetAction(uint64_t expectedPet, uint32_t packedAction, uint64_t targetGuid) {
    LocalRealmCommand cmd{LocalAction::PetAction, expectedPet, packedAction};
    cmd.serviceNpcGuid = targetGuid;
    return command(cmd);
}
bool LocalRealm::setPetSpellAutocast(uint64_t expectedPet, uint32_t spellId, bool enabled) {
    LocalRealmCommand cmd{LocalAction::PetSpellAutocast, expectedPet, spellId};
    cmd.bid = enabled ? 1u : 0u;
    return command(cmd);
}
bool LocalRealm::castSpell(uint32_t spell, uint64_t guid) {
    // Spell::EffectCastButtons reads the caster's buttons MiscValue+132 onward.
    LocalRealmCommand cmd{LocalAction::CastSpell, guid, spell};
    if (const auto* d = content().spell(spell); d && d->castButtonsCount) {
        uint32_t button[4]{};
        for (unsigned k = 0; k < 4 && k < d->castButtonsCount && d->castButtonsFirst + k < 12u; ++k)
            button[k] = impl_->multiCastSpells[d->castButtonsFirst + k];
        cmd.bid = button[0]; cmd.buyout = button[1]; cmd.durationMinutes = button[2]; cmd.serviceNpcGuid = button[3];
    }
    return command(cmd);
}
// the destination cast 4.369 declared (TARGET_FLAG_DEST_LOCATION: Blizzard, Flare, Far Sight) but never
// defined, so GameHandler::castPendingGroundSpell did not link: the CastSpell command with the ground point
// (hasDest, the LAN159 layout the authority and the LAN codec already read), no unit target.
bool LocalRealm::castSpellAt(uint32_t spell, float x, float y, float z) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
    LocalRealmCommand cmd{LocalAction::CastSpell, 0, spell};
    cmd.hasDest = true; cmd.destX = x; cmd.destY = y; cmd.destZ = z;
    return command(cmd);
}
void LocalRealm::setMultiCastSpells(const std::array<uint32_t, 12>& spells) { impl_->multiCastSpells = spells; }
bool LocalRealm::acceptQuest(uint32_t quest, uint64_t guid) { return command({LocalAction::AcceptQuest, guid, quest}); }
bool LocalRealm::turnInQuest(uint32_t quest, uint64_t guid,uint32_t rewardChoice) {
    LocalRealmCommand cmd{LocalAction::TurnInQuest,guid,quest};cmd.bid=rewardChoice;return command(cmd);
}
bool LocalRealm::loot(uint64_t guid) { return command({LocalAction::Loot, guid, 0}); }
bool LocalRealm::skin(uint64_t guid) { return command({LocalAction::SkinCreature, guid, 0}); } // 4.966
bool LocalRealm::equipItem(uint32_t item, uint8_t slot) { return command({LocalAction::EquipItem, slot == 255 ? 0ULL : uint64_t(slot) + 1, item}); }
bool LocalRealm::unequipItem(uint8_t slot) { return command({LocalAction::UnequipItem, 0, slot}); }
bool LocalRealm::abandonQuest(uint32_t quest) { return command({LocalAction::AbandonQuest, 0, quest}); }
bool LocalRealm::cancelCast() { return command({LocalAction::CancelCast, 0, 0}); }
bool LocalRealm::completeIntro() { return command({LocalAction::CompleteIntro, 0, 0}); }
bool LocalRealm::useItem(uint32_t item, uint64_t target) {
    // 2.86: only an item used on a creature takes the unit target.
    // a scroll's TARGET_UNIT_TARGET_ALLY spell takes a character target
    // (a player GUID, high part 0); with anything else targeted the client
    // casts it on its user.
    const auto* def = content().item(item);
    const auto* use = localItemUseSpell(item);
    const auto* spell = use ? content().spell(use->spell) : nullptr;
    const bool allyTarget = spell && spell->itemSpell && localHasTimedAura(*spell) && !spell->buffSelfOnly && !(target >> 48);
    // a worn item's enchantment use spell (an engineering tinker) takes the enemy target.
    const auto* enchantSpell = !use && localPlayer() ? content().spell(localWornEnchantUseSpell(*localPlayer(), item)) : nullptr;
    const bool enchantUse = enchantSpell && localItemHostileShape(*enchantSpell) && !(enchantSpell->areaKind == 1 && !enchantSpell->areaAtTarget);
    // a use event aimed at a unit (a summon at the target, a quest tame, a TARGET_UNIT_TARGET_ANY spell) takes it too.
    const bool eventTarget = def && def->useEvent.spellId &&
        ((def->useEvent.creatureEntry && def->useEvent.creatureDest == 4) || def->useEvent.tameQuest || def->useEvent.targetAny);
    // the Hallow's End Water Bucket (32971): its Throw Bucket lands at a ground point the client cannot pick for an item,
    // so the selected unit's position stands for it (LocalGameplay's 32971 use).
    const bool bucketTarget = item == 32971;
    // P13 a key's OPEN_LOCK at TARGET_GAMEOBJECT_TARGET takes an aimed object (else the realm finds the one it opens).
    const bool lockTarget = spell && spell->itemOpenLockObject && (target >> 32) == (localGameObjectGuid(0) >> 32);
    return command({LocalAction::UseItem, (def && def->useTarget.spellId) || allyTarget || enchantUse || eventTarget || bucketTarget || lockTarget ? target : 0, item});
}
bool LocalRealm::useItemOnWeapon(uint32_t item, bool offHand) {
    LocalRealmCommand cmd{LocalAction::UseItem, 0, item};cmd.bid=offHand?2u:1u;return command(cmd);
}
bool LocalRealm::itemTargetsWeapon(uint32_t item) const {
    const auto* use = localItemUseSpell(item);
    const auto* spell = use ? content().spell(use->spell) : nullptr;
    return spell && spell->itemSpell && spell->unsupportedReason.empty() && spell->weaponImbueKind == kLocalRoguePoisonImbueKind;
}
bool LocalRealm::itemPrefersOffHand(uint32_t item) const {
    const auto* p = localPlayer();
    const auto* use = localItemUseSpell(item);
    const auto* spell = use ? content().spell(use->spell) : nullptr;
    if (!p || !spell) return false;
    auto copy = *p;
    const auto* main = localMainHandStack(copy);
    const auto* off = localOffHandStack(copy);
    return main && off && main->instance.temporaryEnchantId == spell->weaponImbueEnchant &&
           off->instance.temporaryEnchantId != spell->weaponImbueEnchant;
}
bool LocalRealm::itemEnchantsGear(uint32_t item) const {
    const auto* use = localItemUseSpell(item);
    const auto* spell = use ? content().spell(use->spell) : nullptr;
    return spell && spell->itemSpell && spell->unsupportedReason.empty() && (spell->itemEnchantSpell || spell->itemPrismaticEnchant); // P13 the Eternal Belt Buckle
}
/// 4.135 the worn slots Item::IsFitToSpellRequirements admits (the item
/// class, subclass and inventory type masks; a temporary enchantment's hands).
uint32_t LocalRealm::itemEnchantSlots(uint32_t item) const {
    const auto* p = localPlayer();
    // P13 SPELL_EFFECT_ENCHANT_ITEM_PRISMATIC: a worn waist armor with fewer than three sockets and no prismatic one yet.
    if (const auto* use = itemEnchantsGear(item) ? localItemUseSpell(item) : nullptr; use && p)
        if (const auto* spell = content().spell(use->spell); spell && spell->itemPrismaticEnchant) {
            uint32_t mask = 0;
            for (size_t slot = 0; slot < p->equipment.size() && slot < 32; ++slot) {
                const auto* worn = localWornStack(*p, slot);
                const auto* meta = worn ? localMeleeItem(worn->itemId) : nullptr;
                const auto* sockets = worn ? localItemSockets(worn->itemId) : nullptr;
                if (!meta || meta->itemClass != 4 || meta->subclass >= 5 || meta->inventoryType != 6 || worn->instance.prismaticEnchantId ||
                    (sockets && sockets->color[0] && sockets->color[1] && sockets->color[2])) continue;
                mask |= 1u << slot;
            }
            return mask;
        }
    const auto* use = itemEnchantsGear(item) ? localItemUseSpell(item) : nullptr;
    const auto* e = use ? localItemEnchantSpell(use->spell) : nullptr;
    if (!p || !e) return 0;
    uint32_t mask = 0;
    for (size_t slot = 0; slot < p->equipment.size() && slot < 32; ++slot) {
        if (!e->permanent && slot != localEquipmentIndex(LocalEquipmentSlot::MainHand) &&
            slot != localEquipmentIndex(LocalEquipmentSlot::OffHand)) continue;
        const auto* meta = p->equipment[slot] ? localMeleeItem(p->equipment[slot]) : nullptr;
        if (!meta || meta->itemClass != uint32_t(e->itemClass)) continue;
        if (e->subclassMask && (meta->subclass >= 32 || !(e->subclassMask & (1u << meta->subclass)))) continue;
        if (e->inventoryTypeMask && !(meta->inventoryType == 13 && (e->inventoryTypeMask & ((1u << 21) | (1u << 22)))) &&
            (meta->inventoryType >= 32 || !(e->inventoryTypeMask & (1u << meta->inventoryType)))) continue;
        mask |= 1u << slot;
    }
    return mask;
}
bool LocalRealm::itemOpensLocks(uint32_t item) const {
    const auto* use = localItemUseSpell(item);
    const auto* spell = use ? content().spell(use->spell) : nullptr;
    return spell && spell->itemSpell && spell->unsupportedReason.empty() && spell->pickLock;
}
uint32_t LocalRealm::itemKeyTarget(uint32_t item) const {
    const auto* p = localPlayer();
    const auto* use = itemOpensLocks(item) ? localItemUseSpell(item) : nullptr;
    const auto* spell = use ? content().spell(use->spell) : nullptr;
    if (!p || !spell) return 0;
    for (const auto& st : p->inventory) {
        if (!st.count || (st.instance.instanceFlags & kLocalItemFlagUnlocked)) continue;
        const auto* openable = localOpenableItem(st.itemId);
        const auto* lock = openable && openable->lock ? localItemLock(openable->lock) : nullptr;
        if (lock && lock->pickSkill <= spell->pickLockSkill) return st.itemId;
    }
    return 0;
}
bool LocalRealm::useItemOnItem(uint32_t item, uint32_t target) {
    LocalRealmCommand cmd{LocalAction::UseItem, 0, item};cmd.bid=target;return command(cmd);
}
bool LocalRealm::useItemOnEquipment(uint32_t item, uint8_t slot) {
    LocalRealmCommand cmd{LocalAction::UseItem, 0, item};cmd.bid=uint32_t(slot)+1u;return command(cmd);
}
bool LocalRealm::dismount() {return command({LocalAction::Dismount,0,0});}
bool LocalRealm::respawn() { return command({LocalAction::Respawn, 0, 0}); }
uint32_t LocalRealm::localZone() const { return impl_->self.zoneId; }
void LocalRealm::setLocalZone(uint32_t zoneId) {
    if(zoneId>100000 || impl_->self.dead)return;
    const bool changed=impl_->self.zoneId!=zoneId;impl_->self.zoneId=zoneId;
    // the client's rejoin of its zone-dependent channels in the new zone (General, LocalDefense).
    if(changed&&ready())for(const auto name:impl_->ownChannels)if(localChannelZoneDependent(name))sendChat(LocalChatChannel::ChannelJoin,"",name);
}
void LocalRealm::setLocalArea(uint32_t areaId) {
    if(areaId>100000||!impl_->self.guid)return;
    impl_->gameplay.setPlayerArea(impl_->self.guid,impl_->self.zoneId,areaId);
    // a guest tells the authority its zone and area (CMSG_ZONEUPDATE / Player::UpdateArea) when they change.
    auto& p=*impl_;const auto area=areaId?areaId:p.self.zoneId;
    // P20 LAN272 a guest's CONDITION_AREAID area for its quest-giver markers: what the authority's region pass will copy from
    // this report (setPlayerArea's area, else the zone); the host's own record has it from that pass.
    if(!p.authoritative())p.self.areaId=area;
    if(!p.authoritative()&&ready()&&(p.reportedZone!=p.self.zoneId||p.reportedArea!=area)) {
        LocalRealmCommand cmd{LocalAction::ReportArea,area,p.self.zoneId};
        if(command(cmd)){p.reportedZone=p.self.zoneId;p.reportedArea=area;}
    }
}
bool LocalRealm::togglePvp(uint32_t mode) { return mode<=2&&command({LocalAction::TogglePvp,0,mode}); } // 4.926
bool LocalRealm::reclaimCorpse() { return command({LocalAction::ReclaimCorpse}); }
// CMSG_SET_TITLE.
bool LocalRealm::setTitle(uint32_t bit) { return command({LocalAction::SetTitle,0,bit}); }
// the barber chair's use and CMSG_ALTER_APPEARANCE.
bool LocalRealm::barberChair(uint64_t chair) { return command({LocalAction::BarberChair,chair,0}); }
bool LocalRealm::alterAppearance(uint32_t hair,uint32_t color,uint32_t facial,uint32_t skin) {
    LocalRealmCommand cmd{LocalAction::AlterAppearance,0,hair};cmd.bid=color;cmd.buyout=facial;cmd.durationMinutes=skin;return command(cmd);
}
// CMSG_SPIRIT_HEALER_ACTIVATE.
bool LocalRealm::spiritResurrect(uint64_t healer) { LocalRealmCommand cmd{LocalAction::SpiritResurrect};cmd.serviceNpcGuid=healer;return command(cmd); }
// CMSG_RESURRECT_RESPONSE for the offer the snapshot shows.
bool LocalRealm::answerResurrect(bool accept) {
    const auto* p=localPlayer();
    if(!p||!p->dead||!p->resurrectGuid)return false;
    LocalRealmCommand cmd{LocalAction::ResurrectResponse,p->resurrectGuid,accept?1u:0u};
    return command(cmd);
}
bool LocalRealm::canReclaimCorpse()const { return ready() && localCanReclaimCorpse(impl_->self); }
// CMSG_SELF_RES while the death dialog offers it (SMSG_PRE_RESURRECT).
bool LocalRealm::canSelfRes()const { return ready() && impl_->self.dead && !impl_->self.ghost && localSelfResSpell(impl_->self,impl_->gameplay.content()); }
bool LocalRealm::selfRes() { return command({LocalAction::SelfRes}); }
bool LocalRealm::setGraveyards(const std::vector<LocalGraveyardSite>& sites) { return impl_->gameplay.setGraveyards(sites,impl_->error); }
bool LocalRealm::interact(uint64_t guid) { return command({LocalAction::Interact, guid, 0}); }
// the possessed Eye of Kilrogg's position.
bool LocalRealm::movePossessed(float x,float y,float z,float orientation) {
    LocalRealmCommand cmd{LocalAction::PossessMove};cmd.hasDest=true;cmd.destX=x;cmd.destY=y;cmd.destZ=z;cmd.vehicleAimYaw=orientation;return command(cmd);
}
bool LocalRealm::aimVehicle(float yaw,float pitch) {
    LocalRealmCommand cmd{LocalAction::VehicleAim,impl_->self.vehicleGuid,impl_->self.vehicleSeat};
    cmd.serviceNpcGuid=impl_->self.vehicleGuid;cmd.vehicleAimYaw=yaw;cmd.vehicleAimPitch=pitch;return command(cmd);
}
std::vector<LocalVehicleProjectile> LocalRealm::vehicleProjectiles() const {return impl_->projectilesFor(impl_->self);}
std::vector<LocalVehicleCast> LocalRealm::vehicleCasts() const {
    const auto& p=*impl_;if(!ready())return {};
    if(!p.authoritative()&&(!p.vehicleCastsReady||p.vehicleCastMap!=p.self.mapId||p.vehicleCastInstance!=p.self.instanceId||
       p.vehicleCastPositionRevision!=p.self.positionRevision||p.vehicleCastPhase!=p.self.phaseMask))return {};
    return p.vehicleCastsFor(p.self);
}
std::vector<LocalWorldEventState> LocalRealm::worldEventStates() const {
    const auto& p=*impl_;if(!ready())return {};
    if(p.authoritative())return p.worldEventsFor(p.self);
    return p.worldEventsReady&&p.worldEventMap==p.self.mapId&&p.worldEventInstance==p.self.instanceId&&
        p.worldEventPositionRevision==p.self.positionRevision?p.worldEvents:std::vector<LocalWorldEventState>{};
}
bool LocalRealm::eventQuestsRun(uint32_t gameEvent) const {
    if(impl_->authoritative())return impl_->gameplay.worldEventActive(gameEvent);
    return worldEventActive(gameEvent)||worldEventActive(0x70000000u|gameEvent);
}
bool LocalRealm::worldEventActive(uint32_t id) const {
    const auto& events=worldEventStates();const auto it=std::lower_bound(events.begin(),events.end(),id,
        [](const auto& event,uint32_t value){return event.id<value;});
    return it!=events.end()&&it->id==id&&it->enabled&&it->active;
}
std::vector<LocalScriptDialogue> LocalRealm::scriptDialogues() const {
    const auto& p=*impl_;if(!ready())return {};
    if(!p.authoritative()&&(!p.dialoguesReady||p.dialogueMap!=p.self.mapId||p.dialogueInstance!=p.self.instanceId||
       p.dialoguePositionRevision!=p.self.positionRevision))return {};
    return p.dialoguesFor(p.self);
}
uint64_t LocalRealm::overwrittenScriptDialogues() const {return impl_->gameplay.overwrittenScriptDialogues();}
std::vector<LocalTransientObjectView> LocalRealm::transientObjects() const {
    const auto& p=*impl_;if(!ready())return {};
    return p.transientObjectsFor(p.self);
}
uint64_t LocalRealm::transientObjectsRevision() const {return impl_->gameplay.transientObjectsRevision();}
bool LocalRealm::objectTemplate(uint32_t entry,LocalObjectTemplate& result) const {return ready()&&impl_->gameplay.objectTemplate(entry,result);}
bool LocalRealm::useVehicleAbility(uint8_t slot,uint64_t target) {
    LocalRealmCommand cmd{LocalAction::VehicleAbility,target,slot};cmd.serviceNpcGuid=impl_->self.vehicleGuid;return command(cmd);
}
// a destination ability at the ground point the driver picked (the client's targeting circle).
bool LocalRealm::useVehicleAbilityAt(uint8_t slot,float x,float y,float z) {
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z))return false;
    LocalRealmCommand cmd{LocalAction::VehicleAbility,0,slot};cmd.serviceNpcGuid=impl_->self.vehicleGuid;
    cmd.hasDest=true;cmd.destX=x;cmd.destY=y;cmd.destZ=z;return command(cmd);
}
bool LocalRealm::switchVehicleSeat(uint8_t seat) { return command({LocalAction::SwitchVehicleSeat,impl_->self.vehicleGuid,seat}); }
// gossip: a chosen option and a text emote go to the authority; the
// page itself is the owner's own state (LocalRealmPlayer::gossip).
bool LocalRealm::gossipSelect(uint64_t npcGuid,uint32_t menuId,uint32_t optionId) {
    LocalRealmCommand cmd{LocalAction::GossipSelect,npcGuid,optionId};cmd.bid=menuId;return command(cmd);
}
bool LocalRealm::closeGossip() {
    const auto* player=localPlayer();
    if(!player || !player->gossip.open())return false;
    return command({LocalAction::GossipClose,player->gossip.npcGuid,
                    player->gossip.revision,player->gossip.menuId});
}
bool LocalRealm::textEmote(uint32_t emoteId,uint64_t targetGuid) { return command({LocalAction::TextEmote,targetGuid,emoteId}); }
bool LocalRealm::applyGlyph(uint32_t itemId,uint8_t socket) { LocalRealmCommand c{LocalAction::ApplyGlyph,0,itemId};c.bid=socket;return command(c); }
bool LocalRealm::removeGlyph(uint8_t socket) { LocalRealmCommand c{LocalAction::RemoveGlyph};c.bid=socket;return command(c); }
bool LocalRealm::gossipText(uint32_t textId,LocalGossipText& out) const { return ready()&&impl_->gameplay.gossipTextFor(textId,out); }
bool LocalRealm::cycleVehicleSeat(int direction) {
    const auto& p=impl_->self;
    if(!p.vehicleGuid || (direction!=1 && direction!=-1))return false;
    const auto& actors=impl_->gameplay.npcs();
    const auto found=std::find_if(actors.begin(),actors.end(),[&](const auto& n){return n.guid==p.vehicleGuid;});
    const auto* vehicle=found==actors.end()?nullptr:&*found;
    if(!vehicle || !vehicle->vehicleSeatCount)return false;
    for(int i=1;i<vehicle->vehicleSeatCount;++i) {
        const auto seat=uint8_t((int(p.vehicleSeat)+direction*i+vehicle->vehicleSeatCount)%vehicle->vehicleSeatCount);
        if(std::none_of(impl_->players.begin(),impl_->players.end(),[&](const auto& other){return other.guid!=p.guid && other.vehicleGuid==p.vehicleGuid && other.vehicleSeat==seat;}))
            return switchVehicleSeat(seat);
    }
    return false;
}
std::optional<LocalTransientObjectView> LocalRealm::nearbyBattlegroundFlag() const {
    const auto& p=*impl_;
    // and Eye of the Storm's Netherstorm flag (its stand 184141 and the dropped 184142).
    if(p.worldLoading||(p.self.mapId!=489&&p.self.mapId!=kLocalEyeOfTheStormMap)||!p.self.instanceId||p.self.dead||p.self.ghost||!p.self.health)return std::nullopt;
    std::optional<LocalTransientObjectView> nearest;double best=std::numeric_limits<double>::infinity();
    for(const auto& object:transientObjects()) {
        const bool flag=p.self.mapId==489?(object.entry==179830||object.entry==179831||object.entry==179785||object.entry==179786):
                                           (object.entry==kLocalEyFlagStandEntry||object.entry==kLocalEyDroppedFlagEntry);
        if(object.mapId!=p.self.mapId||object.instanceId!=p.self.instanceId||!flag)continue;
        LocalObjectTemplate definition;if(!objectTemplate(object.entry,definition)||(definition.type!=24&&definition.type!=26))continue;
        const float dx=p.self.x-object.x,dy=p.self.y-object.y,dz=p.self.z-object.z;
        if(!localGameObjectAtInteractDistance(localFindGameObjectDisplayBounds(p.gameplay.gameObjectDisplayBounds(),definition.displayId),
            definition.size,object.orientation,dx,dy,dz))continue;
        const double distance=double(dx)*dx+double(dy)*dy+double(dz)*dz;
        if(distance<=best){best=distance;nearest=object;}
    }
    return nearest;
}
bool LocalRealm::useBattlegroundFlag(uint64_t guid) {
    if(!guid)return false;
    return command({LocalAction::UseBattlegroundFlag,guid,0});
}
std::optional<LocalTransientObjectView> LocalRealm::nearbyArathiBasinNode() const {
    const auto& p=*impl_;
    // Isle of Conquest: the nearest selectable banner of the seven nodes (keep banners only after a fallen
    // gate, BattlegroundIC::EventPlayerClickedOnFlag), within IsWithinDistInMap(go, 10).
    if(!p.worldLoading&&p.self.mapId==kLocalIsleOfConquestMap&&p.self.instanceId&&!p.self.dead&&!p.self.ghost&&p.self.health) {
        const auto view=isleOfConquestView();
        if(!validLocalIcView(view)||!view.match||view.owner!=p.self.guid||view.map!=p.self.mapId||view.instance!=p.self.instanceId)return std::nullopt;
        const auto banner=[](uint32_t entry){
            for(const auto& node:kLocalIcNodes) {
                if(node.initialEntry==entry)return true;
                for(const auto b:node.banners)if(b==entry)return true;
            }
            return false;
        };
        // and the Seaforium piles the own team may use: the workshop's of its owner, the enemy keep's huge ones.
        uint8_t team=2;for(const auto& row:p.localBattleground.players)if(row.guid==p.self.guid)team=row.team;
        const auto workshop=view.nodes[size_t(LocalIcNodeId::Workshop)];
        const auto pile=[&](uint32_t entry){
            if(entry==kLocalIcBombsEntry)return (team==0&&workshop==LocalIcNodeState::ControlledA)||(team==1&&workshop==LocalIcNodeState::ControlledH);
            return (entry==kLocalIcHugeBombsAllianceKeep&&team==1)||(entry==kLocalIcHugeBombsHordeKeep&&team==0);
        };
        std::optional<LocalTransientObjectView> nearest;double best=std::numeric_limits<double>::infinity();
        for(const auto& object:transientObjects()) {
            if(object.mapId!=p.self.mapId||object.instanceId!=p.self.instanceId||(object.flags&0x10u)||(!banner(object.entry)&&!pile(object.entry)))continue;
            LocalObjectTemplate definition;
            if(!p.gameplay.objectTemplate(object.entry,definition)||definition.entry!=object.entry||!definition.displayId||
                !localAbBannerWithinUseRadius(p.self.x,p.self.y,p.self.z,{object.x,object.y,object.z,object.orientation},definition.size))continue;
            const double dx=double(p.self.x)-object.x,dy=double(p.self.y)-object.y,dz=double(p.self.z)-object.z;
            const double distance=dx*dx+dy*dy+dz*dz;
            if(distance<=best){best=distance;nearest=object;}
        }
        return nearest;
    }
    // Strand of the Ancients: the nearest graveyard flag, Titan Relic or defenders' portal the view offers
    // (selectable: no GO_FLAG_NOT_SELECTABLE), within IsWithinDistInMap(go, 10).
    if(!p.worldLoading&&p.self.mapId==kLocalStrandOfTheAncientsMap&&p.self.instanceId&&!p.self.dead&&!p.self.ghost&&p.self.health) {
        const auto view=strandOfTheAncientsView();
        if(!validLocalSaView(view)||!view.match||view.owner!=p.self.guid||view.map!=p.self.mapId||view.instance!=p.self.instanceId)return std::nullopt;
        std::optional<LocalTransientObjectView> nearest;double best=std::numeric_limits<double>::infinity();
        const auto self=std::find_if(p.localBattleground.players.begin(),p.localBattleground.players.end(),[&](const auto& row){return row.guid==p.self.guid;});
        const bool ownAttacker=self!=p.localBattleground.players.end()&&self->team<2&&
            (self->team==0?LocalSaTeam::Alliance:LocalSaTeam::Horde)==view.attackers;
        for(const auto& object:transientObjects()) {
            if(object.mapId!=p.self.mapId||object.instanceId!=p.self.instanceId||(object.flags&0x10u))continue;
            const bool flag=localSaFlagGraveyard(object.entry)>=0;
            if(!flag&&object.entry!=kLocalSaTitanRelicEntry&&object.entry!=kLocalSaDefenderPortalEntry&&
               (object.entry!=kLocalSaBombEntry||!ownAttacker))continue; // 4.945 the attackers' Seaforium
            LocalObjectTemplate definition;
            if(!p.gameplay.objectTemplate(object.entry,definition)||definition.entry!=object.entry||!definition.displayId||
                !localAbBannerWithinUseRadius(p.self.x,p.self.y,p.self.z,{object.x,object.y,object.z,object.orientation},definition.size))continue;
            const double dx=double(p.self.x)-object.x,dy=double(p.self.y)-object.y,dz=double(p.self.z)-object.z;
            const double distance=dx*dx+dy*dy+dz*dz;
            if(distance<=best){best=distance;nearest=object;}
        }
        return nearest;
    }
    if(!p.worldLoading&&p.self.mapId==kLocalAlteracValleyMap&&p.self.instanceId&&!p.self.dead&&!p.self.ghost&&p.self.health) { // 4.910
        const auto view=alteracValleyView();
        if(!validLocalAvView(view)||!view.match||view.owner!=p.self.guid||view.map!=p.self.mapId||view.instance!=p.self.instanceId)return std::nullopt;
        std::optional<LocalTransientObjectView> nearest;double best=std::numeric_limits<double>::infinity();
        for(const auto& object:transientObjects()) {
            if(object.mapId!=p.self.mapId||object.instanceId!=p.self.instanceId)continue;
            for(size_t node=0;node<kLocalAvNodeCount;++node) {
                LocalAvNode n;n.owner=view.owners[node];n.state=view.states[node];n.tower=node>=kLocalAvFirstTower;
                const auto& pos=kLocalAvObjectPos[node];
                if(object.entry!=localAvBannerEntry(node,n)||object.x!=pos.x||object.y!=pos.y||object.z!=pos.z)continue;
                LocalObjectTemplate definition;
                if(!p.gameplay.objectTemplate(object.entry,definition)||definition.entry!=object.entry||!definition.displayId||
                    !localAbBannerWithinUseRadius(p.self.x,p.self.y,p.self.z,{object.x,object.y,object.z,object.orientation},definition.size))continue;
                const double dx=double(p.self.x)-object.x,dy=double(p.self.y)-object.y,dz=double(p.self.z)-object.z;
                const double distance=dx*dx+dy*dy+dz*dz;
                if(distance<=best){best=distance;nearest=object;}
            }
        }
        return nearest;
    }
    if(p.worldLoading||p.self.mapId!=kLocalArathiBasinMap||!p.self.instanceId||p.self.dead||p.self.ghost||!p.self.health||
        !(p.self.phaseMask&kLocalAbObjectPhaseMask))return std::nullopt;
    const auto view=arathiBasinView();
    if(!validLocalAbView(view)||view.owner!=p.self.guid||view.map!=p.self.mapId||view.instance!=p.self.instanceId)return std::nullopt;
    std::optional<LocalTransientObjectView> nearest;double best=std::numeric_limits<double>::infinity();
    for(const auto& object:transientObjects()) {
        if(object.mapId!=p.self.mapId||object.instanceId!=p.self.instanceId)continue;
        for(size_t node=0;node<kLocalAbNodePositions.size();++node) {
            if(object.entry!=localAbBannerEntry(node,view.nodes[node]))continue;
            if(!localAbNodeWithinUseRadius(p.self.x,p.self.y,node))continue;
            LocalObjectTemplate definition;
            if(!p.gameplay.objectTemplate(object.entry,definition)||definition.entry!=object.entry||!definition.displayId||
                !localAbBannerWithinUseRadius(p.self.x,p.self.y,p.self.z,
                {object.x,object.y,object.z,object.orientation},definition.size))continue;
            const double dx=double(p.self.x)-object.x,dy=double(p.self.y)-object.y,dz=double(p.self.z)-object.z;
            const double distance=dx*dx+dy*dy+dz*dz;
            if(distance<=best){best=distance;nearest=object;}
        }
    }
    return nearest;
}
bool LocalRealm::useArathiBasinNode(uint64_t guid) {
    if(!guid)return false;
    return command({LocalAction::UseBattlegroundNode,guid,0});
}
std::optional<LocalTransientObjectView> LocalRealm::nearbySpellcasterObject(const std::vector<LocalTransientObjectView>* objects) const {
    if(!ready())return std::nullopt;
    std::vector<LocalTransientObjectView> built;if(!objects){built=transientObjects();objects=&built;}
    const auto& self=impl_->self;
    if(self.dead)return std::nullopt;
    std::optional<LocalTransientObjectView> best;float distance=0;
    const float reach=kLocalObjectInteractionDistance+kLocalDefaultCombatReach+0.388888f;
    for(const auto& object:*objects) {
        if(object.mapId!=self.mapId||object.instanceId!=self.instanceId)continue;
        LocalObjectTemplate t;
        const auto* stone=localRitualTable(object.entry); // 4.368 Ritual of Summoning's MEETINGSTONE Summoning Portal
        if(!(stone&&!stone->tableSpell)&&(!objectTemplate(object.entry,t)||(t.type!=kLocalObjectTypeSpellcaster&&t.type!=kLocalObjectTypeChest)))continue; // 4.1111 a summoned chest
        const float dx=object.x-self.x,dy=object.y-self.y,dz=object.z-self.z,squared=dx*dx+dy*dy+dz*dz;
        if(squared>reach*reach||(best&&squared>=distance))continue;
        best=object;distance=squared;
    }
    return best;
}
std::optional<LocalRealmNpc> LocalRealm::nearbyTransientQuestgiver(const std::vector<LocalTransientObjectView>* objects) const {
    if(!ready())return std::nullopt;
    std::vector<LocalTransientObjectView> built;if(!objects){built=transientObjects();objects=&built;}
    const auto& self=impl_->self;
    if(self.dead||!self.health||self.flight.active||self.vehicleGuid)return std::nullopt;
    const float reach=kLocalObjectInteractionDistance+kLocalDefaultCombatReach+0.388888f;
    float nearest=reach*reach;std::optional<LocalRealmNpc> best;
    for(const auto& object:*objects) {
        const float dx=object.x-self.x,dy=object.y-self.y,dz=object.z-self.z;
        const float squared=dx*dx+dy*dy+dz*dz;
        if(!std::isfinite(squared)||squared>nearest)continue;
        LocalRealmNpc partner;if(!dialogueTarget(object.guid,partner))continue;
        best=std::move(partner);nearest=squared;
    }
    return best;
}
bool LocalRealm::useTransientObject(uint64_t guid, uint64_t selection) {
    if((guid>>32)!=(localTransientObjectGuid(0)>>32)){impl_->actionStatus="Unknown game object";++impl_->actionStatusRevision;return false;}
    LocalRealmCommand cmd{LocalAction::UseGameObject,guid,0};cmd.serviceNpcGuid=selection; // 4.368 a meeting stone's summon target
    return command(cmd);
}
// CMSG_SUMMON_RESPONSE.
bool LocalRealm::answerSummon(bool accept) {
    const auto* p=localPlayer();
    if(!p||!p->summonOfferGuid)return false;
    return command({LocalAction::SummonResponse,p->summonOfferGuid,accept?1u:0u});
}
bool LocalRealm::useGameObject(uint32_t id) {
    LocalRealmCommand cmd{LocalAction::UseGameObject,localGameObjectGuid(id),id};
    const auto* object=content().gameObject(id);
    if(object && object->kind==LocalGameObjectKind::Chair) {
        impl_->actionStatus="Chairs are used through chairSeat";++impl_->actionStatusRevision;return false;
    }
    // 2.97: an instance door or button names the state this client saw.
    if(object && object->instanceObject) {
        const auto state=instanceObjectState(id);
        if(!state){impl_->actionStatus="Waiting for shared object state";++impl_->actionStatusRevision;return false;}
        cmd.bid=state->revision;return command(cmd);
    }
    if(object && !object->catalogObject && localGameObjectStateful(object->kind)) {
        const auto* state=gameObjectState(id);
        if(!state){impl_->actionStatus="Waiting for shared object state";++impl_->actionStatusRevision;return false;}
        cmd.bid=state->revision;
        if(object->kind==LocalGameObjectKind::Door)cmd.buyout=state->status==0?1:0;
    }
    return command(cmd);
}
// 2.97: an instance object's state in this character's instance - the
// authority's own, a guest's replicated copy (the spawn's for an unchanged
// object once the deck arrived), nothing before that.
std::optional<LocalInstanceObjectState> LocalRealm::instanceObjectState(uint32_t id) const {
    const auto& p=*impl_;if(!ready())return std::nullopt;
    const auto* object=p.gameplay.content().gameObject(id);
    if(!object||!object->instanceObject||object->mapId!=p.self.mapId)return std::nullopt;
    // an open-world script object: the world's state (the authority's, a guest's deck copy).
    if(!p.self.instanceId) {
        if(!object->worldObject)return std::nullopt;
        if(p.authoritative())return p.gameplay.instanceObjectState(0,id);
        for(const auto& row:p.remoteWorldObjects)if(row.id==id)return row;
        LocalInstanceObjectState s;s.id=id;s.open=object->initialOpen;s.flags=object->flags;return s;
    }
    if(object->worldObject)return std::nullopt;
    if(p.authoritative())return p.gameplay.instanceObjectState(p.self.instanceId,id);
    if(!p.instanceObjectsReady||p.instanceObjectMap!=p.self.mapId||p.instanceObjectInstance!=p.self.instanceId)return std::nullopt;
    for(const auto& row:p.remoteInstanceObjects)if(row.id==id)return row;
    LocalInstanceObjectState s;s.instanceId=p.self.instanceId;s.id=id;s.open=object->initialOpen;s.flags=object->flags;return s;
}
bool LocalRealm::chairSeat(uint32_t id,LocalChairSeat& seat) const {
    const auto& p=*impl_;seat={};
    if(!ready())return false;
    const auto* object=p.gameplay.content().gameObject(id);
    if(!object || object->kind!=LocalGameObjectKind::Chair || !localGameObjectUsable(*object,p.self,p.gameplay.content()))return false;
    const int slot=localChairNearestFreeSlot(*object,p.self.x,p.self.y,[&](float x,float y){
        return std::any_of(p.players.begin(),p.players.end(),[&](const auto& other){
            return other.guid!=p.self.guid && other.mapId==object->mapId && other.instanceId==p.self.instanceId &&
                std::hypot(other.x-x,other.y-y)<0.1f && std::abs(other.z-object->z)<2.f;
        });
    });
    if(slot<0)return false;
    const auto position=localChairSlotPosition(*object,uint8_t(slot));
    seat.objectId=object->id;seat.slot=uint8_t(slot);seat.mapId=object->mapId;
    seat.x=position[0];seat.y=position[1];seat.z=object->z;seat.orientation=object->orientation;
    seat.standState=localChairStandState(*object);
    return true;
}
bool LocalRealm::questObjectPresent(const LocalGameObject& object) const { return impl_->gameplay.questObjectPresent(object); }
bool LocalRealm::questObjectDepleted(uint32_t id) const {
    const auto& p=*impl_;return p.authoritative() && p.gameplay.questObjectDepleted(p.self.guid,id);
}
const LocalGameObjectState* LocalRealm::gameObjectState(uint32_t id) const {
    const auto& p=*impl_;const auto* object=p.gameplay.content().gameObject(id);
    if(!ready() || !object || !localGameObjectStateful(object->kind) || !localGameObjectVisible(*object,p.self))return nullptr;
    if(p.authoritative())return p.gameplay.gameObjectState(id);
    if(!p.gameObjectContextReady())return nullptr;
    const auto it=std::lower_bound(p.remoteGameObjects.begin(),p.remoteGameObjects.end(),id,
        [](const auto& state,uint32_t key){return state.id<key;});
    return it!=p.remoteGameObjects.end()&&it->id==id?&*it:nullptr;
}
std::vector<LocalGameObjectState> LocalRealm::gameObjectStates() const {
    const auto& p=*impl_;if(!ready())return {};
    return p.authoritative()?p.gameObjectsFor(p.self):p.gameObjectContextReady()?p.remoteGameObjects:std::vector<LocalGameObjectState>{};
}
std::vector<LocalPlayerEmote> LocalRealm::takePlayerEmotes() { // P20 LAN267
    auto& p=*impl_;std::vector<LocalPlayerEmote> out;
    for(const auto& e:p.emoteInbox)if(e.guid!=p.self.guid&&e.mapId==p.self.mapId&&e.instanceId==p.self.instanceId)out.push_back(e);
    p.emoteInbox.clear();return out;
}
void LocalRealm::setLocalMovement(uint32_t moveFlags, float pitch, uint8_t jumpSerial) { // P20 LAN267
    auto& p=*impl_;
    p.reportedMoveFlags=moveFlags&kLocalMoveReportMask;p.reportedPitch=std::isfinite(pitch)?std::clamp(pitch,-1.57f,1.57f):0.f;p.reportedJump=jumpSerial;
    if(!p.authoritative())return;
    p.self.moveFlags=p.reportedMoveFlags;p.self.movePitch=p.reportedPitch;p.self.jumpSerial=p.reportedJump;
    if(auto* record=p.findSaved(p.self.guid)){record->player.moveFlags=p.self.moveFlags;record->player.movePitch=p.self.movePitch;record->player.jumpSerial=p.self.jumpSerial;}
    for(auto& player:p.players)if(player.guid==p.self.guid){player.moveFlags=p.self.moveFlags;player.movePitch=p.self.movePitch;player.jumpSerial=p.self.jumpSerial;}
}
const LocalUnitMovement* LocalRealm::unitMovement(uint64_t guid) const { // P20 LAN267
    const auto& p=*impl_;
    if(!ready()||p.unitMovementReceived<0||p.now-p.unitMovementReceived>2.0||p.unitMovementMap!=p.self.mapId||
       p.unitMovementInstance!=p.self.instanceId||p.unitMovementPosition!=p.self.positionRevision)return nullptr;
    const auto found=p.unitMovements.find(guid);return found==p.unitMovements.end()?nullptr:&found->second;
}
uint32_t LocalRealm::unitMovementRevision() const { return impl_->unitMovementRevision; }
const LocalNpcThreatList* LocalRealm::threatList(uint64_t npc) const { // P20 LAN268
    const auto& p=*impl_;
    if(!ready()||p.threatListReceived<0||p.now-p.threatListReceived>2.0||p.threatListMap!=p.self.mapId||
       p.threatListInstance!=p.self.instanceId||p.threatListPosition!=p.self.positionRevision)return nullptr;
    const auto found=p.threatLists.find(npc);return found==p.threatLists.end()?nullptr:&found->second;
}
uint32_t LocalRealm::threatListRevision() const { return impl_->threatListRevision; }
std::vector<LocalCombatLogRow> LocalRealm::takeCombatLogRows() { return std::exchange(impl_->combatLogInbox, {}); } // P20 LAN268
std::vector<LocalUnitNotice> LocalRealm::takeUnitNotices() { return std::exchange(impl_->noticeInbox, {}); }
std::vector<LocalQuestPushResult> LocalRealm::takeQuestPushResults() { // P20 LAN267
    auto& p=*impl_;std::vector<LocalQuestPushResult> out;
    for(const auto& q:p.questPushInbox)if(q.sharer==p.self.guid)out.push_back(q);
    p.questPushInbox.clear();return out;
}
bool LocalRealm::requestInspect(uint64_t guid) { // P20 LAN267 CMSG_INSPECT
    auto& p=*impl_;if(!ready()||!guid)return false;
    if(p.authoritative()) {
        const auto view=p.inspectFor(p.self,guid);
        if(view)p.inspectViews[guid]=*view;else p.inspectViews.erase(guid);
        ++p.inspectViewRevision;return view.has_value();
    }
    if(!++p.inspectRequestId)++p.inspectRequestId;
    p.inspectRequestGuid=guid;p.inspectRequestAt=p.now;p.lastInspectSend=-1;p.retryInspectRequest();return true;
}
std::optional<LocalInspectView> LocalRealm::inspectView(uint64_t guid) const {
    const auto found=impl_->inspectViews.find(guid);if(found==impl_->inspectViews.end())return std::nullopt;return found->second;
}
uint32_t LocalRealm::inspectRevision() const { return impl_->inspectViewRevision; }
bool LocalRealm::requestInspectAchievements(uint64_t guid) { // P20 LAN267 CMSG_QUERY_INSPECT_ACHIEVEMENTS
    auto& p=*impl_;if(!ready()||!guid)return false;
    if(p.authoritative()) {
        const auto view=p.inspectAchievementsFor(p.self,guid);
        if(view)p.inspectAchievementViews[guid]=*view;else p.inspectAchievementViews.erase(guid);
        ++p.inspectAchievementRevision;return view.has_value();
    }
    if(!++p.inspectAchievementRequestId)++p.inspectAchievementRequestId;
    p.inspectAchievementGuid=guid;p.inspectAchievementAt=p.now;p.lastInspectAchievementSend=-1;
    p.inspectAchievementBytes.clear();p.inspectAchievementParts.clear();p.retryInspectAchievementsRequest();return true;
}
const LocalInspectAchievements* LocalRealm::inspectAchievements(uint64_t guid) const {
    const auto found=impl_->inspectAchievementViews.find(guid);return found==impl_->inspectAchievementViews.end()?nullptr:&found->second;
}
uint32_t LocalRealm::inspectAchievementsRevision() const { return impl_->inspectAchievementRevision; }
std::vector<LocalGameObjectAnimation> LocalRealm::takeGameObjectAnimations() {
    auto& p=*impl_;
    if(!ready()||p.worldLoading)return {};
    p.collectGameObjectAnimations();
    p.goAnimationInbox.prune(localGoAnimationContext(p.self),p.now);
    if(!p.goAnimationInbox.size())return {};
    const auto objects=p.transientObjectsFor(p.self);
    return p.goAnimationInbox.take(localGoAnimationContext(p.self),p.now,[&](const auto& cue){
        return p.goAnimationVisible(cue,p.self,objects);
    });
}
const LocalGameObject* LocalRealm::nearbyGameObject() const {
    const auto& p=*impl_;if(!ready())return nullptr;
    if(p.authoritative())return p.gameplay.nearbyGameObject(p.self);
    const LocalGameObject* best=nullptr;float distance=std::numeric_limits<float>::max();
    // an instance object's phase a script set (the replicated state's; 0 the spawn's).
    const auto phaseOf=[&](const LocalGameObject& o){if(!o.instanceObject)return 0u;const auto s=instanceObjectState(o.id);return s?s->phaseMask:0u;};
    for(const auto& object:p.gameplay.content().gameObjects)if(localGameObjectUsable(object,p.self,p.gameplay.content(),phaseOf(object))) {
        if(object.instanceObject&&object.kind==LocalGameObjectKind::QuestGiver) {
            const auto state=instanceObjectState(object.id);
            if(!state||(state->flags&(kLocalGoFlagLocked|kLocalGoFlagInteractCond|kLocalGoFlagNotSelectable)))continue;
        }
        if(localGameObjectStateful(object.kind)) {
            const auto* state=gameObjectState(object.id);if(!state || state->status==kLocalGameObjectDepleted || state->status==kLocalGameObjectDormant)continue;
        }
        const float dx=object.x-p.self.x,dy=object.y-p.self.y,dz=object.z-p.self.z,squared=dx*dx+dy*dy+dz*dz;
        if(squared<distance){distance=squared;best=&object;}
    }
    // 2.71: a guest offers the catalog quest chests too; the host decides.
    if(!p.self.instanceId)for(const auto* object:p.gameplay.content().questObjectsNear(p.self.mapId,p.self.x,p.self.y,20.f)) {
        if(!localGameObjectUsable(*object,p.self,p.gameplay.content())||!p.gameplay.questObjectPresent(*object))continue;
        const float dx=object->x-p.self.x,dy=object->y-p.self.y,dz=object->z-p.self.z,squared=dx*dx+dy*dy+dz*dz;
        if(squared<distance){distance=squared;best=object;}
    }
    // 3.09: an instance's quest givers and the chests not yet looted there.
    else for(const auto* object:p.gameplay.content().instanceObjectsNear(p.self.mapId,p.self.x,p.self.y,20.f)) {
        const bool lootKind=object->kind==LocalGameObjectKind::Chest||object->kind==LocalGameObjectKind::Resource; // 4.1442 nodes
        if((object->kind!=LocalGameObjectKind::QuestGiver&&!lootKind)||!localGameObjectUsable(*object,p.self,p.gameplay.content(),phaseOf(*object)))continue;
        if(lootKind){const auto state=instanceObjectState(object->id);if(!state||state->activated)continue;}
        if(object->kind==LocalGameObjectKind::QuestGiver){const auto state=instanceObjectState(object->id);if(!state||(state->flags&(kLocalGoFlagLocked|kLocalGoFlagInteractCond|kLocalGoFlagNotSelectable)))continue;}
        const float dx=object->x-p.self.x,dy=object->y-p.self.y,dz=object->z-p.self.z,squared=dx*dx+dy*dy+dz*dz;
        if(squared<distance){distance=squared;best=object;}
    }
    return best;
}
bool LocalRealm::enterVehicle(uint64_t guid, uint8_t seat) { return command({LocalAction::EnterVehicle, guid, seat}); }
bool LocalRealm::exitVehicle() { return command({LocalAction::ExitVehicle, 0, 0}); }
bool LocalRealm::enterPortal(uint32_t id, bool privateInstance) { return command({LocalAction::EnterPortal, privateInstance ? 1ULL : 0ULL, id}); }
bool LocalRealm::leaveInstance() { return command({LocalAction::LeaveInstance, 0, 0}); }
// CMSG_RESET_INSTANCES.
bool LocalRealm::resetInstances() { return command({LocalAction::ResetInstances, 0, 0}); }
bool LocalRealm::setStandState(uint8_t state) { return command({LocalAction::StandStateChange, 0, state}); } // 3.72
bool LocalRealm::destroyTotem(uint8_t slot) { return command({LocalAction::DestroyTotem, 0, slot}); } // 3.82
std::vector<LocalRealmPortal> LocalRealm::availablePortals() const {
    std::vector<LocalRealmPortal> result;
    if (!ready()) return result;
    for (const auto& portal : impl_->gameplay.portals()) if (impl_->gameplay.insidePortal(portal.id, impl_->self)) result.push_back(portal);
    return result;
}
/// 3.32 GameEventMgr::UpdateEventQuests: an event starter's relation holds
/// only while its world event runs - out of it the quest is listed for its
/// ender alone (the copy loses its giver), or not at all. The host asks its
/// gameplay (every event); a guest its world event deck (the realm's ids,
/// 0x70000000 | game_event, of the events on its map).
template<class Runs>
static void localEventQuestRelations(std::vector<LocalQuestDefinition>& quests,const Runs& runs,uint32_t entry,bool object) {
    std::vector<LocalQuestDefinition> kept;kept.reserve(quests.size());
    for(auto& q:quests) {
        if(q.giverEvent&&!runs(q.giverEvent)) {
            auto& giver=object?q.giverObject:q.giverEntry;
            if(giver==entry)giver=0;
            if((object?q.turnInObject:q.turnInEntry)!=entry)continue;
        }
        kept.push_back(std::move(q));
    }
    quests=std::move(kept);
}
std::vector<LocalQuestDefinition> LocalRealm::questsForNpc(uint32_t entry) const {
    auto quests=content().questsForNpc(entry);localEventQuestRelations(quests,[this](uint32_t id){return eventQuestsRun(id);},entry,false);return quests;
}
bool LocalRealm::dialogueTarget(uint64_t guid,LocalRealmNpc& result) const {
    for(const auto& n:npcs())if(n.guid==guid){result=n;return true;}
    if((guid>>32)==(localTransientObjectGuid(0)>>32)) {
        for(const auto& object:transientObjects())if(object.guid==guid) {
            LocalObjectTemplate definition;
            if(object.mapId!=impl_->self.mapId||object.instanceId!=impl_->self.instanceId||
               (object.flags&(kLocalGoFlagLocked|kLocalGoFlagInteractCond|kLocalGoFlagNotSelectable))||
               !objectTemplate(object.entry,definition)||definition.type!=kLocalObjectTypeQuestGiver)return false;
            result={};result.guid=guid;result.entry=object.entry;result.name=definition.name;
            result.mapId=object.mapId;result.instanceId=object.instanceId;
            result.x=object.x;result.y=object.y;result.z=object.z;result.orientation=object.orientation;
            result.health=result.maxHealth=1;result.questGiver=true;
            return true;
        }
        return false;
    }
    const auto id=localGameObjectIdOfGuid(guid);if(!id)return false;
    const auto* object=content().gameObject(id);
    const auto state=object&&object->instanceObject?instanceObjectState(id):std::nullopt;
    // with the phase the object's script set (the state's; 0 the spawn's).
    if(!object||object->kind!=LocalGameObjectKind::QuestGiver||!localGameObjectVisible(*object,impl_->self,state?state->phaseMask:0u)||!impl_->gameplay.questObjectPresent(*object))return false;
    if(object->instanceObject&&!state)return false;
    if((state?state->flags:object->flags)&(kLocalGoFlagLocked|kLocalGoFlagInteractCond|kLocalGoFlagNotSelectable))return false;
    result={};result.guid=guid;result.entry=object->entry;result.name=object->name;result.mapId=object->mapId;
    result.x=object->x;result.y=object->y;result.z=object->z;result.orientation=object->orientation;
    result.health=result.maxHealth=1;result.questGiver=true;return true;
}
std::vector<LocalQuestDefinition> LocalRealm::questsFor(const LocalRealmNpc& partner) const {
    if((partner.guid>>32)==(localTransientObjectGuid(0)>>32)) {
        LocalRealmNpc current;
        if(!dialogueTarget(partner.guid,current)||current.entry!=partner.entry)return {};
        auto out=content().questsForObject(current.entry);
        localEventQuestRelations(out,[this](uint32_t id){return eventQuestsRun(id);},current.entry,true);
        return out;
    }
    const auto id=localGameObjectIdOfGuid(partner.guid);
    if(!id)return questsForNpc(partner.entry);
    LocalRealmNpc current;
    if(!dialogueTarget(partner.guid,current)||current.entry!=partner.entry)return {};
    std::vector<LocalQuestDefinition> out;
    if(const auto* object=content().gameObject(id)) {
        std::vector<uint32_t> ids=object->questStarts;ids.insert(ids.end(),object->questEnds.begin(),object->questEnds.end());
        std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
        for(const auto qid:ids)if(const auto* q=content().quest(qid))out.push_back(*q);
        localEventQuestRelations(out,[this](uint32_t id){return eventQuestsRun(id);},object->entry,true);
    }
    return out;
}

// --- Travel ----------------------------------------------------------------
//
// A guest keeps its own copy of the network for exactly two reasons: it needs
// to draw the flight list and to place the transports it can see. Neither is
// authority - every flight and every boarding is executed and validated on the
// host, which is why takeFlight below sends a command rather than moving
// anyone. The rows themselves come from each console's own client DBCs, which
// both ends must already have to render the world at all.
bool LocalRealm::setTravelNetwork(std::vector<LocalTaxiNode> nodes,
                                  std::vector<LocalTaxiPath> paths,
                                  std::vector<LocalTaxiWaypoint> waypoints) {
    if (!impl_) return false;
    std::string error;
    if (!impl_->gameplay.setTravelNetwork(std::move(nodes), std::move(paths),
                                          std::move(waypoints), error)) {
        impl_->status = "Taxi data unavailable: " + error;
        return false;
    }
    return true;
}

const LocalTravelNetwork& LocalRealm::travel() const { return impl_->gameplay.travel(); }

const std::vector<LocalTransportState>& LocalRealm::transports() const {
    return impl_->gameplay.transports();
}

const LocalRealmNpc* LocalRealm::nearbyFlightMaster() const {
    if (!ready()) return nullptr;
    const auto& self = impl_->self;
    const LocalRealmNpc* best = nullptr;
    float bestDistSq = 8.0f * 8.0f;   // the same reach as any other interaction
    for (const auto& npc : npcs()) {
        if (!npc.flightMaster || npc.dead) continue;
        if (npc.mapId != self.mapId || npc.instanceId != self.instanceId) continue;
        const float dx = npc.x - self.x, dy = npc.y - self.y, dz = npc.z - self.z;
        const float d = dx * dx + dy * dy + dz * dz;
        if (d <= bestDistSq) { bestDistSq = d; best = &npc; }
    }
    return best;
}

std::vector<uint32_t> LocalRealm::flightDestinations() const {
    if (!ready()) return {};
    const LocalRealmNpc* master = nearbyFlightMaster();
    if (!master) return {};
    // The node the player is standing at counts as discovered whether or not
    // it has been saved yet, so the list is not empty on a first visit.
    auto known = impl_->self.knownTaxiNodes;
    if (std::find(known.begin(), known.end(), master->taxiNodeId) == known.end()) {
        known.push_back(master->taxiNodeId);
    }
    auto player=impl_->self;player.knownTaxiNodes=std::move(known);return impl_->gameplay.flightDestinations(player,master->taxiNodeId);
}

// --- Playerbots and the auction house ---------------------------------------

void LocalRealm::setPlayerbotFollowExtra(float yards) {
    if (impl_) impl_->botDirector.setFollowExtra(yards);
}

void LocalRealm::setPlayerbots(bool enabled, size_t count) {
    if (!impl_) return;
    impl_->botDirector.setEnabled(enabled);
    impl_->botDirector.setBotCount(count);
    // Said out loud, both ways. Off is a perfectly ordinary answer here, and it
    // is indistinguishable in a log from the populate that used to be skipped -
    // which is exactly why that fault survived two builds: the roster was empty
    // and nothing anywhere said whether that was the player's choice or a bug.
    LOG_INFO("[LOCAL_BOTS] playerbots ", enabled ? "enabled" : "disabled",
             " count=", count);
    if (!enabled) {
        impl_->botDirector.clear(impl_->botPlayers);
        impl_->refreshPlayers();
        return;
    }
    // The roster itself is built on the first authoritative tick, not here.
    // The host screen calls this before the realm starts, when there is no
    // realm id to seed from and no character to gather around; see the tick.
}

void LocalRealm::setChatSelection(uint64_t guid) { if (impl_) impl_->chatSelection = guid; }
bool LocalRealm::playerbotsEnabled() const {
    return impl_ && impl_->botDirector.enabled();
}

// --- Solo-Balance (local_solo_balance.hpp) ----------------------------------

void LocalRealm::setSoloBalance(const LocalSoloBalance& options) {
    if (!impl_) return;
    auto wanted = options; wanted.player = 0;
    if (wanted == impl_->soloBalanceOptions) return;
    impl_->soloBalanceOptions = wanted;
    impl_->pushSoloBalance();
    LOG_INFO("[LOCAL_SOLO] options enabled=", wanted.enabled, " scaling=", wanted.companionScaling, " danger=", wanted.dangerousOverworld,
             " rates=", wanted.professionRates, " professions=", wanted.manyProfessions, " xp=", wanted.reducedXp, " instances=", wanted.instanceScaling,
             " effective=", impl_->effectiveSoloBalance().active());
}
LocalSoloBalance LocalRealm::soloBalance() const { return impl_ ? impl_->soloBalanceOptions : LocalSoloBalance{}; }
LocalSoloBalance LocalRealm::effectiveSoloBalance() const { return impl_ ? impl_->effectiveSoloBalance() : LocalSoloBalance{}; }
size_t LocalRealm::maxPrimaryProfessions() const {
    const auto live = effectiveSoloBalance();
    return live.active() && live.manyProfessions ? kLocalSoloMaxPrimaryProfessions : kLocalMaxPrimaryProfessions;
}





const std::vector<LocalAuction>& LocalRealm::auctions() const {
    // The host reads its own board; a guest reads the copy the host sent it.
    // Both are the same listings - the guest's is simply one tick behind.
    static const std::vector<LocalAuction> none;
    if (!impl_) return none;
    return impl_->authoritative() ? impl_->botDirector.auctions() : impl_->remoteAuctions;
}

// The three auction actions go through command() like every other action, so a
// guest's buyout is executed by the host and reported back through the ordinary
// action-result path rather than applied locally and undone by the next board
// update.
bool LocalRealm::buyoutAuction(uint32_t auctionId, uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::BuyoutAuction,0,auctionId};cmd.serviceNpcGuid=npcGuid;return command(cmd);
}

bool LocalRealm::bidAuction(uint32_t auctionId, uint32_t amount, uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::BidAuction,amount,auctionId};cmd.serviceNpcGuid=npcGuid;return command(cmd);
}

bool LocalRealm::listAuction(uint32_t itemId, uint16_t count) {
    return command({LocalAction::ListAuction, count, itemId});
}

// --- Instances, merchants, repair and trainers -------------------------------
//
// The lookups below are drawing aids: they answer "what is in front of me and
// what does it sell" so a panel can be built. None of them is authority. Every
// purchase, sale and lesson goes through command() to LocalRealm::Impl::
// runCommand and from there into the ruleset, where the NPC is found again on
// the authority - which is what stops a guest buying from a merchant it drew
// for itself.
bool LocalRealm::setClientMaps(std::vector<LocalMapDefinition> maps) {
    // Client configuration is retained by the realm startup pipeline.
    return impl_->gameplay.setClientMaps(std::move(maps), impl_->error);
}
bool LocalRealm::setWsgSpellMetadata(const std::array<LocalWsgSpellMetadata,5>& rows) {
    auto& p=*impl_;
    if(p.state!=LocalRealmState::Stopped&&p.state!=LocalRealmState::Browsing&&p.state!=LocalRealmState::Error) {
        p.error="WSG metadata cannot change while a realm is active";return false;
    }
    return p.gameplay.setWsgSpellMetadata(rows,p.error);
}
bool LocalRealm::setArenaAllowedEnchantments(const std::vector<uint32_t>& rows) {
    auto& p=*impl_;
    if(p.state!=LocalRealmState::Stopped&&p.state!=LocalRealmState::Browsing&&p.state!=LocalRealmState::Error) {
        p.error="Arena enchant metadata cannot change while a realm is active";return false;
    }
    return p.gameplay.setArenaAllowedEnchantments(rows,p.error);
}
const std::array<LocalWsgSpellMetadata,5>& LocalRealm::wsgSpellMetadata() const {return impl_->gameplay.wsgSpellMetadata();}
const std::vector<LocalMapDefinition>& LocalRealm::clientMaps() const { return impl_->gameplay.clientMaps(); }
bool LocalRealm::setGameObjectDisplayBounds(std::vector<LocalGameObjectDisplayBounds> rows) {
    auto& p=*impl_;
    if(p.state!=LocalRealmState::Stopped&&p.state!=LocalRealmState::Browsing&&p.state!=LocalRealmState::Error) {
        p.error="Cannot change gameobject display geometry during an active session";return false;
    }
    return p.gameplay.setGameObjectDisplayBounds(std::move(rows),p.error);
}
bool LocalRealm::setBattlegroundContent(std::vector<LocalBgProfile> profiles,
                                      std::vector<LocalBgBattlemaster> bindings) {
    auto& p = *impl_;
    const auto reject = [&](const char* reason) { p.error = reason; return false; };
    if (p.state != LocalRealmState::Stopped || bindings.empty() || bindings.size() > 2048)
        return reject("Battleground content must be installed before start");
    LocalBattlegroundDirector staged;
    if (!staged.install(std::move(profiles), p.error)) return false;
    for (const auto& profile : staged.profiles()) {
        if(!profile.pool.empty())continue; // Every concrete referenced venue was validated transactionally.
        const auto* map = p.gameplay.clientMap(profile.map);
        if (!map || map->instanceType != (profile.arena ? 4u : 3u))
            return reject("Battleground profile lacks the matching original Map.dbc type");
    }
    std::sort(bindings.begin(), bindings.end(), [](const auto& a, const auto& b) {
        return a.entry != b.entry ? a.entry < b.entry : a.profile < b.profile;
    });
    for (size_t i = 0; i < bindings.size(); ++i) {
        const auto& b = bindings[i];
        if (!b.entry || !b.profile || (i && b.entry == bindings[i-1].entry && b.profile == bindings[i-1].profile) ||
            !std::any_of(staged.profiles().begin(), staged.profiles().end(), [&](const auto& d) { return d.id == b.profile; }))
            return reject("Invalid battlemaster entry/profile binding");
    }
    if(!staged.restoreNextMatchId(p.arenaMatchSequence))return reject("Cannot restore durable Arena match sequence");
    p.battlegroundDirector = std::move(staged); p.battlemasters = std::move(bindings);
    p.localBattleground = {}; p.battlegroundTick = p.battlegroundSequence = 0;
    p.arenaScoreIdentities.clear();p.localArenaScore={};p.arenaScoreTick=p.arenaScoreSequence=0;p.arenaScorePages.reset();
    p.clearWsgTracking();
    p.clearAbTracking();
    p.clearBgSpiritTracking();
    p.error.clear(); return true;
}
bool LocalRealm::joinBattleground(uint64_t npc, uint32_t profile, bool asGroup, uint8_t arenaSize, bool rated) {
    LocalRealmCommand cmd{LocalAction::BattlegroundJoin}; cmd.id = profile; cmd.serviceNpcGuid = npc;
    cmd.bid = arenaSize; cmd.buyout = rated ? 1 : 0; cmd.durationMinutes = asGroup ? 1 : 0;
    return command(cmd);
}
bool LocalRealm::leaveBattlegroundQueue(uint64_t expectedTicket) {
    return command({LocalAction::BattlegroundQueueLeave, expectedTicket});
}
bool LocalRealm::answerBattleground(uint64_t expectedMatch, bool accept) {
    return command({LocalAction::BattlegroundAnswer, expectedMatch, accept ? 1u : 0u});
}
const LocalBgOwnerView& LocalRealm::battlegroundView() const { return impl_->localBattleground; }
LocalArenaScoreView LocalRealm::arenaScoreView() const {
    const auto& p=*impl_;
    if(p.authoritative())return p.arenaScoreViewFor(p.self.guid);
    if(p.state!=LocalRealmState::Connected||!localArenaScoreCurrent(p.localArenaScore,p.localBattleground,
        p.self.guid,p.self.mapId,p.self.instanceId,p.self.positionRevision,p.worldLoading))return {};
    return p.localArenaScore;
}
bool LocalRealm::queryBattlegroundSpiritHealer(uint64_t guide) { return impl_->requestBgSpirit(guide,false); }
LocalWsgView LocalRealm::battlegroundObjectiveView() const {
    const auto& p=*impl_;
    if(p.authoritative())return p.wsgViewFor(p.self.guid);
    if(p.state!=LocalRealmState::Connected||p.wsgLastReceived<0||p.now-p.wsgLastReceived>5||
       !localWsgCurrent(p.localWsg,p.localBattleground,p.self.guid,p.self.mapId,p.self.instanceId,p.self.positionRevision,p.worldLoading,p.self.phaseMask))return {};
    return p.localWsg;
}
LocalSaView LocalRealm::strandOfTheAncientsView() const { // 4.944
    const auto& p=*impl_;
    if(p.authoritative())return p.strandOfTheAncientsViewFor(p.self.guid);
    if(p.state!=LocalRealmState::Connected||p.saLastReceived<0||p.now-p.saLastReceived>5||
       !localSaCurrent(p.localSa,p.localBattleground,p.self.guid,p.self.mapId,p.self.instanceId,
            p.self.positionRevision,p.worldLoading))return {};
    return p.localSa;
}
LocalIcView LocalRealm::isleOfConquestView() const { // 4.950
    const auto& p=*impl_;
    if(p.authoritative())return p.isleOfConquestViewFor(p.self.guid);
    if(p.state!=LocalRealmState::Connected||p.icLastReceived<0||p.now-p.icLastReceived>5||
       !localIcCurrent(p.localIc,p.localBattleground,p.self.guid,p.self.mapId,p.self.instanceId,
            p.self.positionRevision,p.worldLoading))return {};
    return p.localIc;
}
LocalAvView LocalRealm::alteracValleyView() const { // 4.910
    const auto& p=*impl_;
    if(p.authoritative())return p.alteracValleyViewFor(p.self.guid);
    if(p.state!=LocalRealmState::Connected||p.avLastReceived<0||p.now-p.avLastReceived>5||
       !localAvCurrent(p.localAv,p.localBattleground,p.self.guid,p.self.mapId,p.self.instanceId,
            p.self.positionRevision,p.worldLoading))return {};
    return p.localAv;
}
LocalEyView LocalRealm::eyeOfTheStormView() const { // 4.904
    const auto& p=*impl_;
    if(p.authoritative())return p.eyeOfTheStormViewFor(p.self.guid);
    if(p.state!=LocalRealmState::Connected||p.eyLastReceived<0||p.now-p.eyLastReceived>5||
       !localEyCurrent(p.localEy,p.localBattleground,p.self.guid,p.self.mapId,p.self.instanceId,
            p.self.positionRevision,p.worldLoading))return {};
    return p.localEy;
}
LocalAbView LocalRealm::arathiBasinView() const {
    const auto& p=*impl_;
    if(p.authoritative())return p.arathiBasinViewFor(p.self.guid);
    if(p.state!=LocalRealmState::Connected||p.abLastReceived<0||p.now-p.abLastReceived>5||
       !localAbCurrent(p.localAb,p.localBattleground,p.self.guid,p.self.mapId,p.self.instanceId,
            p.self.positionRevision,p.worldLoading))return {};
    return p.localAb;
}
bool LocalRealm::queueBattlegroundSpiritHeal(uint64_t guide) { return impl_->requestBgSpirit(guide,true); }
LocalBgSpiritView LocalRealm::battlegroundSpiritView() const {
    const auto& p=*impl_;
    if(p.authoritative())return p.bgSpiritViewFor(p.self.guid);
    // A lost terminal clear or stalled authority must not leave a permanent
    // queued/countdown claim. No local revival is inferred from this timeout.
    if(p.state!=LocalRealmState::Connected||p.bgSpiritLastReceived<0||p.now-p.bgSpiritLastReceived>5||
       !localBgSpiritCurrent(p.localBgSpirit,p.localBattleground,
       p.self.guid,p.self.mapId,p.self.instanceId,p.self.positionRevision,p.worldLoading,p.self.dead,p.self.ghost))return {};
    return p.localBgSpirit;
}
const std::vector<LocalBgProfile>& LocalRealm::battlegroundProfiles() const { return impl_->battlegroundDirector.profiles(); }
std::vector<uint32_t> LocalRealm::battlegroundProfilesForNpc(uint64_t guid) const {
    std::vector<uint32_t> result;
    const auto& p = *impl_;
    if (!ready() || !guid || p.self.dead || p.worldLoading) return result;
    const auto found = std::find_if(p.gameplay.npcs().begin(),p.gameplay.npcs().end(),
        [&](const auto& n) { return n.guid == guid; });
    if (found==p.gameplay.npcs().end() || !found->battlemaster ||
        !localNpcInTalkRange(p.self,*found) || !p.gameplay.npcVisibleTo(p.self,*found)) return result;
    if (p.state!=LocalRealmState::Connected &&
        !p.gameplay.serviceNpc(p.self,kLocalNpcFlagBattlemaster,guid)) return result;
    for (const auto& binding : p.battlemasters) if (binding.entry==found->entry)
        result.push_back(binding.profile);
    return result;
}
const LocalMapDefinition* LocalRealm::clientMap(uint32_t mapId) const {
    return impl_->gameplay.clientMap(mapId);
}
const std::vector<LocalInstanceState>& LocalRealm::instances() const {
    return impl_->gameplay.instances();
}
std::vector<LocalInstanceLockView> LocalRealm::instanceLocks() const {
    if(!impl_->authoritative())return impl_->self.lockViews;
    return localInstanceLockViews(impl_->gameplay.instances(),impl_->self.guid);
}
bool LocalRealm::setSkillLines(const std::vector<LocalSkillLine>& lines) {
    return impl_->gameplay.setSkillLines(lines, impl_->error);
}
const std::vector<LocalSkillLine>& LocalRealm::skillLines() const {
    return impl_->gameplay.skillLines();
}
const LocalRealmNpc* LocalRealm::nearbyBanker(uint64_t npcGuid) const {
    return ready() ? impl_->gameplay.serviceNpc(impl_->self, kLocalNpcFlagBanker, npcGuid) : nullptr;
}
const LocalRealmNpc* LocalRealm::nearbyVendor(uint64_t npcGuid) const {
    return ready() ? impl_->gameplay.serviceNpc(impl_->self, kLocalNpcFlagAnyVendor, npcGuid) : nullptr;
}
const LocalRealmNpc* LocalRealm::nearbyRepairer(uint64_t npcGuid) const {
    return ready() ? impl_->gameplay.serviceNpc(impl_->self, kLocalNpcFlagRepair, npcGuid) : nullptr;
}
const LocalRealmNpc* LocalRealm::nearbyClassTrainer() const {
    return ready() ? impl_->gameplay.serviceNpc(impl_->self, kLocalNpcFlagTrainerClass) : nullptr;
}
const LocalRealmNpc* LocalRealm::nearbyProfessionTrainer() const {
    return ready() ? impl_->gameplay.serviceNpc(impl_->self, kLocalNpcFlagTrainerProfession) : nullptr;
}
const LocalRealmNpc* LocalRealm::nearbyInnkeeper() const {
    return ready() ? impl_->gameplay.serviceNpc(impl_->self, kLocalNpcFlagInnkeeper) : nullptr;
}
std::vector<uint32_t> LocalRealm::vendorStock(uint64_t npcGuid) const {
    if (impl_->state == LocalRealmState::Connected) {
        std::vector<uint32_t> rows;
        const auto* npc = nearbyVendor(npcGuid);
        if (npc && npc->guid == impl_->merchantGuid && !impl_->self.dead && !impl_->self.flight.active)
            for (const auto& row : impl_->remoteMerchant) rows.push_back(row.itemId);
        return rows;
    }
    return ready() ? impl_->gameplay.vendorStock(impl_->self, npcGuid) : std::vector<uint32_t>{};
}
int32_t LocalRealm::vendorRemaining(uint32_t itemId, uint64_t npcGuid) const {
    if (impl_->state == LocalRealmState::Connected) {
        const auto* npc = nearbyVendor(npcGuid);
        if (npc && npc->guid == impl_->merchantGuid && !impl_->self.dead && !impl_->self.flight.active)
            for (const auto& row : impl_->remoteMerchant) if (row.itemId == itemId) return row.remaining;
        return 0;
    }
    return ready() ? impl_->gameplay.vendorRemaining(impl_->self, itemId, npcGuid) : 0;
}
void LocalRealm::refreshMerchant(uint64_t npcGuid) {
    auto& p = *impl_; if (p.state != LocalRealmState::Connected) return;
    const bool changed = p.merchantGuid != npcGuid || !p.merchantRequest;
    if (!changed && p.lastMerchantRequestSend >= 0 && p.now - p.lastMerchantRequestSend < 1.0) return;
    if (changed) {
        p.merchantGuid = npcGuid; if (!++p.merchantRequest) ++p.merchantRequest;
        p.remoteMerchant.clear(); p.remoteBuyback.clear(); p.collectingMerchant = 0;
        p.merchantReceived.fill(false); for (auto& rows : p.merchantChunks) rows.clear();
    }
    Writer w; w.u32(p.merchantRequest); w.u64(npcGuid); p.send(Message::MerchantQuery, p.session, w, p.host);
    p.lastMerchantRequestSend = p.now;
}
std::vector<LocalMerchantBuyback> LocalRealm::vendorBuyback(uint64_t npcGuid) const {
    if (!ready() || impl_->self.dead || impl_->self.flight.active) return {};
    const auto* npc = nearbyVendor(npcGuid); if (!npc) return {};
    if (impl_->state == LocalRealmState::Connected)
        return npc->guid == impl_->merchantGuid ? impl_->remoteBuyback : std::vector<LocalMerchantBuyback>{};
    return impl_->self.buyback;
}
bool LocalRealm::buybackItem(uint32_t entryId, uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::BuybackItem, 0, entryId}; cmd.serviceNpcGuid = npcGuid; return command(cmd);
}
uint32_t LocalRealm::vendorBuyPrice(uint32_t itemId, uint16_t count) const {
    const auto* item = content().item(itemId);
    if (!item) return 0;
    uint8_t rank = 0;
    if (ready()) {
        if (const auto* vendor = nearbyVendor()) {
            if (const auto* npc = content().npc(vendor->entry)) {
                const auto& factions = impl_->gameplay.factionTemplates();
                const auto it = std::lower_bound(factions.begin(), factions.end(), npc->faction,
                    [](const LocalFactionTemplate& row, uint32_t id) { return row.id < id; });
                if (it != factions.end() && it->id == npc->faction && it->faction)
                    rank = localReputationRank(impl_->self, it->faction);
            }
        }
    }
    return uint32_t(std::min<uint64_t>(localVendorDiscountedBuyTotal(*item, count, rank), 1000000000ULL));
}
uint32_t LocalRealm::vendorSellPrice(uint32_t itemId, uint16_t count) const {
    const auto* item = content().item(itemId);
    return item ? localVendorSellPrice(*item, count) : 0;
}
std::vector<uint32_t> LocalRealm::trainableSpells(uint64_t npcGuid) const {
    return ready() ? impl_->gameplay.trainableSpells(impl_->self,npcGuid) : std::vector<uint32_t>{};
}
uint32_t LocalRealm::flightCost(uint64_t npcGuid,uint32_t routeCost) const {
    return ready() ? impl_->gameplay.flightCost(impl_->self,npcGuid,routeCost) : routeCost;
}
std::vector<LocalGameplay::TrainerSpellOffer> LocalRealm::trainerSpellOffers(uint64_t npcGuid) const {
    return ready() ? impl_->gameplay.trainerSpellOffers(impl_->self,npcGuid) : std::vector<LocalGameplay::TrainerSpellOffer>{};
}
std::vector<LocalGameplay::TrainerRecipeOffer> LocalRealm::trainerRecipeOffers(uint64_t npcGuid) const {
    return ready() ? impl_->gameplay.trainerRecipeOffers(impl_->self,npcGuid) : std::vector<LocalGameplay::TrainerRecipeOffer>{};
}
std::optional<LocalGameplay::TrainerRankOffer> LocalRealm::trainerRankOffer(uint64_t npcGuid, uint32_t skill) const {
    return ready() ? impl_->gameplay.trainerRankOffer(impl_->self,npcGuid,skill) : std::nullopt;
}
bool LocalRealm::sellToVendor(uint32_t itemId, uint16_t count, uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::SellToVendor, count, itemId}; cmd.serviceNpcGuid = npcGuid;
    return command(cmd);
}
bool LocalRealm::buyFromVendor(uint32_t itemId, uint16_t count, uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::BuyFromVendor, count, itemId}; cmd.serviceNpcGuid = npcGuid;
    return command(cmd);
}
bool LocalRealm::buyBankSlot(uint64_t banker) { LocalRealmCommand cmd{LocalAction::BuyBankSlot}; cmd.serviceNpcGuid = banker; return command(cmd); } // 4.1006
bool LocalRealm::equipBankBag(uint32_t cell, uint32_t slot, uint64_t banker) { LocalRealmCommand cmd{LocalAction::EquipBankBag, 0, cell, slot}; cmd.serviceNpcGuid = banker; return command(cmd); }
bool LocalRealm::unequipBankBag(uint32_t slot, uint32_t cell, uint64_t banker) { LocalRealmCommand cmd{LocalAction::UnequipBankBag, 0, slot, cell}; cmd.serviceNpcGuid = banker; return command(cmd); }
bool LocalRealm::pushQuest(uint32_t quest) { return command({LocalAction::QuestPush, 0, quest}); } // 4.1005
bool LocalRealm::answerQuestShare(uint32_t quest, bool accept) { return command({LocalAction::QuestShareAnswer, 0, quest, accept ? 1u : 0u}); }
bool LocalRealm::requestLogout() { return command({LocalAction::LogoutRequest}); } // P20 CMSG_LOGOUT_REQUEST
bool LocalRealm::cancelLogout() { return command({LocalAction::LogoutCancel}); } // P20 CMSG_LOGOUT_CANCEL
bool LocalRealm::equipBag(uint32_t cell, uint32_t bagSlot) { return command({LocalAction::EquipBag, 0, cell, bagSlot}); } // 4.1004
bool LocalRealm::unequipBag(uint32_t bagSlot, uint32_t cell) { return command({LocalAction::UnequipBag, 0, bagSlot, cell}); }
bool LocalRealm::repairEquipment(uint64_t npcGuid, uint32_t which) {
    LocalRealmCommand cmd{LocalAction::RepairEquipment, 0, which}; cmd.serviceNpcGuid = npcGuid; // 4.976 which item
    return command(cmd);
}
bool LocalRealm::learnTalent(uint32_t id,uint32_t rank){return command({LocalAction::LearnTalent,0,id,rank});}
bool LocalRealm::learnPetTalent(uint64_t pet,uint32_t id,uint32_t rank){return command({LocalAction::LearnPetTalent,pet,id,rank});}
bool LocalRealm::resetTalents(){return command({LocalAction::ResetTalents});}
bool LocalRealm::reportPvpAfk(uint64_t guid){LocalRealmCommand cmd{LocalAction::ReportPvpAfk,guid};return command(cmd);} // 4.1028
bool LocalRealm::cancelTempEnchant(uint8_t hand){return command({LocalAction::CancelTempEnchant,0,hand});} // 4.1024
bool LocalRealm::abandonPet(uint64_t pet){return command({LocalAction::PetAbandon,pet,0});} // 4.1037
bool LocalRealm::stablePet(uint64_t master){return command({LocalAction::StablePet,master,0});} // 4.1037
bool LocalRealm::unstablePet(uint64_t master,uint32_t petNumber){return command({LocalAction::UnstablePet,master,petNumber});} // 4.1037
bool LocalRealm::setAppearanceHidden(uint8_t hidden){return command({LocalAction::ShowAppearance,0,uint32_t(hidden&3)});} // 4.1040
bool LocalRealm::setOptOutOfLoot(bool pass){return command({LocalAction::OptOutOfLoot,0,pass?1u:0u});} // 4.1041
bool LocalRealm::setInstanceExtended(uint32_t mapId,bool extend,uint8_t difficulty){return command({LocalAction::InstanceExtend,difficulty,mapId,extend?1u:0u});} // 4.1042; P16 target: the difficulty
bool LocalRealm::respondInstanceLock(bool accept){return command({LocalAction::InstanceLockResponse,0,0,accept?1u:0u});} // 4.1043
bool LocalRealm::setDungeonDifficulty(uint8_t difficulty){return command({LocalAction::SetDungeonDifficulty,0,uint32_t(difficulty)});} // 4.1047
bool LocalRealm::setRaidDifficulty(uint8_t difficulty){return command({LocalAction::SetDungeonDifficulty,0,uint32_t(difficulty),1u});} // 4.1051
bool LocalRealm::renamePet(uint64_t pet,const std::string& name){LocalRealmCommand cmd{LocalAction::PetRename,pet};cmd.guildText=name;return command(cmd);} // 4.1020
bool LocalRealm::learnSpell(uint32_t spellId,uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::LearnSpell,0,spellId};cmd.serviceNpcGuid=npcGuid;return command(cmd);
}
bool LocalRealm::trainRiding(uint16_t rank,uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::TrainRiding,0,rank};cmd.serviceNpcGuid=npcGuid;return command(cmd);
}
bool LocalRealm::discoverTaxi(uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::DiscoverTaxi};cmd.serviceNpcGuid=npcGuid;return command(cmd);
}
bool LocalRealm::depositBankItem(uint32_t itemId,uint16_t count,uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::BankDeposit,count,itemId};cmd.serviceNpcGuid=npcGuid;return command(cmd);
}
bool LocalRealm::depositBankFromSlot(uint32_t bagSlot,uint16_t count,LocalItemStack expectedSource,uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::BankDepositFromSlot,count,bagSlot};
    cmd.bid=expectedSource.itemId;cmd.buyout=expectedSource.count;cmd.serviceNpcGuid=npcGuid;return command(cmd);
}
bool LocalRealm::destroyBackpackItem(uint32_t cell,uint16_t count,LocalItemStack expected) {
    LocalRealmCommand cmd{LocalAction::DestroyItem,count,cell};cmd.bid=expected.itemId;cmd.buyout=expected.count;return command(cmd); // 4.976
}
bool LocalRealm::moveBackpackItem(uint32_t source,uint32_t destination,uint16_t count,LocalItemStack expectedSource,LocalItemStack expectedDestination,uint64_t banker,bool fromBank){
    LocalRealmCommand cmd{fromBank?LocalAction::BankWithdrawSlot:LocalAction::BackpackMove,count,source};
    cmd.buyout=destination;cmd.bid=expectedSource.itemId;cmd.durationMinutes=expectedDestination.itemId;
    cmd.bankSourceCount=expectedSource.count;cmd.bankDestinationCount=expectedDestination.count;cmd.serviceNpcGuid=banker;return command(cmd);
}
bool LocalRealm::depositBankSlot(uint32_t bagSlot,uint32_t bankSlot,uint16_t count,
        LocalItemStack expectedSource,LocalItemStack expectedDestination,uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::BankDepositSlot,count,bagSlot};
    cmd.buyout=bankSlot;cmd.bid=expectedSource.itemId;cmd.durationMinutes=expectedDestination.itemId;
    cmd.bankSourceCount=expectedSource.count;cmd.bankDestinationCount=expectedDestination.count;
    cmd.serviceNpcGuid=npcGuid;return command(cmd);
}
bool LocalRealm::withdrawBankItem(uint32_t slot,uint16_t count,uint32_t expectedItem,uint64_t npcGuid,uint16_t expectedCount) {
    LocalRealmCommand cmd{LocalAction::BankWithdraw,count,slot};cmd.bid=expectedItem;cmd.buyout=expectedCount;cmd.serviceNpcGuid=npcGuid;return command(cmd);
}
bool LocalRealm::moveBankItem(uint32_t sourceSlot,uint32_t destinationSlot,uint16_t count,
        LocalItemStack expectedSource,LocalItemStack expectedDestination,uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::BankMove,count,sourceSlot};
    cmd.buyout=destinationSlot;cmd.bid=expectedSource.itemId;cmd.durationMinutes=expectedDestination.itemId;
    cmd.bankSourceCount=expectedSource.count;cmd.bankDestinationCount=expectedDestination.count;
    cmd.serviceNpcGuid=npcGuid;return command(cmd);
}
bool LocalRealm::craftRecipe(uint32_t recipeId,uint32_t count) {return command({LocalAction::CraftItem,count,recipeId});}
bool LocalRealm::craftEnchant(uint32_t recipeId,uint32_t slot) {LocalRealmCommand cmd{LocalAction::CraftItem,1,recipeId};cmd.bid=slot;return command(cmd);} // 4.983 slot 1-19
bool LocalRealm::castFishing(uint32_t spellId,float x,float y,float z){LocalRealmCommand cmd{LocalAction::FishCast,0,spellId};cmd.destX=x;cmd.destY=y;cmd.destZ=z;cmd.hasDest=true;return command(cmd);} // 4.869
bool LocalRealm::salvageItem(uint32_t spellId,uint32_t itemId){LocalRealmCommand cmd{LocalAction::SalvageItem,0,itemId,spellId==kLocalDisenchantSpell?0u:spellId==kLocalProspectingSpell?1u:2u};return command(cmd);} // 4.868
bool LocalRealm::unlearnProfession(uint32_t skillId) {return command({LocalAction::UnlearnProfession,0,skillId});}
bool LocalRealm::learnRecipe(uint32_t recipeId,uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::LearnRecipe,0,recipeId};cmd.serviceNpcGuid=npcGuid;return command(cmd);
}
bool LocalRealm::learnProfession(uint32_t skillId,uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::LearnProfession,0,skillId};cmd.serviceNpcGuid=npcGuid;return command(cmd);
}
bool LocalRealm::trainProfessionRank(uint32_t skillId,uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::TrainProfessionRank,0,skillId};cmd.serviceNpcGuid=npcGuid;return command(cmd);
}
bool LocalRealm::setHome(uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::SetHome,0,0};cmd.serviceNpcGuid=npcGuid;return command(cmd);
}
bool LocalRealm::returnHome() { return command({LocalAction::ReturnHome, 0, 0}); }
bool LocalRealm::hearthAndResurrect() { return command({LocalAction::HearthAndResurrect, 0, 0}); } // 4.1665

bool LocalRealm::takeFlight(uint32_t destinationNode) {
    return command({LocalAction::TakeFlight, 0, destinationNode});
}

bool LocalRealm::boardTransport(uint32_t transportEntry) {
    return command({LocalAction::BoardTransport, 0, transportEntry});
}

bool LocalRealm::leaveTransport() {
    return command({LocalAction::LeaveTransport, 0, 0});
}
const std::vector<LocalRealmNpc>& LocalRealm::npcs() const {
    return impl_->authoritative() ? impl_->npcView : impl_->gameplay.npcs();
}
const std::vector<LocalRealmPet>& LocalRealm::pets() const {
    return impl_->authoritative() ? impl_->petView : impl_->gameplay.pets();
}
const LocalWorldContent& LocalRealm::content() const { return impl_->gameplay.content(); }
uint8_t LocalRealm::auctionHouseFor(uint64_t npcGuid) const {
    for (const auto& npc : npcs()) if (npc.guid == npcGuid) return impl_->gameplay.auctionHouseFor(npc);
    return kLocalAuctionHouseNeutral;
}
const std::string& LocalRealm::actionStatus() const { return impl_->actionStatus; }
uint64_t LocalRealm::actionStatusRevision() const { return impl_->actionStatusRevision; }
bool LocalRealm::save() { return impl_->saveRealm(); }
void LocalRealm::stop() {
    if (!impl_) return;
    auto& p = *impl_;
    if (p.authoritative()) p.saveRealm();
    p.sendDeparture();
    if(p.socket!=INVALID_SOCK){net::closeSocket(p.socket);p.socket=INVALID_SOCK;}
    p.partyDirector=LocalPartyDirector{};p.commitParty({});p.gameplay.setPartyMembership({});
    p.clearBattlegrounds();p.clearLfg();p.clearCalendar();p.clearTickets();
    p.clearSocial();p.clearChat();p.clearMail();p.pendingCommands.clear();p.pendingProgress.reset();p.collectingProgress=0;p.progressReceived.fill(false);p.lobbyPending=false;p.worldLoading=false;
    p.clearStableTracking();
    p.remoteAuctions.clear();p.auctionSequence=0;p.collectingAuctions=0;p.auctionParts=0;
    p.auctionReceived.fill(false);for(auto& page:p.auctionChunks)page.clear();
    p.petView.clear();p.petSequence=0;p.collectingPets=0;p.petParts=0;
    p.gameplay.setRemoteVehicleProjectiles({});p.projectileSequence=p.projectileTick=0;
    p.clearTransientObjectTracking();
    p.gameplay.setRemoteVehicleCasts({});p.vehicleCastSequence=p.vehicleCastTick=0;p.vehicleCastsReady=false;
    p.vehicleCastMap=p.vehicleCastInstance=p.vehicleCastPositionRevision=p.vehicleCastPhase=0;
    p.gameplay.setRemoteScriptDialogues({});p.dialogueSequence=p.dialogueTick=p.collectingDialogues=0;p.dialogueParts=p.dialogueTotal=0;p.dialoguesReady=false;
    p.dialogueMap=p.dialogueInstance=p.dialoguePositionRevision=0;p.dialogueReceived.fill(false);for(auto& page:p.dialogueChunks)page.clear();
    p.clearGameObjects();p.gameObjectSequence=p.gameObjectTick=0;
    p.clearWorldEvents();p.worldEventSequence=p.worldEventTick=0;p.worldEventMillisRemainder=0;
    p.petReceived.fill(false);for(auto& page:p.petChunks)page.clear();
    p.session=p.joinNonce=0;
    clearLocalCombo(p.self);p.self.meleeViews={};p.self.meleeSerial=0;
    for(auto& record:p.saved){clearLocalCombo(record.player);record.player.meleeViews={};record.player.meleeSerial=0;}
    p.state = LocalRealmState::Stopped; p.status = "Local realm stopped";
    p.players.clear(); p.publicCharacterAuras.clear(); p.peers.clear();
}
size_t LocalRealm::playerLimit() const { return impl_->playerLimit; }
float LocalRealm::worldTimeHours() const { return impl_->dayClock.hours(impl_->now); }
LocalRealmState LocalRealm::state() const { return impl_->state; }
bool LocalRealm::ready() const { return impl_->authoritative() || impl_->state == LocalRealmState::Connected; }
bool LocalRealm::isHost() const { return impl_->state == LocalRealmState::Hosting; }
bool LocalRealm::combatActive(const LocalRealmPlayer& player) const {
    if(!ready()||player.dead||player.ghost||!player.health)return false;
    return impl_->authoritative()?impl_->gameplay.combatActive(player):player.authorityInCombat;
}
bool LocalRealm::setHumanRatingRatios(std::vector<LocalHumanRatingRatio> rows) {
    if(ready()){impl_->error="Human rating configuration is fixed before realm start";return false;}
    return impl_->gameplay.setHumanRatingRatios(std::move(rows),impl_->error);
}
std::optional<float> LocalRealm::humanResilienceBonus(const LocalRealmPlayer& player,unsigned school) const {
    return impl_->gameplay.humanResilienceBonus(player,school);
}
const LocalRealmPlayer* LocalRealm::localPlayer() const { return ready() ? &impl_->self : nullptr; }
const std::vector<LocalRealmPlayer>& LocalRealm::players() const { return impl_->players; }
const std::string& LocalRealm::error() const { return impl_->error; }
const std::string& LocalRealm::status() const { return impl_->status; }
uint16_t LocalRealm::port() const { return impl_->port; }

} // namespace wowee::game

namespace wowee::game {
bool LocalRealm::listAuction(uint32_t itemId, uint16_t count, uint32_t bid, uint32_t buyout, uint32_t minutes) {
    return command({LocalAction::ListAuction, count, itemId, bid, buyout, minutes});
}
bool LocalRealm::listAuctionStacks(uint32_t itemId, uint16_t count, uint16_t stacks,
        uint32_t bid, uint32_t buyout, uint32_t minutes, uint64_t npcGuid) {
    LocalRealmCommand cmd{LocalAction::ListAuction,count,itemId,bid,buyout,minutes};
    cmd.serviceNpcGuid=npcGuid;
    cmd.auctionCount=stacks;
    return command(cmd);
}
bool LocalRealm::cancelAuction(uint32_t id, uint64_t npcGuid) {LocalRealmCommand cmd{LocalAction::CancelAuction,0,id};cmd.serviceNpcGuid=npcGuid;return command(cmd);}
std::vector<LocalMail> LocalRealm::inbox() const {
    if(!ready())return {};if(impl_->state==LocalRealmState::Connected)return impl_->remoteMail;
    const auto now=uint32_t(std::time(nullptr));
    std::vector<LocalMail> rows;for(const auto& m:impl_->mailbox.messages)if(m.recipient==impl_->self.guid&&m.delivered(now))rows.push_back(m);return rows;
}
uint64_t LocalRealm::mailRevision()const{return impl_->mailRevision;}
uint64_t LocalRealm::mailResultRevision()const{return impl_->mailResultRevision;}
bool LocalRealm::mailResultSuccess()const{return impl_->mailResultSuccess;}
bool LocalRealm::mailAccess(uint64_t service)const {
    if(!ready())return false;
    if(impl_->state!=LocalRealmState::Connected)return impl_->mailReach(impl_->self,service);
    const auto& p=impl_->self;if(p.dead || p.flight.active || p.castingSpellId || p.transportEntry)return false;
    if(nearbyLocalMailbox(content(),p,service))return true;
    return false;
}
void LocalRealm::requestMail(uint64_t service){
    auto& p=*impl_;if(p.state!=LocalRealmState::Connected || !mailAccess(service) || (p.lastMailRequest>=0 && p.now-p.lastMailRequest<1))return;
    Writer w;w.u64(service);p.send(Message::MailQuery,p.session,w,p.host);p.lastMailRequest=p.now;
}
bool LocalRealm::sendMail(uint64_t service,const std::string& recipient,const std::string& subject,const std::string& body,uint32_t money,uint32_t cod,const std::vector<LocalTradeItem>& attachments){
    LocalRealmCommand cmd{LocalAction::MailSend};cmd.serviceNpcGuid=service;cmd.mailRecipient=recipient;cmd.mailSubject=subject;cmd.mailBody=body;cmd.bid=money;cmd.buyout=cod;cmd.mailAttachments=attachments;return command(cmd);
}
bool LocalRealm::mailAction(LocalAction action,uint64_t service,uint32_t id,uint32_t slot){
    if(action<LocalAction::MailTakeMoney || action>LocalAction::MailRead)return false;
    LocalRealmCommand cmd{action,slot,id};cmd.serviceNpcGuid=service;return command(cmd);
}
} // namespace wowee::game

namespace wowee::game {
std::vector<std::pair<uint32_t,uint32_t>> LocalRealm::outdoorWorldStates() const { // 4.927
    const auto& p=*impl_;
    if(p.authoritative())return p.gameplay.outdoorWorldStates(p.self.guid);
    if(p.state!=LocalRealmState::Connected||p.outdoorLastReceived<0||p.now-p.outdoorLastReceived>5)return {};
    return p.localOutdoor;
}
} // namespace wowee::game
