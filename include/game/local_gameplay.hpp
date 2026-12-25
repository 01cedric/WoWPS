#pragma once
#include "game/local_party.hpp"
#include "game/local_unit_movement.hpp" // P20 LAN267
#include "game/local_collision.hpp"
#include "game/local_ground_height.hpp"
#include "game/local_liquid.hpp"
#include "game/local_entry_recovery.hpp"
#include "game/local_map_area.hpp"
#include "game/local_gameobject_display_bounds.hpp"
#include "game/local_combat_events.hpp"
#include "game/local_combat_log_relay.hpp" // P20 LAN268
#include "game/local_pvp_score.hpp"
#include "game/local_runes.hpp"
#include "game/local_rune_conversion.hpp"
#include "game/local_equipment.hpp"
#include "game/local_travel.hpp"
#include "game/reputation_standing.hpp"
#include "game/local_quest_chain.hpp"
#include "game/local_smart_row_mask.hpp" // 4.1726
#include "game/local_script_actions.hpp"
#include "game/local_world_event.hpp"
#include "game/local_vehicle_effects.hpp"
#include "game/local_holiday.hpp"
#include "game/local_pet_stable.hpp"
#include "game/local_pet_spell_source_info.hpp"
#include "game/local_environment_rules.hpp" // 4.1546
#include "game/local_solo_balance.hpp"
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <random>
#include <functional>
#include <optional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace wowee::game {
// the timed character buffs an object script's INVOKER_CAST puts on its invoker (generate_npc_spell_profiles.py's
// GO_INVOKER_CHARACTER_AURAS): Invocation of the Wickerman (24705, the Wickerman Ember's gossip - MOD_XP_PCT 10 and
// MOD_REPUTATION_GAIN 10 at TARGET_UNIT_TARGET_ALLY, the invoker its own explicit target, 2 h).
inline constexpr uint32_t kLocalGoInvokerCharacterAuras[]={24705u};
inline constexpr bool localGoInvokerCharacterAura(uint32_t id){for(const auto a:kLocalGoInvokerCharacterAuras)if(a==id)return true;return false;}
// an object script's invoker reagent cast that sends an event (generate_npc_spell_profiles.py GO_INVOKER_EVENT_CASTS):
// the character pays the reagents (Spell::TakeReagents) and Map::ScriptsStart runs the triggered SEND_EVENT's event with
// it as the source - the Four Dragons' eggs (35 Apexis Shards: Obsidia, Rivendark, Furywing, Insidion).
struct LocalGoInvokerEventCast { uint32_t spell, reagent, count, event; };
inline constexpr LocalGoInvokerEventCast kLocalGoInvokerEventCasts[]={{41036u,32569u,35u,15005u},{41045u,32569u,35u,15004u},
    {41049u,32569u,35u,15003u},{41051u,32569u,35u,15002u},
    // or a reagent payment alone, an event of 0 (GO_INVOKER_REAGENT_CASTS: a lone DUMMY at the caster): the Fel Crystal
    // Prism's 35 Apexis Shards (40962).
    {40962u,32569u,35u,0u}};
inline constexpr const LocalGoInvokerEventCast* localGoInvokerEventCast(uint32_t spell){
    for(const auto& c:kLocalGoInvokerEventCasts)if(c.spell==spell)return &c;
    return nullptr;}
// an object script's invoker cast that does nothing (GO_INVOKER_FORCED_INERT): a FORCE_CAST of a reagent payment, whose
// forced copy is triggered and so free, its dummy unheard - the Fel Crystal Prism's 40958 (-> 40962).
inline constexpr uint32_t kLocalGoInvokerInertCasts[]={40958u};
inline constexpr bool localGoInvokerInertCast(uint32_t id){for(const auto a:kLocalGoInvokerInertCasts)if(a==id)return true;return false;}
// the character teleports an object script's INVOKER_CAST has its invoker cast at itself (generate_npc_spell_profiles.py's
// GO_INVOKER_CHARACTER_TELEPORTS): the Greater Moonlight Spell Focus's Holiday - Teleport: Moonglade (26448, TARGET_UNIT_TARGET_ANY:
// the invoker its own target) and the Lunar Teleports to the capitals (26450 / 26452 / 26453 / 26454 / 26455 / 26456).
inline constexpr uint32_t kLocalGoInvokerCharacterTeleports[]={26448u,26450u,26452u,26453u,26454u,26455u,26456u};
inline constexpr bool localGoInvokerCharacterTeleport(uint32_t id){for(const auto a:kLocalGoInvokerCharacterTeleports)if(a==id)return true;return false;}
// item teleports whose TELEPORT_UNITS is at TARGET_UNIT_TARGET_ANY, cast at the item's user (Drakuru's Last Wish 43059's
// 57553, 'Anywhere but here...'); kept in sync with generate_npc_spell_profiles.py ITEM_SELF_TARGET_TELEPORTS.
inline constexpr uint32_t kLocalItemSelfTeleports[]={57553u};
inline constexpr bool localItemSelfTeleport(uint32_t id){for(const auto a:kLocalItemSelfTeleports)if(a==id)return true;return false;}
/// P05 line of sight . Defined in game/local_line_of_sight.hpp, which the
/// authority's own translation unit includes; every other consumer of this
/// header only ever sees the pointer.
class LocalCollisionData;
class LocalWorldCatalog;
struct LocalHumanRatingRatio;
class LocalVendorInventory;
enum class LocalResourceType : uint8_t { Mana = 0, Rage = 1, Energy = 3, RunicPower = 6 };
struct LocalFactionTemplate {
    uint32_t id = 0, faction = 0, flags = 0, factionGroup = 0, friendGroup = 0, enemyGroup = 0;
    std::array<uint32_t, 4> enemies{}, friends{};
};
struct LocalFactionReputationBase {
    uint32_t factionId = 0;
    std::array<uint32_t,4> raceMasks{}, classMasks{};
    std::array<int32_t,4> base{};
    // Faction.dbc: the reputation flags of each base entry, the parent
    // team (m_parentFactionID), the spillover rates and the highest rank that
    // still takes incoming spillover; whether any Faction.dbc row names this
    // faction as its team (GetFactionTeamList).
    std::array<uint32_t,4> flags{};
    uint32_t parent = 0;
    float spilloverRateIn = 0.f, spilloverRateOut = 0.f;
    uint8_t spilloverMaxRankIn = 0;
    bool hasSubFactions = false;
};
inline int32_t localFactionBaseReputation(const LocalFactionReputationBase& row, uint8_t race, uint8_t classId, bool* matched = nullptr) {
    const uint32_t raceMask = race && race <= 32 ? (1u << (race - 1)) : 0;
    const uint32_t classMask = classId && classId <= 32 ? (1u << (classId - 1)) : 0;
    // ReputationMgr::GetBaseReputation: an entry of neither race nor class
    // mask matches nobody (3.35; before, it matched everyone).
    for (size_t i=0;i<4;++i) {
        if (((row.raceMasks[i] & raceMask) || (!row.raceMasks[i] && row.classMasks[i])) &&
            ((row.classMasks[i] & classMask) || !row.classMasks[i])) {
            if (matched) *matched = true;
            return row.base[i];
        }
    }
    if (matched) *matched = false;
    return 0;
}
struct LocalAreaTriggerVolume {
    uint32_t id = 0, mapId = 0;
    // Raw/server coordinates from AreaTrigger.dbc, not render-space coordinates.
    float x = 0, y = 0, z = 0, radius = 0;
    float boxLength = 0, boxWidth = 0, boxHeight = 0, boxYaw = 0;
};
/// One SkillLine.dbc row, as the local realm needs it. Category 9 is a
/// secondary skill and 11 a primary profession; nothing else is trainable here.
struct LocalSkillLine {
    uint32_t id = 0, category = 0;
    std::string name;
};
inline constexpr uint32_t kLocalSkillCategorySecondary = 9;
inline constexpr uint32_t kLocalSkillCategoryProfession = 11;
struct LocalRealmPortal {
    uint32_t id = 0, sourceMapId = 0, targetMapId = 0;
    std::string name;
    bool instanceMap = false;
    // Map.dbc InstanceType: 0 world, 1 party dungeon, 2 raid, 3 battleground,
    // 4 arena. Zero when the client has no row for the target map, in which
    // case instanceMap rests on the catalog alone as it always did.
    uint32_t instanceType = 0, maxPlayers = 0;
};
/// One row of the client's Map.dbc, as the local realm needs it. This is what
/// makes a dungeon or raid entrance usable on the client's own authority rather
/// than only when the world catalog happens to carry the map.
struct LocalMapDefinition {
    uint32_t id = 0, instanceType = 0, maxPlayers = 0, expansion = 0;
    std::string name;
    bool instance() const { return instanceType == 1 || instanceType == 2; }
};
// Host-owned, session-only PvP worlds. They share the dungeon allocator but
// never masquerade as permanent dungeon bindings in Save56.
struct LocalPvpMember {
    uint64_t guid=0;
    uint8_t team=0;
    bool departed=false; // Runtime lease; preserve original party seats and result identity.
    bool operator==(const LocalPvpMember&) const = default;
};
struct LocalPvpInstance {
    uint64_t match=0;
    uint32_t id=0,mapId=0;
    bool arena=false;
    std::vector<LocalPvpMember> members;
    std::vector<LocalPvpScoreRow> scores; // Host RAM only; preserves departed result rows.
};
struct LocalPvpLocation {
    uint32_t mapId=0,instanceId=0;
    float x=0,y=0,z=0,orientation=0;
};
// Host-only live BG query result. No client-supplied grave/team or Save56 data.
struct LocalBgResurrectionStatus {
    uint64_t match=0,guide=0;
    uint32_t map=0,instance=0,positionRevision=0,remainingMs=0;
    bool queued=false;
    bool operator==(const LocalBgResurrectionStatus&) const = default;
};
struct LocalInstanceState {
    uint32_t id = 0, mapId = 0;
    // 0: legacy shared; human GUID: solo private; high-bit key: a session
    // party's durable instance owner. This is not the transient party ID.
    uint64_t groupId = 0;
    // 2.96 (Save48) InstanceScript::GetCompletedEncounterMask: bit
    // DungeonEncounter.Bit of every encounter credited in this instance
    // (Map::UpdateEncounterState on a boss kill).
    uint32_t completedEncounters = 0;
    // 2.98 (Save50) InstanceScript::GetBossState by boss id (EncounterState;
    // missing entries are NOT_STARTED), at most localInstanceBossCount(mapId).
    std::vector<uint8_t> bossStates;
    // 3.00 (Save51) InstanceSave::GetResetTime: the local instance day (from
    // Instance.ResetTimeHour) of the map's global reset; 0 = none (a map
    // without a reset period, or not yet scheduled).
    uint32_t resetDay = 0;
    // 3.00 (Save51) the players permanently bound to this instance
    // (InstancePlayerBind::perm, InstanceMap::PermBindAllPlayers); a
    // permanent bind makes the save unresettable (InstanceSave::CanReset).
    std::vector<uint64_t> permanentPlayers;
    // 4.1042 (Save99) InstancePlayerBind::extended (CMSG_SET_SAVED_INSTANCE_EXTEND): the permanent binds that outlive
    // the next global reset (PlayerUnbindInstanceNotExtended), a subset of permanentPlayers.
    std::vector<uint64_t> extendedPlayers;
    uint8_t difficulty = 0; // 4.1047 (Save100) InstanceSave::GetDifficulty: 1 DUNGEON_DIFFICULTY_HEROIC
    // 3.01 (Save52) InstanceScript::SetData values of the tracked types
    // (localInstanceDataType): {type, value}, sorted by type.
    std::vector<std::pair<uint32_t, uint32_t>> data;
};
inline constexpr size_t kLocalMaxInstancePermanentBinds = 128;
/// 3.00 (Save51) Player::AddInstanceEnterTime: an instance a player entered
/// and the realm seconds until it stops counting against the hourly limit.
struct LocalInstanceEntryTime {
    uint64_t guid = 0;
    uint32_t instanceId = 0, remainingSeconds = 0;
    bool operator==(const LocalInstanceEntryTime&) const = default;
};
/// 2.96 (Save48) Map::SaveCreatureRespawnTime: a dead creature of an instance
/// and the seconds of active realm time until it may return.
inline constexpr uint32_t kLocalMaxInstanceRespawnSeconds = 7 * 86400;
struct LocalInstanceRespawnState {
    uint32_t instanceId = 0, spawnId = 0, remainingSeconds = 0;
    bool operator==(const LocalInstanceRespawnState&) const = default;
};

struct LocalItemInstanceState {
    // Concrete item-object state. These values intentionally mirror the
    // per-instance portion of ItemDef so a local-realm item can travel through
    // bank, mail, trade and auction escrow without being reconstructed from its
    // template and losing its roll/enchant/durability state.
    uint32_t instanceFlags = 0;
    uint32_t permanentEnchantId = 0;
    uint32_t temporaryEnchantId = 0;
    // Item::GetEnchantmentDuration of TEMP_ENCHANTMENT_SLOT for an
    // enchantment that keeps its own time (a rogue poison): the milliseconds
    // left, counted only while the item is worn (Player::UpdateEnchantTime);
    // zero for every other enchantment. Save69 and later.
    uint32_t temporaryEnchantRemainingMs = 0;
    // Item::GetSpellCharges spent on this item: the on-use spell's charges
    // it has used (a mana gem's three). Zero is full. Save70 and later.
    uint8_t spellChargesSpent = 0;
    // ITEM_FIELD_DURATION: the seconds an item of limited duration has left; zero until the authority
    // first sees the item (Item::Create's full duration). Save93, carried and banked stacks.
    uint32_t durationLeft = 0;
    std::array<uint32_t,3> socketEnchantIds{};
    uint32_t curDurability = 0, maxDurability = 0;
    int32_t randomPropertyId = 0;
    uint32_t suffixFactor = 0;
    bool soulbound = false;
    // an ITEM_FLAG_ITEM_PURCHASE_RECORD item bought with an ExtendedCost
    // (Item::SetPaidMoney/SetPaidExtendedCost/SetRefundRecipient): what it cost, the buyer
    // and the buyer's played time then (Item::IsRefundExpired: two hours). Save81, carried
    // and banked stacks only; a transfer leaves it behind and the item is no longer refundable.
    uint32_t refundMoney = 0, refundExtendedCost = 0, refundPlayedAt = 0;
    uint64_t refundRecipient = 0;
    // ITEM_FIELD_FLAG_BOP_TRADEABLE (Item::SetSoulboundTradeable): a looted single bind-on-pickup item the
    // other eligible looters may still be handed in a trade, for two hours of the owner's played time from
    // ITEM_FIELD_CREATE_PLAYED_TIME (Item::CheckSoulboundTradeExpire). Save87, carried stacks only.
    uint32_t bopTradePlayedAt = 0;
    std::vector<uint64_t> bopTradeAllowed;
    // P13 PRISMATIC_ENCHANTMENT_SLOT (Spell::EffectEnchantItemPrismatic: the Eternal Belt Buckle's 3729 - one more socket, the
    // item's first one without a colour). Save107, LAN271, with the item wherever it goes.
    uint32_t prismaticEnchantId = 0;
    // P13 a wrapped gift (WorldSession::HandleWrapItemOpcode): its character_gifts row - the item's own entry and ITEM_FIELD_FLAGS
    // before the wrapping - and ITEM_FIELD_GIFTCREATOR; the stack's itemId is the gift's (5043 ...), instanceFlags
    // ITEM_FIELD_FLAG_WRAPPED. Opening it (HandleOpenItemOpcode) gives both back. Save107, LAN271.
    uint32_t giftEntry = 0, giftFlags = 0;
    uint64_t giftCreator = 0;
    bool operator==(const LocalItemInstanceState&) const = default;
};
inline constexpr uint32_t kLocalBopTradeSeconds = 2 * 3600;
inline constexpr size_t kLocalBopTradeMaxLooters = 40;
inline bool localBopTradeable(const LocalItemInstanceState& i, uint64_t partner, uint32_t ownerPlayed) {
    return !i.bopTradeAllowed.empty() && ownerPlayed <= i.bopTradePlayedAt + kLocalBopTradeSeconds &&
           std::find(i.bopTradeAllowed.begin(), i.bopTradeAllowed.end(), partner) != i.bopTradeAllowed.end();
}
inline constexpr uint32_t kLocalItemFlagPurchaseRecord = 0x1000, kLocalItemRefundSeconds = 2 * 3600;
struct LocalItemStack {
    uint32_t itemId = 0;
    uint16_t count = 0;
    uint8_t bagSlot = 255;
    LocalItemInstanceState instance{};
    bool operator==(const LocalItemStack&) const = default;
};
inline constexpr size_t kLocalBankSlots = 28;
// Spell.dbc's PowerType -2 (POWER_HEALTH) as LocalSpellDefinition::resourceType.
inline constexpr uint8_t kLocalHealthPower = 254;
struct LocalMerchantBuyback {
    uint32_t id = 0, itemId = 0, price = 0;
    uint16_t count = 0;
    bool operator==(const LocalMerchantBuyback&) const = default;
};
inline constexpr size_t kLocalMaxBuyback = 12;
/// Depleted physical merchant offer. Restocking uses active simulation time;
/// offline time does not replenish stock. Only the partial interval is saved.
struct LocalVendorStockRecord {
    uint64_t npcGuid = 0;
    uint32_t entry = 0, itemId = 0, remaining = 0;
    uint64_t elapsedMs = 0;
    bool operator==(const LocalVendorStockRecord&) const = default;
};
/// A profession this character has learned. `skillId` is a SkillLine.dbc id,
/// `max` the rank cap a trainer has sold them, `current` the points earned
/// towards it. Points come from crafting; `progress` is the fraction of the
/// next point already earned, in thousandths - see localCraftSkillChance()
/// about why this realm accumulates the client's own skill-up chance rather
/// than rolling it.
inline constexpr size_t kLocalMaxStatAuras = 16;
/// 3.62 an indefinite character aura (SpellDuration -1: Aspect of the Hawk)
/// holds this remainingMs. It never counts down - Aura::Update leaves a
/// negative max duration alone - and is presented with no duration at all.
inline constexpr uint32_t kLocalIndefiniteStatAuraMs = 0xffffffffu;
// the Ensorcelled Choker's (38699) Scourge Disguise 51966: its endless aura ends through spell_scourge_disguise_instability
// (51971, urand(3 min, 5 min)) and Scourge Disguise Expiring 52010 (10 s) - carried as one timed aura of urand(190 s, 310 s).
inline constexpr uint32_t kLocalScourgeDisguiseItemSpell = 51966u;
/// P13 spell_item_draenic_pale_ale's SPELL_PINK_ELEKK (the drinker's 30 s mount).
inline constexpr uint32_t kLocalPinkElekkMountSpell = 49908u;
// P13 spell_item_reindeer_transformation's casts by the mounted speed rates (Unit::GetSpeedRate): flight >= 4.1 Flying Reindeer 44827
// (310 %), >= 3.8 44825 (280 %), >= 1.6 44824 (60 %), else run >= 2.0 Reindeer 25859 (100 %), else 25858 (60 %).
inline constexpr std::array<uint32_t,5> kLocalReindeerMounts{44827u,44825u,44824u,25859u,25858u};
// P13 spell_item_teach_language: Learn Gnomish Binary 50242 (TEAM_ALLIANCE) / Learn Goblin Binary 50246 (else).
inline constexpr uint32_t kLocalLearnGnomishBinarySpell = 50242u, kLocalLearnGoblinBinarySpell = 50246u;
// P13 spell_item_gnomish_universal_remote's urand(0, 2): Control Machine 8345, Mobility Malfunction 8346, Target Lock 8347.
inline constexpr std::array<uint32_t,3> kLocalUniversalRemoteSpells{8345u,8346u,8347u};
// the item scripts (LocalSpellDefinition::itemScript) and the spells each casts (localItemScriptChildren).
// spell_item_rocket_boots (51582): Rocket Boots Engaged 30452 (its PERIODIC_TRIGGER_SPELL Rocket Blast 39850, whose dummy's
// 20 % Rocket Boots Malfunction 51581).
inline constexpr uint8_t kLocalItemScriptRocketBoots = 1;
// spell_item_net_o_matic (13120): urand(0, 99) < 2 Net-o-Matic 16566 (the user's own 20 s root), < 4 13119 (the unit's root, the user's
// charge at it and her endless 13139 dummy), else 13099 (the unit's root) - each cast at the unit hit, triggered.
inline constexpr uint8_t kLocalItemScriptNetOMatic = 2;
// spell_item_six_demon_bag (14537): urand(0, 99) < 25 Fireball 15662, < 50 Frostbolt 11538, < 70 Chain Lightning 21179, < 80 Polymorph
// 14621 (TARGET_UNIT_CASTER: the user is the sheep whatever the 30 % self-cast roll names), < 95 Enveloping Winds 25189, else Summon
// Felhound Minion 14642 at the user - triggered, with the cast item.
inline constexpr uint8_t kLocalItemScriptSixDemonBag = 3;
// spell_yogg_saron_in_the_maws_of_the_old_god (64184, the Unbound Fragments of Val'anyr 45896): CheckCast - the user's selected unit is
// Yogg-Saron 33288 casting Deafening Roar (64189); its DUMMY aura at the nearby Yogg-Saron, whose boss_yoggsaron::SpellHit AddLootMode(32).
inline constexpr uint8_t kLocalItemScriptMawsOfTheOldGod = 4;
inline constexpr uint32_t kLocalInTheMawsOfTheOldGod = 64184u, kLocalYoggSaronEntry = 33288u, kLocalYoggDeafeningRoarData = 64189u;
// Foam Sword Attack (62973, the Foam Swords 45061 / 45176-45179): MOD_STUN 1 s and TRIGGER_SPELL Bonked! 62991 at TARGET_UNIT_CONE_ENTRY
// (5 yd) - the conditions: a player, not the caster, holding ON GUARD! 62972 (a worn Foam Sword's equip aura); spell_gen_bonked at the
// third stack: Foam Sword Defeat 62994 (an unscripted dummy), the stacks go and the ON GUARD! sword is destroyed.
inline constexpr uint8_t kLocalItemScriptFoamSword = 5;
inline constexpr uint32_t kLocalFoamSwordAttack = 62973u, kLocalBonked = 62991u;
inline constexpr std::array<uint32_t,5> kLocalFoamSwords{45061u,45176u,45177u,45178u,45179u};
// An item spell whose only work at its explicit creature is that creature's SmartAI SPELLHIT (no SpellScript, no handler of its
// DUMMY / SCRIPT_EFFECT), its conditions (17) naming the entries it may be used at; and beside it, a wild summon at a caster destination
// (Spell::EffectSummonType's default arm, TEMPSUMMON_TIMED_DESPAWN for the spell's duration): kLocalItemUnitHits.
inline constexpr uint8_t kLocalItemScriptUnitHit = 6;
struct LocalItemUnitHit { uint32_t spell; std::array<uint32_t,3> entries; uint32_t summonEntry, summonMs; float summonDist, summonAngle; int16_t scalePct=0; };
inline constexpr LocalItemUnitHit kLocalItemUnitHits[] = {
    // Unbanish Azaloth 37834 (the Scroll of Demonic Unbanishing 30811): SCRIPT_EFFECT at Azaloth 21506 - its SPELLHIT removes the flag,
    // gives the credit 21892, frees him and sends him at the warlocks.
    {37834u,{21506u,0u,0u},0u,0u,0.f,0.f},
    // Exorcism Feather 38606 (31518): its DUMMY at the Raven's Wood Leafbeard 21326 (no handler, no SPELLHIT row) and the Koi-Koi Spirit
    // 22226 at TARGET_DEST_CASTER_FRONT_RIGHT (5 yd, -45 degrees; SummonProperties 64) for 3 min - whose death sets the Leafbeard's data.
    {38606u,{21326u,0u,0u},22226u,180000u,5.f,-0.78539816f},
    // Plague Spray 43381 (33621): at a Plagued Dragonflayer Tribesman 23564 / Rune-Caster 24198 / Handler 24199 (their SPELLHIT's kill
    // credit 24281) - its endless MOD_SCALE +20 % on the creature beside two PERIODIC_TRIGGER_SPELLs that change nothing: Hate to Zero
    // 40467 (spell_dbc, no effect) and Plagued Vrykul Dummy 43385 (an unhandled SCRIPT_EFFECT at the players around it).
    {43381u,{23564u,24198u,24199u},0u,0u,0.f,0.f,20},
};
inline const LocalItemUnitHit* localItemUnitHit(uint32_t spell){for(const auto& r:kLocalItemUnitHits)if(r.spell==spell)return &r;return nullptr;}
// spell_q12611_deathbolt (Thalgran Blightbringer 28443's Deathbolt 51854, its SCRIPT_EFFECT at the player): a player holding Freya's Ward
// 51845 casts Sevenfold Retribution 51856 at him, triggered; else he casts Deathbolt 51855 at her, triggered.
inline constexpr uint32_t kLocalFreyasWard = 51845u, kLocalThalgranDeathbolt = 51854u, kLocalDeathboltDamage = 51855u, kLocalSevenfoldRetribution = 51856u;
// To Infinity And Above 37896 (the X-52 Rocket Helmet; no script): the self knockback up, the ground zone of PERIODIC_DAMAGE at the user's
// spot, and the PERIODIC_DAMAGE_PERCENT at the user - the three effects of one cast, run by the item script's runtime.
inline constexpr uint8_t kLocalItemScriptRocketHelmet = 7;
// Launching Reaver Buster 33824 (the Reaver Buster Launcher 28131; no spell_script_names / spell_scripts / conditions row): SCHOOL_DAMAGE 3600-4400
// fire at the explicit unit, PERIODIC_DAMAGE_PERCENT (19-21 % of its maximum health, one tick after 1 s) at it, and EFFECT_2's QUEST_COMPLETE
// (Spell::EffectQuestComplete: AreaExploredOrEventHappens of quest 10162) at the user - run by the item script's runtime.
inline constexpr uint8_t kLocalItemScriptReaverBuster = 8;
inline constexpr uint32_t kLocalReaverBusterSpell = 33824u, kLocalReaverBusterQuest = 10162u;
// P13 the last item scripts of the audit's refusals (each a SpellScript / SEND_EVENT AzerothCore 4e80596 runs for one item spell):
// Socrethar's Stone 35745 (spell_item_socrethars_stone), Call of Vaelastrasz 16349 (spell_blackrock_spire_call_of_vaelastrasz), Light Lamp 60535
// (spell_item_light_lamp), Defile Uther's Tomb 30098 (event 10561), Magnetic Core 64444 (spell_mimiron_magnetic_core_summon), Instant Statue 74890.
inline constexpr uint8_t kLocalItemScriptSocretharsStone = 9, kLocalItemScriptVaelastrasz = 10, kLocalItemScriptLightLamp = 11,
                         kLocalItemScriptUtherTomb = 12, kLocalItemScriptMagneticCore = 13, kLocalItemScriptInstantStatue = 14;
inline constexpr uint32_t kLocalAreaInvasionPointOverlord = 3900u, kLocalAreaSocretharsSeat = 3742u, kLocalBrsMap = 229u;
inline constexpr uint32_t kLocalAerialCommandUnit = 33670u, kLocalMagneticCoreEntry = 34068u, kLocalGhostOfUther = 17233u, kLocalUtherTrigger = 17253u,
                          kLocalVaelastraszTheRed = 10340u;
// the Noblegarden Bunny (the Easter Egg Trap's 5 %): its AuraInterruptFlags HITBYSPELL | TAKE_DAMAGE are watched.
inline constexpr uint32_t kLocalNoblegardenBunnySpell = 61734u;
inline constexpr uint32_t kLocalRocketBootsEngaged = 30452u, kLocalRocketBlast = 39850u, kLocalRocketBootsMalfunction = 51581u;
inline constexpr std::array<uint32_t,6> localItemScriptChildren(uint8_t script) {
    switch(script) {
        case kLocalItemScriptRocketBoots:return {kLocalRocketBootsEngaged,kLocalRocketBootsMalfunction,0,0,0,0};
        case kLocalItemScriptNetOMatic:return {16566u,13119u,13099u,13139u,0,0};
        case kLocalItemScriptSixDemonBag:return {15662u,11538u,21179u,14621u,25189u,14642u};
        case kLocalItemScriptFoamSword:return {kLocalBonked,0,0,0,0,0};
        default:return {};
    }
}
/// the Monstrous Kaliri Egg 185549's auto-close time (gameobject_template data3 3000, GAMEOBJECT_TYPE_GOOBER):
/// GameObject::UseDoorOrButton's restore time after spell_item_skyguard_blasting_charges opens it.
inline constexpr uint32_t kLocalKaliriEggAutoCloseMs = 3000u;
/// P13 EMOTE_STATE_DANCE (SharedDefines.h Emote 10).
inline constexpr uint32_t kLocalEmoteStateDance = 10u;
inline constexpr uint32_t kLocalScourgeDisguiseMinMs = 190000u;
inline constexpr uint32_t kLocalScourgeDisguiseMaxMs = 310000u;
// the quest (class 12) disguise items' on-use spells whose self APPLY_AURA FORCE_REACTION (139) the character holds as
// its own aura (generate_item_use_spells.py DISGUISE_ITEMS): decoded through the held-aura shapes (areaAuraSpell), read by
// localPlayerForcedRank. Furbolg Form 6405, Scarlet Illusion 19690, Illusion: Black Dragonkin 19937,
// Taint of Shadow 23179, Bird Spirit Illusion 32038, Crate Disguise 37097, Elixir of Shadows 37678,
// Iron Rune Overseer Disguise 48064, Scourge Disguise 51966, Cultist Hood 61131. Each is still admitted only through the
// item shapes (a timed buff at the user); the rest stay refused.
inline constexpr uint32_t kLocalItemDisguiseSpells[] = {6405u,19690u,19937u,23179u,32038u,34603u/* P13 Sunfury Disguise */,35409u/* P13 Brain Damage */,37097u,37678u,48064u,51966u,61131u};
inline constexpr bool localItemDisguiseSpell(uint32_t id){for(const auto s:kLocalItemDisguiseSpells)if(s==id)return true;return false;}
inline constexpr size_t kLocalMaxHealingAuraViews=8;
/// 4.1092 the client control bits a creature control kind sets: 1 stun, 2 root, 4 fear, 8 confuse, 16 silence,
/// 32 charm; the kinds of two controls in one spell: 7 root and silence, 8 root and fear, 9 stun and fear.
inline constexpr uint8_t localControlKindMask(uint8_t kind) {
    switch(kind){case 1:return 1;case 2:return 2;case 3:return 4;case 4:return 8;case 5:return 16;case 6:return 1|32;
        case 7:return 2|16;case 8:return 2|4;case 9:return 1|4;case 10:return 1|2;/* P15 stun and root */
        case 11:return 64;/* P4 LAN273 possessed by a character (Mind Control): no client control, no stun */default:return 0;}
}
struct LocalHealingAuraView {
    uint32_t spellId=0,remainingMs=0,durationMs=0;
    uint64_t casterGuid=0;
    uint8_t stacks=1;
    // Harmful (creature-cast) views only: the effect amounts the authority
    // resolved at application. Healing views keep both zero.
    int32_t armorModifier=0;
    uint8_t slowPercent=0;
    int8_t armorPercent=0; // LAN105: MOD_RESISTANCE_PCT on armor (TOTAL_PCT)
    uint8_t controlKind=0; // LAN106: 1 = MOD_STUN, 2 = MOD_ROOT, LAN107: 3 = MOD_FEAR, 4 = MOD_CONFUSE, 5 = MOD_SILENCE, LAN229: 6 = MOD_CHARM; LAN236/237: 7-9 two controls (localControlKindMask)
    // LAN107: the remaining creature-cast amounts resolved at application.
    // schoolMask scopes the damage-done and damage-taken modifiers.
    int32_t attackPower=0,damageDoneFlat=0,damageTakenFlat=0;
    std::array<int8_t,5> baseStatLevel{}; // P14 round 6 F1b LAN275 the level term of each base stat percentage (Shrink 35013)
    int32_t damageDoneFlat2=0;uint8_t damageDoneSchool2=0; // P14 round 6 F1b LAN275 a second MOD_DAMAGE_DONE of other schools (Hex of Ravenclaw 6922: -5 physical, -12 the rest)
    int16_t damageDonePct=0,damageTakenPct=0,healingPct=0,hastePct=0;
    bool hasteRanged=false; // 4.1362 the haste reaches the ranged attack too
    uint8_t schoolMask=0;
    bool breakOnDamage=false; // AURA_INTERRUPT_FLAG_TAKE_DAMAGE on the control
    // LAN108: MOD_CASTING_SPEED_NOT_STACK, MOD_HIT_CHANCE, MOD_DODGE/PARRY/BLOCK_PERCENT,
    // MOD_RESISTANCE on a magic school and MOD_DISARM from creature casts.
    int16_t castSpeedPct=0;
    int8_t hitChancePct=0,dodgePct=0,parryPct=0,blockPct=0;
    int32_t resistance=0;
    uint8_t resistanceSchool=0;
    bool disarmed=false;
    // P4 MOD_DISARM_OFFHAND / MOD_DISARM_RANGED (Dismantle, Disarm's 278, Psychic Horror's 64058): UNIT_FLAG2_DISARM_OFFHAND /
    // _RANGED, Unit::CanUseAttackType false for that hand. LAN108's disarm byte carries them as bits 1 and 2.
    bool disarmedOffHand=false,disarmedRanged=false;
    // LAN111 (2.54): SPELL_AURA_MOD_TOTAL_STAT_PERCENTAGE per stat (strength,
    // agility, stamina, intellect, spirit), a TOTAL_PCT multiplier each.
    std::array<int8_t,5> statPct{};
    bool operator==(const LocalHealingAuraView&) const = default;
};
// Thin presentation rows only. No gameplay modifiers, runtime tokens or owner
// inventory/talent data travel in the LAN134 public icon channel.
struct LocalOwnerAuraView {
    uint32_t spellId=0,remainingMs=0,durationMs=0;
    uint64_t casterGuid=0;
    uint8_t stacks=1,flags=0;
    bool operator==(const LocalOwnerAuraView&) const = default;
};
inline constexpr size_t kLocalMaxPublicAuraIcons=50; // Ordinary48 plus at most two WSG objectives.
/// Spell::EffectInterruptCast: the interrupted school(s) stay locked for the
/// interrupting spell's duration (Unit::ProhibitSpellSchool).
struct LocalSchoolLockout { uint8_t schoolMask=0; uint32_t remainingMs=0; bool operator==(const LocalSchoolLockout&) const = default; };
/// Distinct school masks a character can be locked out of at once (wire bound).
inline constexpr size_t kLocalMaxSchoolLockouts=8;
/// What an owner projects: one indefinite raid area aura. There is no timer
/// here by construction - every consumer of LocalStatAura::remainingMs treats it
/// as a decrementing lease, and an indefinite emitter has no lease. Rules,
/// bounds and source anchors live in include/game/local_area_aura.hpp.
struct LocalAreaAuraEmitter {
    uint32_t spellId=0, mapId=0, instanceId=0;
    /// Effect-zero amount, computed once through the original caster at
    /// activation, as AuraEffect::CalculateAmount does.
    uint32_t amount=0;
    /// Which of the three source effects this emitter carries. Zero-amount
    /// marker effects are carried and contribute nothing, which is what the
    /// reference does; it is not a claim that their aura types are implemented.
    uint8_t effectMask=0;
    /// Authority-only identity of one activation; never serialized.
    uint64_t generation=0;
    bool operator==(const LocalAreaAuraEmitter&) const = default;
};
/// What a recipient holds. Derived, rebuilt by the authority, never saved and
/// never accepted from a client. `effective` false is the reference's
/// "application kept, effects stripped" state (SpellAuras.cpp:621-625), which
/// exists so a dominant neighbour can still be found.
struct LocalAreaAuraApplication {
    uint32_t spellId=0, mapId=0, instanceId=0;
    uint64_t emitterGuid=0, emitterGeneration=0;
    uint32_t amount=0;
    uint8_t effectMask=0;
    bool effective=false;
    bool operator==(const LocalAreaAuraApplication&) const = default;
};
struct LocalStatAura {
    uint32_t spellId=0, remainingMs=0, mapId=0, instanceId=0;
    uint64_t casterGuid=0; // zero denotes legacy/self caster
    uint32_t absorbRemaining=0;
    uint8_t stacks=1;
    uint8_t procCharges=0;
    uint32_t procCooldownMs=0, manaRegenRemainder=0;
    uint32_t procAmountSnapshot=0;
    bool hasProcAmountSnapshot=false;
    uint32_t buffArmorSnapshot=0; // Caster-modified armor; zero reads legacy unmodified amount.
    uint64_t costModGeneration=0; // Session-only identity; a refresh cannot spend an older cast reservation.
    uint16_t reflectChanceBasisPointsSnapshot=0; // Ward effect1 at application; persisted.
    uint64_t applicationGeneration=0; // Authority-only identity of one aura application; never serialized.
    std::array<uint64_t,3> runeEffectTokens{}; // 4.63 separate session identities for each CONVERT_RUNE effect.
    // Save55 rune counts; Save56 maximum of every stat-aura application.
    // No session owners/tokens are persisted; zero maximum denotes legacy unknown.
    bool hasRuneAuraSnapshot=false;
    std::array<uint8_t,3> runeAuraCounts{};
    uint32_t applicationDurationMs=0;
    // the caster's level and SPELLMOD_ALL_EFFECTS percentage when a stat
    // system buff was applied: SpellEffectInfo::CalcValue's RealPointsPerLevel
    // term and Unit::ApplyEffectModifiers read them once, at the aura's
    // creation (Save53). Zero on an older save and on every other aura.
    uint8_t casterLevel=0; uint16_t effectModPct=0;
    // and the flat SPELLMOD_ALL_EFFECTS added before the percentage
    // (Glyphs of Rapid Fire, Sprint; Save72).
    uint16_t effectModFlat=0;
    // the model a transform aura chose at its application (Save73).
    uint32_t transformDisplayId=0;
    bool operator==(const LocalStatAura&) const = default;
};
struct LocalProfessionSkill { uint16_t skillId = 0, current = 0, max = 0, progress = 0; };
struct LocalRecipeAccess {
    uint32_t races = 0, classes = 0, excludedRaces = 0, excludedClasses = 0;
};
/// One trade-skill recipe, joined from the client's own SkillLineAbility.dbc
/// and Spell.dbc. Nothing here is authored: the reagents, the item produced and
/// the skill thresholds are all columns of the player's own data files.
struct LocalRecipe {
    uint32_t spellId = 0;
    uint16_t skillId = 0;
    /// SkillLineAbility.MinSkillLineRank: the skill needed to learn it.
    uint16_t requiredSkill = 0;
    /// TrivialSkillLineRankHigh/Low: the skill at which this recipe stops
    /// granting points (grey) and where it starts to taper (green).
    uint16_t trivialHigh = 0, trivialLow = 0;
    uint32_t createdItemId = 0;
    uint16_t createdCount = 1;
    uint32_t killCredit = 0; // 4.1222 a KILL_CREDIT effect at the crafter
    std::string name;
    /// Spell.dbc Reagent[8]/ReagentCount[8], as many as the recipe declares.
    std::vector<LocalItemStack> reagents;
    // Non-consumed Spell.dbc Totem item requirements. Tool-category and world
    // focus rules are separate and are not represented by these exact IDs.
    std::array<uint32_t, 2> tools{};
    // Spell::EffectCreateItem's amount (BasePoints + 1 .. BasePoints + DieSides) and the spell's own
    // RecoveryTime / Category / CategoryRecoveryTime (transmutes, cloth), kept in real time.
    uint16_t createdCountMax = 1;
    // an enchanter's recipe: its ENCHANT_ITEM spell (local_item_enchant.hpp) cast at one of the caster's
    // items instead of an item made; createdItemId is 0 then.
    uint32_t enchantSpell = 0;
    uint32_t vellumScroll = 0; // 4.984 its effect's ItemType: the scroll a vellum becomes
    // a profession research (spell_gen_profession_research): CREATE_ITEM_2 of spell_loot_template and an explicit
    // discovery instead of an item; createdItemId is 0 then.
    bool research = false;
    bool lootCraft = false; // 4.1422 a loot-crafting CREATE_ITEM_2: the created placeholder is replaced by the spell's spell_loot_template
    // P13 the tailoring cloth crafts' effect at the crafter (kLocalRecipeCrafterEffects): a TRIGGER_SPELL's timed self aura
    // (Moonwell Restoration 31462, 36746, the dummy 35259), and Spellcloth's periodic Summon Netherstorm Backlash - the
    // creature entry, the delay of the aura's one tick and the summon's lifetime.
    uint32_t crafterBuffSpellId = 0;
    uint32_t crafterSummonEntry = 0, crafterSummonSpellId = 0, crafterSummonDelayMs = 0, crafterSummonDurationMs = 0;
    uint32_t cooldownMs = 0, category = 0, categoryCooldownMs = 0;
    // Alternative SkillLineAbility race/class restrictions for this skill.
    std::vector<LocalRecipeAccess> access;
    // Keep previously learned recipe IDs loadable even when a source rule
    // cannot be executed. Such a recipe is visible but cannot be sold/crafted.
    std::string unsupportedReason;
};
// a trade skill's long recovery (SpellCooldowns with real-time expiry): the recipe spell or, with bit 31,
// its category; readyAt Unix seconds. Save84.
struct LocalCraftCooldown { uint32_t key = 0, readyAt = 0; bool operator==(const LocalCraftCooldown&) const = default; };
inline constexpr size_t kLocalMaxCraftCooldowns = 32;
struct LocalCooldown {
    uint32_t spellId=0,remainingMs=0;
    // Authority provenance of a freshly started recovery. Legacy/load
    // records reconstruct membership from installed source definitions.
    uint32_t sourceCategory=0,sourceFamily=0,maxDurationMs=remainingMs;
    bool infinite=false;
};
inline constexpr size_t kLocalMaxCategoryCooldowns=16;
struct LocalCategoryCooldown {
    uint32_t category=0,family=0,remainingMs=0;
    // Zero denotes the old max(spell,category) layout with unknown origin.
    uint32_t originSpellId=0;
    uint32_t maxDurationMs=remainingMs;
    // The classification at the last Arena clear must survive save/load,
    // independently of maxDurationMs (reconstructed from remaining on load).
    uint8_t arenaClearPolicy=0; // 0 untouched, 1 normal+override, 2 override only
    bool infinite=false;
};
enum class LocalCastStatus : uint8_t { None = 0, Casting, Finished, Interrupted, Failed };
enum class LocalQuestStatus : uint8_t { Active = 0, Complete = 1, Rewarded = 2, Failed = 3 }; // 4.1025 QUEST_STATUS_FAILED (Save95)
/// 2.85 a daily (kind 1) or weekly (kind 2) quest rewarded in `period`: the
/// 4.1726 or monthly (kind 3: QUEST_SPECIAL_FLAGS_MONTHLY, World::ResetMonthlyQuests on the 1st at 06:00), period a month index;
/// local day (06:00 to 06:00) or week (Thursday 06:00) index since 1970.
struct LocalTimedQuestReward {
    uint32_t questId = 0;
    uint8_t kind = 0;
    uint32_t period = 0;
    bool operator==(const LocalTimedQuestReward&) const = default;
};
inline constexpr size_t kLocalMaxTimedQuestRewards = 128;
inline constexpr size_t kLocalMaxRewardedRepeatableQuests = 4096; // P15 Save108: the repeatable quests rewarded at least once
/// 2.87 the members of a quest pool offered in a period: the `max` members
/// with the lowest hash of (pool, period, quest) - a deterministic stand-in
/// for PoolMgr's random pick at the reset. Period 0 (no clock) offers none.
inline bool localQuestPoolOffered(uint32_t pool,uint32_t period,const std::vector<uint32_t>& members,size_t max,uint32_t quest) {
    if(!period||!max)return false;
    const auto score=[&](uint32_t id){uint64_t x=(uint64_t(pool)<<32)^(uint64_t(period)*0x9e3779b97f4a7c15ULL)^(uint64_t(id)*0xbf58476d1ce4e5b9ULL);
        x^=x>>31;x*=0x94d049bb133111ebULL;x^=x>>29;return std::make_pair(x,id);};
    const auto mine=score(quest);size_t below=0;
    for(const auto id:members)if(id!=quest&&score(id)<mine)++below;
    return below<max;
}
struct LocalQuestProgress {
    uint32_t id = 0;
    LocalQuestStatus status = LocalQuestStatus::Active;
    std::vector<uint16_t> progress;
};
struct LocalReputationEntry {
    uint32_t factionId = 0;
    int32_t standing = 0;
    // FactionState::Flags (FACTION_FLAG_AT_WAR 0x2, _INACTIVE 0x20, ...) once the realm set them
    // (ReputationMgr::Initialize's GetDefaultStateFlags before that). Save88.
    uint16_t flags = 0; bool flagsKnown = false;
};
inline constexpr size_t kLocalMaxReputations = 128;
inline constexpr uint32_t kLocalRaceMaskAlliance = 0x44D; // RACEMASK_ALLIANCE: Human, Dwarf, Night Elf, Gnome, Draenei

// Persistent, authority-owned state for data-driven world scripts.  The value
// is deliberately a signed 32-bit scalar: quest/event scripts can use it as a
// counter, enum or boolean without inventing a new save field for every event.
// Rows are kept sorted by scriptId so save/LAN validation is deterministic.
struct LocalScriptState {
    uint32_t scriptId = 0;
    int32_t value = 0;
    bool operator==(const LocalScriptState&) const = default;
};
inline constexpr size_t kLocalMaxScriptStates = 64;

// 4.1703 (Save104) WorldState's SunsReachReclamationData: the Isle of Quel'Danas phase (0 Staging Area .. 3 Harbor),
// the opened subphases (portal 1, anvil 2, alchemy lab 4, monument 8) and the ten quest counters (local_suns_reach.inc).
struct LocalSunsReachState {
    uint8_t phase = 0, subphaseMask = 0;
    std::array<uint32_t,10> counters{};
    bool operator==(const LocalSunsReachState&) const = default;
};
inline bool validLocalSunsReachState(const LocalSunsReachState& s) { return s.phase <= 3 && s.subphaseMask <= 15; }

// Save37/LAN92: bounded one-shot script timers.  Only the timer identity and
// remaining authority time are persisted; the action remains immutable world
// content.  Rows are kept sorted by timerId for deterministic save/wire data.
struct LocalScriptTimer {
    uint32_t timerId = 0;
    uint32_t remainingMs = 0;
    bool operator==(const LocalScriptTimer&) const = default;
};
inline constexpr size_t kLocalMaxScriptTimers = 16;

// Small data-driven bridge from authoritative gameplay events into the
// persistent state introduced by Save36/LAN91.  5.3 extends the same atomic
// transition with start/restart/cancel operations for bounded script timers.
enum class LocalScriptTriggerKind : uint8_t {
    QuestAccept = 0, QuestComplete = 1, QuestReward = 2, NpcTalk = 3, NpcKill = 4,
    VehicleEnter = 5, VehicleExit = 6, QuestAbandon = 7, AreaEnter = 8, AreaLeave = 9, ObjectUse = 10, EscortStart = 11, EscortWaypoint = 12, EscortComplete = 13, EscortFail = 14
};
enum class LocalScriptValueOp : uint8_t { None = 0, Set = 1, Add = 2 };
struct LocalScriptTrigger {
    LocalScriptTriggerKind kind = LocalScriptTriggerKind::QuestAccept;
    uint32_t sourceId = 0;
    uint32_t requiredScriptId = 0;
    int32_t requiredValue = 0;
    uint32_t scriptId = 0;
    LocalScriptValueOp valueOp = LocalScriptValueOp::None;
    int32_t value = 0;
    uint32_t addPhaseMask = 0, removePhaseMask = 0;
    uint32_t scheduleTimerId = 0, scheduleDelayMs = 0, cancelTimerId = 0;
    std::vector<uint32_t> actionIds;
};
struct LocalScriptTimerAction {
    uint32_t timerId = 0;
    uint32_t requiredScriptId = 0;
    int32_t requiredValue = 0;
    uint32_t scriptId = 0;
    LocalScriptValueOp valueOp = LocalScriptValueOp::None;
    int32_t value = 0;
    uint32_t addPhaseMask = 0, removePhaseMask = 0;
    uint32_t scheduleTimerId = 0, scheduleDelayMs = 0, cancelTimerId = 0;
    std::vector<uint32_t> actionIds;
};
struct LocalEscortPoint { float x=0,y=0,z=0; uint32_t waitMs=0; };
struct LocalEscortRoute {
    uint32_t id=0,questId=0,spawnId=0;
    float speed=2.5f,followRadius=25,failRadius=100;
    uint32_t timeoutMs=600000;
    std::vector<LocalEscortPoint> points;
    bool combat=false;
    float combatChaseRadius=10;
};
struct LocalEscortProgress {
    uint32_t routeId=0,nextPoint=0,waitMs=0,remainingMs=0;
    float x=0,y=0,z=0;
    uint32_t guideHealth=0; // Save41. Zero hydrates a legacy non-combat route once.
    bool operator==(const LocalEscortProgress&)const=default;
};
inline bool validLocalEscortProgress(const LocalEscortProgress& e) {
    if(!e.routeId)return e==LocalEscortProgress{};
    return e.nextPoint<=64 && e.waitMs<=60000 && e.remainingMs && e.remainingMs<=1800000 && e.guideHealth<=1000000000 &&
        std::isfinite(e.x)&&std::isfinite(e.y)&&std::isfinite(e.z)&&
        std::abs(e.x)<=100000 && std::abs(e.y)<=100000 && std::abs(e.z)<=20000;
}
struct LocalScriptArea {
    uint32_t id = 0, mapId = 0;
    float x = 0, y = 0, z = 0, radius = 1, hysteresis = .5f;
    uint32_t requiredPhaseMask = 0, excludedPhaseMask = 0;
};
inline constexpr size_t kLocalMaxScriptAreas = 32;
inline bool validLocalScriptAreaIds(const std::vector<uint32_t>& ids) {
    if(ids.size()>kLocalMaxScriptAreas)return false;
    uint32_t previous=0;
    for(auto id:ids) {if(!id || id<=previous)return false;previous=id;}
    return true;
}
inline bool validLocalScriptMutation(uint32_t scriptId, LocalScriptValueOp valueOp, int32_t value,
                                     uint32_t addPhaseMask, uint32_t removePhaseMask) {
    if (addPhaseMask & removePhaseMask) return false;
    if (unsigned(valueOp) > unsigned(LocalScriptValueOp::Add)) return false;
    if (valueOp == LocalScriptValueOp::None) {
        if (scriptId || value) return false;
    } else if (!scriptId) return false;
    return valueOp != LocalScriptValueOp::None || addPhaseMask || removePhaseMask;
}
inline bool validLocalScriptTrigger(const LocalScriptTrigger& trigger) {
    if (!trigger.sourceId || (trigger.addPhaseMask & trigger.removePhaseMask)) return false;
    if (unsigned(trigger.kind) > unsigned(LocalScriptTriggerKind::EscortFail) ||
        unsigned(trigger.valueOp) > unsigned(LocalScriptValueOp::Add)) return false;
    if ((trigger.scheduleTimerId == 0) != (trigger.scheduleDelayMs == 0)) return false;
    if (trigger.scheduleTimerId && trigger.scheduleTimerId == trigger.cancelTimerId) return false;
    const bool hasMutation = trigger.valueOp != LocalScriptValueOp::None || trigger.scriptId || trigger.value ||
                             trigger.addPhaseMask || trigger.removePhaseMask;
    if (hasMutation && !validLocalScriptMutation(trigger.scriptId, trigger.valueOp, trigger.value,
                                                  trigger.addPhaseMask, trigger.removePhaseMask)) return false;
    return validLocalScriptActionRefs(trigger.actionIds) &&
           (hasMutation || trigger.scheduleTimerId || trigger.cancelTimerId || !trigger.actionIds.empty());
}
inline LocalScriptTrigger localScriptTimerTransition(const LocalScriptTimerAction& action) {
    LocalScriptTrigger transition;
    transition.sourceId=action.timerId;
    transition.requiredScriptId=action.requiredScriptId;transition.requiredValue=action.requiredValue;
    transition.scriptId=action.scriptId;transition.valueOp=action.valueOp;transition.value=action.value;
    transition.addPhaseMask=action.addPhaseMask;transition.removePhaseMask=action.removePhaseMask;
    transition.scheduleTimerId=action.scheduleTimerId;transition.scheduleDelayMs=action.scheduleDelayMs;
    transition.cancelTimerId=action.cancelTimerId;
    transition.actionIds=action.actionIds;
    return transition;
}
inline bool validLocalScriptTimerAction(const LocalScriptTimerAction& action) {
    return validLocalScriptTrigger(localScriptTimerTransition(action));
}
inline bool validLocalScriptStates(const std::vector<LocalScriptState>& states) {
    if (states.size() > kLocalMaxScriptStates) return false;
    uint32_t previous = 0;
    for (const auto& state : states) {
        if (!state.scriptId || state.scriptId <= previous) return false;
        previous = state.scriptId;
    }
    return true;
}
inline bool validLocalScriptTimers(const std::vector<LocalScriptTimer>& timers) {
    if (timers.size() > kLocalMaxScriptTimers) return false;
    uint32_t previous = 0;
    for (const auto& timer : timers) {
        if (!timer.timerId || !timer.remainingMs || timer.timerId <= previous) return false;
        previous = timer.timerId;
    }
    return true;
}
// P04 diminishing returns, on creatures and (2.35) on characters. Authority-only:
// a guest renders what the host owns, and the diminished result already travels
// as the control's remaining time, so this record is neither persisted nor replicated.
struct LocalNpcDiminishing {
    uint8_t group=0, hitCount=0, stack=0;
    // Stamped when the last aura of the group is removed. Held at the width of
    // the clock it is compared against: truncating it to 32 bits turns the
    // window comparison into nonsense once a realm has been up 49.7 days, which
    // would silently switch diminishing returns off rather than wrap.
    uint64_t hitTimeMs=0;
};
/// 2.40: the gossip tables (gossip_menu, gossip_menu_option, npc_text and
/// their `conditions` rows) as the catalog's gossip packs carry them.
struct LocalGossipCondition {
    uint8_t type = 0, elseGroup = 0;   // ConditionMgr.h ConditionTypes; the OR group
    bool negative = false;
    uint32_t value1 = 0, value2 = 0, value3 = 0;
};
struct LocalGossipMenuText {
    uint32_t textId = 0;
    std::vector<LocalGossipCondition> conditions;
};
/// 2.41: one gameobject_template row the catalog's objects.pack carries (a
/// template a SmartAI row or a creature's spell summons).
struct LocalObjectTemplate {
    uint32_t entry = 0, type = 0, displayId = 0, flags = 0;
    float size = 1;
    std::string name;
    std::array<int32_t, 24> data{};
};
inline constexpr uint32_t kLocalObjectTypeButton = 1, kLocalObjectTypeQuestGiver = 2, kLocalObjectTypeChest = 3, kLocalObjectTypeGeneric = 5, kLocalObjectTypeTrap = 6,
    kLocalObjectTypeSpellFocus = 8, kLocalObjectTypeText = 9, kLocalObjectTypeGoober = 10, kLocalObjectTypeDuelArbiter = 16;
inline constexpr uint32_t kLocalObjectTypeDoor = 0, kLocalObjectTypeChair = 7; // P15 a summoned door or chair (placeObject)
/// GameObjectTemplate::GetLinkedGameObjectEntry: the data field of the linked trap.
inline uint32_t localObjectLinkedTrap(const LocalObjectTemplate& t) {
    switch(t.type){case kLocalObjectTypeChest:return t.data[7]>0?uint32_t(t.data[7]):0u;case kLocalObjectTypeSpellFocus:return t.data[2]>0?uint32_t(t.data[2]):0u;
        case kLocalObjectTypeGoober:return t.data[12]>0?uint32_t(t.data[12]):0u;default:return 0u;}
}
/// A summoned game object on the authority (WorldObject::SummonGameObject,
/// Spell::EffectSummonObjectWild / EffectSummonObject): its place, its
/// lifetime (a timer, its owner's presence, or neither for a wild object),
/// the owner's slot it occupies and, for a trap, GameObject::Update's state.
struct LocalTransientObject {
    uint64_t guid = 0;
    uint32_t entry = 0, displayId = 0, mapId = 0, instanceId = 0, type = 0;
    uint32_t flags = 0; // effective authority flags, initialized from the template
    uint8_t goState = 255; // no explicit presentation override until a script sets it
    uint8_t lootState = 0; // authority AI state, distinct from the client GO_STATE
    uint64_t lootStateUnit = 0; // selected activation target; checkpointed with the object
    float x = 0, y = 0, z = 0, orientation = 0, scale = 1;
    uint32_t remainingMs = 0;     // the despawn timer (timed)
    bool timed = false;
    uint64_t owner = 0;           // the creature it belongs to (0: a wild object)
    uint64_t summoner = 0;        // the creature that placed it (a wild trap fires as it)
    uint32_t summonerEntry = 0;   // ... or as a trigger of its entry and level once it is gone
    uint8_t summonerLevel = 0;
    uint8_t slot = 0;             // Unit::m_ObjectSlot (1-4), 0 none
    uint64_t linkedTo = 0;        // the object this linked trap came with
    uint64_t transmitter = 0;     // Spell::EffectTransmitted's SetOwnerGUID: the character whose item spell placed it
    uint32_t spellId = 0;         // the spell that summoned it (0: a row)
    // P14 WorldObject::SummonGameObject / Spell::EffectSummonObjectWild: the object takes its summoning creature's phase mask
    // (GameObject::Create(..., GetPhaseMask())) - only characters sharing a phase see or use it. 0: every phase (an
    // object no creature placed, as before).
    uint32_t phaseMask = 0;
    // GAMEOBJECT_TYPE_TRAP: data2 diameter, data3 spell, data4 type (0 stays,
    // 1 despawns after the cast, 2 a bomb), data5 cooldown s, data7 start delay s.
    uint32_t trapSpellId = 0, trapCooldownMs = 0, trapReadyInMs = 0;
    float trapRadius = 0;
    uint8_t trapType = 0;
    bool trapSpent = false;
    uint64_t ownerPlayer = 0;     // 4.25 the character a hunter trap belongs to
    // GAMEOBJECT_TYPE_SPELLCASTER (a mage's portal): data0 the spell its
    // use casts at the user, data1 charges (0 none), data2 partyOnly; the uses.
    uint32_t casterSpellId = 0, casterCharges = 0, casterUses = 0;
    bool casterPartyOnly = false;
    // GAMEOBJECT_TYPE_SUMMONING_RITUAL: the unique users (the owner first),
    // the time left before the owner's ritual spell, and where the owner's
    // channel holds her. Authority-only.
    std::array<uint64_t,5> ritualUsers{};
    uint32_t ritualReadyMs = 0;
    float ritualAnchorX = 0, ritualAnchorY = 0, ritualAnchorZ = 0;
};
inline constexpr size_t kLocalMaxTransientObjects = 256;
inline uint64_t localTransientObjectGuid(uint32_t serial) { return 0xf120000100000000ULL | uint64_t(serial); }
/// What a LAN guest keeps of a summoned object (its template from the guest's own catalog).
struct LocalTransientObjectView {
    uint64_t guid = 0;
    uint32_t entry = 0, mapId = 0, instanceId = 0;
    float x = 0, y = 0, z = 0, orientation = 0;
    // 255 means the object has no replicated explicit GameObject state.
    // WSG doors use the protocol GameObject go-state values: 0=open, 1=closed.
    uint8_t goState = 255;
    uint32_t flags = 0; // effective host flags, not re-derived from guest templates
    bool operator==(const LocalTransientObjectView&) const = default;
};
struct LocalGossipOption {
    uint16_t id = 0;
    uint8_t icon = 0, type = 0;        // GossipOptionIcon, GossipOptionType
    uint32_t npcFlag = 0, actionMenuId = 0, boxMoney = 0;
    bool boxCoded = false;
    std::string text, boxText;
    std::vector<LocalGossipCondition> conditions;
};
struct LocalGossipMenu {
    uint32_t id = 0;
    std::vector<LocalGossipMenuText> texts;
    std::vector<LocalGossipOption> options;
};
struct LocalGossipTextVariant {
    float probability = 0;
    uint8_t language = 0;
    std::string maleText, femaleText;
    std::array<uint16_t,6> emotes{};   // (delay, emote) x 3
};
struct LocalGossipText {
    uint32_t id = 0;
    std::vector<LocalGossipTextVariant> variants;
};
struct LocalGossipOwner { uint32_t entry = 0, menuId = 0, npcFlags = 0; };
/// What a player sees of a creature's gossip (Player::PlayerTalkClass): the
/// creature, the menu shown, its npc_text, the options that passed their
/// conditions and the creature's flags, and whether the quest list is the
/// page instead. `revision` grows with every change so a guest redraws.
struct LocalGossipShownOption {
    uint16_t id = 0;
    uint8_t icon = 0, type = 0;
    uint32_t actionMenuId = 0, boxMoney = 0;
    std::string text, boxText;
};
struct LocalGossipState {
    uint64_t npcGuid = 0;
    uint32_t menuId = 0, textId = 0, revision = 0;
    // OFFER_QUEST without directAdd: the quest whose details the page shows
    // (SendQuestGiverQuestDetails), acceptable from this creature.
    uint32_t offeredQuestId = 0;
    bool questMenu = false;
    std::vector<LocalGossipShownOption> options;
    bool open() const { return npcGuid != 0; }
};
inline constexpr size_t kLocalMaxGossipOptions = 32;
inline constexpr uint32_t kLocalGossipDefaultText = 0xffffff; // DEFAULT_GOSSIP_MESSAGE
// AchievementMgr's CriteriaProgress (counter, date of the latest change) and CompletedAchievementData (date),
// unix seconds, each sorted by its id. Host-owned and saved (Save76), never owner input.
struct LocalAchievementProgress { uint32_t criteria=0, counter=0, date=0; bool operator==(const LocalAchievementProgress&) const = default; };
struct LocalAchievementEarned { uint32_t achievement=0, date=0; bool operator==(const LocalAchievementEarned&) const = default; };
// AchievementMgr::_timedAchievements: a timed criteria's running timer (milliseconds left); never saved, as in AC.
struct LocalAchievementTimer { uint32_t criteria=0, remainingMs=0; bool operator==(const LocalAchievementTimer&) const = default; };
// a permanent instance bind as Player::SendRaidInfo reports it (the guest's copy, LAN228).
struct LocalInstanceLockView { uint32_t mapId=0, resetDay=0; uint8_t difficulty=0; bool extended=false; };
// P20 LAN268 a kill notice for the owner: kLocalKillPvpCredit is Player::RewardHonor's SMSG_PVP_CREDIT (the honour, the
// victim - none for a battleground or objective award - and PLAYER_FIELD_BYTES' LIFETIME_MAX_PVP_RANK of a victim
// character); kLocalKillPartyKill is Unit::Kill's SMSG_PARTYKILLLOG (the character with the killing blow and its victim) to
// every member of the killer's group, or the killer alone.
inline constexpr uint8_t kLocalKillPvpCredit = 1, kLocalKillPartyKill = 2;
inline constexpr size_t kLocalKillLogSize = 8;
struct LocalKillRecord { uint32_t serial=0, honor=0, rank=0; uint8_t kind=0; uint64_t killer=0, victim=0;
    bool operator==(const LocalKillRecord&) const = default; };
struct LocalRealmPlayer {
    uint64_t guid = 0;
    std::string name;
    uint32_t mapId = 0, instanceId = 0;
    LocalResourceType resourceType = LocalResourceType::Mana;
    float x = -8949.95f, y = -132.493f, z = 83.5312f, orientation = 0;
    uint8_t race = 1, classId = 1, gender = 0, level = 1;
    // Appearance chosen at character creation (CharSections indices). Saved
    // with the player from save version 4 on; older saves read as zeros.
    uint8_t skin = 0, face = 0, hairStyle = 0, hairColor = 0, facialHair = 0;
    bool useFemaleModel = false;
    uint32_t health = 100, maxHealth = 100, mana = 100, maxMana = 100;
    // 4.1902 (authority-only) the timed auras' SPELL_AURA_MOD_INCREASE_HEALTH / _2 amounts already added to the health
    // (AuraEffect::HandleAuraModIncreaseHealth: ModifyHealth by the amount on apply, back off - at least 1 left - on removal).
    uint32_t auraHealthGranted = 0;
    // derived (stats(), never saved): the timed buffs' MOD_SKILL - {skill, amount}.
    std::array<std::pair<uint16_t,int16_t>,2> auraSkillBonus{};
    // PLAYER_SELF_RES_SPELL (never saved): a soulstone's spell kept at death (Unit::Kill / Player::setDeathState).
    uint32_t selfResSpellId=0;
    bool authorityInCombat=false; // LAN132 public authority projection only; never saved or owner input.
    float castDestX=0,castDestY=0,castDestZ=0;bool castHasDest=false; // 4.369 a cast in progress's ground destination; never saved.
    // LAN162 projection of the controlled hunter pet's talents, never saved:
    // its tree (kLocalNoPetTalentTree without one), the points it may spend and the rank spells it holds.
    uint8_t petTalentTree=3, petTalentPointsMax=0;
    std::vector<uint32_t> petTalentSpells;
    // LAN163 projection: the controlled hunter pet's four spell buttons
    // (CharmInfo action bar slots 3-6, packed as pet::packPetAction), never saved.
    std::array<uint32_t,4> petBarSpells{};
    // LAN241 projection, never saved: the controlled pet's spellbook (Pet::m_spells less the removed ones,
    // what SMSG_PET_SPELLS lists after the action bar - the pet tab of the spellbook) and its running cooldowns
    // {spell, remaining ms} (SMSG_SPELL_COOLDOWN for the pet: the pet bar's and the pet tab's cooldown spirals).
    std::vector<uint32_t> petBookSpells;
    std::vector<std::pair<uint32_t,uint32_t>> petCooldowns;
    bool mountCanFly=false; // 4.373 LAN160: a flying mount in a flyable, not no-fly area (CAN_FLY); projection only, never saved.
    uint64_t summonOfferGuid=0; // 4.368 LAN158: the pending Meeting Stone Summon's summoner; projection only, never saved.
    uint32_t xp = 0, xpToLevel = 400, money = 0, positionRevision = 0;
    uint32_t honorPoints=0; // Save57; host-owned currency, never owner input.
    std::vector<LocalAchievementProgress> achievementProgress; // 4.876
    std::vector<LocalAchievementEarned> achievementsEarned; // 4.876
    std::vector<LocalAchievementTimer> achievementTimers; // 4.1895 StartTimedAchievement; host-only, never saved
    std::array<uint32_t,128> exploredZones{}; // 4.877 PLAYER_EXPLORED_ZONES (Save77)
    std::array<uint32_t,6> knownTitles{}; uint32_t chosenTitle=0; // 4.878 PLAYER__FIELD_KNOWN_TITLES, PLAYER_CHOSEN_TITLE (Save78)
    // PLAYER_FIELD_LIFETIME_HONORABLE_KILLS and PLAYER_FIELD_KILLS' today half with its day (Save79).
    uint32_t lifetimeHonorableKills=0, honorKillDay=0; uint16_t todayHonorableKills=0;
    // Player::GetRandomWinner (character_battleground_random): the reset day (1 + days since
    // 1970 counted from 06:00, World::ResetRandomBG) of the last Call to Arms win; Save82.
    uint32_t randomBgWinDay=0;
    std::vector<LocalCraftCooldown> craftCooldowns; // 4.978 Save84
    // Player::m_deathExpireTime and the corpse's GhostTime (Unix seconds): the corpse reclaim delay
    // (Player::GetCorpseReclaimDelay: 30 / 60 / 120 s by deaths within 5-minute steps). Save86.
    uint32_t deathExpireTime=0, ghostTime=0;
    // the open world's PvP state: PLAYER_FLAGS_IN_PVP - the character's wish (CMSG_TOGGLE_PVP, Save80) -,
    // IsPvP (UNIT_BYTE2_FLAG_PVP, LAN190) and pvpInfo.EndTimer on the authority's clock (0 none; the flag drops
    // 300 s after it, PLAYER_FLAGS_PVP_TIMER shows from 4 s on). Only the authority changes them.
    bool pvpDesired=false, pvpActive=false; uint64_t pvpEndMs=0;
    // PLAYER_FLAGS_HIDE_HELM / HIDE_CLOAK (CMSG_SHOWING_HELM / CMSG_SHOWING_CLOAK): bit 0 helm, bit 1 cloak hidden. Save98, LAN221.
    uint8_t hideAppearance=0;
    // Player::m_timedquests: the TimeAllowed quests taken and the Unix second each runs out. Save101.
    std::vector<std::pair<uint32_t,uint32_t>> questTimers;
    // the authority's permanent binds of this player (SMSG_RAID_INSTANCE_INFO), sent to a LAN guest
    // with its progress (LAN228); never saved, the authority reads its own instances.
    std::vector<LocalInstanceLockView> lockViews;
    uint8_t raidDifficulty=0; // 4.1051 Player::GetRaidDifficulty (MSG_SET_RAID_DIFFICULTY): 0 10, 1 25, 2 10 heroic, 3 25 heroic. Save102, LAN227
    uint8_t dungeonDifficulty=0; // 4.1047 Player::GetDungeonDifficulty (CMSG_SET_DUNGEON_DIFFICULTY): 1 heroic. Save100, LAN226
    bool passOnLoot=false; // 4.1041 Player::m_PassOnGroupLoot (CMSG_OPT_OUT_OF_LOOT); never saved
    bool ffaPvp=false; // 4.1021 UNIT_BYTE2_FLAG_FFA_PVP (Player::UpdateFFAPvPState); never saved
    // Player::ReportedAfkBy (m_bgData.bgAfkReporter / bgAfkReportedCount) and the Idle 43680 / Inactive 43681
    // debuffs' remaining time; never saved.
    std::vector<uint64_t> afkReporters; uint8_t afkReportsMade=0; uint32_t afkIdleMs=0, afkInactiveMs=0;
    uint8_t weatherType=0, weatherGrade=0; // 4.1030 the zone's Weather (type, grade x 255) the character sees; LAN219
    // Player::m_HomebindTimer: inside a party's instance after leaving that party (m_InstanceValid false),
    // the time left before RepopAtGraveyard (60 s, SMSG_RAID_GROUP_ONLY); a rejoin cancels it. Never saved.
    uint32_t instanceInvalidMs=0;
    // Player::SetPendingBind: entering a party's instance that holds a permanent bind but not this
    // character's (InstanceMap::AddPlayerToMap's SMSG_INSTANCE_LOCK_WARNING_QUERY); never saved. The time left and the
    // completed encounters go to the owner (LAN224); the instance and the last one seen stay on the authority.
    uint32_t pendingBindMs=0, pendingBindMask=0, pendingBindInstance=0, lastInstanceSeen=0;
    uint32_t contestedPvpMs=0; // 4.1026 PLAYER_FLAGS_CONTESTED_PVP's timer (Unit::SetContestedPvP); never saved
    // transient: false on a LAN guest's own copy until the host's first achievement state arrives.
    bool achievementsKnown=true;
    uint32_t exploredRevision=0,lastExploredArea=0,lastExploredXp=0; // 4.877 the latest discovery, for the client's message; never saved
    // Player::SendLogXPGain of the latest kill or quest: the XP, its rest bonus and the victim's entry (0: a quest); never saved.
    uint32_t xpLogRevision=0,xpLogAmount=0,xpLogRested=0,xpLogVictimEntry=0;
    uint32_t arenaPoints=0; // Save61/LAN147; host-owned rated reward currency, never owner input.
    // PLAYER_FIELD_KNOWN_CURRENCIES (characters.knownCurrencies): every currency ever held (local_currency.hpp's
    // bits), which the currency tab lists; Save105/LAN258, host-owned.
    uint64_t knownCurrencies=0;
    // characters.at_login: AT_LOGIN_CUSTOMIZE / _CHANGE_FACTION / _CHANGE_RACE (local_character_change.hpp), set by
    // the host's `.character customize / changefaction / changerace`, and AT_LOGIN_RESURRECT after a change; Save106/LAN260.
    uint16_t atLoginFlags=0;
    uint32_t formSpellId=0,druidMana=0,druidManaRemainder=0; // Save25: active form and hidden mana.
    // Unit::RewardRage's tenths below this realm's whole rage points
    // (ModifyPower(POWER_RAGE, addRage * 10)). Session-only, never saved.
    uint8_t rageTenths=0;
    // Save54 / LAN123: POWER_RUNIC_POWER uses internal tenths too.
    // `mana` remains the displayed whole points, with this carry in [0,9].
    uint8_t runicPowerTenths=0;
    // Hallow's End: the Tricked or Treated marker (24755, SPELL_AURA_DUMMY)
    // the innkeepers' gossip option checks. Session-only authority state.
    uint32_t trickedOrTreatedMs=0;
    uint32_t sourceTeleportMs=0, sourceTeleportQuest=0; // 4.1384 a quest source spell's teleport, pending (authority-only)
    bool dead = false;
    // Save32/wire87: the corpse stays at the death location while its owner
    // moves as a ghost. Health remains zero until authoritative reclaim.
    bool ghost = false, corpseValid = false;
    // PLAYER_FLAGS_IS_OUT_OF_BOUNDS (WorldSession::HandleMovementOpcodes below Map::GetMinHeight): set by the
    // fall into the void, cleared by Player::RepopAtGraveyard. Authority-only, not saved and not on the LAN wire
    // (deviation: the reference keeps it in the saved playerFlags; it only lives from the void death to the release).
    bool outOfBounds = false;
    uint32_t corpseMapId = 0, corpseInstanceId = 0, corpseZoneId = 0;
    uint32_t zoneId = 0; // Terrain-derived local zone; unknown for remote actors.
    // P15 Map::GetSpawnMode of the character's map (its instance's difficulty, 0 outside one) for CONDITION_SPAWNMASK quest
    // gates. Set by the region pass; not saved. P20 LAN272 the owner's progress block carries it to a guest (its markers).
    uint8_t mapSpawnMode = 0;
    // P15 WorldObject::GetAreaId for CONDITION_AREAID quest gates: the area the character reported (playerAreas), set by the
    // region pass like mapSpawnMode; not saved. P20 LAN272 a guest keeps the area it reports (LocalRealm::setLocalArea).
    uint32_t areaId = 0;
    float corpseX = 0, corpseY = 0, corpseZ = 0, corpseOrientation = 0;
    // 4.34 (LAN121) Player::setResurrectRequestData: a resurrection offered to
    // the dead character - its caster (m_resurrectGUID, the one value the
    // network vitals carry), where the caster stood (m_resurrectMap/X/Y/Z, the
    // instance beside it) and the health and mana it restores. Never saved;
    // cleared by a new death, an answer or a return to life.
    uint64_t resurrectGuid = 0;
    uint32_t resurrectMapId = 0, resurrectInstanceId = 0, resurrectHealth = 0, resurrectMana = 0;
    float resurrectX = 0, resurrectY = 0, resurrectZ = 0;
    // Legacy saves skip onboarding; createPlayer opts new identities into it.
    bool introSeen = true;
    std::vector<LocalItemStack> inventory;
    // the four bag slots (INVENTORY_SLOT_BAG_START 19 .. 22); a cell beyond the backpack is a bag's.
    // Save89. An older save's stacks beyond the 16 backpack cells went to the bank, the rest to
    // `pendingSystemMail` (a system letter the realm sends; Save89).
    std::array<LocalItemStack, 4> bags{};
    // Player::GetDivider: the quest a party member shares with this character and who shares it (transient,
    // the owner's network vitals).
    uint32_t questShareId = 0; uint64_t questShareFrom = 0;
    bool questShareConfirm = false; // P20 the quest is asked by SendQuestConfirmAccept (QUEST_FLAGS_PARTY_ACCEPT), not shared (never saved)
    // P20 WorldSession::HandleLogoutRequestOpcode / HandleLogoutCancelOpcode / ShouldLogOut (session state, never saved; the
    // owner's progress block): one serial per request or cancel, its phase (kLocalLogout*), LogoutResponse's LogoutResult
    // (1 in combat, 2 dueling, 3 falling) and flags (kLocalLogoutInstant: Instant; kLocalLogoutHeld: the request sat the
    // character down, rooted and stunned it - CanFreeMove), and the realm time the twenty seconds started (authority only).
    uint32_t logoutSerial = 0; uint8_t logoutPhase = 0, logoutResult = 0, logoutFlags = 0; double logoutStartedAt = 0;
    // P20 LAN268 the owner's newest kill notices (kLocalKill*), oldest first, each with its serial (session state, never
    // saved; the owner's progress block).
    std::array<LocalKillRecord, kLocalKillLogSize> killLog{}; uint32_t killLogSerial = 0;
    std::vector<LocalItemStack> pendingSystemMail;
    std::array<LocalItemStack, kLocalBankSlots> bank{}; // Stable personal bank slots.
    // the bank's bag slots (BANK_SLOT_BAG_START 67 .. 73): how many are bought (PLAYER_BYTES_2's bank bag
    // count, CMSG_BUY_BANK_SLOT), the bags in them and their cells (bag * 36 + slot). Save90.
    uint8_t bankBagSlots = 0;
    // Player::m_resetTalentsCost / m_resetTalentsTime (characters.resettalents_cost/_time), Save91.
    uint32_t resetTalentsCost = 0, resetTalentsTime = 0;
    // the weapon and defense skills below their level maximum (skill line, value); Save94.
    std::vector<std::pair<uint16_t,uint16_t>> weaponSkills;
    // character_queststatus_seasonal: the seasonal quests rewarded and the run (world event cycle) they were
    // rewarded in; Save96.
    std::vector<std::pair<uint32_t,uint32_t>> seasonalRewards;
    // Player::_restBonus (characters.rest_bonus), logout_time and is_logout_resting (Save92), and the
    // session's rest flags (REST_FLAG_IN_TAVERN 1 / IN_CITY 2), _restTime and _innTriggerId.
    float restBonus = 0;
    uint32_t logoutTime = 0; bool logoutResting = false;
    uint8_t restFlags = 0; uint32_t restTime = 0, innTriggerId = 0;
    std::array<LocalItemStack, 7> bankBags{};
    std::array<LocalItemStack, 7 * 36> bankBagItems{};
    // The most recent twelve sales, newest first. IDs never shift when an
    // older row is bought back, so a delayed LAN command cannot buy another row.
    uint32_t buybackSerial = 0;
    std::vector<LocalMerchantBuyback> buyback;
    // Canonical nineteen worn slots. Each reference reserves one inventory
    // copy; equipped items remain in inventory, including paired duplicates.
    std::array<uint32_t, kLocalEquipmentSlotCount> equipment{};
    // Only accepted, unrewarded quests occupy the bounded active log.
    std::vector<LocalQuestProgress> quests;
    // Strictly increasing unique IDs; objective data is no longer needed after
    // rewarding. Kept separate so completed quests never occupy active slots.
    std::vector<uint32_t> completedQuestIds;
    // the daily and weekly quests rewarded in the current reset period
    // (Player::SetDailyQuestStatus / SetWeeklyQuestStatus); the authority
    // drops a record when its period ends (World::ResetDailyQuests). Save46.
    std::vector<LocalTimedQuestReward> timedQuestRewards;
    // P15 Player::SetRewardedQuest of a repeatable (daily, weekly, monthly or plain repeatable) quest: m_RewardedQuests keeps
    // it after the first reward, and only Player::SatisfyQuestPreviousQuest's IsQuestRewarded reads it (GetQuestRewardStatus
    // and GetQuestStatus ignore it for a repeatable). Sorted, unique, at most kLocalMaxRewardedRepeatableQuests. Save108;
    // P20 LAN272 a guest's copy holds the ones a chain gate names (the owner's progress block, writeMarkerState).
    std::vector<uint32_t> rewardedRepeatableQuests;
    // Standalone reputation is authoritative character progression. Only
    // factions this character has actually met/changed are retained; an absent
    // faction reads as neutral (0). Save34/LAN89.
    std::vector<LocalReputationEntry> reputations;
    // runtime-only (never saved, never sent): the factions whose next
    // fractional reputation change rounds up (FactionState::roundedUp).
    std::vector<uint32_t> reputationRoundUp;
    // Save34 migration marker. Runtime-only: old saves/new characters seed the
    // matching Faction.dbc base standings once; Save34+ restores exact state.
    bool migrateLegacyReputation = true;
    bool migrateReputationFlags = true; // 4.1001 a save before 88 carried no faction flags
    // Save36/LAN91. Bit 0 is the normal world; additional bits are authored
    // script phases. Script variables are generic persistent event state.
    uint32_t phaseMask = 1;
    std::vector<LocalScriptState> scriptStates;
    std::vector<LocalScriptTimer> scriptTimers;
    // 5.4 vehicle occupancy is session-only. Saving an active seat would leave
    // a character attached to an actor that may not exist after reconnect.
    uint64_t vehicleGuid = 0;
    uint32_t vehicleId = 0;
    uint8_t vehicleSeat = 0;
    bool vehicleControl = false;
    // Authority-only distance budget, replenished by simulation time rather
    // than packets. A guest cannot gain movement by flooding position reports.
    float vehicleMoveAllowance = 0;
    // Save38 remembers only the exit-script identity, never a live actor/seat.
    uint32_t vehicleRecoveryId = 0;
    uint32_t vehicleRideRemainingMs = 0; // 4.1224 a timed CONTROL_VEHICLE ride: the aura's expiry ends it
    // Save39: edge membership survives reload, so standing inside an area does
    // not repeatedly award entry credit. Instance transfers create new edges.
    std::vector<uint32_t> scriptAreaIds;
    uint32_t scriptAreaInstanceId = 0;
    LocalEscortProgress escort; // Save40: exact route cursor, position, wait and online timeout.
    std::vector<uint32_t> knownSpells;
    std::vector<LocalHealingAuraView> healingAuras; // transient presentation only; never saved
    // Creature-cast periodic damage on this character: transient presentation
    // derived by the authority (never saved), drawn as harmful auras.
    std::vector<LocalHealingAuraView> harmfulAuras;
    std::vector<LocalOwnerAuraView> publicAuraIcons;
    bool publicAuraIconsReady=false; // guest remote presentation, never saved/owner Progress/input.
    // 2.40: the gossip page open with a creature (Player::PlayerTalkClass);
    // authority state mirrored to the owner's client, never saved.
    LocalGossipState gossip;
    // LAN107: creature knockbacks (SMSG_MOVE_KNOCK_BACK) - the sequence rises
    // per knockback and the owning client applies the newest one once - and
    // the school lockouts of creature interrupts.
    uint32_t knockbackSequence=0;
    float knockbackCos=0,knockbackSin=0,knockbackSpeedXY=0,knockbackSpeedZ=0;
    // 4.51 (LAN122) Spell::EffectCharge's MotionMaster::MoveCharge - the point
    // and the speed; the sequence rises per charge and the owning client runs
    // the newest one once.
    uint32_t chargeSequence=0;
    float chargeX=0,chargeY=0,chargeZ=0,chargeSpeed=0;
    std::vector<LocalSchoolLockout> schoolLockouts;
    // Diminishing returns for creature controls on this character
    // (Unit::GetDiminishing/IncrDiminishing). Authority-only; never saved or
    // replicated - the diminished duration travels in harmfulAuras.
    std::vector<LocalNpcDiminishing> diminishing;
    // a passive talent proc's internal cooldown (spell_proc Cooldown): the talent has no
    // aura application to hold it. Authority-only; neither save nor LAN.
    std::array<std::pair<uint32_t,uint32_t>,4> passiveProcCooldowns{};
    uint8_t hotStreakCrits=0; // 4.555 spell_mage_hot_streak _critStreak (not saved)
    std::vector<LocalStatAura> statAuras; // timed recipient effects; shield capacity is bounded against content
    // What this character projects, and what it currently receives. The emitter
    // is saved; the derived applications are rebuilt by the authority and never
    // saved or accepted from a client. See include/game/local_area_aura.hpp.
    std::vector<LocalAreaAuraEmitter> areaEmitters;
    std::vector<LocalAreaAuraApplication> areaAuras;
    std::vector<std::pair<uint32_t,uint8_t>> talents; // talent ID and learned rank (1..5), at most 71 points
    // Save47/LAN112: Dual Talent Specialization (Player::m_specsCount,
    // m_activeSpec). `talents` and `glyphs` always hold the ACTIVE group, so
    // every rule that reads them reads the live specialization; the other
    // group waits in the inactive fields and trades places in ActivateSpec.
    // `inactiveTalentSpells` are the talent-based spells (a talent's own
    // spell and trainer ranks of it) the other group knows - the reference's
    // per-spec spell mask (Player::GetLearnSpellSpecMask).
    uint8_t talentGroupCount = 1, activeTalentGroup = 0;
    std::vector<std::pair<uint32_t,uint8_t>> inactiveTalents;
    std::vector<uint32_t> inactiveTalentSpells;
    // GlyphProperties.dbc ids by socket (Player::m_Glyphs[spec][slot]); zero is
    // an empty socket.
    std::array<uint16_t,6> glyphs{}, inactiveGlyphs{};

    // Trade-skill recipes this character has been taught. Separate from
    // knownSpells because a recipe is not cast at anything: it is crafted, and
    // the rules that gate it are skill points rather than mana and range.
    std::vector<uint32_t> knownRecipes;
    std::vector<LocalCooldown> cooldowns;
    std::vector<LocalCategoryCooldown> categoryCooldowns;
    bool migrateLegacyCooldowns=false; // Preserved until imported category metadata is available.
    // Six independent base-rune timers, authority-owned; save format 9.
    LocalRuneCooldowns runeCooldownMs{};
    // current types are authority-session state, projected to LAN/UI but
    // not saved. InitRunes starts base types; 4.63 binds supported timed auras.
    LocalRuneTypes runeTypes = kLocalBaseRuneTypes;
    std::array<LocalRuneConversionOwner,6> runeOwners{}; // Authority-only; neither save nor LAN.
    // each rune's grace (Runes::runes[i].GracePeriod): authority-only,
    // never saved or sent (Player::InitRunes starts it at zero).
    LocalRuneGrace runeGraceMs{};
    // Owner-only cast progress; active casts are cancelled on load/reconnect.
    uint32_t castingSpellId = 0, castRemainingMs = 0, castTotalMs = 0, globalCooldownMs = 0;
    uint32_t weaponChangeTimerMs = 0; // 4.1013 Player::m_weaponChangeTimer (not saved)
    uint32_t itemDurationMs = 0; // 4.1018 the part second Player::UpdateItemDuration has not counted (not saved)
    uint32_t castSequence = 0, castPushbackMs = 0; // Session-only owner presentation; never saved.
    uint64_t nextCostModGeneration=0, castCostModGeneration=0;
    uint32_t castPreparedCost=0, castCostModSpellId=0;
    bool castCostPrepared=false; // Prepare-time power cost is retained through expiry/refresh. Never saved.
    uint8_t castPushbackCount = 0; // Authority-only, at most two damaging hits per cast.
    uint64_t castTarget = 0;
    // the cast in progress is a channel (SPELL_STATE_CASTING): it
    // started at once and runs castRemainingMs down at castTarget.
    bool castChanneling = false;
    // P15 a script's channel of the character outside its cast slot (Unit::CastSpell of a triggered SPELL_ATTR1_CHANNELED
    // spell with no duration - the Ribbon Pole's ribbon, spell_midsummer_ribbon_pole): the spell and its channel object
    // (UNIT_CHANNEL_SPELL / UNIT_FIELD_CHANNEL_OBJECT). It ends when the script removes it or the character starts a cast
    // (Spell::prepare's InterruptNonMeleeSpells). Session-only on the authority: neither saved nor on the LAN wire.
    uint32_t auraChannelSpell = 0;
    uint64_t auraChannelTarget = 0;
    // P16 4.1900 SPELL_AURA_OVERRIDE_SPELLS' OverrideSpellData id (PLAYER_FIELD_BYTES2's low 16 bits, AuraEffect::
    // HandleAuraOverrideSpells): the client's override action bar (bonus page 5, actions 121-130) shows that row's spells.
    // Set by the script that gives the aura (Frenzied Bloodthirst: 241); session state, on the LAN wire (LAN263), not saved.
    uint32_t overrideSpellsId = 0;
    LocalCastStatus castStatus = LocalCastStatus::None;
    // Owner-only, session-local successful cast events, including instant spells
    // with no cooldown. Failed/interrupted casts never advance this serial.
    uint32_t castRevision = 0, lastCastSpellId = 0;
    uint64_t lastCastTarget = 0;
    // Envenom's caster aura (session-local): its spell and the time it has
    // left - Unit::CalcSpellDuration of the points spent.
    uint32_t envenomSpellId = 0, envenomRemainingMs = 0;
    // 2.89: a glyph being inscribed - the glyph item whose on-use spell is the
    // cast in progress, and the socket it goes to (Spell::m_glyphIndex).
    // Session-only like the rest of the cast; zero item is no item cast.
    uint32_t castItemId = 0;
    uint8_t castGlyphSocket = 0;
    // Authority-only origin used to interrupt movement and map/instance travel.
    float castOriginX = 0, castOriginY = 0, castOriginZ = 0;
    uint32_t castOriginMap = 0, castOriginInstance = 0;
    // Runtime values are kept on the authority; cooldowns are persisted.
    uint64_t attackTarget = 0;
    bool preyOnTheWeak = false; // 4.659 (authority-only) spell_rog_prey_on_the_weak holds 58670
    uint32_t naturesGuardianCooldownMs = 0; // 4.673 (authority-only) the talent proc's 30 s spell_proc cooldown
    uint32_t setupCooldownMs = 0; // 4.680 (authority-only) Setup's 1 s spell_proc cooldown
    uint32_t unfairAdvantageCooldownMs = 0; // 4.684 (authority-only) Unfair Advantage's 1 s spell_proc cooldown
    uint32_t enduringWinterCooldownMs = 0; // 4.686 (authority-only) Enduring Winter's 6 s spell_proc cooldown
    uint32_t nightfallCooldownMs = 0; // 4.693 (authority-only) Nightfall's 6 s spell_proc cooldown
    uint32_t eclipseLunarCooldownMs = 0, eclipseSolarCooldownMs = 0; // 4.700 (authority-only) spell_dru_eclipse's 30 s cooldowns
    uint64_t shieldBrokenCasterTransient = 0; // 4.735 (authority-only) the caster of a Power Word: Shield the last hit spent
    bool iceBarrierBrokenTransient = false; // 4.734 (authority-only) the last hit spent an Ice Barrier
    uint32_t mageAbsorbedTransient = 0; // 4.733 (authority-only) what the mage's wards, Ice Barrier and Mana Shield absorbed of the last hit
    uint32_t shieldAbsorbedTransient = 0; // 4.732 (authority-only) what Power Word: Shield absorbed of the last hit
    uint32_t scentOfBloodMs = 0; uint8_t scentOfBloodStacks = 0; // 4.709 (authority-only) 50421's time and stacks
    // Unit::AddExtraAttacks / _lastExtraAttackSpell: swings run at the next update.
    uint64_t extraAttackTarget = 0; uint32_t lastExtraAttackSpell = 0; uint8_t pendingExtraAttacks = 0;
    // Encounter-local combo state. Only target/points are sent to the owner;
    // the authority epoch prevents reuse after NPC reset or respawn.
    uint64_t comboTarget=0;
    uint64_t comboTargetEpoch=0;uint32_t comboPositionRevision=0;
    // PLAYER_BYTES_3's inebriation (0..100) and the sobering timer
    // (Player::Update: one point every 9 s, HandleSobering). Save71.
    uint8_t drunk=0;uint32_t drunkTimerMs=0;
    uint8_t comboPoints=0;
    float attackTimer = 0, deadTimer = 0;
    float offHandTimer=0;
    // CURRENT_MELEE_SPELL: a next-swing attack (Heroic Strike, Maul,
    // Raptor Strike) waiting for the next main-hand swing at its target.
    // Runtime only, like attackTimer.
    uint32_t nextSwingSpellId=0;uint64_t nextSwingTarget=0;
    // AURA_STATE_DEFENSE: the reactive timer (Unit::StartReactiveTimer,
    // REACTIVE_TIMER_START 5 s) after a dodge, parry or block. Runtime only.
    uint32_t defenseStateMs=0;
    // Rune Strike's enabling aura (56817): a Death Knight that dodges or
    // parries may replace its next main-hand swing for five seconds. This is
    // deliberately separate from AURA_STATE_DEFENSE: a block enables Revenge
    // but must not enable Rune Strike. Runtime only.
    uint32_t runeStrikeStateMs=0;
    // AURA_STATE_HUNTER_PARRY (REACTIVE_HUNTER_PARRY, 5 s after a hunter
    // parries: Counterattack) and the Victorious aura (32216, 20 s after a
    // warrior's killing blow on an experience or honor target: Victory Rush's
    // AURA_STATE_WARRIOR_VICTORY_RUSH). Runtime only, like defenseStateMs.
    uint32_t hunterParryStateMs=0,victoriousMs=0;
    uint32_t ghostWolfRegenMs=0; // 4.452 Glyph of Ghost Wolf: elapsed time of 2645's OBS_MOD_HEALTH (5 s period)
    uint32_t overpowerReactiveMs=0,overpowerReadyMs=0; // 4.436 REACTIVE_OVERPOWER (4 s), Glyph of Overpower's 68051 (6 s, one charge)
    // ThreatManager::RegisterRedirectThreat (Misdirection): the unit the
    // character's threat goes to, while the redirecting aura lasts. Runtime only.
    uint64_t threatRedirectGuid=0;uint32_t threatRedirectSpell=0;uint8_t threatRedirectPct=0;
    float meleePeriodMain=0,meleePeriodOff=0; // Authority-only period used to preserve swing progress across aura changes.
    uint32_t rangedPeriodMs=0; // 3.61 authority-only: the ranged period the running ranged timer was scaled for.
    uint32_t meleeWeaponMain=0,meleeWeaponOff=0,meleeForm=0;
    std::array<LocalMeleeView,4> meleeViews{};uint32_t meleeSerial=0,meleeViewPositionRevision=0; // Owner-only transient presentation window.
    uint32_t druidManaCapacity=0; // Derived maximum caster mana, owner wire only; rebuilt on load.
    uint32_t regenerationTickMs=0; // Authority-only two-second health/decay cadence.
    uint32_t manaRegenSubMilli=0; // Authority-only millionths; saved thousandths stay compatible.
    uint32_t manaRegenDelayMs=0,resourceRegenRemainder=0; // Save24: delay and thousandths of a resource unit.
    bool gameplayInitialized = false;
    uint32_t rangedAutoSpellId=0,rangedWeapon=0,rangedRemainingMs=0;
    uint64_t rangedTarget=0;
    float rangedOriginX=0,rangedOriginY=0,rangedOriginZ=0;
    uint32_t rangedOriginRevision=0;
    uint32_t returnMapId = 0, returnInstanceId = 0;
    float returnX = 0, returnY = 0, returnZ = 0, returnOrientation = 0;
    bool hasInstanceReturn = false;
    float portalCooldown = 0;
    // Flight points this character has visited. Retail sells a flight only to
    // a node the player has already discovered, and that rule is what keeps a
    // level-one character from crossing the continent in a minute.
    std::vector<uint32_t> knownTaxiNodes;
    uint16_t ridingSkill = 0; // Riding: untrained, apprentice 75, journeyman 150, expert 225, artisan 300 (4.373).
    // Player::m_Played_time: seconds in the world, all told and at this level (playedLevelOf the level it counts).
    uint32_t playedTotal = 0, playedLevel = 0; uint8_t playedLevelOf = 0;
    bool coldWeatherFlying = false; // 4.373 Cold Weather Flying (54197): Player::canFlyInZone's Northrend requirement
    bool migrateLegacyRiding = false; // Save16 encodes a pending migration as reserved riding value 65535.
    // A taxi flight in progress. Persisted with the character, so a save made
    // mid-flight resumes rather than dropping the player out of the sky.
    LocalFlightState flight;
    // Transport the character is standing on, and where on its hull. Position
    // is stored as an offset so the passenger rides with the hull instead of
    // being teleported to it every tick.
    uint32_t transportEntry = 0;
    float transportOffsetX = 0, transportOffsetY = 0, transportOffsetZ = 0;
    float transportLastYaw = 0;
    // Professions learned from a trainer. Bounded like every other per-character
    // list here; retail allows two primaries and the secondaries, so the cap is
    // a corruption guard rather than a limit a player can reach.
    std::vector<LocalProfessionSkill> professions;
    // Where the innkeeper this character last spoke to stands, and how long
    // until they can return to it. The position is the innkeeper's own, so
    // nothing about home is invented; an unbound character has hasHome false
    // and simply cannot use it.
    bool hasHome = false;
    uint32_t homeMapId = 0;
    float homeX = 0, homeY = 0, homeZ = 0, homeOrientation = 0;
    float hearthCooldown = 0;
    // What the owner's own client last said about how this character is moving;
    // see kLocalMovementFalling. Reported alongside the position and never
    // saved: it describes this instant, not the character.
    uint8_t movementState = 0;
    // P20 LAN267 the owner client's MovementInfo input flags (kLocalMoveReportMask: direction, turn, pitch, walk, fall, swim,
    // ascend / descend, fly), its pitch and its jump count - what AzerothCore relays to the other clients in the MSG_MOVE_*
    // broadcasts. Reported with the position like movementState; never saved.
    uint32_t moveFlags = 0; float movePitch = 0; uint8_t jumpSerial = 0;
    // UNIT_FIELD_BYTES_1's stand state (Unit::SetStandState): 0 stand,
    // 1 sit, 3 sleep, 8 kneel - what CMSG_STANDSTATECHANGE accepts. Session
    // state, never saved: the reference stands every character up at login
    // (HandlePlayerLogin). A sitting character stands when it moves or turns
    // (WorldSession::HandleMovementOpcodes): the sitAnchor fields are where
    // it sat, on the authority only.
    uint8_t standState = 0;
    uint32_t sitAnchorMap = 0;
    float sitAnchorX = 0, sitAnchorY = 0, sitAnchorZ = 0, sitAnchorOrientation = 0;
    uint32_t mountSpellId = 0; // session-only; learned spell remains in persistent knownSpells
    uint32_t mountTimedMs = 0; // P13 session-only: what is left of a timed MOUNTED aura (the Pink Elekk 49908) while mountSpellId holds it
    // Player::m_lastPotionId: the potion used in combat whose cooldown
    // starts when combat ends (Player::UpdatePotionCooldown); until then every
    // potion is SPELL_FAILED_NOT_READY. Authority-only, never saved (the
    // reference does not keep it across a login either).
    uint32_t lastPotionItem = 0;

    // The fall in progress, measured by the authority alone. `fallStartZ` is the
    // height the descent began at and `fallRevision` the positionRevision it
    // began under - a relocation bumps that and abandons the measurement, which
    // is what stops a portal, a flight or the below-the-world rescue from
    // arriving as a fall. Runtime only, like attackTimer.
    bool falling = false;
    // Player::m_MirrorTimer[BREATH_TIMER] / [FIRE_TIMER] (-1 DISABLED_MIRROR_TIMER), the breath bar's maximum and
    // its scale (-1 while it runs down, +10 while it refills); host-authored, the breath travels in the vitals.
    int32_t breathMs = -1, breathMaxMs = 0, fireMs = -1; int8_t breathScale = 0;
    // the FATIGUE mirror timer (getMaxTimer: 60 s) of dark water, as the breath timer (LAN204).
    int32_t fatigueMs = -1; int8_t fatigueScale = 0;
    uint32_t liquidAuraSpell = 0; int32_t liquidAuraMs = 0; // 4.970 the liquid's SpellId held and its tick (runtime only)
    float fallStartZ = 0;
    uint32_t fallRevision = 0;
    // the Brewfest rental ram's speed state (kLocalBrewfestRam*: active, the pace, the neutral level's slow, the
    // exhaustion); host-authored in the vitals (LAN247), never saved - a reload ends the ram.
    uint8_t brewfestRam = 0;
};
// LocalRealmPlayer::brewfestRam: bits 0-1 the pace (1 Ram - Trot 42992, 2 Canter 42993, 3 Gallop 42994), the
// neutral level's MOD_DECREASE_SPEED -50 (43310 EFFECT_0), Exhausted Ram 43332 (-85), and the ram itself.
inline constexpr uint8_t kLocalBrewfestRamPaceMask=0x03, kLocalBrewfestRamDecrease=0x04, kLocalBrewfestRamExhausted=0x08,
    kLocalBrewfestRamActive=0x80;
inline bool localValidBrewfestRam(uint8_t v){return !v||((v&kLocalBrewfestRamActive)&&!(v&0x70));}
/// Unit::UpdateSpeed(MOVE_RUN) of the rider: MOD_INCREASE_MOUNTED_SPEED of the pace (25 / 100 / 185) on the base bonus,
/// capped by the largest USE_NORMAL_MOVEMENT_SPEED (43310's 3, the pace's 9 / 14 / 20, Exhausted Ram's 1) over the
/// player base run speed 7; then the strongest MOD_DECREASE_SPEED (-50, -85) as a slow percent.
inline float localBrewfestRamRunMultiplier(uint8_t ram,float base) {
    static constexpr int32_t kPaceSpeed[4]={0,25,100,185},kPaceNormal[4]={3,9,14,20};
    const uint8_t pace=ram&kLocalBrewfestRamPaceMask;
    return std::min(base*(1.f+float(kPaceSpeed[pace])/100.f),float(kPaceNormal[pace])/7.f);
}
inline uint8_t localBrewfestRamSlowPercent(uint8_t ram) {
    return (ram&kLocalBrewfestRamExhausted)?85:(ram&kLocalBrewfestRamDecrease)?50:0;
}
// Player::GetNextResetTalentsCost: 1, 5 and 10 gold, then 5 gold more per reset up to 50 gold; a month
// (30 days) since the last reset takes 5 gold off per month, to no less than 10 gold.
inline uint32_t localNextResetTalentsCost(const LocalRealmPlayer& p, uint32_t now) {
    constexpr uint32_t gold = 10000, month = 30u * 24u * 3600u;
    if (p.resetTalentsCost < 1 * gold) return 1 * gold;
    if (p.resetTalentsCost < 5 * gold) return 5 * gold;
    if (p.resetTalentsCost < 10 * gold) return 10 * gold;
    const uint64_t months = now > p.resetTalentsTime ? (now - p.resetTalentsTime) / month : 0;
    if (months > 0) {
        const int64_t cost = int64_t(p.resetTalentsCost) - int64_t(5 * gold) * int64_t(months);
        return cost < int64_t(10 * gold) ? 10 * gold : uint32_t(cost);
    }
    return std::min<uint32_t>(p.resetTalentsCost + 5 * gold, 50 * gold);
}

inline bool validLocalVehicleState(const LocalRealmPlayer& p) {
    if (!p.vehicleGuid) return !p.vehicleId && !p.vehicleSeat && !p.vehicleControl;
    return p.vehicleId && p.vehicleSeat < 8 && !p.dead && !p.ghost && p.health &&
        !p.flight.active && !p.transportEntry &&
        (p.vehicleGuid & 0xffff000000000000ULL) == 0xf130000000000000ULL &&
        uint32_t((p.vehicleGuid >> 32) & 0xffff) == p.instanceId;
}
inline void copyLocalVehicleState(LocalRealmPlayer& to, const LocalRealmPlayer& from) {
    to.vehicleGuid=from.vehicleGuid;to.vehicleId=from.vehicleId;
    to.vehicleSeat=from.vehicleSeat;to.vehicleControl=from.vehicleControl;
}
inline int32_t localScriptState(const LocalRealmPlayer& player, uint32_t scriptId) {
    const auto found = std::lower_bound(player.scriptStates.begin(), player.scriptStates.end(), scriptId,
        [](const LocalScriptState& state, uint32_t id) { return state.scriptId < id; });
    return found != player.scriptStates.end() && found->scriptId == scriptId ? found->value : 0;
}
inline bool localSetScriptState(LocalRealmPlayer& player, uint32_t scriptId, int32_t value) {
    if (!scriptId) return false;
    auto found = std::lower_bound(player.scriptStates.begin(), player.scriptStates.end(), scriptId,
        [](const LocalScriptState& state, uint32_t id) { return state.scriptId < id; });
    if (found != player.scriptStates.end() && found->scriptId == scriptId) {
        if (!value) player.scriptStates.erase(found);
        else found->value = value;
        return true;
    }
    if (!value) return true;
    if (player.scriptStates.size() >= kLocalMaxScriptStates) return false;
    player.scriptStates.insert(found, LocalScriptState{scriptId, value});
    return true;
}
inline bool localScriptConditionMatches(const LocalRealmPlayer& player, uint32_t scriptId, int32_t value) {
    return !scriptId || localScriptState(player, scriptId) == value;
}
inline bool localSetScriptTimer(LocalRealmPlayer& player, uint32_t timerId, uint32_t remainingMs) {
    if (!timerId || !remainingMs) return false;
    auto found = std::lower_bound(player.scriptTimers.begin(), player.scriptTimers.end(), timerId,
        [](const LocalScriptTimer& timer, uint32_t id) { return timer.timerId < id; });
    if (found != player.scriptTimers.end() && found->timerId == timerId) { found->remainingMs = remainingMs; return true; }
    if (player.scriptTimers.size() >= kLocalMaxScriptTimers) return false;
    player.scriptTimers.insert(found, LocalScriptTimer{timerId, remainingMs});
    return true;
}
inline bool localCancelScriptTimer(LocalRealmPlayer& player, uint32_t timerId) {
    if (!timerId) return false;
    const auto found = std::lower_bound(player.scriptTimers.begin(), player.scriptTimers.end(), timerId,
        [](const LocalScriptTimer& timer, uint32_t id) { return timer.timerId < id; });
    if (found == player.scriptTimers.end() || found->timerId != timerId) return true;
    player.scriptTimers.erase(found);
    return true;
}
inline bool localApplyScriptMutation(LocalRealmPlayer& player, uint32_t requiredScriptId, int32_t requiredValue,
                                     uint32_t scriptId, LocalScriptValueOp valueOp, int32_t value,
                                     uint32_t addPhaseMask, uint32_t removePhaseMask) {
    if (!validLocalScriptMutation(scriptId, valueOp, value, addPhaseMask, removePhaseMask) ||
        !localScriptConditionMatches(player, requiredScriptId, requiredValue)) return false;
    const uint32_t nextPhaseMask = (player.phaseMask | addPhaseMask) & ~removePhaseMask;
    if (!nextPhaseMask) return false;
    LocalRealmPlayer staged; staged.phaseMask = player.phaseMask; staged.scriptStates = player.scriptStates;
    if (valueOp != LocalScriptValueOp::None) {
        const int64_t current = localScriptState(staged, scriptId);
        const int64_t next = valueOp == LocalScriptValueOp::Set ? int64_t(value) : current + int64_t(value);
        if (next < INT32_MIN || next > INT32_MAX) return false;
        if (next && !localScriptState(staged, scriptId) && staged.scriptStates.size() >= kLocalMaxScriptStates) return false;
        if (!localSetScriptState(staged, scriptId, int32_t(next))) return false;
    }
    player.phaseMask = nextPhaseMask;
    player.scriptStates = std::move(staged.scriptStates);
    return true;
}
inline bool localScriptTriggerMatches(const LocalRealmPlayer& player, const LocalScriptTrigger& trigger) {
    return localScriptConditionMatches(player, trigger.requiredScriptId, trigger.requiredValue);
}
inline bool localApplyScriptTrigger(LocalRealmPlayer& player, const LocalScriptTrigger& trigger) {
    if (!validLocalScriptTrigger(trigger) || !localScriptTriggerMatches(player, trigger)) return false;
    LocalRealmPlayer staged; staged.phaseMask = player.phaseMask; staged.scriptStates = player.scriptStates; staged.scriptTimers = player.scriptTimers;
    const bool hasMutation = trigger.valueOp != LocalScriptValueOp::None || trigger.addPhaseMask || trigger.removePhaseMask;
    if (hasMutation && !localApplyScriptMutation(staged, trigger.requiredScriptId, trigger.requiredValue, trigger.scriptId,
                                                trigger.valueOp, trigger.value, trigger.addPhaseMask, trigger.removePhaseMask)) return false;
    if (trigger.cancelTimerId && !localCancelScriptTimer(staged, trigger.cancelTimerId)) return false;
    if (trigger.scheduleTimerId && !localSetScriptTimer(staged, trigger.scheduleTimerId, trigger.scheduleDelayMs)) return false;
    player.phaseMask = staged.phaseMask;
    player.scriptStates = std::move(staged.scriptStates);
    player.scriptTimers = std::move(staged.scriptTimers);
    return true;
}
inline bool localApplyScriptTimerAction(LocalRealmPlayer& player, const LocalScriptTimerAction& action) {
    if (!validLocalScriptTimerAction(action) || !localScriptConditionMatches(player, action.requiredScriptId, action.requiredValue)) return false;
    return localApplyScriptTrigger(player,localScriptTimerTransition(action));
}
inline bool localPhaseVisible(uint32_t playerPhaseMask, uint32_t requiredMask, uint32_t excludedMask) {
    if (!playerPhaseMask) return false;
    if (excludedMask && (playerPhaseMask & excludedMask)) return false;
    return !requiredMask || (playerPhaseMask & requiredMask) != 0;
}

/// Standalone reputation helpers. The rank is the item_template convention
/// (0=Hated .. 7=Exalted); standing is clamped to the WotLK range.
inline int32_t localReputationStanding(const LocalRealmPlayer& player, uint32_t factionId) {
    if (!factionId) return 0;
    const auto found = std::find_if(player.reputations.begin(), player.reputations.end(),
        [&](const LocalReputationEntry& row) { return row.factionId == factionId; });
    return found == player.reputations.end() ? 0 : found->standing;
}
inline uint8_t localReputationRank(const LocalRealmPlayer& player, uint32_t factionId) {
    const auto& standing = reputationStandingFor(localReputationStanding(player, factionId));
    return uint8_t(std::clamp(standing.id - 1, 0, 7));
}
inline bool localMeetsReputation(const LocalRealmPlayer& player, uint32_t factionId, uint8_t requiredRank) {
    return factionId == 0 || (requiredRank < 8 && localReputationRank(player, factionId) >= requiredRank);
}
inline bool localChangeReputation(LocalRealmPlayer& player, uint32_t factionId, int32_t delta) {
    if (!factionId || !delta) return false;
    auto found = std::lower_bound(player.reputations.begin(), player.reputations.end(), factionId,
        [](const LocalReputationEntry& row, uint32_t id) { return row.factionId < id; });
    const int32_t old = found != player.reputations.end() && found->factionId == factionId ? found->standing : 0;
    const int64_t changed = std::clamp<int64_t>(int64_t(old) + delta, -42000, 42999);
    if (changed == old) return false;
    if (found == player.reputations.end() || found->factionId != factionId) {
        if (player.reputations.size() >= kLocalMaxReputations) return false;
        player.reputations.insert(found, LocalReputationEntry{factionId, int32_t(changed)});
    } else found->standing = int32_t(changed);
    return true;
}
inline bool validLocalReputations(const LocalRealmPlayer& player) {
    if (player.reputations.size() > kLocalMaxReputations) return false;
    uint32_t previous = 0;
    for (const auto& row : player.reputations) {
        if (!row.factionId || row.factionId <= previous || row.standing < -42000 || row.standing > 42999) return false;
        previous = row.factionId;
    }
    return true;
}

// ItemLimitCategory.dbc: MaxCount items of a category (mode 0,
// ITEM_LIMIT_CATEGORY_MODE_HAVE: owned; 1, _EQUIP: equipped at once).
struct LocalItemLimitCategory { uint32_t id=0; uint16_t maxCount=0; uint8_t mode=0; };
// TotemCategory.dbc: a tool category's type and mask
// (Player::IsTotemCategoryCompatiableWith) and its name.
struct LocalTotemCategory { uint32_t id=0, type=0, mask=0; std::string name; };
// ItemExtendedCost.dbc (ItemExtendedCostEntryfmt "niiiiiiiiiiiiiix"): honor, arena
// points, the lowest arena slot whose team counts, five turn-in items with counts and the
// personal arena rating a purchase needs (Player::BuyItemFromVendorSlot).
struct LocalItemExtendedCost {
    uint32_t id=0, honorPoints=0, arenaPoints=0, arenaSlot=0;
    std::array<uint32_t,5> items{}, counts{};
    uint32_t personalRating=0;
};
struct LocalItemDefinition {
    uint32_t id = 0, displayId = 0;
    // Original item_template provenance; unknown authored templates are not
    // implicitly consumables. Arena cleanup must test both Class and Flags.
    uint8_t sourceItemClass = 255;
    uint32_t sourceItemFlags = 0;
    bool isConjuredConsumable() const { return sourceItemClass == 0 && (sourceItemFlags & 2U); }
    std::string name;
    uint32_t requiredReputationFaction = 0;
    uint8_t requiredReputationRank = 0; // 0=Hated .. 7=Exalted, item_template convention.

    uint16_t stack = 1;
    // item_template.maxcount (0: no limit) and ItemLimitCategory, read by
    // Player::CanTakeMoreSimilarItems before any bag room.
    uint32_t maxCount = 0;
    uint16_t itemLimitCategory = 0;
    // item_template.ItemLevel and Quality of a wearable item (ItemTemplate::GetItemLevelIncludingQuality).
    uint16_t itemLevel = 0;
    uint8_t quality = 0;
    // item_template.TotemCategory, and RequiredSkill / RequiredSkillRank
    // on the items that carry one (IsTotemCategoryCompatiableWith's skill
    // arm is their one reader; the catalog patch writes them nowhere else).
    uint16_t totemCategory = 0, requiredSkill = 0, requiredSkillRank = 0;
    // slot retains legacy schema-1/catalog meaning. Use inventoryType through
    // localEquipmentSlotMask for runtime equipment compatibility.
    uint8_t slot = 0, inventoryType = 0;
    uint32_t maxHealth = 0, attack = 0, armor = 0, heal = 0, mana = 0, value = 0;
    // item_template.StartQuest: using the item begins that quest.
    uint32_t startQuest = 0;
    // an on-use spell whose only effect is SPELL_EFFECT_CREATE_ITEM on
    // the user (Spell::EffectCreateItem): the reagents it takes, the spell
    // focus it needs nearby (GAMEOBJECT_TYPE_SPELL_FOCUS), whether the used
    // item is spent, its recovery time. Zero spellId: none.
    struct UseCreateFocus { uint32_t mapId = 0; float x = 0, y = 0, z = 0, radius = 0; uint32_t phaseMask = 0, objectEntry = 0; }; // 4.1462 phaseMask: the place's phase (0 any)
    // objectEntry: a spell focus no spawn places but an installed script summons (Acolyte Magaz's Summoning Circle 92388):
    // the place is any such summoned object of the user's map and instance, within radius of it (GameObjectFocusCheck).
    struct UseCreate {
        uint32_t spellId = 0, itemId = 0, cooldownMs = 0;
        uint32_t channelMs = 0; // 4.1154 a channel whose periodic tick at its end makes the item (spell_q12619_emblazon_runeblade)
        uint16_t count = 1;
        bool consume = false;
        std::vector<LocalItemStack> reagents;
        std::vector<UseCreateFocus> focus;
        // TARGET_UNIT_NEARBY_ENTRY's creature: one of these entries (alive, or a corpse) within the distance.
        std::vector<uint32_t> nearCreatures; float nearCreatureDistance = 0; bool nearCreatureDead = false;
        uint32_t areaGroupId = 0; // 4.1486 Spell.dbc AreaGroupId (SpellInfo::CheckLocation): the zone or area the use needs
        // a SpellScript's roll_chance_i between two CREATE_ITEM casts (chancePct for itemId, else altItemId), and its
        // CheckCast on a quest in the log that is not complete (spell_item_demon_broiled_surprise).
        uint8_t chancePct = 100; uint32_t altItemId = 0; uint16_t altCount = 0; uint32_t questIncomplete = 0;
        // spell_q9452_cast_net: the other outcome casts a summon at the user instead (altSummonEntry, TEMPSUMMON_TIMED_DESPAWN).
        uint32_t altSummonEntry = 0, altSummonMs = 0;
    } useCreate;
    // an on-use spell whose only effect is SPELL_EFFECT_SEND_EVENT of an event the realm runs
    // (local_event_scripts.hpp): its cast time, the spell focus nearby, a spent charge, the
    // recovery; the user is the event's source and (an effect at TARGET_UNIT_CASTER) its target.
    struct UseEvent {
        uint32_t spellId = 0, eventId = 0, cooldownMs = 0, castMs = 0;
        uint32_t reputationFaction = 0, reputationAmount = 0; // 4.1420 SPELL_EFFECT_REPUTATION for the user
        uint32_t userInvisibility = 0; // 4.1421 a TRIGGER_SPELL of Invisibility (32612) at the user
        uint32_t userAura = 0; // 4.1451 a character phase aura at the user (its own effect or a TRIGGER_SPELL of it)
        std::vector<uint32_t> questComplete; // 4.1166 SPELL_EFFECT_QUEST_COMPLETE (Spell::EffectQuestComplete) of these quests at the user
        // P15 Spell::EffectQuestComplete of a QUEST_FLAGS_TRACKING quest outside the user's log: CanTakeQuest, then SetRewardedQuest
        // (the Dalaran Teleport Crystal Flag 12845 of Teleport to Violet Stand 42953).
        std::vector<uint32_t> flagQuests;
        std::vector<uint32_t> credits; // 4.1190 KILL_CREDIT / KILL_CREDIT2 for the user (Player::KilledMonsterCredit)
        std::vector<LocalItemStack> reagents; // 4.1192 Spell::CheckItems / TakeReagents
        std::vector<uint32_t> totems; // 4.1694 Spell::CheckItems' totems: carried, not taken (SPELL_FAILED_TOTEMS)
        uint32_t notQuestComplete = 0; // 4.1192 a QUEST_COMPLETE cast condition, negated: that quest not complete in the log
        // the scripted state of an uncatalogued object spawn (guid at mapId x/y/z): OPEN_LOCK at it keeps it active for
        // spawnOpenMs (a BUTTON's autoCloseTime) within spawnRange; spawnActiveDistance - a CheckCast needing it active that near.
        // a periodic trigger's one tick: the summon after creatureDelayMs; targetHit - the aimed creature hears the spell.
        uint32_t creatureDelayMs = 0; bool targetHit = false;
        // a location-branched SpellScript: the first point within 40 yd on branchMapId - its group event, its cast at the
        // user (an aura) or its summon at the user (spell_image_of_drakuru_reagent_check).
        // a branch with an area: the user's area (or zone) instead of the point (spell_q12735_song_of_cleansing).
        struct Branch { float x = 0, y = 0, z = 0; uint32_t quest = 0, aura = 0, summon = 0, area = 0; };
        std::vector<Branch> branches; uint32_t branchMapId = 0;
        uint32_t expireMs = 0, expireEntry = 0; // 4.1398 the aura's expiry changes the aimed creature (spell_inoculate_nestlewood_owlkin)
        // P15 spell_scholomance_boon_of_life_aura (Ras Frostwhisper, The Lich, Ras Frostwhisper 5466): OnApply the aimed creature attacks the
        // caster with 10000 threat (expireAttack); as the aura ends (not cancelled) it shows expireDisplayId (MODEL_RAS_HUMAN 3975), is
        // healed to full (expireHeal) and its instance's SetData(expireDataType, expireDataValue) (DATA_RAS_HUMAN 2, 1) follows
        // (expireDataSet), after its talk group 0 (expireTalk).
        uint32_t expireDisplayId = 0, expireDataType = 0, expireDataValue = 0;
        bool expireHeal = false, expireAttack = false, expireDataSet = false, expireTalk = false;
        // TELEPORT_UNITS of the user to its spell_target_position (the user's own map).
        bool teleport = false; uint32_t teleportMapId = 0; float teleportX = 0, teleportY = 0, teleportZ = 0, teleportO = 0;
        // the teleport back when the use spell's aura ends (spell_linked_spell -spell -> a TELEPORT_UNITS to its
        // spell_target_position): the Gossamer Potion's Out of Body Experience 49097 -> Arugal Teleport Back 49098, at
        // creditDelayMs (the aura's duration) and only while the user is still on the teleport's map.
        bool returnTeleport = false; uint32_t returnMapId = 0; float returnX = 0, returnY = 0, returnZ = 0, returnO = 0;
        uint32_t spawnGuid = 0, spawnMapId = 0, spawnOpenMs = 0; float spawnX = 0, spawnY = 0, spawnZ = 0, spawnRange = 0, spawnActiveDistance = 0;
        // or SPELL_EFFECT_SUMMON_OBJECT_WILD (Spell::EffectSummonObjectWild): the template placed for the
        // spell's duration (0: no despawn timer) at the caster (dest 0), front left at 2 yd (1, TARGET_DEST_CASTER_SUMMON),
        // in front (2) or behind (3) at the radius; the cast condition NEAR_GAMEOBJECT negated: none of the entry in reach.
        uint32_t objectEntry = 0, objectDurationMs = 0, notNearObject = 0;
        uint8_t objectDest = 0; float objectRadius = 0, notNearDistance = 0;
        std::array<float,3> objectAt{}; bool objectAtSet = false; // P15 TARGET_DEST_DB: the spell_target_position spot of the object
        std::vector<uint32_t> objectChoices; // P15 a script's random object summon: one of these entries in place of objectEntry
        // a DUMMY at TARGET_UNIT_NEARBY_ENTRY: the nearest living creature of these entries within the range
        // (its implicit-target conditions) hears the spell (SpellHit); none in range, the cast fails.
        uint32_t hitAura = 0; // 4.1434 the hit creature must carry this aura (CONDITION_AURA on the target)
        // P15 a SpellScript's DUMMY that credits only while the user carries this aura and then removes it (the creature-cast
        // views and the user's own auras: spell_q12683_take_sputum_sample's HasAuraEffect / RemoveAurasDueToSpell).
        uint32_t userAuraRequired = 0;
        std::vector<uint32_t> hitEntries; float hitRange = 0; uint32_t hitSpell = 0; // 4.1334 a triggered dummy
        uint32_t creditsOnHitEntry = 0; // 4.1823 the credits only when the hit creature is this entry (its own SPELLHIT credit)
        // or SPELL_EFFECT_SUMMON of a wild summon (SummonProperties category 0, type 0): the creature at the
        // destination (objectDest's kinds) for the spell's duration (0: until it dies), summoned by the user.
        uint32_t creatureEntry = 0, creatureDurationMs = 0; uint8_t creatureDest = 0, creatureCount = 1; float creatureRadius = 0;
        // a SpellScript's random pick of the summon (spell_q14112_14145_chum_the_water: RAND of four SUMMON spells) - one of
        // these entries in place of creatureEntry; inWater: CONDITION_IN_WATER (40) on the cast (Unit::IsInWater).
        std::vector<uint32_t> creatureChoices; bool inWater = false;
        bool creatureCompanion = false; // 4.1216 a questgiver minipet / ally guardian: the owner's companion
        bool creatureVehicle = false; // 4.1226 SUMMON_CATEGORY_VEHICLE: the user rides the summon
        // SUMMON_CATEGORY_PUPPET (or a script's possess): the user possesses the summon for creaturePossessMs (0: no
        // timer) with the phase its aura adds; creaturePossessTarget: an existing creature of that entry within 100 yd instead.
        bool creaturePossess = false; uint32_t creaturePossessMs = 0, creaturePossessPhase = 0;
        bool targetKill = false; // 4.1763 an INSTAKILL of the aimed creature after the other effects (the Sanctified Crystal 29364)
        uint8_t holidayGame = 0; // P15 a holiday minigame the use starts: 1 the Midsummer torch catching (Impl::torchCatchStart)
        bool possessTarget = false; // 4.1629 the aimed creature (targetAny / targetEntry) is possessed instead of a summon (a MOD_CHARM tick)
        std::array<float,3> creatureAt{}; bool creatureAtSet=false; uint32_t creditDelayMs=0; // 4.1414 a fixed summon spot; the credits after a delay
        std::array<float,3> creatureOffset{}; // 4.1218 a script's RelocateOffset of the caster destination (along the facing)
        uint32_t activeEvent = 0; // 4.1344 a CONDITION_ACTIVE_EVENT cast condition: the world event that must run
        uint16_t areaGroupId = 0; // 4.1178 the spell's AreaGroupId (SpellInfo::CheckLocation): used only in its zones and areas
        // creatureDest 4: at the explicit unit target (TARGET_DEST_TARGET_ENEMY / _ANY), a creature within
        // castRange; NEAR_CREATURE negated: no living creature of the entry within the distance.
        float castRange = 0; uint32_t notNearCreature = 0; float notNearCreatureDistance = 0;
        std::vector<uint32_t> notNearCreatureMore; // 4.1751 further negated NEAR_CREATURE cast conditions at the same distance (each must be absent)
        // P16 an instance script's once-per-instance summon check (spell_pagles_point_cast: InstanceScript::GetData(DATA_GAHZRANKA) -
        // the creature already created in this instance, or its boss DONE): boss id + 1, 0 none. Checked with creatureEntry.
        uint32_t instanceOnceBoss = 0;
        uint32_t nearCreature = 0; float nearCreatureDistance = 0; bool nearCreatureDead = false; // 4.1307 a NEAR_CREATURE cast condition
        std::vector<uint32_t> nearCreatureAlts; // 4.1657 its ElseGroups' further entries (any one of them that near)
        // an aura on the aimed creature whose tick after carryDelayMs despawns it and gives the user a carried aura: every
        // carryTickMs for carryMs its triggered carrySpell reaches the nearest living carryEntry within carryRange (SpellHit), the
        // first hit ending it (spell_item_eye_of_grillok).
        uint32_t carryEntry = 0, carrySpell = 0, carryDelayMs = 0, carryTickMs = 0, carryMs = 0; float carryRange = 0;
        // an ACTIVATE_OBJECT at these object entries: the nearest within hitObjectRange (or every one, hitObjectArea) is
        // used by the caster (GameObject::Use) and its SmartGameObjectAI hears the SpellHit.
        std::vector<uint32_t> hitObjects; float hitObjectRange = 0; bool hitObjectArea = false;
        uint32_t tameQuest = 0, tameMs = 0, tameCharmMs = 0; // 4.1297 a quest tame (the Taming Rods): quest, tame time, charm time
        uint32_t targetEntry = 0, targetEntryAlt = 0, targetEntryAlt2 = 0 /* 4.1419 */; uint8_t targetHealthBelowPct = 0; /* 4.1520 a CheckCast on the aimed unit's health (Unit::GetHealthPct() < pct) */ bool targetDead = false; bool targetAny = false; // 4.1334 TARGET_UNIT_TARGET_ANY: a creature in range
        // a SpellScript CheckCast on the aimed unit (spell_gen_valthalak_amulet); 4.1259 or a second entry
        bool consume = false, targetSelf = false;
        uint8_t charges = 0; // P15 Item::GetSpellCharges of a consumed use (spellcharges -N, N > 1): the last charge takes the item
        std::vector<UseCreateFocus> focus;
    } useEvent;
    // a recipe (Player::CastItemUseSpell's learning case): Learning (483)
    // is cast for its own cast time and teaches the item's second spell
    // (ITEM_SPELLTRIGGER_LEARN_SPELL_ID, Spell::EffectLearnSpell); the gates
    // are Player::CanUseItem's - the item's races, classes and team
    // (ITEM_FLAG2_FACTION_HORDE 1 / ALLIANCE 2), skill and skill rank, level.
    // Zero spellId: none.
    struct TeachRecipe {
        uint32_t spellId = 0, learningSpellId = 0, castTimeMs = 0, interruptFlags = 0;
        uint32_t allowableRaces = 0, allowableClasses = 0; // zero: every one
        uint16_t requiredSkill = 0, requiredSkillRank = 0;
        uint8_t requiredLevel = 0, team = 0;
    } teachRecipe;
    // an on-use spell cast at a creature: SPELL_EFFECT_DUMMY on the
    // unit, whose SmartAI answers SPELLHIT, and KILL_CREDIT / KILL_CREDIT2 on
    // the user. The rules are the creatures its conditions allow (entry 0:
    // any; an aura the target must carry, or must not). Zero spellId: none.
    // a container that opens (ITEM_FLAG_HAS_LOOT, no lock): its
    // item_loot_template rows, rolled as a game object's loot.
    // P15 reference: a reference_loot_template row (itemId 0) processed maxCount times (contentRefs); condition: the index + 1 of
    // its condition list in contentConditions (LootItem::AllowedForPlayer), 0 none.
    struct ContentRow { uint32_t itemId = 0; float chance = 100; uint8_t group = 0; uint16_t minCount = 1, maxCount = 1; bool questRequired = false;
                        uint32_t reference = 0, condition = 0; };
    std::vector<ContentRow> contents;
    std::vector<std::pair<uint32_t,std::vector<ContentRow>>> contentRefs; // P15 a container's native reference tables, by id
    std::vector<std::vector<LocalGossipCondition>> contentConditions;   // P15 its rows' condition lists
    // P15 a locked container whose Lock.dbc row takes an item key (LOCK_KEY_ITEM): the key opens it (the key's OPEN_LOCK at
    // the item, Spell::EffectOpenLock's ITEM_FIELD_FLAG_UNLOCKED, then the loot) - spent when its charges are -1.
    uint32_t lockKey = 0; bool lockKeyConsumed = false;
    // dataId/dataValue/dataPresent: CONDITION_AI_DATA (104) on the target - SmartAI::GetData(dataId) == dataValue.
    struct UseTargetRule { uint32_t entry = 0, aura = 0, dataId = 0, dataValue = 0; bool auraPresent = true, dataPresent = true; };
    // a reproduced SpellScript's UpdateEntry of the hit creature, by the user's race mask (Apply Salve).
    struct UseTargetEntryUpdate { uint32_t entry = 0, raceMask = 0, newEntry = 0, despawnMs = 0; bool attack = false; /* 4.1444 raceMask 0: any team; attack: AttackStart(caster), no credit, no flight */ };
    struct UseTarget {
        std::vector<UseTargetEntryUpdate> entryUpdates;
        uint32_t spellId = 0, cooldownMs = 0;
        uint8_t schoolMask = 1;
        float range = 5;
        bool dead = false, consume = false;
        bool eitherState = false; // 4.1189 SPELL_ATTR2_CAN_TARGET_DEAD without a CONDITION_ALIVE: a corpse or a living unit
        bool nearby = false; // 4.1837 TARGET_UNIT_NEARBY_ENTRY: the nearest creature the rules name in range, not the selected unit
        uint32_t threat = 0; // 4.1837 SPELL_EFFECT_THREAT: the threat the hit creature adds for the user
        uint32_t damageLow = 0, damageHigh = 0; // 4.1857 SPELL_EFFECT_SCHOOL_DAMAGE at the hit creature: the rolled damage (0: none)
        uint32_t casterAuraMale = 0, casterAuraFemale = 0; // 4.1845 a SpellScript's CheckCast: the user holds the aura of its gender (Warsong disguise)
        uint32_t createItemId = 0; uint8_t createCount = 1; // 4.1189 its CREATE_ITEM for the user (Spell::EffectCreateItem)
        uint32_t despawnTargetMs = 0; // 4.1762 the SpellScript's DespawnOrUnsummon of the hit creature (spell_hawk_hunting); 0: it stays
        uint32_t areaGroupId = 0; // 4.1355 SpellInfo::CheckLocation's AreaGroupId
        // the aura the spell puts on the creature: present for durationMs (0: until removed), holding it (1 stun, 2 root).
        bool targetAura = false; uint8_t targetAuraControl = 0; uint32_t targetAuraMs = 0;
        int16_t targetAuraDamagePct = 0; uint8_t targetAuraDamageSchool = 0; // 4.1911 its MOD_DAMAGE_PERCENT_DONE of a school mask
        uint8_t targetAuraHolderPct = 0; uint32_t targetAuraHolderMs = 0; // 4.1911 its PERIODIC_DAMAGE_PERCENT: % of max health per amplitude
        uint32_t targetAuraPeriodicSpell = 0, targetAuraPeriodicMs = 0; // 4.1358 a PERIODIC_TRIGGER_SPELL the holder hears each tick
        uint32_t targetAuraPeriodicCreateItem = 0; bool targetAuraPeriodicKill = false; // 4.1415 the tick's item for the caster, the holder's death
        std::vector<uint32_t> hitSpells; // 4.1359 the triggered spells the hit creature hears after the spell itself
        std::vector<UseTargetRule> rules;
        std::vector<uint32_t> credits;
        std::vector<LocalItemStack> reagents; // 4.1305 Spell::CheckItems / TakeReagents
        std::vector<UseCreateFocus> focus; // 4.1910 RequiresSpellFocus: one of these spell focus spawns within its radius
    } useTarget;
};
enum class LocalProcEffect : uint8_t { None, DamageAttacker, RestoreMana, MeleeDamageShield, HealOwner, RestorePower, AddComboPoints, HealOwnerPctMaxHealth, ApplyOwnerAura, ConsumeOwnerAuraCharge, ConsumeSpellCostCharge, Ignite, RestorePetPower, CastAtEnemy /* 4.556 */, OverpowerReady /* 4.575 */, ExtraAttack /* 4.581 */, HealOwnerPctDamage /* 4.583 */ };
/// Who an effect is applied to, as distinct from whose aura selected it.
/// Unit::GetSpellModOwner and the owned-creature recipient are two different
/// relationships: an owner supplies modifiers, a recipient receives the effect.
enum class LocalProcRecipient : uint8_t { AuraOwner = 0, OwnedPet = 1 };
struct LocalProcDefinition {
    LocalProcEffect effect=LocalProcEffect::None;
    uint32_t spellId=0, flags=0, cooldownMs=0, amount=0, baseLevel=0, maxLevel=0;
    uint32_t schoolMask=0,spellFamily=0;
    std::array<uint32_t,3> spellFamilyFlags{};
    float amountPerLevel=0, range=0;
    uint8_t chance=0, charges=0;
    // Filters describe the event that triggers this aura. Child spell school
    // and family above remain independent (not reused as event filters).
    uint32_t triggerSchoolMask=0,triggerSpellFamily=0;
    std::array<uint32_t,3> triggerSpellFamilyFlags{};
    uint32_t hitMask=LocalProcHitNormal|LocalProcHitCritical;
    float ppm=0; // Zero uses chance; positive values need a weapon event period.
    uint8_t phaseMask=LocalProcPhaseHit;
    uint8_t spellTypeMask=7; // Source spell_proc damage1, heal2, other4.
    bool allowTriggered=false;
    uint8_t pushbackPercent=0; // Reviewed Earth Shield secondary effect.
    uint8_t resourceType=0; // RestorePower: rage1 or energy3 in displayed units; RestorePetPower: source focus2.
    uint8_t recipient=uint8_t(LocalProcRecipient::AuraOwner); // LocalProcRecipient; never reinterpreted as an owner.
    uint64_t requiredForms=0; // The passive aura's own form mask, independent of its sibling.
    uint32_t attributesMask=0;
    uint8_t disableEffectsMask=0,sourceEffectMask=1;
    bool hasUnsupportedConditions=false,hasUnsupportedScript=false;
};
struct LocalPassiveCastModifier {
    uint8_t operation=0; // 0: direct; 3/12/23: source effect slots 0/1/2; 5: range; 8: all effects; 10: cast; 11: recovery; 14: cost; 22: periodic.
    bool percentage=false; // Aura 108; aura 107 retains a flat amount.
    bool active=false; // Operation zero is a real direct-amount modifier.
    bool anyDirection=false; // 4.281 a timed aura's modifier counts either way (Arcane Power's +20 % cost).
    int32_t amount=0;
    std::array<uint32_t,3> mask{};
};
static_assert(sizeof(LocalPassiveCastModifier)==20, "Bounded modifier record size");
// the installed spell list's bound (setStarterSpells and every import
// that appends to it). 8192 was reached: the class, creature, pet and talent
// imports left the glyph import 43 of its 350 auras at 3.52 and none at 3.53.
// At 2224 bytes a definition, 12288 of them retain about 27 MB.
// the equip and set procs (4.882-4.885) reached 12288: the glyph import, last, lost 36 auras. 14336 hold them
// (about 32 MB). 4.1324 the creatures' addon auras brought the class, creature and talent imports to 14180 before
// the pet, WSG and glyph imports: 16384 (about 36 MB).
// the unchanged import reached 16465 definitions: 14 class abilities reported "import capacity exceeded" and
// about 250 talents whose child-spell checks share this bound (Improved Hamstring, Ignite, ...) were rejected as
// unavailable, and setStarterSpells would refuse the set. No array, bitset, save field or LAN field is sized by this
// bound (the definitions stay local; LAN peers compare only the content fingerprint, saves carry spell ids), so it is a
// memory guard alone: 24576 (about 54 MB at the 2224-byte record if ever filled; about 37 MB in use today).
inline constexpr size_t kLocalMaxSpellDefinitions=24576;
// Spell::EffectInebriate's Drunken Vomit (a 4 s self stun).
inline constexpr uint32_t kLocalDrunkenVomitSpell = 67468;
// a creature's own reading of a class spell id carries this bit (npcVariantOf the class id); what a
// player sees - a combat event, an aura icon, a cast bar - names the class id (localDisplaySpellId).
inline constexpr uint32_t kLocalNpcClassVariantBit=0x20000000u;
// the chain part of a creature spell (its chained effects alone) carries this bit.
inline constexpr uint32_t kLocalNpcChainPartBit=0x10000000u;
inline constexpr uint32_t localDisplaySpellId(uint32_t id){return id&0x40000000u?id:id&~(kLocalNpcClassVariantBit|kLocalNpcChainPartBit);}
struct LocalSpellDefinition {
    uint16_t passiveArmorAttackPowerDivisor=0;
    uint8_t passiveOffhandDamagePct=0,passiveWeaponHitPct=0;
    int8_t passiveSchoolTakenPct=0;uint8_t passiveSchoolTakenMask=0;uint32_t passiveRequiredForms=0; /* 4.587 Stances: the aura holds only in these forms (bit form-1) */ int8_t passiveFormThreatFlat=0; /* 4.598 SPELLMOD_EFFECT3 on the stance passive's MOD_THREAT */ uint8_t passiveCritTakenReductionPct=0,passiveBearItemArmorPct=0; /* 4.601 Survival of the Fittest */ uint8_t passiveLifeTapManaPct=0; /* 4.605 Improved Life Tap */ uint8_t passiveGlacierRotPct=0; /* 4.606 */ uint8_t passiveIcyTouchPct=0; /* 4.607 */ uint8_t passiveTormentTheWeakPct=0; /* 4.608 */ uint8_t passiveRendAndTearPct=0,passiveRendAndTearCrit=0; /* 4.609 */ uint8_t passiveMindTraumaChance=0; /* 4.611 */ uint8_t passiveImprovedDevouringPlaguePct=0; /* 4.616 */ uint8_t passiveRestorativeTotemsPct=0; /* 4.617 */ uint8_t passivePoisonChance=0,passivePoisonPpmPct=0; /* 4.620 Improved Poisons */ uint8_t passiveDrainSoulManaPct=0; /* 4.622 Improved Drain Soul */ uint8_t passiveThornsPct=0,passiveBarkskinDazeChance=0; /* 4.623 Brambles */ uint8_t passiveWildFormPct=0; /* 4.624 Heart of the Wild */ uint8_t passiveRageFromDamagePct=0; /* 4.627 Endless Rage */ uint8_t passiveRagePer5Tenths=0; /* 4.628 Anger Management */ uint8_t passiveCostRefundPct=0;std::array<uint32_t,3> costRefundMask{}; /* 4.633 Primal Precision */ uint8_t passiveRangedHastePct=0; /* 4.636 Serpent's Swiftness */ uint8_t passiveSprintPurgeChance=0; /* 4.640 Improved Sprint */ uint8_t passiveInitiativeChance=0; /* 4.641 Initiative */ uint8_t passiveMasterShapeshifterPct=0; /* 4.642 Master Shapeshifter */ uint8_t passiveFadePurgeChance=0,passiveAuraPushbackPct=0; /* 4.643 Improved Shadowform */ uint8_t passiveEmpoweredRenewPct=0; /* 4.646 Empowered Renew */ uint8_t passiveImprovedInsectSwarmPct=0; /* 4.647 Improved Insect Swarm */ uint8_t passiveAttackerMeleeMissPct=0; /* 4.650 Frigid Dreadplate */ uint8_t passiveAttackerRangedMissPct=0; /* 4.651 Arctic Winds */ uint8_t passiveAttackerSpellHitPct=0,passiveAttackerSpellHitMask=0,passiveFreedomStunChance=0; /* 4.652 Divine Purpose */ uint8_t passiveMeleeCritTakenPct=0,passiveSpellCritTakenPct=0; /* 4.653 Demonic Resilience */ uint8_t passiveStunnedCatAbsorbPct=0; /* 4.654 Primal Tenacity */ uint8_t passiveStunFearAbsorbPct=0; /* 4.655 Nerves of Steel */ uint8_t passiveSpellDeflectAbsorbPct=0; /* 4.656 Spell Deflection */ uint8_t passiveRelentlessChancePerCombo=0; /* 4.657 Relentless Strikes */ uint8_t passivePreyCritDamagePct=0; /* 4.659 Prey on the Weak */ uint8_t passiveStealthDetect=0; /* 4.660 Heightened Senses */ uint8_t passiveEarthlivingLowHealthChance=0; /* 4.661 Blessing of the Eternals */ uint8_t passiveCutToTheChaseChance=0; /* 4.664 Cut to the Chase */ uint8_t passiveQuickRecoveryPct=0; /* 4.665 Quick Recovery */ uint8_t passiveThrillOfTheHuntChance=0; /* 4.666 Thrill of the Hunt */ uint8_t passiveDeadlyBrewChance=0; /* 4.667 Deadly Brew */ uint8_t passiveJudgementsOfTheWiseChance=0; /* 4.668 Judgements of the Wise */ uint32_t passiveSecondWindSpell=0; /* 4.669 Second Wind */ uint32_t passiveCritHealChild=0; std::array<uint32_t,3> passiveCritHealMask{}; /* 4.670 Inspiration, Ancestral Healing */ uint8_t passiveEyeForAnEyePct=0; /* 4.671 Eye for an Eye */ uint8_t passiveBlessedRecoveryPct=0; uint32_t passiveBlessedRecoverySpell=0; /* 4.672 Blessed Recovery */ uint8_t passiveNaturesGuardianPct=0; /* 4.673 Nature's Guardian */ uint8_t passiveNecrosisPct=0; /* 4.674 Necrosis */ uint8_t passiveBloodCakedChance=0; /* 4.675 Blood-Caked Blade */ uint8_t passiveVendettaPct=0; /* 4.676 Vendetta */ uint8_t passiveIlluminationChance=0; /* 4.677 Illumination */ uint8_t passiveSpiritualAttunementPct=0; /* 4.678 Spiritual Attunement */ uint32_t passiveLayOnHandsChild=0; /* 4.679 Improved Lay on Hands */ uint8_t passiveSetupChance=0; /* 4.680 Setup */ uint8_t passiveDamageShieldPct=0; /* 4.681 Damage Shield */ uint32_t passiveSafeguardChild=0; /* 4.682 Safeguard */ uint8_t passiveButcheryRunic=0,passiveRunicPer5Tenths=0; /* 4.683 Butchery */ uint8_t passiveUnfairAdvantagePct=0; /* 4.684 Unfair Advantage */ uint32_t passiveBladeBarrierChild=0; /* 4.685 Blade Barrier */ uint8_t passiveHuntingPartyChance=0; /* 4.686 Hunting Party */ uint32_t passiveImprovedBlinkChild=0; /* 4.686 Improved Blink */ uint8_t passiveEnduringWinterChance=0; /* 4.686 Enduring Winter */ uint8_t passiveWildQuiverChance=0; /* 4.687 Wild Quiver */ uint8_t passiveSiphonLifePct=0; /* 4.687 Siphon Life */ uint8_t passiveAnnihilationChance=0; /* 4.688 Annihilation */ uint32_t passiveChilblainsChild=0; /* 4.689 Chilblains */ uint8_t passiveFireAndBrimstonePct=0; /* 4.690 Fire and Brimstone */ uint8_t passiveSoulSiphonStep=0,passiveSoulSiphonMax=0; /* 4.691 Soul Siphon */ uint8_t passiveSoulLeechManaPct=0,passiveSoulLeechReplenishChance=0; /* 4.692 Improved Soul Leech */ uint8_t passiveNightfallChance=0; /* 4.693 Nightfall */ uint32_t passiveMoltenCoreChild=0;uint8_t passiveMoltenCoreChance=0; /* 4.694 Molten Core */ uint8_t passiveRuthlessnessChance=0; /* 4.695 Ruthlessness */ uint8_t passiveBlazingSpeedChance=0; /* 4.696 Blazing Speed */ uint32_t passiveSpellCritDebuffChild=0;uint8_t passiveSpellCritDebuffChance=0; /* 4.697 Improved Shadow Bolt, Improved Scorch, Winter's Chill */ uint32_t passiveBodyAndSoulChild=0;uint8_t passiveBodyAndSoulPoisonChance=0; /* 4.698 Body and Soul */ uint8_t passiveSubtletyPct=0;bool passiveOverkill=false; /* 4.699 Master of Subtlety, Overkill */ uint8_t passiveEclipseChance=0; /* 4.700 Eclipse */ uint32_t passiveCrusaderChild=0; /* 4.701 Heart of the Crusader */ uint32_t passiveIcyTalonsChild=0; /* 4.702 Icy Talons */ uint32_t passiveInfectedWoundsChild=0; /* 4.703 Infected Wounds */ uint8_t passiveWaylayChance=0; /* 4.704 Waylay */ uint8_t passiveSuddenDoomChance=0; /* 4.705 Sudden Doom */ uint8_t passiveDelayedDotPct=0; /* 4.706 Righteous Vengeance, Unholy Blight */ uint8_t passiveDeepWoundsRank=0; /* 4.707 Deep Wounds */ uint8_t passiveAncestralAwakeningPct=0; /* 4.708 Ancestral Awakening */ uint8_t passiveScentOfBloodStacks=0; /* 4.709 Scent of Blood */ uint8_t passivePainAndSufferingChance=0; /* 4.710 Pain and Suffering */ uint32_t passiveDecimationChild=0; /* 4.711 Decimation */ uint8_t passiveMasterOfElementsPct=0,passiveEverlastingAfflictionChance=0; /* 4.712 */ uint32_t passiveMiseryChild=0; /* 4.713 Misery */ uint32_t passiveBlizzardChill=0; /* 4.714 Improved Blizzard */ uint32_t passiveCryptFeverChild=0; /* 4.715 Crypt Fever */ uint8_t passiveRevitalizeChance=0;uint8_t passiveFrostbiteChance=0; /* 4.718 */uint8_t passiveShadowWeavingChance=0; /* 4.719 */uint8_t passiveGraceChance=0; /* 4.720 */uint32_t passiveInfusionChild=0;uint8_t passiveInfusionHotPct=0; /* 4.721 */uint8_t passiveFingersOfFrostChance=0; /* 4.722 */uint8_t passiveMissileBarrageChance=0; /* 4.723 */uint8_t passiveExposeWeaknessChance=0; /* 4.724 */uint8_t passiveOwlkinFrenzyChance=0; /* 4.725 */uint8_t passiveDivineAegisPct=0; /* 4.726 */uint8_t passiveLivingSeedChance=0,passiveLivingSeedPct=0; /* 4.727 */uint32_t passiveRapidFireManaAura=0,passiveRapidKillingManaAura=0; /* 4.728 */uint8_t passiveNetherProtectionChance=0; /* 4.729 */uint8_t passiveAcclimationChance=0; /* 4.730 */uint8_t passiveReflectiveShieldPct=0; /* 4.732 */uint8_t passiveIncantersAbsorptionPct=0; /* 4.733 */uint8_t passiveShatteredBarrierChance=0; /* 4.734 */uint8_t passiveRaptureManaTenthsPct=0,passiveRaptureTargetChance=0; /* 4.735 */uint8_t passiveCheatDeathChance=0; /* 4.736 */uint8_t passiveArdentDefenderPct=0,passiveArdentDefenderHealPct=0; /* 4.737 */uint32_t passiveArcanePotencyChild=0; /* 4.738 */uint8_t passiveImpactChance=0; /* 4.739 */uint8_t passiveKillingMachinePpm=0,passiveKillingMachineChance=0; /* 4.740 */uint8_t passivePiercingShotsPct=0; /* 4.741 */uint8_t passiveSacredCleansingChance=0; /* 4.742 */uint32_t passiveBorrowedTimeChild=0;uint8_t passiveBorrowedTimeShieldPct=0; /* 4.743 */uint8_t passiveBurnoutManaPct=0; /* 4.744 */uint8_t passiveEmpoweredFireChance=0; /* 4.745 */uint8_t passiveMaelstromPpm=0; /* 4.746 */uint8_t passiveLightningOverloadChance=0; /* 4.747 */uint8_t passiveImpBloodPresenceHealPct=0,passiveImpFrostPresenceStaminaPct=0; /* 4.749 */uint8_t passiveImpUnholyPresenceSpeedPct=0,passiveImpUnholyPresenceRunePct=0; /* 4.750 */uint8_t passiveElementalOathPct=0; /* 4.755 */bool passiveLeaderOfThePack=false; /* 4.756 */bool passiveBeastWithin=false; /* 4.757 */bool passiveWarbringer=false; /* 4.758 */uint8_t passiveNurturingCatHealPct=0; /* 4.759 */uint8_t passiveImpurityPct=0; /* 4.760 */uint8_t passiveKotjEnragePct=0,passiveKotjTigerEnergy=0; /* 4.761 */uint8_t passiveKidneyTakenPct=0; /* 4.762 */uint32_t passiveJudgementsOfThePureChild=0; /* 4.763 */uint32_t passiveImprovedFearChild=0; /* 4.764 */uint8_t passiveFelSynergyChance=0,passiveFelSynergyPct=0; /* 4.765 */std::array<uint32_t,3> passiveNoDodgeMask{}; /* 4.768 */uint8_t passiveManaFeedPct=0; /* 4.770 */uint8_t passiveApSpellDamagePct=0,passiveApSpellDamageMask=0,passiveApHealingPct=0; /* 4.771 */uint32_t passiveBloodFrenzyChild=0;uint8_t passiveBloodFrenzyPct=0; /* 4.773 */uint8_t passiveFrostWardingChance=0; /* 4.775 */uint8_t passivePointOfNoEscapeCrit=0; /* 4.776 */uint8_t passiveJudgementsOfTheJustRank=0; /* 4.777 */uint8_t passiveChilledToTheBoneRank=0; /* 4.778 */uint8_t passivePermafrostRank=0;bool debuffAmountsFixed=false; /* 4.779 Permafrost; a runtime copy whose debuff amounts are final */uint32_t passiveSniperTrainingChild=0; /* 4.780 */uint8_t passiveImprovedFaerieFireCrit=0; /* 4.781 */uint8_t passiveImprovedLotpPct=0; /* 4.783 */uint8_t passiveMagicAbsorptionManaPct=0,passiveMagicAbsorptionTenthsPerLevel=0; /* 4.784 */uint8_t passiveStaticShockChance=0; /* 4.785 */uint8_t passiveImprovedWaterShieldChance=0; /* 4.786 */uint8_t passiveSheathHotPct=0; /* 4.787 */uint8_t passiveGuardedByLightChance=0; /* 4.788 */bool passiveEbonPlaguebringer=false; /* 4.789 */uint32_t passiveDesecrationZone=0; /* 4.791 */uint8_t passiveWanderingPlaguePct=0; /* 4.792 */uint8_t passivePetHealthPct=0,passivePetArmorPct=0,passivePetDamagePct=0,passivePetCritPct=0,passivePetFocusRegenPct=0,passiveMaxHealthPct=0; /* 4.793 */ uint8_t passiveShadowBiteManaPct=0;bool passiveDemonAbilityMods=false; /* 4.794 */ uint8_t passiveEmpoweredImpChance=0; /* 4.796 */ uint8_t passivePetApPct=0; /* 4.797 */ uint8_t passiveNoxiousStingsPct=0; /* 4.799 */ uint8_t passivePetFrenzyChance=0; /* 4.800 */ uint8_t passivePetKindredPct=0;uint32_t passiveKindredSpeedSpell=0;uint32_t passiveSpiritBondSpell=0;uint8_t passiveSpiritBondHealPct=0,passiveSpiritBondTakenPct=0; /* 4.801 */ uint32_t passiveFocusedFireSpell=0; /* 4.802 */ uint8_t passiveInvigorationChance=0; /* 4.804 */ uint8_t passiveCobraStrikesChance=0; /* 4.805 */ uint32_t passiveEntrapmentSpell=0;uint16_t passiveEntrapmentMs=0; /* 4.806 */ uint8_t passiveLockAndLoadTrapChance=0,passiveLockAndLoadTickChance=0; /* 4.807 */ uint8_t passiveBurningDeterminationChance=0; /* 4.809 */ uint8_t passiveAstralShiftPct=0; /* 4.810 */ uint8_t passiveFrozenPowerPct=0,passiveFrozenPowerChance=0; /* 4.811 */ uint8_t passiveEarthgrabChance=0,passiveEarthenPowerChance=0; /* 4.812 */ uint8_t passiveRenewedHopeCrit=0,passiveRenewedHopeChance=0; /* 4.813 */ uint8_t passiveSpellReflectTargets=0; /* 4.814 */ uint8_t passivePetOwnerCritPct=0; /* 4.816 */ uint8_t passiveCritHealAmountPct=0; /* 4.817 */ uint8_t passiveSanctifiedWrathPct=0; /* 4.818 */ uint32_t passiveSavageCombatChild=0;uint8_t passiveSavageCombatPct=0; /* 4.819 */ uint8_t passiveMasterPoisonerCrit=0,passiveMasterPoisonerKeepChance=0; /* 4.820 */ uint8_t passivePredatoryLevelPct=0,passivePredatoryWeaponPct=0,passivePredatorySwiftnessPerCombo=0; /* 4.821 */ uint32_t passiveFerociousInspirationChild=0; /* 4.822 */ uint8_t passiveBloodwormChance=0; /* 4.823 */ uint8_t passiveDeathRuneKind=0,passiveDeathRuneChance=0; std::array<uint32_t,3> passiveDeathRuneMask{}; /* 4.824 1 Blood base runes, 2 the others */ uint8_t passiveDivineGuardianPct=0; /* 4.825 */ uint8_t passiveTitansGripPenaltyPct=0; /* 4.826 */ uint8_t passiveHonorAmongThievesChance=0;bool passiveHonorAmongThievesRanged=false; /* 4.827 */ uint32_t passiveTurnTheTablesChild=0; /* 4.828 */ uint8_t passiveDemonicPactPct=0; /* 4.829 */ uint16_t passiveMasterConjurorPct=0; /* 4.830 */ uint8_t passiveMasterDemonologistRank=0; int8_t buffSchoolCritPct=0;uint8_t buffSchoolCritMask=0; /* 4.831 a timed MOD_SPELL_CRIT_CHANCE_SCHOOL */ uint8_t passiveImprovedDevotionHealPct=0,passiveImprovedConcentrationPct=0,passiveSanctifiedRetributionPct=0,passiveSwiftRetributionPct=0; /* 4.832 */ bool passiveSpiritOfRedemption=false; /* 4.833 */ uint8_t passiveDemonicKnowledgePct=0; /* 4.834 */ uint8_t passiveFelVitalityPct=0,passiveMaxManaPct=0; /* 4.835 */ uint8_t passiveThassarianChance=0,strikeApBonusPct=0; /* 4.836 */ bool passiveMasterOfGhouls=false; /* 4.838 */ /* 4.716 Revitalize */ // 4.471 a talent's MOD_DAMAGE_PERCENT_TAKEN (Spell Warding)
    uint8_t passiveHealingDonePct=0; // 4.473 a talent's MOD_HEALING_DONE_PERCENT (Purification)
    uint8_t passiveSpellPowerStatPct=0,passiveSpellPowerStatMask=0,passiveSpellPowerStat=0,passiveHealingStatPct=0,passiveHealingStat=0; // 4.483 a talent's MOD_SPELL_DAMAGE/HEALING_OF_STAT_PERCENT
    uint8_t passiveSpellHitPct=0;int8_t passiveSchoolCostPct=0;uint8_t passiveSchoolCostMask=0; // 4.486 MOD_SPELL_HIT_CHANCE, MOD_POWER_COST_SCHOOL_PCT (Elemental Precision)
    uint8_t passiveVersusPct=0;uint32_t passiveVersusMask=0;uint8_t passiveLowHealthSpellDonePct=0; /* 4.590 Molten Fury */ uint32_t passiveOverrideScript=0;uint8_t passiveOverrideScriptPct=0;std::array<uint32_t,3> passiveOverrideScriptMask{}; /* 4.591 Tundra Stalker, Rage of Rivendare */ bool passiveOverrideScriptBelow35=false; /* 4.592 Merciless Combat (icon 2656) */ uint32_t passiveOverrideScriptB=0;uint8_t passiveOverrideScriptPctB=0;std::array<uint32_t,3> passiveOverrideScriptMaskB{}; /* 4.594 a second script effect (Death's Embrace) */ // 4.498 a talent's MOD_DAMAGE_DONE_VERSUS (Crusade)
    uint8_t passiveSpeedPct=0; // 4.497 a talent's MOD_INCREASE_SPEED (Pursuit of Justice)
    uint8_t passiveMaxEnergy=0,passiveMaxRunicPower=0; // 4.496 a talent's MOD_INCREASE_ENERGY of energy / runic power (Vigor, Runic Power Mastery)
    uint8_t passiveEnergyRegenPct=0; // 4.495 a talent's MOD_POWER_REGEN_PERCENT of energy (Vitality)
    uint8_t passiveBlockCritPct=0; // 4.518 MOD_BLOCK_CRIT_CHANCE (Critical Block)
    uint8_t passiveBlockValuePct=0; // 4.517 MOD_SHIELD_BLOCKVALUE_PCT (Shield Mastery)
    uint8_t passiveMeleeApStatPct=0,passiveMeleeApStat=0; // 4.516 MOD_ATTACK_POWER_OF_STAT_PERCENT (Hunter vs. Wild)
    uint8_t passiveRangedApStatPct=0,passiveRangedApStat=0; // 4.494 a talent's MOD_RANGED_ATTACK_POWER_OF_STAT_PERCENT (Careful Aim)
    uint8_t passiveArmorStatPct=0,passiveArmorStat=0; // 4.493 a talent's MOD_RESISTANCE_OF_STAT_PERCENT on armor
    uint8_t passiveHealingTakenPct=0; // 4.492 a talent's MOD_HEALING_PCT (GetMaxPositiveAuraModifier)
    uint8_t passiveSchoolHitPct=0,passiveSchoolHitMask=0; // 4.489 a talent's MOD_INCREASES_SPELL_PCT_TO_HIT
    uint8_t passiveCastSpeedPct=0; // 4.485 a talent's MOD_CASTING_SPEED_NOT_STACK (Netherwind Presence)
    uint8_t passiveStealthLevel=0; // 4.484 a talent's MOD_STEALTH_LEVEL of STEALTH_GENERAL (Master of Deception)
    uint8_t passiveMeleeHastePct=0; // 4.482 a talent's MOD_MELEE_HASTE (Lightning Reflexes)
    uint8_t passiveSchoolCritPct=0,passiveSchoolCritMask=0; // 4.475 a talent's MOD_SPELL_CRIT_CHANCE_SCHOOL (Holy Specialization, Critical Mass)
    uint8_t passiveSchoolDonePct=0,passiveSchoolDoneMask=0; // 4.474 a talent's MOD_DAMAGE_PERCENT_DONE on magic schools (Piercing Ice, Black Ice)
    uint8_t passiveAttackPowerPct=0; // 4.470 a talent's MOD_ATTACK_POWER_PCT (melee attack power)
    uint8_t passiveDodgePct=0,passiveParryPct=0,passiveBlockPct=0/* 4.544 MOD_BLOCK_PERCENT */; // 4.467 a talent's MOD_DODGE_PERCENT / MOD_PARRY_PERCENT
    uint8_t passiveExpertise=0; // 4.464 a talent's MOD_EXPERTISE (Weapon Expertise)
    uint8_t passiveCritDamagePct=0,passiveCritDamageMask=0; // 4.514 MOD_CRIT_DAMAGE_BONUS by school (Poleaxe Specialization)
    int8_t passiveTargetDodgePct=0; // 4.503 MOD_COMBAT_RESULT_CHANCE VICTIMSTATE_DODGE on the attacker (Weapon Mastery)
    uint8_t passivePhysicalDamagePct=0;
    uint8_t passiveEquipmentArmorPct=0,passiveFeralCritPct=0,passiveFeralDodgePct=0,passiveCatRunPct=0;
    uint8_t passiveBearDodgePct=0; // 4.586 MOD_DODGE_PERCENT with Stances Bear / Dire Bear (Natural Reaction)
    uint8_t directEffectSlot=255,periodicEffectSlot=255; // Exact DBC slot; 255 denotes unknown/aggregate.
    uint8_t stormstrikeProfile=0,stormstrikeManaChancePct=0;
    uint8_t passiveIntellectAttackPowerPct=0,passiveDualWieldHitPct=0;
    bool passiveCanParry=false,passiveCanDualWield=false;
    // the weapon or armor skill learning this spell teaches
    // (SkillLineAbility SKILL_LINE_ABILITY_LEARNED_ON_SKILL_LEARN,
    // Player::_addSpell): Plate Mail 293, Mail 413, Dual Wield 118.
    uint16_t proficiencySkill=0;
    // a weapon skill a weapon master teaches (not a class trainer's).
    bool weaponMasterSkill=false;
    // a class trainer's learn spell (SPELL_EFFECT_LEARN_SPELL): the
    // spells it teaches and the riding skill tier it gives (75, 150).
    std::array<uint32_t,3> learnSpells{};
    uint32_t learnedByTalentId=0; // 4.281 taught by a learn talent (spell_learn_spell)
    uint16_t learnRidingSkill=0;
    uint8_t physicalDamageDonePct=0,damageTakenPct=0;
    uint8_t periodicHealMaxHealthPct=0;
    uint8_t arcaneBlastProfile=0; // Ordinary ranks 1; internal four-stack aura 2.
    // Source crit metadata distinguishes magic, melee, ranged and non-damaging
    // spells. Only explicitly reviewed retaliation leaves may roll proc crits.
    std::array<uint8_t,5> passiveTotalStatPct{};
    uint8_t passiveSpellCritPct=0;
    uint8_t clearcastingProfile=0; // Mage parent1, Omen parent2, Mage child3, Druid child4.
    int16_t chargedCostPct=0;
    std::array<uint32_t,3> chargedCostMask{};
    bool omenProcEligible=false; // Exact source script admission for an ordinary spell hit.
    uint32_t sourceRawCastTimeMs=0; // Unmodified DBC cast time used by spell PPM.
    uint8_t sourceDamageClass=0;
    bool sourceNotAProc=false; // Source attribute permits triggered spell proc selection.
    bool sourceDoNotConsumeResources=false;
    bool sourceIgnoreCasterModifiers=false;
    uint8_t rangedAutoProfile=0;
    // Reviewed SPELL_EFFECT_APPLY_AREA_AURA_RAID profile: caster-anchored, one
    // fixed radius, indefinite duration. Zero on every other spell. The marker
    // effects are retained with their real source values rather than normalised
    // away; carrying them is not a claim that their aura types are implemented.
    // SPELL_AURA_ABILITY_PERIODIC_CRIT (286) grant: the family and class mask it
    // affects. Zero on every spell the importer has admitted at this baseline -
    // no granting row is importable yet, and none is fabricated.
    uint32_t periodicCritFamily=0;
    std::array<uint32_t,3> periodicCritMask{};
    uint8_t areaAuraProfile=0,areaAuraEffectMask=0;bool areaAuraTalentPassive=false; // 4.751 an owner-bound talent rank (DurationIndex 0): the emitter lives while the rank is learned
    std::array<uint8_t,3> areaAuraTypes{};
    std::array<int32_t,3> areaAuraAmounts{};
    std::array<uint32_t,3> areaAuraMiscValues{};
    float areaAuraRadius=0;
    std::array<float,3> areaAuraRadii{}; // 4.332 a party aura's per-effect radius (Trueshot Aura)
    // P13 a totem's APPLY_AREA_AURA_PARTY (AnyGroupedUnitInObjectRangeCheck without raid: the owner's subgroup) and its
    // PERIODIC_ENERGIZE amplitude (Enamored Water Spirit's Mana Spring 24853).
    bool areaAuraParty=false;uint32_t areaAuraPeriodicMs=0;
    // P13 spell_item_draenic_pale_ale (50180): the elekk entry, GetEffectValue's range, the GetClosePoint radius, the mount.
    uint32_t paleAleElekkEntry=0,paleAleMountSpell=0;uint8_t paleAleElekkMin=0,paleAleElekkMax=0;float paleAleElekkRadius=0;
    // P13 a periodic child's TRIGGER_MISSILE at TARGET_DEST_CASTER_RADIUS whose landing casts a guardian summon (Pumpkin Soldiers 50071 -> 50062).
    uint32_t itemMissileSummonSpell=0;float itemMissileRadius=0;
    // P13 the Piccolo of the Flaming Fire 18400: an endless item aura whose AuraInterruptFlags (MOVE, CAST, MELEE_ATTACK ...)
    // end it (itemAuraMoveBreak), its periodic trigger due at the application too (SPELL_ATTR5_EXTRA_INITIAL_PERIOD); and
    // its child 17512's scripted SMSG_EMOTE EMOTE_STATE_DANCE at the players around the user (itemDanceRadius).
    bool itemAuraMoveBreak=false,itemPeriodicTriggerAtApply=false;float itemDanceRadius=0;
    // SpellDuration.dbc -1. durationMs stays zero: this is not a lease.
    bool indefiniteDuration=false;
    // Reviewed SPELL_EFFECT_SUMMON_PET profile: the creature entry the caster's
    // controlled summon is built from, and which effect slot named it. Zero on
    // every spell that is not such a summon.
    uint32_t summonPetEntry=0,summonPetDurationMs=0;
    uint8_t summonPetKind=0,summonPetEffectSlot=255;
    // the hunter's pet spells: 1 Call Pet (SUMMON_PET of MiscValue 0, the
    // stable's current pet), 2 Dismiss Pet (POWER_DRAIN of happiness at the pet,
    // DISMISS_PET), 3 Revive Pet (RESURRECT_PET at this health percentage).
    // Tame Beast is channel profile 15.
    uint8_t hunterPetAction=0,hunterPetRevivePct=0;
    uint32_t hunterPetHappinessDrain=0;
    // Feed Pet (action 4): FEED_PET's trigger, Feed Pet Effect's
    // PERIODIC_ENERGIZE of happiness - its amplitude and duration.
    uint32_t hunterPetFeedSpell=0,hunterPetFeedIntervalMs=0,hunterPetFeedDurationMs=0;
    // Intimidation (action 6: the pet's next hit stuns for this long and
    // adds this threat) and Bestial Wrath (action 7: the pet deals this much
    // more damage for this long).
    // Conjure Mana Gem: the gem a recharge (Spell::CheckItems casting
    // EFFECT_1's value, SPELL_EFFECT_RECHARGE_ITEM) restores when it is owned.
    uint32_t rechargeItemId=0;
    uint32_t hunterPetEffectMs=0,hunterPetAuraMs=0;int32_t hunterPetEffectValue=0;uint32_t hunterPetEffectSpell=0;
    // Spell::SummonGuardian of a SUMMON_CATEGORY_PET summon at
    // TARGET_DEST_TARGET_ENEMY (Shadowfiend): the guardian appears at the
    // explicit enemy, which the cast therefore needs.
    bool summonGuardianAtTarget=false;
    uint8_t summonGuardianCount=0; // 4.338 Spell::EffectSummonType's numSummons (0: one)
    bool summonGuardianStationary=false; // 4.371 an inert TempSummon (SUMMON_TYPE_NONE): neither moves nor fights
    bool summonGuardianAtCaster=false; // 4.240 an item's guardian at TARGET_DEST_CASTER_SUMMON
    bool summonGuardianRandom=false; // P13 at TARGET_DEST_CASTER_RANDOM: a random distance up to summonGuardianDist and direction
    bool summonGuardianExact=false; // 4.1902 at TARGET_DEST_CASTER: the caster's own position
    uint32_t itemRemoveAuraSpell=0; // P13 a spell_scripts SCRIPT_COMMAND_REMOVE_AURA on the user (Hourglass Sand's 23170)
    bool itemRuntimeUse=false; // P13 an item use the realm's item-use script answers by its item (the Lunar Festival rocket clusters)
    bool itemOpenLockObject=false; // P13 a key's OPEN_LOCK at TARGET_GAMEOBJECT_TARGET: the aimed object's use with the key (Spell::EffectOpenLock)
    uint32_t itemPrismaticEnchant=0; // P13 SPELL_EFFECT_ENCHANT_ITEM_PRISMATIC's enchantment at the aimed item (Eternal Belt Buckle 55655: 3729)
    bool itemAllyStack=false; // P13 an item proc's stacking MOD_HEALING at the healed ally (Fecundity 38333, Touched by a Troll 60518)
    bool itemMagicDust=false; // P13 spell_item_magic_dust: its sleep at a unit of level 30+ may be prevented (localMagicDustPreventsAura)
    bool summonGuardianEndless=false; // P4 / P13 SpellDuration -1, the lifetime its own AI's despawn (localItemGuardianScript)
    float itemPartyAuraRadius=0; // 4.1910 an item's timed APPLY_AREA_AURA_PARTY: the party members within it hold the aura too
    bool areaHealAuraParty=false; // 4.1910 its heal over time ticks on the holder's party (Unit::IsInPartyWith), not its raid
    // a scripted item guardian's spell attack (npc_pet_gen_valkyr_guardian's Smite: guardianBlastMin/Max/Range its
    // damage and range), its school and the share of the damage that heals the guardian.
    uint32_t guardianSmiteSpell=0;uint8_t guardianSmiteSchool=0,guardianSmiteHealPct=0;
    // a guardian at the cast's ground point (TARGET_FLAG_DEST_LOCATION: Inferno), and the spell the summon spell's
    // TRIGGER_SPELL casts there (Spell::EffectTriggerSpell at TARGET_DEST_DEST: Inferno Effect's damage and stun).
    bool summonGuardianAtDest=false;uint32_t destTriggerSpell=0;
    uint32_t companionEntry=0; // 4.1209 a companion (SUMMON_TYPE_MINIPET) the caster calls at TARGET_DEST_CASTER_SUMMON
    uint32_t ownerFactionSummonEntry=0,ownerFactionSummonMs=0; // 4.1910 a TempSummon of the caster's faction at its spot (the dragonlings)
    // P13 the default case's destination and side: the effect radius ahead (TARGET_DEST_CASTER_FRONT) or a random point
    // between the caster's combat reach and the radius (TARGET_DEST_CASTER_RANDOM); SUMMON_CATEGORY_WILD keeps the
    // creature's own faction (only SUMMON_CATEGORY_ALLY takes the summoner's).
    float ownerFactionSummonDist=0;bool ownerFactionSummonRandom=false,ownerFactionSummonWild=false;
    bool ownerFactionSummonExact=false; // P13 TARGET_DEST_DEST_FRONT: the radius ahead exactly, no combat reach (the Copper Racers)
    uint8_t buffWeaponCritPct=0,buffMeleeHitPct=0; // 4.1910 a weapon proc's timed MOD_WEAPON_CRIT_PERCENT / MOD_HIT_CHANCE (Felstriker)
    uint32_t companionDurationMs=0; // 4.1910 an item's companion beside its auras: the summon's lifetime (0: until dismissed)
    uint32_t companionMusic=0; // 4.1899 its TRIGGER_SPELL's PLAY_MUSIC at the caster (Sen'jin Fetish's 49963): the SoundEntries id
    float summonGuardianDist=0.f,summonGuardianAngle=0.f; // 4.241 its destination from the caster (Spell::SelectImplicitCasterDestTargets)
    // Raise Dead (spell_dk_raise_dead): EFFECT_1's TARGET_UNIT_DEST_AREA_ENTRY
    // radius around the caster for a corpse, the guardian its EFFECT_1 value
    // names (46585: the creature and its duration), and 48289's reagent taken
    // when no corpse was found. Its cooldown starts when the ghoul goes
    // (SPELL_ATTR0_COOLDOWN_ON_EVENT, Unit::SetMinion -> SendCooldownEvent).
    uint32_t raiseDeadGhoulEntry=0,raiseDeadDurationMs=0,raiseDeadReagent=0;uint8_t raiseDeadReagentCount=0;float raiseDeadRadius=0.f;
    uint32_t raiseAllyEntry=0,raiseAllyDurationMs=0,raiseAllyAura=0; // 4.1110 Raise Ally: the dead ally's possessed ghoul
    // Army of the Dead: the self channel's MOD_DAMAGE_PERCENT_TAKEN, and its
    // trigger's summon (42651: the creature, its duration, the random radius
    // of TARGET_DEST_CASTER_RANDOM around the caster).
    int16_t channelDamageTakenPct=0;uint32_t armyGhoulEntry=0,armyDurationMs=0;float armyRadius=0.f;
    // Corpse Explosion (spell_dk_corpse_explosion): EFFECT_0's value as the
    // base point of EFFECT_1's damage spell (50444, its radius) at the corpse,
    // EFFECT_1's corpse search radius around the explicit target.
    uint32_t corpseExplosionDamage=0,corpseExplosionSpell=0;float corpseExplosionSearchRadius=0.f,corpseExplosionDamageRadius=0.f;
    // a Runeforging rune (local_runeforging.hpp): the enchantment it puts
    // on the weapon and its EQUIP_SPELL auras - MOD_TOTAL_STAT_PERCENTAGE of
    // stamina, MOD_SKILL defense, MOD_PARRY_PERCENT, MOD_DAMAGE_PERCENT_TAKEN of
    // the magic schools and MECHANIC_DURATION_MOD_NOT_STACK of silence / disarm.
    uint32_t runeEnchantId=0;
    int16_t runeStaminaPct=0,runeDefense=0,runeParryPct=0,runeMagicTakenPct=0,runeSilencePct=0,runeDisarmPct=0;
    // a rune's self aura: Unholy Strength's HEAL_PCT of the maximum health
    // (spell_dk_rune_of_the_fallen_crusader: critical at the melee critical
    // chance), and Cinderglacier's spell_proc charges - spent by a damaging spell
    // of the aura's family whose flags meet the mask (the aura goes with the last).
    uint8_t runeHealPct=0,damageDoneCharges=0;
    std::array<uint32_t,3> damageDoneChargeMask{};
    // a totem summon (SUMMON_TYPE_TOTEM, local_totem_import.hpp): the
    // summon slot 1-4 (fire, earth, water, air), the caster-relative target
    // 41-44, the creature, the totem's health (the summon effect's CalcValue)
    // and the creature spell 0 it casts on itself. The health interval is the
    // inclusive DieSides interval before RealPointsPerLevel and spell
    // modifiers. Zero on every other spell.
    uint8_t totemSlot=0,totemTarget=0;
    // SPELL_EFFECT_DESTROY_ALL_TOTEMS (Totemic Recall): the effect's
    // CalcValue, the percentage of the recalled totems' base costs returned
    // (Spell::EffectDestroyAllTotems), and its effect index for the modifiers.
    uint8_t totemRecallPct=0,totemRecallSlot=255;
    uint32_t totemEntry=0,totemAuraSpell=0;
    bool totemInert=false; // 4.166 a totem without creature spells
    // the totem creature's spell 1 when it is an enemy area aura of
    // MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE (Totem of Wrath's 30708).
    uint8_t totemEnemyCritPct=0;float totemEnemyCritRadius=0;
    int32_t totemHealth=0,totemHealthMax=0;
    float totemHealthPerLevel=0;
    bool totemHealthPctOwner=false;
    // a pulse totem (local_totem_import.hpp): its creature spell 0 is a
    // SPELL_AURA_PERIODIC_TRIGGER_SPELL on the totem itself (Magma, Earthbind)
    // - that carrier aura, the child the totem casts every amplitude, the
    // amplitude, and whether the first cast comes 100 ms after the summon
    // (SPELL_ATTR5_EXTRA_INITIAL_PERIOD) instead of one amplitude later.
    uint32_t totemPulseAura=0,totemPulseSpell=0,totemPulseMs=0;
    bool totemPulseAtApply=false;
    // Stoneclaw Totem: its creature spell 1 (Totem::InitSummon casts it
    // too) - spell_sha_stoneclaw_totem's absorb value and the absorb it casts on
    // each of the owner's totems (55277) - and the PROC_TRIGGER_SPELL of its
    // passive on PROC_FLAG_TAKEN_DAMAGE: Stoneclaw Stun at the attacker and its
    // chance. On the pulse child (Stoneclaw Totem Effect): Spell::EffectThreat's
    // value at every enemy around the totem.
    uint32_t stoneclawAbsorb=0,stoneclawAbsorbSpell=0,stoneclawStunSpell=0;
    uint8_t stoneclawStunChance=0;
    int32_t totemThreat=0;
    // Grounding Totem: creature spell 0 is APPLY_AREA_AURA_PARTY of
    // SPELL_AURA_SPELL_MAGNET (its radius), creature spell 1 the
    // PERIODIC_TRIGGER_SPELL that casts it again every amplitude.
    float totemMagnetRadius=0;uint32_t totemMagnetRefreshMs=0;
    // Earth Elemental Totem: a totem placed by TARGET_SRC_CASTER plus a
    // caster-relative totem target with a radius (its distance), whose creature
    // spell summons a guardian beside it (Spell::SummonGuardian, SUMMON_CATEGORY_ALLY /
    // SUMMON_TYPE_GUARDIAN) for that spell's duration; the guardian's
    // npc_pet_shaman_earth_elemental casts Angered Earth: ATTACK_ME and THREAT
    // of this value at every enemy within this radius.
    float totemPlaceDistance=0;uint32_t totemGuardianEntry=0,totemGuardianDurationMs=0;
    float guardianTauntRadius=0;uint32_t guardianTauntThreat=0;
    // Fire Elemental Totem's guardian (npc_pet_shaman_fire_elemental):
    // Fire Blast's damage range and reach, Fire Nova's damage range, radius and
    // cast time, Fire Shield's (13376) base damage, per-level growth from its
    // base level and radius.
    uint32_t guardianBlastMin=0,guardianBlastMax=0,guardianNovaMin=0,guardianNovaMax=0,guardianNovaCastMs=0,guardianShieldBase=0,guardianShieldBaseLevel=0;
    float guardianBlastRange=0,guardianNovaRadius=0,guardianShieldRadius=0,guardianShieldPerLevel=0;
    // an active totem (Totem::InitStats: its creature spell 0 has a cast
    // time, TOTEM_ACTIVE): the spell TotemAI casts at its victim (Searing
    // Totem's Attack). Zero for a passive totem.
    uint32_t totemActiveSpell=0;
    // SPELL_EFFECT_RESURRECT_NEW at an ally's corpse (TARGET_FLAG_CORPSE_ALLY):
    // the health it restores (the effect's CalcValue), the mana (its MiscValue)
    // and its effect index for the caster's modifiers. Zero health: none.
    uint32_t resurrectHealth=0,resurrectMana=0;uint8_t resurrectSlot=255;
    // P13 SPELL_EFFECT_RESURRECT (18, Spell::EffectResurrect: Powerful Smelling Salts 10850): resurrectHealth is a percentage -
    // CountPctFromMaxHealth(damage) and CalculatePct(GetMaxPower(POWER_MANA), damage) of the raised character, resurrectMana unused.
    bool resurrectPct=false;
    // a pulse child's scripted heal (spell_sha_healing_stream_totem): the
    // heal the totem casts at each unit its dummy hit, with the dummy's value.
    uint32_t totemHealSpell=0;
    uint8_t totemManaTidePct=0; // 4.337 Mana Tide: the carrier aura's amount, percent of maximum mana
    // a pulse child that cleanses the owner's party around the totem:
    // Tremor Totem's SPELL_EFFECT_DISPEL_MECHANIC mechanics (a bit per
    // MiscValue), Cleansing Totem's scripted dispel (spell_sha_cleansing_-
    // totem_pulse casts 52025 at each unit its dummy hit).
    uint32_t totemDispelMechanicMask=0,totemDispelSpell=0;
    // Spell.dbc TotemCategory[2] (222/223): the tool categories
    // Spell::CheckItems asks the caster's items for.
    std::array<uint32_t,2> totemCategories{};
    uint8_t wardProfile=0,moltenShieldsChancePct=0;
    bool npcOnly=false,sourceCantReflect=false,sourceAlwaysHit=false;
    float sourceProjectileSpeed=0;
    bool sourceCantCrit=false,procCanCrit=false;
    uint8_t spiritCritRatingPct=0,incomingCritReductionPct=0,mageArmorGroup=0;
    uint8_t meleeSpecialProfile=0; // 1: reviewed Bloodthirst AP-based melee special.
    uint32_t triggeredAuraSpellId=0; // Scripted self aura, resolved and admitted before cast commit.
    bool triggeredOnly=false; // Internal chain child: never learned, trained or directly cast.
    bool trapBuff=false; // 4.924 a battleground/arena power-up trap's aura: TARGET_UNIT_TARGET_ANY is the touching player
    uint8_t meleeHastePct=0; // Reviewed temporary aura 138: both melee hands, never ranged.
    uint32_t procParentTalentId=0; // Internal child is valid only for its current allocated parent rank.
    uint8_t comboProfile=0,comboGain=0;
    bool comboFinisher=false,weaponDamage=false,normalizedWeapon=false,requiresBehind=false;
    // SPELL_ATTR1_REQ_COMBO_POINTS1/2 on a warrior spell (Overpower): the combo point a
    // dodge gives (Unit::ProcDamageAndSpellFor, REACTIVE_OVERPOWER) or 68051's IGNORE_AURASTATE.
    bool reactiveOverpower=false;
    // a seal's zero ADD_PCT_MODIFIER SPELLMOD_COST (Seal of Wisdom's EFFECT_1 on the healing
    // spells it names): its amount is the paladin's EFFECT2 modifier (Glyph of Seal of Wisdom -5).
    std::array<uint32_t,3> sealCostMask{};
    uint32_t trackVersusMask=0;uint8_t trackVersusSlot=0; // 4.463 a tracking aura's zero MOD_DAMAGE_DONE_VERSUS (creature type mask, effect)
    bool sealZeroExpertise=false; // 4.457 Seal of Vengeance / Corruption's zero MOD_EXPERTISE (EFFECT2)
    std::array<uint32_t,3> sealHealMask{}; // 4.456 Seal of Light's zero ADD_PCT_MODIFIER DAMAGE on the paladin's heals
    // a finisher's SpellDuration maximum (Unit::CalcSpellDuration spreads
    // min..max over the points); 0 when the duration does not follow them.
    uint32_t durationMaxMs=0;
    // Envenom's caster modifiers for the finisher's points' duration:
    // PROC_PER_MINUTE pct and CHANCE_OF_SUCCESS flat, with the flags[0] words
    // of the poisons they modify.
    uint16_t envenomPpmPct=0;uint8_t envenomChance=0;uint32_t envenomPpmMask=0,envenomChanceMask=0;
    // Vanish: Spell::EffectSanctuary, spell_rog_vanish_purge and spell_rog_vanish.
    bool vanishProfile=false;
    // the rank's Vanish aura (its TRIGGER_SPELL), and on that aura: its MOD_INCREASE_SPEED as Glyph of Vanish
    // raises it (58038, EFFECT3 +30), ended with the stealth it is.
    uint32_t vanishAuraSpell=0; bool vanishSpeedAura=false;
    // SPELL_EFFECT_THREAT (63) at the hostile unit target (Feint, Cower):
    // Spell::EffectThreat adds CalcValue - here always a reduction - with
    // ignoreModifiers, clamped at zero by ThreatReference::AddThreat.
    bool threatEffect=false;int32_t threatAmount=0;float threatPerLevel=0;
    // a character's taunts and hostile auras on creatures. tauntProfile 1:
    // SPELL_EFFECT_ATTACK_ME beside SPELL_AURA_MOD_TAUNT at the hostile target
    // (Taunt, Growl, Dark Command, Hand of Reckoning); 2: MOD_TAUNT on the
    // enemies around the caster (Challenging Shout / Roar). tauntDamageSpell is
    // Hand of Reckoning's 67485, which Spell::EffectTaunt casts when the target's
    // victim is not the caster. debuffAttackPower (with its RealPointsPerLevel)
    // and debuffMeleeHastePct are SPELL_AURA_MOD_ATTACK_POWER and
    // SPELL_AURA_MOD_MELEE_HASTE on the creatures hit (Demoralizing Shout / Roar,
    // Thunder Clap), both negative.
    uint8_t tauntProfile=0;uint32_t tauntDamageSpell=0;
    int32_t debuffAttackPower=0,debuffMeleeHastePct=0;float debuffAttackPowerPerLevel=0;
    uint8_t debuffAttackPowerSlot=255,debuffHasteSlot=255; // the effect index of each (SPELLMOD_EFFECT1-3)
    // SPELL_AURA_MOD_HIT_CHANCE on the creature (Insect Swarm), negative;
    // Spell::EffectInterruptCast (Pummel, Kick, Shield Bash, Counterspell, Wind
    // Shear, Mind Freeze) with the TRIGGER_SPELL beside it (Shield Bash's
    // Dazed) and Spell::EffectModifyThreatPercent (Wind Shear).
    int32_t debuffHitChancePct=0;uint8_t debuffHitChanceSlot=255;
    bool interruptCast=false;uint32_t interruptTriggerSpell=0;int32_t threatPercent=0;
    uint32_t sourceChannelInterruptFlags=0; // column 33, every spell (CHANNEL_INTERRUPT_FLAG_INTERRUPT 0x8)
    // SPELL_ATTR2_DO_NOT_RESET_COMBAT_TIMERS / SPELL_ATTR6_DOESNT_RESET_SWING_TIMER_IF_INSTANT:
    // the exceptions to the attack timer reset after a cast with SPELL_INTERRUPT_FLAG_INTERRUPT.
    bool sourceNoResetCombatTimers=false,sourceNoResetIfInstant=false;
    // P4 Spell::DoAllEffectOnTarget's gates of Player::CastItemCombatSpell: SPELL_ATTR0_CANCELS_AUTO_ATTACK_COMBAT (Gouge, Sap,
    // Blind, the Wyvern Stings; Intervene 3411 by SpellInfoCorrections, the corrected column), SPELL_ATTR4_SUPPRESS_WEAPON_PROCS (the seals'
    // and judgements' damage) and SPELL_ATTR3_SUPPRESS_CASTER_PROCS (canEffectTrigger false: the Mutilate and Shiv parents).
    bool sourceCancelsAutoAttack=false,sourceSuppressWeaponProcs=false,sourceSuppressCasterProcs=false;
    // a character's USES_RANGED_SLOT spell with a cast time of DmgClass
    // RANGED (Steady Shot): SpellInfo::CalcCastTime's 500 ms are in
    // castTimeMs, Unit::ModSpellCastTime scales it by the ranged attack speed.
    // hunterDazedBonus: EFFECT_1's CalcValue, which Spell::EffectSchoolDMG's
    // hunter arm adds at a dazed target (Steady Shot's DUMMY).
    bool rangedHasteCast=false;int32_t hunterDazedBonus=0;
    bool triggeredChild=false; // 3.55 decoded as a parent's triggered child: its own range row is not read
    // a worn item's ITEM_SPELLTRIGGER_CHANCE_ON_HIT spell of DmgClass MELEE: cast triggered, it still rolls
    // Unit::MeleeSpellHitResult (Unit::SpellHitResult dispatches MELEE there whatever the cast's trigger flags).
    bool itemChanceOnHitChild=false;
    // an item proc's charged self buff (kLocalItemChargedBuffs): the charges its application holds; proc carries
    // the SpellProcEntry that spends them (ConsumeOwnerAuraCharge), none when the charge is inert.
    uint8_t itemBuffCharges=0;
    // more hostile auras at the unit target, each with its effect slot:
    // SPELL_AURA_MOD_RESISTANCE_PCT on armor (Sunder Armor's 58567, Expose
    // Armor, Faerie Fire, Curse of Weakness, Shattering Throw), negative;
    // SPELL_AURA_MOD_RESISTANCE on magic schools and
    // SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN (Curse of the Elements), each with
    // its school mask. triggerDebuffSpell: a TRIGGER_SPELL at the hit unit
    // whose triggered child carries such an aura (Sunder Armor -> 58567).
    int32_t debuffArmorPct=0,debuffResistance=0,debuffDamageTakenPct=0;
    int32_t debuffStatFlat=0;uint8_t debuffStatSlot=255; // 4.1897 MOD_STAT below zero at a creature (held, read by nothing)
    uint8_t healEchoShieldPct=0;uint32_t healEchoShieldSpell=0;bool healEchoShieldReplace=false; // P13 Persistent Shield: a weaker shield replaced, a stronger kept
    // spell_item_blood_draining_enchant (Blood Reserve 64568): damage that leaves the holder below 35 % casts this heal
    // (64569's CalcValue x the stacks, twice - the script's HandleProc casts it again after removing the aura) and spends the aura.
    uint32_t lowHealthHealSpell=0; // 4.1902 spell_item_blessing_of_ancient_kings: this percent of each heal as the shield
    uint8_t itemDamageEchoPct=0;uint32_t itemDamageEchoSpell=0; // 4.1899 Necrotic Touch: this percent of each done melee hit cast as the spell
    uint8_t debuffChainTargets=0; // 4.1899 the hostile aura effect's own ChainTarget (Thunderfury's resistance on 5), its 10 yd magic jumps
    uint8_t debuffArmorSlot=255,debuffResistanceSlot=255,debuffDamageTakenSlot=255;
    uint8_t debuffResistanceMask=0,debuffDamageTakenMask=0;
    uint32_t triggerDebuffSpell=0;
    // P13 spell_item_linken_boomerang (15712): its TRIGGER_SPELLs at the hit unit prevented, each cast there at this chance instead.
    std::array<uint32_t,2> itemHitChanceSpells{};uint8_t itemHitChancePct=0;
    // a self armor's PROC_TRIGGER_SPELL on the melee attacker (Frost Armor,
    // Ice Armor: ProcFlags TAKEN melee auto / melee class spell, chance 100) -
    // its child (Chilled) at the creature that struck.
    uint32_t attackerChillSpell=0;
    // Nature's Grasp: a self aura whose PROC_TRIGGER_SPELL (ProcFlags 0x28
    // at chance 100) casts its child at the creature striking the caster, its
    // charges and spell_proc's cooldown between procs.
    uint32_t attackerGraspSpell=0;uint8_t attackerGraspCharges=0;uint16_t attackerGraspCooldownMs=0;
    uint8_t attackerGraspChance=0; // 4.273 an item's taken-melee proc chance (Gift of Arthas: 30); 0 = always
    // an item buff's PROC_TRIGGER_SPELL (Dragonbreath Chili, the Brewfest
    // ales): the child cast triggered at the struck unit or the holder, from the
    // spell's ProcFlags (spell_proc where a row exists), chance and cooldown.
    // spell_item_runescroll_of_fortitude / _drums_of_forgotten_kings / _drums_of_the_wild:
    // a SCRIPT_EFFECT at TARGET_UNIT_CASTER_AREA_RAID casting the child on every unit
    // hit (the Runescroll's: by the unit itself, from level `itemRaidScriptMinLevel`).
    // an item buff's SPELL_AURA_TRANSFORM at the user: the creature entry whose model it shows.
    uint32_t buffTransformEntry=0;
    uint32_t buffTransformDisplay[2]={0,0}; // 4.1334 a scripted TRANSFORM's own models by gender (spell_gen_aura_service_uniform)
    // a control's SPELL_AURA_TRANSFORM at the same target (Polymorph, Hex): the creature
    // entry whose model the controlled unit shows, and the mage sheep Glyph of the Penguin turns.
    uint32_t controlTransformEntry=0; bool controlTransformSheep=false;
    // SPELL_AURA_MOD_SCALE / MOD_SCALE_2 of an item buff at the user (percent).
    int16_t buffScalePct=0;
    int16_t buffVersusPct=0; uint32_t buffVersusMask=0; // 4.1383 a self aura's MOD_DAMAGE_DONE_VERSUS (creature type mask, percent)
    // a scripted DUMMY casting one of the kLocalItemRandomCasts children on the user.
    bool itemRandomCast=false;
    bool itemTriggerAtTarget=false;
    bool createItemAtTarget=false; // 4.250 its CREATE_ITEM at TARGET_UNIT_TARGET_ALLY (a thrown toy)
    bool itemTriggerByGender=false; // 4.244 spell_hallows_end_put_costume: [0] male, [1] female
    bool itemRandomCostume=false; // 4.1796 spell_hallows_end_trick: localItemRandomCostume's urand(0, 7) child, by the member's gender
    bool itemDismount=false; // 4.243 its DISPEL_MECHANIC of MECHANIC_MOUNT at the target (a costume) // 4.242 its TRIGGER_SPELL at TARGET_UNIT_TARGET_RAID (a costume)
    // SPELL_AURA_MOD_FACTION_REPUTATION_GAIN (up to two factions) and SPELL_AURA_MOD_XP_PCT
    // of a timed aura (Thrallmar's / Honor Hold's Favor's linked 32172).
    std::array<uint16_t,2> buffRepFactions{};std::array<int16_t,2> buffRepPct{};int16_t buffXpPct=0;
    // SPELL_AURA_MOD_REPUTATION_GAIN of a timed aura (every faction, not for a no-bonus quest).
    int16_t buffRepAllPct=0;
    // spell_gen_filter_party_level_80: the area leaves out units of this level or above (0: none).
    uint8_t areaLevelBelow=0;
    // SPELL_AURA_MOD_SPEED_ALWAYS of a timed aura (Drums of Speed): Unit::UpdateSpeed's
    // GetTotalAuraMultiplier, times the largest MOD_INCREASE_SPEED.
    int16_t buffSpeedAlwaysPct=0;
    uint32_t itemRaidScriptSpell=0;float itemRaidScriptRadius=0;uint8_t itemRaidScriptMinLevel=0;
    uint32_t itemProcSpell=0,itemProcFlags=0;uint16_t itemProcCooldownMs=0;uint8_t itemProcChance=0,itemProcTypeMask=7;bool itemProcCastPhase=false;
    uint32_t itemProcFamily=0;std::array<uint32_t,3> itemProcFamilyMask{}; // P13 an on-use buff's spell_proc SpellFamilyName / SpellFamilyMask (Arcane Infused 23721: Arcane Shot)
    bool itemScriptedProc=false;uint8_t itemProcStackAmount=0; // 4.1109 kLocalItemScriptedProcs: the script casts, stacks reach the amount
    bool itemProcOnBlock=false; // P13 spell_proc HitMask PROC_HIT_BLOCK: only a blocked hit procs (Vigilance of the Colossus 33089)
    uint8_t itemProcAvoidMask=0; // P4 spell_proc HitMask PROC_HIT_DODGE 0x10 / PARRY 0x20: only the holder's avoidance procs (37514)
    uint16_t itemProcHitMask=0; // P4 the aura's whole spell_proc HitMask (localSpellProcHitMask), 0: the defaults
    std::array<uint32_t,4> itemClassSpells{}; // P13 spell_pal_blessing_of_faith: the user's class picks one (druid, paladin, priest, shaman)
    uint8_t itemProcCharges=0; // P13 an on-use buff's ProcCharges: each proc spends one, the last removes the aura
    uint32_t itemStackSpell=0,itemStackDropFlags=0; // P13 kLocalItemStackBuilders: the stacks the use applies, the events taking one
    // Retaliation: the DUMMY aura's charges and the strike spell_warr_retaliation
    // casts at a creature striking the warrior's front.
    uint32_t retaliationSpell=0;uint8_t retaliationCharges=0;
    // Fear Ward: the charges its MECHANIC_IMMUNITY spends on an immune hit.
    uint8_t immunityCharges=0;
    // Spell Reflection: REFLECT_SPELLS on the warrior, its chance and its charges.
    uint8_t reflectCharges=0,buffReflectChancePct=0;
    // P13 an item buff's REFLECT_SPELLS (every school, 127) or REFLECT_SPELLS_SCHOOL (its MiscValue schools) on the user, its
    // amount buffReflectSchoolPct: the spell reflectors (spell_item_spell_reflectors: Fire 23097 / Frost 23131 / Shadow 23132,
    // the amount by the caster's level at application - 100, 50 above 60, 4 above 70), the Sheen of Zanza's 3 % (24417) and its
    // child's 100 % with one charge (30003: reflectCharges, spent by a reflected spell - spell_proc HitMask PROC_HIT_REFLECT).
    uint8_t buffReflectSchoolMask=0,buffReflectSchoolPct=0;
    // Holy Shield: SPELL_AURA_MOD_BLOCK_PERCENT on the caster, and its
    // SPELL_AURA_PROC_TRIGGER_DAMAGE answering a blocked attack (spell_proc
    // HitMask BLOCK) - the effect's value, its index, the aura's charges.
    int32_t buffBlockPct=0;uint32_t blockProcDamage=0;uint8_t blockProcCharges=0,blockProcSlot=255;
    // SPELL_AURA_MOD_SHIELD_BLOCKVALUE_PCT (Shield Block): the block value's PCT_MOD.
    int32_t buffBlockValuePct=0;
    int32_t buffBlockValueFlat=0; // 4.896 SPELL_AURA_MOD_SHIELD_BLOCKVALUE (158)
    // MOD_MELEE / RANGED_ATTACK_POWER_VERSUS of an item buff (Elixir of Demonslaying, Scourgebane Draught).
    int32_t buffApVersus=0,buffRangedApVersus=0;uint32_t buffApVersusMask=0;
    int8_t buffSpellCritPct=0; // 4.254 an item buff's MOD_SPELL_CRIT_CHANCE (Destruction)
    int16_t buffArmorTotalPct=0; // 4.277 an item buff's MOD_RESISTANCE_PCT on armor (Berserking: -5): UNIT_MOD_ARMOR TOTAL_PCT
    int16_t buffTargetResist=0;uint8_t buffTargetResistMask=0; // 4.276 an item buff's MOD_TARGET_RESISTANCE (Empowerment)
    int16_t buffSpellDamageVersus=0;uint16_t buffSpellDamageVersusMask=0; // 4.265 an item buff's MOD_FLAT_SPELL_DAMAGE_VERSUS (Scourgebane Infusion)
    int16_t buffStealthLevel=0; // 4.260 an item buff's MOD_STEALTH_LEVEL of STEALTH_GENERAL (Sneaking)
    uint16_t buffSkillId=0;int16_t buffSkillBonus=0; // 4.259 an item buff's MOD_SKILL (Captain Rumsey's Lager)
    // a passive SPELL_AURA_SAFE_FALL (Safe Fall, Feline Grace): yards off a fall.
    uint16_t passiveSafeFall=0;
    // a paladin seal (SPELL_SPECIFIC_SEAL) and its melee proc: 1
    // Righteousness (spell_pal_seal_of_righteousness, 25742), 2 Justice (20170),
    // 3 Light (20167), 4 Wisdom (20168); the proc's spell_proc PPM (0: every hit).
    uint8_t sealProfile=0;uint32_t sealProcSpell=0;float sealPpm=0;
    uint32_t sealEffectSpell=0; // 4.85 Seal of Vengeance / Corruption: the weapon strike scaled by the DoT's stacks
    uint32_t sealJudgementSpell=0; // the seal's EFFECT_2 DUMMY amount: its judgement damage (else 54158)
    uint8_t sealProcAttributes=0; // spell_proc AttributesMask (21084: PROC_ATTR_TRIGGERED_CAN_PROC)
    // a judgement (spell_pal_judgement): the debuff it casts at the target
    // (20185, 20186, 20184); a judgement debuff: 1 Light, 2 Wisdom, 3 Justice and
    // the attacker's percentage its proc restores (CountPctFromMaxHealth / of
    // GetCreateMana); Justice's USE_NORMAL_MOVEMENT_SPEED amount (yards a second).
    uint32_t judgementDebuff=0;uint8_t judgementDebuffKind=0,judgementDebuffPct=0;
    // the paladin's immunity family (spell_pal_immunities 1: Divine
    // Protection, Divine Shield, Hand of Protection; 2 Avenging Wrath's
    // ExcludeCasterAuraSpell 61987; 3 spell_pal_lay_on_hands on the paladin
    // herself) and a marker it puts on (1 Forbearance 25771, 2 Avenging Wrath
    // Marker 61987; 61988 is held while either is).
    uint8_t forbearanceProfile=0,paladinMarker=0;
    // a timed buff's MOD_DAMAGE_PERCENT_DONE (79) on a school mask,
    // MOD_HEALING_DONE_PERCENT (136), SCHOOL_IMMUNITY (39) and MOD_PACIFY (25);
    // SPELL_ATTR1_IMMUNITY_PURGES_EFFECT of a positive immunity.
    int8_t buffSchoolCostPct=0;uint8_t buffSchoolCostMask=0; /* 4.757 */int16_t buffDamageDonePct=0,buffHealingDonePct=0;uint8_t buffDamageDoneMask=0,buffSchoolImmunity=0,buffDamageImmunity=0/* 4.1901 SPELL_AURA_DAMAGE_IMMUNITY */,buffPacify=0;bool buffImmunityPurges=false;
    // Bloodlust / Heroism (spell_sha_bloodlust / _heroism): the debuff each
    // unit hit casts on itself (Sated 57724 / Exhaustion 57723) - a unit holding
    // either is no target - and that debuff's marker; a timed buff's
    // MOD_CASTING_SPEED_NOT_STACK.
    uint32_t raidHasteDebuff=0;bool raidHasteMarker=false;int16_t buffCastSpeedPct=0;
    // FEATHER_FALL, HOVER and WATER_WALK of a timed buff (Slow Fall,
    // Levitate, Water Walking); Spell::EffectLeap's distance ahead
    // (TARGET_DEST_CASTER_FRONT_LEAP: Blink); TELEPORT_UNITS to TARGET_DEST_HOME
    // (Astral Recall).
    int32_t buffInvisDetect=0; uint8_t buffInvisDetectType=0; // 4.98 Detect Invisibility: MOD_INVISIBILITY_DETECT amount and type
    int32_t buffStealthDetect=0; // Track Hidden: MOD_STEALTH_DETECT of the normal stealth type
    int16_t buffAttackPowerPct=0; // Aspect of the Beast: MOD_ATTACK_POWER_PCT on the hunter
    int16_t buffRangedAttackPowerPct=0; // 4.897 MOD_RANGED_ATTACK_POWER_PCT (Call of the Wild)
    bool buffFeatherFall=false,buffHover=false,buffWaterWalk=false,buffWaterBreathing=false,casterTeleportHome=false;float leapDistance=0;
    bool preventsFleeing=false; // 4.447 SPELL_AURA_PREVENTS_FLEEING (Glyph of Rake's 54820)
    uint32_t buffDispelImmuneMask=0; // 4.446 SPELL_AURA_DISPEL_IMMUNITY (Glyph of Remove Curse's 60803)
    // MOD_STUN on the caster itself (Ice Block), the debuff a script casts
    // on the caster after the hit (spell_mage_ice_block: Hypothermia) and that
    // debuff's marker; OBS_MOD_POWER - a percentage of the maximum mana every
    // amplitude (Divine Plea); passiveCastModifiers that hold while this timed
    // aura does (Divine Plea's ADD_PCT_MODIFIER on the paladin's heals).
    // a consumable's self SPELL_AURA_DUMMY no script handles (Gassy):
    // the aura only shows (kLocalInertItemAuras).
    bool buffInertDummy=false;
    // a consumable's SPELL_EFFECT_DUMMY on its user no script handles (a
    // firework): the item is used, nothing else happens.
    bool inertDummyEffect=false;
    // P13 an item's endless aura at the user's companion (TARGET_UNIT_MINIPET): MOD_SCALE's percentage (Pet Biscuit 46168) or
    // TRANSFORM's creature entry (Ethereal Mutagen 52009) - the companion's scale or model while it lives (inertUnitAura 90).
    uint16_t companionScalePct=0;uint32_t companionTransformEntry=0;
    uint32_t companionKillMs=0; // P13 Experimental Mixture 49736: its periodic INSTAKILL child (49763) kills the companion at the first tick
    // P13 a looted chest's trap aura at the looter (Touch of Zanzil 9991, Magenta Cap Sickness 10136, Aquatic Miasma 19727): applied as
    // the looter's own held aura at the trap (kLocalChestTrapCasts); chestTrapDamage..Max the trap's SCHOOL_DAMAGE at the looter.
    bool chestTrapAura=false;uint32_t chestTrapDamage=0,chestTrapDamageMax=0;
    bool chestTrapCasterBonus=false;uint8_t stateImmuneStealthMask=0; // P16 Plague Mist 16432: the looter's bonus on its ticks; STATE_IMMUNITY to MOD_STEALTH (1) / MOD_INVISIBILITY (2)
    uint8_t inertUnitAura=0; // 4.1904 an item's unscripted DUMMY aura at the explicit unit: its TargetA (6 enemy, 21 ally, 25 any, 90 the user's companion; P13 5 the pet, nothing lands)
    bool inertDestDummy=false; // 4.1907 an item's unscripted DUMMY at the ground point (or TRIGGER_MISSILE of one): needs the point
    // P13 an item's unscripted aura at the units around its ground point (TARGET_UNIT_DEST_AREA_ENTRY 8 / _ALLY 31): the
    // TargetA, the radius and SPELL_ATTR3_ONLY_ON_PLAYER; the aura only shows on each unit it lands on (Party Fever 6758 ...).
    uint8_t itemDestAreaAura=0;bool itemDestAreaPlayersOnly=false;float itemDestAreaRadius=0.f;
    // P13 the same area's other shapes: TARGET_UNIT_DEST_AREA_ENEMY (16) too; itemDestAreaDummy - a bare DUMMY effect, no aura
    // lands (Dropping The Nether Modulator 33655); itemDestAreaEntries - the creature entries its conditions (13, CONDITION_
    // OBJECT_ENTRY_GUID) allow at TARGET_UNIT_DEST_AREA_ENTRY (0: none named). Every creature hit hears the spell (SpellHit).
    bool itemDestAreaDummy=false;std::array<uint32_t,2> itemDestAreaEntries{};
    // an item's effects at each creature of an area, then its SpellHit (Spell::DoAllEffectOnTarget): itemAreaUnitTarget
    // the TargetA (7 TARGET_UNIT_SRC_AREA_ENTRY around the user, 16 TARGET_UNIT_DEST_AREA_ENEMY around the ground point), its radius
    // and the entries its conditions (13, CONDITION_OBJECT_ENTRY_GUID) name; the effects: a DISPEL of every aura of a DispelType
    // (itemAreaDispelType), THREAT (itemAreaThreat), up to two SCHOOL_DAMAGE rolls (itemAreaDamageMin / Max, each effect's radius) and a script's
    // DespawnOrUnsummon(0, itemAreaDespawnRespawnSeconds); itemAreaObjectEntry / Radius - the objects of a TARGET_GAMEOBJECT_SRC_AREA
    // ACTIVATE_OBJECT the script prevents (UseDoorOrButton); itemAreaQuestIncomplete / itemAreaFlying - the scripts' CheckCast.
    uint8_t itemAreaUnitTarget=0,itemAreaDispelType=0;bool itemAreaFlying=false;float itemAreaUnitRadius=0.f,itemAreaObjectRadius=0.f;
    std::array<uint32_t,2> itemAreaUnitEntries{},itemAreaDamageMin{},itemAreaDamageMax{};std::array<float,2> itemAreaDamageRadius{};
    uint32_t itemAreaThreat=0,itemAreaDespawnRespawnSeconds=0,itemAreaObjectEntry=0,itemAreaQuestIncomplete=0;
    bool inertChannel=false; // 4.1904 ... held by the user's channel, on the user too (TargetA caster, TargetB the unit)
    // Spell::EffectReputation at the user: up to two {faction, amount}.
    std::array<uint32_t,2> reputationFaction{};std::array<int32_t,2> reputationAmount{};
    // spell_item_flask_of_the_north (67019): the DUMMY casts one of
    // itemTriggerSpells (spell power 67016, attack power 67017, strength
    // 67018) by the user's class, at random among the class's choices.
    bool itemTriggerByClass=false;
    // spell_item_anti_venom (7932, 7933, 23786): the DUMMY at the friendly
    // target removes every aura of DISPEL_POISON whose SpellLevel is 25 or less.
    bool antiVenomScript=false;
    bool buffFly=false; uint16_t buffFlightSpeedPct=0; // 4.380 an item child's FLY / MOD_INCREASE_FLIGHT_SPEED at the drinker
    uint8_t buffSelfControl=0; // 4.379 an item child's own MOD_ROOT (2) / MOD_FEAR (4) at the drinker
    bool buffSelfStun=false,markerDebuff=false,buffTimedSpellMods=false;uint32_t casterAfterHitAura=0;
    uint8_t buffPeriodicManaPct=0;uint32_t buffPeriodicManaMs=0;
    // spell_gen_replenishment_aura (Replenishment, 57669): PERIODIC_ENERGIZE
    // of mana, the holder's maximum x this permille at the application.
    uint16_t buffPeriodicMaxManaPermille=0;uint32_t buffPeriodicMaxManaMs=0;
    // spell_pri_vampiric_touch: the spell a Mind Blast's caster casts on
    // itself when the holder of this aura takes the hit (Replenishment).
    uint32_t mindBlastReplenishSpell=0;
    // SPELL_EFFECT_LEAP_BACK (Disengage): Unit::JumpTo's speeds and
    // direction; spell_hun_disengage's in-combat requirement.
    float leapBackSpeedXY=0,leapBackSpeedZ=0;bool leapBackForward=false,casterInCombatOnly=false;
    // Innervate: PERIODIC_ENERGIZE of mana whose amount spell_dru_innervate
    // sets - the druid caster's create mana's percentage over the aura's ticks.
    uint16_t buffPeriodicCreateManaPct=0;uint32_t buffPeriodicCreateManaMs=0;
    // SPELL_ATTR0_CU_REQ_TARGET_FACING_CASTER (Gouge): the target faces the caster.
    bool requiresTargetFacing=false;
    // SPELL_EFFECT_CHARGE at the hostile unit target (Charge, Intercept) at
    // the spell's Speed (SPEED_CHARGE 42 without one); spell_warr_charge's
    // DUMMY casts 34846 (ENERGIZE rage) with the effect's value.
    bool chargeTarget=false,chargeStartsAttack=false;float chargeSpeed=0;int32_t chargeRage=0;
    // ExcludeTargetAuraSpell on a creature target (Charge's No Teleport, 65219).
    uint32_t excludeNpcAuraSpell=0;
    // the effect slot of a snare beside its own damage at the same target
    // (Frostfire Bolt 0, Avenger's Shield 1): the template's immunity strips it.
    uint8_t snareSlot=0;
    // SPELL_AURA_MOD_DAMAGE_FROM_CASTER at the hostile target (Black Arrow,
    // Haunt): the caster's damage of the spells its EffectSpellClassMask names.
    int32_t debuffSpellCritTakenPct=0;uint8_t debuffSpellCritTakenMask=0,debuffSpellCritTakenSlot=255; // 4.697 MOD_ATTACKER_SPELL_CRIT_CHANCE
    int32_t debuffAttackerCritPct=0;uint8_t debuffAttackerCritSlot=255; // 4.701 MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE
    int32_t debuffSpellHitTakenPct=0;uint8_t debuffSpellHitTakenMask=0,debuffSpellHitTakenSlot=255; // 4.713 MOD_ATTACKER_SPELL_HIT_CHANCE
    int32_t debuffFromCasterPct=0;uint8_t debuffFromCasterSlot=255;std::array<uint32_t,3> debuffFromCasterMask{};
    // spell_warl_haunt: the DUMMY's share of the hit damage the target heals
    // the warlock with when the aura goes (48210).
    uint8_t hauntHealPct=0;
    // Spell::EffectSchoolDMG's Incinerate arm (+ damage / 4 at an Immolated target).
    bool incinerateProfile=false;
    // SPELL_AURA_MOD_ATTACKER_SPELL_HIT_CHANCE on the caster (Cloak of
    // Shadows) and its 35729 (Spell::EffectDummy: the harmful magic auras go).
    int32_t buffAttackerSpellHitPct=0;uint8_t buffAttackerSpellHitMask=0;bool cloakPurge=false;
    // Hurricane: the PERSISTENT_AREA_AURA MOD_MELEE_HASTE (the dynamic
    // object's enemies in its radius) beside the destination channel.
    float groundDebuffRadius=0;int32_t groundDebuffHastePct=0;
    // SPELL_AURA_CHANNEL_DEATH_ITEM (86) at the hostile target (Shadowburn's
    // 29341): EffectItemType and the aura's amount, given to the caster when the
    // target dies under it (AuraEffect::HandleChannelDeathItem).
    uint32_t deathItem=0;uint8_t deathItemCount=0,deathItemSlot=255;
    // SPELL_AURA_MOD_STEALTH (16) of Stealth / Prowl: its CalcValue base and
    // RealPointsPerLevel (5 a level); SPELL_ATTR1_NOT_BREAK_STEALTH (0x20).
    int32_t stealthAmount=0;float stealthPerLevel=0;
    bool sourceNotBreakStealth=false;
    bool sourceOnlyStealthed=false; // 4.03 SPELL_ATTR0_ONLY_STEALTHED (Ravage, Pounce)
    // the TRIGGER_SPELL's effect slot (a template immunity strips it) - it
    // may sit beside a direct damage or a weapon strike (Icy Touch's Frost
    // Fever, Plague Strike's Blood Plague); SPELL_AURA_MOD_RANGED_HASTE on the
    // creature (Frost Fever), negative; the death knight's arm of
    // Spell::EffectWeaponDmg (1 Plague Strike, 2 Blood Strike, 3 Obliterate)
    // with Effects[EFFECT_2].CalcValue() (the percentage per two diseases).
    uint8_t triggerDebuffSlot=0;
    int32_t debuffRangedHastePct=0;uint8_t debuffRangedHasteSlot=255;
    uint8_t deathKnightStrikeArm=0;int32_t strikeDiseaseAmount=0;
    // spell_dk_death_strike: EFFECT_0's DamageMultiplier, the caster's
    // health percentage healed per disease (Death Strike, arm 4);
    // spell_dk_death_coil: the damage spell its DUMMY casts at a hostile target
    // with the effect's value (47632).
    uint8_t deathStrikeHealPct=0;uint32_t scriptDamageSpell=0,scriptEffectValue=0,scriptHealSpell=0;
    // a script's MELEE-class damage spell cast at the unit hit with the
    // DUMMY's value (spell_warr_execute's 20647, spell_warr_slam's 50783) and
    // Execute's damage per tenth of rage used (the DUMMY's DamageMultiplier);
    // on a glyph's SPELL_AURA_DUMMY a script reads, the aura's amount.
    uint32_t scriptMeleeSpell=0;float scriptRageMultiplier=0;int32_t glyphDummyAmount=0;
    // a glyph's SPELL_AURA_OVERRIDE_CLASS_SCRIPTS: its MiscValue (7801 the
    // breakable control's damage cap, 7917 Shadowburn's critical) and the
    // spells its class mask affects (spellFamily + overrideScriptMask).
    uint32_t overrideScript=0;std::array<uint32_t,3> overrideScriptMask{};
    bool glyphDiseaseRefresh=false; // 4.60: Glyph of Disease's script marker
    // spell_dk_blood_boil: the runic power of 65658 (SPELL_EFFECT_ENERGIZE
    // on the caster) cast once after the first target the spell hits.
    uint8_t afterHitRunicPower=0;
    // spell_dk_scourge_strike: after the strike hit, 70890 cast at the
    // target with the hit's damage x this percentage (EFFECT_2's value) per
    // disease of the caster there.
    uint32_t afterHitDamageSpell=0;uint8_t afterHitDiseasePct=0;
    // SPELL_EFFECT_CREATE_ITEM at the caster: the item and
    // SpellEffectInfo::CalcValue (Spell::DoCreateItem's `damage`).
    uint32_t createItemId=0;uint16_t createItemCount=0;float createItemPerLevel=0.f;
    // P13 the item spell's RequiresSpellFocus beside its CREATE_ITEM (the quest samples 12802-12808, 17161, Break Tool 4954): Spell::
    // CheckCast's SPELL_FAILED_REQUIRES_SPELL_FOCUS unless a spell focus of the id stands near - the cast item's catalog places.
    uint32_t itemSpellFocus=0;
    // P13 SPELL_EFFECT_SUMMON_CHANGE_ITEM (34): the cast item becomes this one (Spell::EffectSummonChangeItem).
    uint32_t itemChangeTo=0;
    // P4 a worn item's pet-scaling marker aura (Void Star Talisman 37386, Leggings of Beast Mastery 38297): its PROC_TRIGGER_SPELL
    // names a spell Spell.dbc lacks under ProcFlags 0 (never procs) and its other effect is the equip effect row's spell damage or a
    // MOD_STAT of 0; spell_warl_generic_scaling / spell_hun_generic_scaling read the aura on the owner (localOwnerWearsEquipSpell).
    bool itemPetScalingMarker=false;
    // P4 a class spell that is also a worn item's ITEM_SPELLTRIGGER_CHANCE_ON_HIT spell (Shield Wall 871 on Glaive of the Defender 23051):
    // Player::CastItemCombatSpell casts it TRIGGERED_FULL_MASK & ~TRIGGERED_IGNORE_SPELL_AND_CATEGORY_CD - a timed self aura held
    // back by the spell's cooldown (Spell::CheckCast) and starting it (Spell::SendSpellCooldown: AddSpellAndCategoryCooldowns).
    bool itemChanceOnHitClassSpell=false;
    // P13 spell_item_luffa (23595, its only effect DISPEL_MECHANIC of MECHANIC_BLEED at the user): every harmful bleed
    // aura on the user whose caster is at most this level goes; none such is SPELL_FAILED_NOTHING_TO_DISPEL.
    uint8_t itemBleedCleanseMaxLevel=0;
    // P13 Suicide 7 (Martin's Broken Staff's use): SPELL_EFFECT_INSTAKILL at the user alone - Spell::EffectInstaKill's
    // Unit::DealDamage of the user's whole health by the user (nothing while Spirit of Redemption 27827 holds).
    bool itemSelfInstakill=false;
    // P13 Area Death (TEST) 265 (Martin Fury's use): INSTAKILL at TARGET_UNIT_SRC_AREA_ENEMY around the user - this radius.
    float itemAreaInstakillRadius=0.f;
    // P13 an item's SUMMON of a wild creature (SummonProperties category 0, type 0: EffectSummonType's default arm, TEMPSUMMON_
    // TIMED_DESPAWN for the spell's duration, summoned by the user) at its clicked ground point: Spotlight 25823 (15631 at TARGET_
    // UNIT_DEST_AREA_ENTRY's dest), Throw Ground Flower 45729 (TRIGGER_MISSILE of 45728's summon of 25518 at TARGET_DEST_DEST,
    // after the missile's flight - sourceProjectileSpeed). The entry and its duration.
    uint32_t itemDestSummonEntry=0,itemDestSummonMs=0;
    // P13 an item aura's periodic child that summons a wild creature at a random point around the aura's owner (BOTM - Flowery
    // Brew - Summon Flowers 49798: TARGET_DEST_DEST_RANDOM within the radius, TEMPSUMMON_TIMED_DESPAWN for the spell's duration).
    uint32_t itemRandomSummonEntry=0,itemRandomSummonMs=0;float itemRandomSummonRadius=0.f;
    bool itemSummonFront=false; // P13 at TARGET_DEST_CASTER_FRONT instead: the radius straight ahead, short of a collision (Haunted's 17694)
    uint32_t itemWildObjectEntry=0; // P13 an item's SUMMON_OBJECT_WILD at the clicked point (Spell::EffectSummonObjectWild), for durationMs
    // P13 spell_item_goblin_bomb's backfire, Malfunction Explosion 13261: SCHOOL_DAMAGE of every party member around the user
    // (TARGET_SRC_CASTER + TARGET_UNIT_SRC_AREA_PARTY, the user too) - rolled from min to max, within the radius.
    float itemPartyBlastRadius=0.f; uint32_t itemPartyBlastMin=0, itemPartyBlastMax=0;
    // P13 [PH] Squirt Gun 61868: its TRIGGER_MISSILE's unscripted aura at the explicit unit (Drenched 61870), beside its own inert
    // aura at the user - each only shows, for its own duration.
    uint32_t itemInertTargetAura=0;
    bool itemWildObjectAtCaster=false; // P13 ... or at the user's own spot (TARGET_DEST_CASTER: the Dalaran Firework 55420)
    // Spell::EffectTransmitted (TRANS_DOOR) rather than SUMMON_OBJECT_WILD: SetOwnerGUID(caster) on the object and its
    // linked trap (LocalTransientObject::transmitter) - the Toy Train Set 61031, the Spirit Candle 65460.
    bool itemWildObjectOwned=false;
    // a trap's area spell at the allies of its owner (Spirit Candle 65459: TARGET_SRC_CASTER + TARGET_UNIT_SRC_AREA_ALLY):
    // the radius around the trap GameObject::CastSpell's trigger stands at.
    float itemTrapAllyRadius=0;
    // P13 an item child's SUMMON beside its other effects (Honey Touched 49750's bees, Watched 49754's squirrel, Argent Dawn Banner
    // 54471, Jungle Madness Summon 49950): Spell::EffectSummonType's default arm of a wild or ally SummonProperties (category 0 / 1,
    // type 0) - numSummons the effect's value for the properties AzerothCore lists (64, 181, ...), else one; the first at the
    // destination, the rest at GetRandomPoint(dest, radius); TEMPSUMMON_TIMED_DESPAWN for the spell's duration, by the user; an
    // ALLY one takes the user as owner and the user's faction. The destination (Spell::SelectImplicitCasterDestTargets): 72
    // TARGET_DEST_CASTER_RANDOM (combat reach + (radius - reach) x rand_norm, a random angle), 73 TARGET_DEST_CASTER_RADIUS (the
    // radius, a random angle), 47 TARGET_DEST_CASTER_FRONT (the radius ahead) - at least the caster's combat reach, short of a collision.
    uint32_t itemWildSummonEntry=0,itemWildSummonMs=0;uint8_t itemWildSummonMin=0,itemWildSummonMax=0,itemWildSummonDest=0;
    bool itemWildSummonAlly=false;float itemWildSummonRadius=0.f;
    // P13 spell_linked_spell's CREATE_ITEM child of an item spell (BOTM - Create Empty Brew Bottle 51655 after the Brew of the Month
    // drinks 42254 ... 43961): Spell::_cast casts it, triggered, at the user - Spell::DoCreateItem of one (full bags give nothing).
    uint32_t itemLinkedCreateItem=0;
    // P13 an item child's own triggers (Honey Touched 49750's Rooted 50095, Jungle Madness! 49962's FORCE_CAST 49949): its
    // itemTriggerSpells are self auras the item use applies with it; itemLinkedSelfAura its spell_linked_spell self aura (50010).
    bool itemChildTriggers=false;uint32_t itemLinkedSelfAura=0;
    uint32_t itemPlayMusic=0; // P13 Spell::EffectPlayMusic of an item child (Jungle Madness Music 49963: 7294), to the caster's client
    bool itemGroundFront=false; // P13 a child's PERSISTENT_AREA_AURA at TARGET_DEST_CASTER_FRONT (Argent Glory 54492): the zone the radius ahead
    // P13 spell_item_brewfest_hops (Fresh Brewfest Hops 66052: 1, Fresh Dwarven Hops 66050: 2 - the faction swap): every
    // 3 s the mounted holder not on a Brewfest ram or kodo rides one (spell_item_brewfest_mount_transformation).
    uint8_t brewfestHops=0;
    // SPELL_EFFECT_TELEPORT_UNITS at the caster to TARGET_DEST_DB (the
    // mage's Teleport spells): the spell_target_position row of the effect.
    bool casterTeleport=false;uint32_t casterTeleportMap=0;
    float casterTeleportX=0.f,casterTeleportY=0.f,casterTeleportZ=0.f,casterTeleportO=0.f;
    // a consumable's on-use spell (Player::CastItemUseSpell), cast only
    // through its item, and SPELL_EFFECT_ENERGIZE of mana at the caster (a
    // mana potion, Spell::EffectEnergize): SpellEffectInfo::CalcValue's range.
    bool itemSpell=false;uint32_t energizeMana=0,energizeManaMax=0;
    // an item spell's ENERGIZE of rage (MiscValue 1) or energy (3) at the
    // caster (rage and energy potions, Thistle Tea), in the reference's units
    // (rage x 10); and its TRIGGER_SPELL effects at the caster (conjured food
    // and drink, buff foods): each child cast on the user, triggered.
    uint32_t energizeOther=0,energizeOtherMax=0;uint8_t energizeOtherPower=0;uint8_t energizeOtherSlot=3; // 4.478 the class spell's ENERGIZE effect (Bloodrage: 0)
    uint32_t energizeOther2=0,energizeOther2Max=0;uint8_t energizeOther2Power=0; // 4.232 an item's second ENERGIZE (Energized: rage and energy)
    std::array<uint32_t,3> itemTriggerSpells{};
    // a class spell's ENERGIZE of rage at the caster uses energizeOther
    // too (Bloodrage); its TRIGGER_SPELL at the caster (Bloodrage's 29131),
    // cast on the caster, triggered. A timed self aura's PERIODIC_ENERGIZE
    // (the power, the amount in the reference's units, the amplitude) and
    // SPELL_AURA_INTERRUPT_REGEN. Life Tap's DUMMY RealPointsPerLevel and its
    // script's energize child (spell_warl_life_tap's 31818).
    uint32_t selfTriggerSpell=0;
    int32_t buffPeriodicEnergize=0;uint8_t buffPeriodicEnergizePower=0;uint32_t buffPeriodicEnergizeMs=0;uint8_t buffPeriodicEnergizeSlot=3/* 4.478 */;bool buffInterruptRegen=false;
    // spell_dru_enrage / spell_dru_bear_form_passive: while the aura holds,
    // the bear form passive's MOD_BASE_RESISTANCE_PCT loses 48 (Bear Form) or 59
    // (Dire Bear Form).
    bool buffBearEnrageArmor=false;
    // spell_dru_frenzied_regeneration: every amplitude, up to 10 rage (100
    // of the reference's) into CalculatePct(max health, points x rage / 100)
    // healed by 22845.
    uint8_t rageToHealthPoints=0;uint32_t rageToHealthMs=0,rageToHealthSpell=0;
    // SPELL_AURA_REDUCE_PUSHBACK of a timed self buff on every school
    // (Barkskin): Spell::Delayed / DelayedChannel's GetTotalAuraModifier.
    uint8_t buffPushbackPct=0;
    // Deterrence: SPELL_AURA_MOD_PARRY_PERCENT (Player::UpdateParryPercentage)
    // and SPELL_AURA_DEFLECT_SPELLS (Unit::MagicSpellHitResult / MeleeSpellHitResult's
    // ranged arm: a caster in front, the victim not stunned).
    int8_t buffParryPct=0;uint8_t buffDeflectPct=0;
    // Spell::EffectActivateRune (Empower Rune Weapon): how many cooling blood
    // and unholy runes its two effects make ready, and its frost runes all.
    uint8_t activateBloodRunes=0,activateUnholyRunes=0;
    struct RuneConversionEffect {
        LocalRuneType from=LocalRuneType::Blood;
        uint8_t count=0;
        bool active=false;
    };
    // bounded, constant, timed self CONVERT_RUNE -> Death only.
    std::array<RuneConversionEffect,3> runeConversions{};
    struct RuneActivationEffect {
        LocalRuneType type=LocalRuneType::Blood;
        uint8_t count=0;
        bool active=false;
    };
    // constant self ACTIVATE_RUNE; implicit child must be absent.
    std::array<RuneActivationEffect,3> runeActivations{};
    float scriptEffectPerLevel=0;uint32_t scriptEnergizeSpell=0;
    // a script's triggered cast at each enemy an area DUMMY hits whose
    // threat list holds the caster (spell_warl_soulshatter's 32835).
    uint32_t areaScriptThreatSpell=0;
    // SPELL_AURA_MOD_HEALING_PCT on every school (Mortal Strike, Aimed
    // Shot), negative; SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT of one
    // mechanic (Mangle's bleed), positive.
    int32_t debuffHealingPct=0,debuffMechanicTakenPct=0;
    uint8_t debuffHealingSlot=255,debuffMechanicTakenSlot=255,debuffMechanicTakenMechanic=0;
    // Spell::EffectWeaponDmg of a character's strike without a combo
    // profile or a next swing: damage..damageMax is its fixed_bonus
    // (normalizedWeapon for NORMALIZED_WEAPON_DMG), weaponPercent its
    // WEAPON_PERCENT_DAMAGE, applied before the fixed bonus when its effect
    // comes first (the reference's effect order).
    bool weaponStrike=false,weaponPercentFirst=false;
    // SPELL_AURA_RANGED_ATTACK_POWER_ATTACKER_BONUS at the hostile unit
    // target (Hunter's Mark): its attackers' ranged attack power; the spell's
    // SPELL_ATTR5_LIMIT_N (a new application removes the caster's other one);
    // a RANGED class chain (Multi-Shot: Spell::SearchChainTargets' 7.5 yd
    // around the explicit target, in front of the caster, the nearest first).
    int32_t debuffRangedAttackerAp=0;uint8_t debuffRangedAttackerApSlot=255;
    bool sourceLimitN=false,rangedChain=false,chainBounceFar=false,revengeChain=false; // 4.815 revengeChain
    // Spell::CheckCasterAuras: SPELL_ATTR5_ALLOW_WHILE_STUNNED (1),
    // _FLEEING (2), _CONFUSED (4); SPELL_ATTR1_IMMUNITY_TO_HOSTILE_AND_FRIENDLY_EFFECTS;
    // and the immunities the spell's own effects grant (SCHOOL_IMMUNITY's school,
    // MECHANIC_IMMUNITY's mechanic, DISPEL_IMMUNITY's dispel mask).
    uint8_t sourceAllowWhileControl=0,castImmuneSchoolMask=0;bool sourceImmunityToFriendly=false;
    uint32_t castImmuneMechanicMask=0,castImmuneDispelMask=0;
    // TARGET_UNIT_TARGET_CHAINHEAL_ALLY (45): TARGET_CHECK_RAID - the
    // explicit target and every chain target are the caster or its group
    // (Healing Wave, Chain Heal).
    bool healRaidTarget=false;
    // TARGET_UNIT_PET (5) of a periodic heal (Mend Pet): Spell::-
    // SelectImplicitCasterObjectTargets takes the caster's GetGuardianPet; no
    // explicit target, Spell::CheckCast's SPELL_FAILED_NO_PET without one.
    bool healPetTarget=false;
    // SPELL_EFFECT_HEAL_MAX_HEALTH with CalcValue 0 (Lay on Hands): the
    // caster's maximum health (`heal` is 1 so every heal gate sees a heal), and
    // the ENERGIZE of mana its target receives beside it.
    bool healCasterMaxHealth=false;uint32_t healTargetEnergizeMana=0;
    // the Recombobulators' (18805 / 23064) ENERGIZE range at the ally (healTargetEnergizeMana its low end) and
    // their DISPEL_MECHANIC there (the MECHANIC_* removed from the healed unit, 0: none).
    uint32_t healTargetEnergizeManaMax=0;uint8_t itemAllyDispelMechanic=0;
    uint32_t channelLinkedSelfAura=0; // the Gnomish Death Ray's spell_linked_spell 13278 -> 13493 (its self damage over the channel)
    float itemSelfKnockbackZ=0.f; // Ejector Seat 54621's KNOCK_BACK at the user (MiscValue 0: straight up at amount / 10)
    uint32_t createItemSecondId=0; // The Breaking 22989's TRIGGER_SPELL of 22991 - its CREATE_ITEM at the user (one), after the first
    // SPELL_EFFECT_HEALTH_LEECH (Death Coil): EffectMultipleValue x 1000 of
    // the direct damage dealt, healed to the caster (Spell::DoAllEffectOnTarget).
    uint16_t directLeechPermille=0;
    // spell_pal_holy_shock: the DUMMY at TARGET_UNIT_TARGET_ANY casts the
    // rank's damage spell at a hostile target and its heal at a friendly one.
    uint32_t dualDamageSpell=0,dualHealSpell=0;
    // SPELL_EFFECT_POWER_DRAIN of mana at TARGET_UNIT_PET (Dark Pact): its
    // CalcValue (through SpellDamageBonusDone) drained, EffectMultipleValue x
    // 1000 of what was drained given to the caster.
    uint32_t petManaDrain=0;uint16_t petManaDrainPermille=0;
    // a character's channel (SPELL_ATTR1_IS_CHANNELED), in the reviewed
    // shapes: 1 PERIODIC_LEECH at the target (Drain Life), 2 PERIODIC_TRIGGER_SPELL
    // on the caster casting its child at the channel target (Arcane Missiles),
    // 3 PERIODIC_TRIGGER_SPELL_WITH_VALUE likewise, the aura's amount as the
    // child's base points, beside a snare (Mind Flay). The channel lasts
    // durationMs; ChannelInterruptFlags end it early (Spell::update).
    // 3.99: 5 a self channel (SPELL_ATTR1_IS_SELF_CHANNELED) whose trigger's child
    // hits the enemies around the caster, beside its PERIODIC_DAMAGE on the
    // caster (Hellfire); 6 a PERIODIC_TRIGGER_SPELL on the channel target whose
    // child hits the enemies around that target (Mind Sear).
    uint8_t channelProfile=0;
    // 4.1904 22: an item's inert DUMMY aura on the user and the unit, held while the unit stays alive, on the map and in
    // range (the focusing lenses).
    // 4.155 16: a bandage - its PERIODIC_HEAL at the friendly target held by the
    // channel, the target's Recently Bandaged (11196) refusing and following it.
    bool bandage=false;
    uint32_t channelSelfDamage=0; // 3.99 the caster's own PERIODIC_DAMAGE per amplitude (Hellfire)
    // P13 an item's self channel (profile 24): the user's flat PERIODIC_ENERGIZE of mana and PERIODIC_HEAL per amplitude (its
    // PERIODIC_DAMAGE is channelSelfDamage).
    uint32_t channelEnergizeMana=0,channelSelfHeal=0;
    // P4 an item's self channel holding the caster's own MOD_ROOT for the channel (Ravager's Bladestorm 9632, profile 5).
    bool channelSelfRoot=false;
    // P13 an item use's self channel of a PERIODIC_TRIGGER_SPELL alone (Goblin Dragon Gun 13183): profile 5, its child in a cone.
    bool itemUseChannel=false;
    // P13 Power Circle 45042 (Shifting Naaru Sliver): its TRIGGER_SPELL 45043's PERSISTENT_AREA_AURA at the user's spot - the
    // circle's radius and life; spell_item_power_circle gives its caster Limitless Power (`powerCircleBuff`) while inside.
    uint32_t powerCircleBuff=0,powerCircleMs=0;float powerCircleRadius=0;
    float channelSelfDamagePerLevel=0; // its RealPointsPerLevel (SpellEffectInfo::CalcValue)
    // Health Funnel (profile 9): channelSelfDamage is the spell's
    // ManaPerSecond, the caster's damage per heal tick (SPELL_ATTR2_NO_TARGET_-
    // PER_SECOND_COST); this the caster's MOD_HEALTH_REGEN_PERCENT for the channel.
    int16_t channelHealthRegenPct=0;
    uint32_t channelTriggerSpell=0,channelTriggerValue=0,channelIntervalMs=0,channelInterruptFlags=0;
    // Evocation (channel profile 11): OBS_MOD_POWER on the channelling
    // caster - this percentage of its maximum mana at every channelIntervalMs.
    uint8_t channelManaPct=0;
    // Explosive Shot: PERIODIC_DUMMY at the target whose every tick casts
    // `periodicCastSpell` with the aura's CalcValue as its base points
    // (AuraEffect::HandlePeriodicDummyAuraTick's hunter arm); the first tick at
    // the application with SPELL_ATTR5_START_PERIODIC_AT_APPLY.
    uint32_t periodicCastSpell=0,periodicCastValue=0,periodicCastValueMax=0,periodicCastIntervalMs=0;
    bool periodicCastAtApply=false;
    // spell_mage_living_bomb: the spell (the DUMMY's amount) the caster
    // casts at the target as the aura expires (AURA_REMOVE_BY_EXPIRE).
    uint32_t expireCastSpell=0;
    // spell_warl_seed_of_corruption_dummy: the DUMMY's damage buffer (its
    // CalcValue, through SpellDamageBonusDone at the application) and the
    // explosion (27285's rank) the caster casts at the holder once the damage
    // it takes spends the buffer, it nears death, or it dies.
    uint32_t seedBuffer=0,seedExplosionSpell=0;
    // spell_dru_lifebloom AfterRemove (AURA_REMOVE_BY_EXPIRE): the DUMMY's
    // amount (CalcValue) x the stack healed by 33778 at the holder, and half
    // the stack's ManaCostPercentage of the caster's create mana returned (64372).
    uint32_t bloomHeal=0,bloomHealSpell=0;
    // SPELL_AURA_PERIODIC_MANA_LEECH at the creature (Viper Sting): with a
    // ManaCostPercentage, the amount is a percentage of the target's maximum
    // mana, capped at twice that of the caster's (HandlePeriodicManaLeechAuraTick);
    // the caster gains the drained mana x EffectMultipleValue. It rides the
    // periodic damage container (periodicDamage 1, no damage dealt).
    uint8_t manaLeechPct=0;float manaLeechMultiplier=0;
    // Spell::EffectTriggerSpell without a target (Typhoon): the child the
    // caster casts triggered once the spell resolves - no cost, cooldown,
    // global cooldown, reagent or cast time of its own; its own targets.
    uint32_t castTriggeredSpell=0;
    // spell_warr_shattering_throw (Shattering Throw's linked 64380): the
    // target's auras of these mechanics go (RemoveAurasWithMechanic,
    // AURA_REMOVE_BY_ENEMY_SPELL) - MECHANIC_IMMUNE_SHIELD.
    uint32_t removeTargetMechanicMask=0;
    // Spell::EffectPowerBurn of Mana Burn (8129): this percentage of the
    // target's maximum mana, at most twice that of the caster's, burned; the
    // burned amount x EffectMultipleValue is the spell's damage.
    uint8_t powerBurnPct=0;float powerBurnMultiplier=0;
    uint16_t leechPermille=0; // EffectMultipleValue x 1000 (Drain Life: the caster heals 1.0 x the damage)
    bool channelChild=false;  // the child of a channel: TARGET_UNIT_CHANNEL_TARGET is the parent's target
    // SPELL_ATTR0_ON_NEXT_SWING(_NO_DAMAGE) for a character: the reviewed
    // single SPELL_EFFECT_WEAPON_DAMAGE shape waits as CURRENT_MELEE_SPELL for
    // the next main-hand swing (Heroic Strike, Maul, Raptor Strike).
    bool nextSwing=false;
    uint8_t nextSwingAttackPowerPct=0; // 4.55 Rune Strike: 15% main-hand AP, after its 150% weapon component.
    // CasterAuraState (1: AURA_STATE_DEFENSE; 4.43 7: HUNTER_PARRY,
    // 10: WARRIOR_VICTORY_RUSH); a chain that starts at the
    // caster (SPELL_ATTR2_CHAIN_FROM_CASTER, Cleave).
    uint8_t casterAuraState=0;bool chainFromCaster=false;
    uint8_t casterAuraStateNot=0; // 4.02 CasterAuraStateNot AURA_STATE_FAERIE_FIRE (12): Stealth, Prowl
    // TargetAuraState (2: AURA_STATE_HEALTHLESS_20_PERCENT);
    // SPELL_ATTR0_USES_RANGED_SLOT (SpellInfo::IsRangedWeaponSpell).
    uint8_t targetAuraState=0;bool sourceUsesRangedSlot=false;
    // Spell::SelectImplicitAreaTargets of a character's spell: 1 the
    // enemies around the caster (SRC/DEST_CASTER with SRC/DEST_AREA_ENEMY,
    // `areaRadius`), 2 the caster's party around the caster
    // (TARGET_UNIT_CASTER_AREA_PARTY), 3 the explicit ally's party around it
    // (TARGET_UNIT_LASTTARGET_AREA_PARTY); MaxAffectedTargets (0 = all). A
    // spell_linked_spell SPELL_LINK_CAST child cast after the hits.
    uint8_t areaKind=0,maxAffectedTargets=0;uint32_t linkedCastSpell=0;
    // Spell::SelectImplicitConeTargets: the enemies of an area of kind 1
    // in a cone before the caster (TARGET_UNIT_CONE_ENEMY_24 / 54 / 104, a
    // spell_cone row overriding), 0 for a full circle. `areaLeeway`: the
    // target's radius takes WorldObject::GetLeewayBonusRadius (SRC_AREA_ENEMY,
    // CASTER_AREA_PARTY / RAID and the cones). `areaSnareSlot`: the effect slot
    // of an area's MOD_DECREASE_SPEED (Cone of Cold); `areaHitTriggerSpell`:
    // the spell a script casts, triggered, at every unit the area hit
    // (spell_warl_shadowflame).
    float areaConeDegrees=0;bool areaLeeway=false;uint8_t areaSnareSlot=255;uint32_t areaHitTriggerSpell=0;
    // Spell::EffectKnockBack on every unit an area hit (Blast Wave,
    // Thunderstorm): MiscValue / 10 the horizontal and the effect's value / 10
    // the vertical speed, its effect slot; the glyph whose aura on the caster
    // makes the spell's script prevent it (spell_mage_blast_wave,
    // spell_sha_thunderstorm). Spell::EffectEnergizePct at the caster beside
    // an area (Thunderstorm's mana): the percentage, the power, the slot.
    float areaKnockbackSpeedXY=0,areaKnockbackSpeedZ=0;uint8_t areaKnockbackSlot=255;uint32_t areaKnockbackGlyph=0;
    int32_t casterEnergizePct=0;uint8_t casterEnergizePower=0,casterEnergizePctSlot=255;
    // the timed buffs of the stat system: SPELL_AURA_MOD_STAT (29) per
    // stat (TOTAL_VALUE), SPELL_AURA_MOD_ATTACK_POWER / RANGED_ATTACK_POWER
    // (99 / 124, TOTAL_VALUE) and SPELL_AURA_MOD_TOTAL_STAT_PERCENTAGE (137,
    // every stat's TOTAL_PCT).
    std::array<int32_t,5> buffStats{};int32_t buffAttackPower=0,buffRangedAttackPower=0,buffStatPct=0;
    // SPELL_AURA_MOD_RANGED_HASTE on the caster (Rapid Fire): Unit::ApplyAttackTimePercentMod(RANGED_ATTACK).
    int32_t buffRangedHastePct=0;
    // SPELL_AURA_MOD_DODGE_PERCENT on the caster (Aspect of the Monkey,
    // Aspect of the Dragonhawk's 61848): Player::UpdateDodgePercentage adds
    // the total after the diminishing return.
    int32_t buffDodgePct=0;
    // SPELL_AURA_MOD_ATTACKER_RANGED_HIT_CHANCE on the caster (Evasion 2):
    // Unit::MeleeSpellMissChance's RANGED arm for whoever shoots it.
    int32_t buffAttackerRangedHitPct=0;
    int32_t buffAttackerMeleeHitPct=0; // 4.686 MOD_ATTACKER_MELEE_HIT_CHANCE (Improved Blink)
    // spell_linked_spell SPELL_LINK_AURA (type 2): the aura applied with
    // this one on its target and removed with it (Aspect of the Dragonhawk's
    // 61848); linkedAuraChild marks such a child.
    uint32_t linkedAuraSpell=0;bool linkedAuraChild=false;
    // a form passive's SPELL_LINK_AURA child of SPELL_AURA_MOD_THREAT
    // (Tank Class Passive Threat): 100 + its amount, 0 on every other spell.
    uint16_t formLinkedThreatPct=0;
    // the stat and attack power effects' RealPointsPerLevel (one value
    // for all of them: Battle Shout) and SPELL_AURA_MOD_INCREASE_HEALTH_2
    // (230, Commanding Shout: TOTAL_VALUE health that keeps the health
    // percentage, AuraEffect::HandleAuraModIncreaseMaxHealth).
    float buffPerLevel=0;uint32_t buffMaxHealth=0;
    // per-effect RealPointsPerLevel of a Well Fed's stats (one per stat), its
    // MOD_RATING and its MOD_DAMAGE_DONE / MOD_HEALING_DONE.
    std::array<float,5> buffStatPerLevel{};float buffRatingPerLevel=0,buffSpellPerLevel=0;
    // SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE (143) on a character: the
    // magic schools it names and its amount (Mark / Gift of the Wild,
    // Shadow Protection) - the highest per school counts, as BASE_VALUE.
    uint8_t buffResistMask=0;int32_t buffResistExclusive=0;
    // a self buff's SPELL_AURA_MOD_RESISTANCE (22) on magic schools, TOTAL_VALUE
    // (Mage Armor); MOD_DAMAGE_DONE (13) on magic schools and MOD_HEALING_DONE
    // (135), the spell power SpellBaseDamage/HealingBonusDone adds (Inner Fire);
    // MOD_MANA_REGEN_INTERRUPT (134), the spirit regen kept while casting (Mage
    // Armor); and the ProcCharges damage-taken hits spend (Inner Fire: ProcFlags
    // TAKEN melee / ranged auto and melee / ranged class spells, chance 100).
    uint8_t buffResistAddMask=0,buffSpellDamageMask=0,buffManaRegenInterruptPct=0,buffManaSpiritRegenPct=0/* 4.536 a timed MOD_POWER_REGEN_PERCENT of mana */,buffTakenCharges=0; bool buffTakenChargesMagic=false;uint16_t buffTakenChargeCooldownMs=0; // 4.327 Bone Shield (spell_proc 49222)
    uint8_t buffManaRegenInterruptSlot=255; // 4.185 its effect index (SPELLMOD_EFFECT1-3)
    int32_t buffResistAdd=0,buffSpellDamage=0,buffSpellHealing=0;
    // the caster's MOD_DAMAGE_DONE of the physical school alone (Tiger's
    // Fury): AuraEffect::HandleModDamageDone's TOTAL_VALUE of the weapon damage.
    int32_t buffWeaponDamage=0;
    // SPELL_AURA_MOD_TOTAL_THREAT on the caster (Fade): HostileReference::-
    // addTempThreat of the amount on every creature's reference to it while it lasts.
    int32_t buffTempThreat=0;
    // Mutilate: its two TRIGGER_SPELLs, the main hand's and the off hand's
    // weapon strike (SPELL_ATTR3_REQUIRES_OFF_HAND_WEAPON: OFF_ATTACK).
    uint32_t weaponTriggerMain=0,weaponTriggerOff=0;
    // SPELL_AURA_MOD_DAMAGE_TAKEN at the hostile target (Hemorrhage): a flat
    // amount for its school mask, its charges spent by the hits the creature
    // takes (the spell's ProcFlags); and Spell::EffectWeaponDmg's rogue arm -
    // this percentage more with a dagger in the main hand.
    int32_t debuffDamageTakenFlat=0;uint8_t debuffDamageTakenFlatMask=0,debuffDamageTakenFlatSlot=255,debuffTakenCharges=0;
    int32_t debuffDamageDoneFlat=0;uint8_t debuffDamageDoneFlatMask=0,debuffDamageDoneFlatSlot=255; // 4.280 MOD_DAMAGE_DONE below zero at the enemy (Unholy Curse)
    uint32_t debuffTakenProcFlags=0;uint8_t weaponDaggerPct=0;
    // Shiv: SPELL_ATTR4_WEAPON_SPEED_COST_SCALING and spell_rog_shiv's off-hand strike.
    bool costWeaponSpeedScaling=false,shivStrike=false,scatterShotStop=false,buffAllowOnlyAbility=false; uint8_t markOfBloodCharges=0,markOfBloodPct=0;uint32_t markOfBloodSpell=0; /* 4.328 */ uint8_t hysteriaSelfDamagePct=0;uint16_t hysteriaIntervalMs=0; /* 4.331 */ uint32_t itemSelfDotAmount=0,itemSelfDotIntervalMs=0; /* 4.396 an item's PERIODIC_DAMAGE on its user */ uint8_t itemSelfDotMaxHealthPct=0,itemSelfManaDrainPct=0; /* P13 spell_item_skull_of_impeding_doom: those ticks x the user's maximum health / mana % */ uint32_t formAreaAuraSpell=0; /* 4.333 Moonkin Form's 24907 */ bool learnedPassiveMods=false; /* 4.334 Tree of Life Passive 5420 */ std::array<uint32_t,2> chargeTriggerSpells{}; bool jumpBehindTarget=false; /* 4.336 Feral Charge */ uint32_t shadowstepAura=0;float shadowstepDistance=0.f; // 4.326 Shadowstep's 36563 and its DEST_TARGET_BACK radius // 4.324 spell_hun_scatter_shot (37506)
    // SPELL_AURA_MOD_DETECT_RANGE at the hostile target (Mind Soothe, Soothe
    // Animal): yards added to its aggro range (Creature::GetAggroRange).
    int32_t debuffDetectRange=0;uint8_t debuffDetectRangeSlot=255;
    // SPELL_AURA_HASTE_SPELLS at the hostile target (Curse of Tongues): its
    // UNIT_MOD_CAST_SPEED (Unit::ApplyCastTimePercentMod, a slow when negative).
    int32_t debuffCastSpeedPct=0;uint8_t debuffCastSpeedSlot=255;
    // Disarm / Dismantle: MOD_DISARM (bit 0), MOD_DISARM_OFFHAND (1), MOD_DISARM_RANGED (2).
    uint8_t debuffDisarmMask=0,debuffDisarmSlot=255;
    // spell_warr_intimidating_shout's FilterTargets: the area's targets
    // leave the explicit target out (it takes the TRIGGER_SPELL instead).
    bool areaExcludeExplicit=false;
    // Dampen / Amplify Magic: SPELL_AURA_MOD_DAMAGE_TAKEN (14) and
    // MOD_HEALING (115) on a character, a flat amount for each school mask.
    int32_t buffDamageTakenFlat=0,buffHealingTakenFlat=0;uint8_t buffDamageTakenFlatMask=0,buffHealingTakenFlatMask=0;
    int32_t buffMeleeTakenFlat=0; // P13 SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN at the user (the crab figurines 26581 / 26609)
    // Unit::CalculateDefaultCoefficient of this spell, DIRECT then DOT, as
    // a character computes it and as a creature does (a creature's instant
    // spell counts 3.5 s in GetCastingTimeForBonus); and whether
    // SpellHealingBonusTaken drops its TakenTotal (a health leech or funnel).
    std::array<float,2> takenCoefficient{},takenCoefficientCreature{};bool takenHealingNoFlat=false;
    // a hunter trap: Spell::EffectSummonObject's slot (1-4) and template, the
    // trap's spell, and TARGET_DEST_CASTER_FRONT's distance (the effect radius).
    uint32_t trapObjectEntry=0,trapEffectSpell=0;uint8_t trapSlot=0;float trapPlaceDistance=0;
    // Freezing Arrow: the triggered summon's duration (the trap stands at the destination).
    uint32_t trapDurationMs=0;
    // Mass Dispel: the radius of its destination (friends and enemies, up to
    // maxAffectedTargets each); the magic dispel rides dispelTypes/Counts[0].
    float massDispelRadius=0;
    // Divine Intervention: the aura its TRIGGER_SPELL puts on the raid member;
    // that aura's MOD_UNATTACKABLE and spell_pal_divine_intervention marker.
    uint32_t interventionSpell=0;bool buffUnattackable=false,interventionAura=false;
    bool buffFeignDeath=false; // 4.119 SPELL_AURA_FEIGN_DEATH on the caster (AuraEffect::HandleFeignDeath)
    // Invisibility (66): the fade's PERIODIC_TRIGGER_SPELL of the server-side
    // 35009 (MODIFY_THREAT_PERCENT at the enemies around the caster, every
    // interval) and, when the fade expires, the invisibility it casts (32612:
    // SANCTUARY, MOD_INVISIBILITY, MOD_INVISIBILITY_DETECT).
    bool buffInvisibilityFade=false,buffInvisibility=false;int8_t invisibilityThreatPct=0;
    uint32_t buffPhaseMask=0; // 4.1415 SPELL_AURA_PHASE: the holder's phase while the aura lasts (AuraEffect::HandlePhase)
    bool buffPhaseAtCaster=false; // 4.1451 the phase effect aims at the caster (TARGET_UNIT_CASTER), not the cast's target
    uint32_t invisibilitySpell=0,invisibilityThreatIntervalMs=0;float invisibilityThreatRadius=0.f;
    // Righteous Defense: the taunt its DUMMY casts at the friend's attackers.
    uint32_t righteousDefenseSpell=0;
    // Banish / Cyclone: the stun carries SCHOOL_IMMUNITY (127) and MOD_HEALING_PCT -100.
    bool controlImmunityShield=false;
    // Tricks of the Trade: the member's damage aura, the rogue's proc aura and its duration.
    uint32_t tricksDamageSpell=0,tricksProcSpell=0,tricksProcMs=0;
    // Master's Call: the spell its pet casts at the friend (54216).
    uint32_t mastersCallSpell=0;
    // Savage Defense: the passive's absorb aura; the absorb's attack power percentage.
    uint32_t savageDefenseSpell=0;uint8_t savageDefensePct=0;
    // Sacred Shield: the absorb the friend gets, the proc's cooldown; the
    // absorb's Flash of Light critical bonus for its caster.
    uint32_t sacredShieldSpell=0,sacredShieldCooldownMs=0;uint8_t sacredShieldCritPct=0;
    // Death Pact: the % of the knight's maximum health its heal returns.
    uint8_t deathPactPct=0;
    // SPELL_AURA_MOD_AOE_DAMAGE_AVOIDANCE on the caster (Feint 8), every school.
    int8_t buffAoeAvoidancePct=0;
    // the same aura as a talent rank (Enveloping Shadows), every school.
    int8_t passiveAoeAvoidancePct=0;
    // Starfall: every interval up to two random enemies within the radius
    // in the druid's line of sight take the star; the star's splash hits the
    // enemies around each of them.
    int16_t buffMaxManaPct=0; uint8_t energizeManaPct=0; // 4.107 Hymn of Hope's 64904: MOD_INCREASE_ENERGY_PERCENT of mana, ENERGIZE_PCT of mana
    uint32_t penanceIntervalMs=0,penanceDurationMs=0; // 4.106 Penance: its channel's amplitude and duration
    uint32_t demonicCircleObject=0,demonicCircleTeleport=0; // 4.105 the circle the summon places; the teleport's summon spell
    uint16_t bloodTapRunicPower=0; // 4.104 Blood Tap: its launch activation and this ENERGIZE (runic power tenths)
    uint32_t preCastDamageSpell=0; // 4.101 Spell::m_preCastSpell cast at the hit unit (Faerie Fire (Feral) in a bear form: 60089)
    uint32_t starfallStarSpell=0,starfallSplashSpell=0,starfallIntervalMs=0;float starfallRadius=0;
    // SPELL_EFFECT_TRANS_DOOR of a GAMEOBJECT_TYPE_SPELLCASTER (a mage's
    // portal) at TARGET_DEST_CASTER_FRONT: the object, the spell its use casts at
    // the user, the effect radius it stands at.
    uint32_t portalObjectEntry=0,portalEffectSpell=0;float portalPlaceDistance=0;
    // a consumable object's SCRIPT_EFFECT spell: casts localObjectScriptCast's spells at the user.
    bool objectScriptCast=false;
    // spell_pri_circle_of_healing's FilterTargets: the caster's raid around
    // the destination, the lowest health first, this many (Glyph: one more).
    uint8_t areaHealLowest=0;bool areaHealAnyAlly=false; // 4.1899 the area's every friendly character, no group check (Echoes of Light)
    // a second HEAL at TARGET_UNIT_CASTER beside the ally's (Binding Heal),
    // and SPELL_ATTR1_EXCLUDE_CASTER (SpellInfo::CheckTarget: not the caster as
    // the explicit target).
    uint32_t healCasterAmount=0,healCasterAmountMax=0;float healCasterPerLevel=0;bool excludeCasterTarget=false;
    // MOD_SPELL_DAMAGE_OF_STAT_PERCENT (174: a stat's share as spell
    // damage on the magic schools, Fel Armor), OBS_MOD_HEALTH (20: a share of
    // the maximum health every amplitude) and MOD_AURA_DURATION_BY_DISPEL
    // (245: a creature's harmful aura of that dispel type shortened, Mage Armor).
    uint8_t buffSpellPowerStat=0,buffSpellPowerStatPct=0,buffSpellPowerStatMask=0,buffHealthPctPerTick=0,buffDispelDurationType=0;
    uint8_t buffHealthPctSlot=255; // 4.399 the OBS_MOD_HEALTH effect's index
    uint8_t buffHealingStatPct=0; // 4.405 MOD_SPELL_HEALING_OF_STAT_PERCENT of buffSpellPowerStat (Glyph of Life Tap)
    uint8_t glyphTakenSlot=255,glyphTakenMask=0; // 4.411 a zero MOD_DAMAGE_PERCENT_TAKEN slot only a glyph's EFFECT1-3 fills
    uint8_t buffAttackerCritReductionPct=0; // 4.407 a negative MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE on the holder (Glyph of Barkskin's 63058)
    uint32_t buffHealthPctIntervalMs=0;int32_t buffDispelDurationPct=0;
    // SPELL_AURA_MOD_MELEE_HASTE on the caster (Slice and Dice):
    // Unit::ApplyAttackTimePercentMod of both hands, one factor per aura.
    uint8_t buffMeleeHastePct=0;
    // SPELL_AURA_TRACK_CREATURES (44): the creature types the character
    // tracks (PLAYER_TRACK_CREATURES), an indefinite aura (SPELL_SPECIFIC_TRACKER).
    uint32_t trackCreatureMask=0;
    // a shaman weapon imbue: the enchantment Spell::EffectEnchantItemTmp puts
    // on the main hand, its kind (1 Flametongue: spell_sha_flametongue_weapon),
    // the passive aura's script base points and the triggered child.
    // 4.09: 2 Frostbrand (an ITEM_ENCHANTMENT_TYPE_COMBAT_SPELL at its PPM), 3
    // Earthliving (the passive's PROC_TRIGGER_SPELL on a direct heal done).
    uint32_t weaponImbueEnchant=0,weaponImbueChild=0;int32_t weaponImbueAmount=0;uint8_t weaponImbueKind=0;float weaponImbuePpm=0;
    // an item spell whose one effect enchants the target item
    // (kLocalItemEnchantSpells: an armor kit, a sharpening stone, a scroll).
    bool itemEnchantSpell=false;
    // a timed self buff's SPELL_AURA_MOD_RATING (189): the amount and the
    // CombatRating mask (MiscValue) Player::ApplyRatingMod adds it to.
    int32_t buffRating=0;uint32_t buffRatingMask=0;
    int32_t buffRating2=0;uint32_t buffRating2Mask=0; // P13 a second MOD_RATING effect of other ratings (Blinding Light 23733)
    // SPELL_EFFECT_INEBRIATE's drunk value (an alcoholic drink); 4.142
    // at 100 the user's Drunken Vomit (a 25 % chance).
    uint8_t inebriate=0;
    // EffectBonusMultiplier (Spell.dbc 229-231): the spell power
    // coefficient of an effect without a spell_bonus_data row.
    std::array<float,3> bonusMultiplier{};
    uint16_t weaponPercent=100;
    uint8_t weaponPercentSlot=255; // 4.189 its effect index (CalculateSpellDamage: ALL_EFFECTS, then EFFECT1-3)
    float directPerCombo=0,periodicPerCombo=0,extraEnergyMultiplier=0;
    uint64_t requiredForms=0,excludedForms=0;
    uint8_t formId=0;bool notShapeshifted=false,allowWithoutForm=false;
    uint32_t id = 0, mana = 0, cooldownMs = 0, damage = 0, heal = 0;
    bool directIgnoresArmor=false,periodicIgnoresArmor=false;
    int16_t passiveSchoolThreatPercent=0;uint8_t passiveSchoolThreatMask=0;
    int8_t requiredItemClass=-1;
    uint32_t requiredItemSubclasses=0,requiredInventoryTypes=0;
    bool requiresMainHand=false,requiresOffHand=false;
    uint8_t chainTargets=1;
    uint16_t chainMultiplierPermille=1000;
    float chainRadius=0,areaRadius=0; // Reviewed caster-centered direct damage only.
    uint32_t cooldownCategory=0,categoryCooldownMs=0;
    bool noCategoryCooldownMods=false;
    uint32_t allowableClasses = 0;
    uint32_t talentId=0,talentTab=0;
    uint8_t talentRank=0,talentRow=0;
    std::array<uint32_t,3> talentPrerequisites{};
    std::array<uint8_t,3> talentPrerequisiteRanks{};
    uint32_t buffAbsorb=0,absorbSchoolMask=0;
    // spell_dk_anti_magic_shell_self: percent of each matching hit and
    // the maximum-health percentage stored as the aura's finite pool.
    uint8_t antiMagicAbsorbPct=0,antiMagicHealthPct=0;
    // Divine Sacrifice (64205, spell_pal_divine_sacrifice): the party
    // SPLIT_DAMAGE_PCT share, the paladin's health floor (EFFECT_1) and the
    // budget % of her maximum health per group member (EFFECT_2), radius in yd.
    // Killing Spree (51690, spell_rog_killing_spree): the PERIODIC_DUMMY
    // amplitude, the enemies' radius at the cast and the two weapon strikes
    // each tick casts at a random one of them (57841, its trigger 57842).
    // Aura Mastery (31821): ADD_PCT_MODIFIER SPELLMOD_EFFECT1..3 of the
    // paladin auras of each effect's SpellClassMask[0]; spell_pal_aura_mastery's
    // 64364 at the raid members holding the paladin's Concentration Aura
    // (REDUCE_PUSHBACK and MECHANIC_IMMUNITY interrupt / silence).
    // Beacon of Light (53563): the % of Light's Beacon (53651) and its raid
    // radius around the beacon's holder.
    // Ghoul Frenzy (63560) at the knight's ghoul: OBS_MOD_HEALTH % every
    // amplitude and MOD_MELEE_HASTE %.
    // an APPLY_AREA_AURA_RAID with a duration (Path of Frost): the aura on
    // its caster and, while it lasts, on every raid member within this radius.
    // Snake Trap's 45145: its TRIGGER_SPELL 57879's two summons (viper /
    // venomous snake counts), their duration and the destination radius.
    // Soul Link (19028): spell_pet_auras' 25228 at the demon, an
    // APPLY_AREA_AURA_OWNER of SPLIT_DAMAGE_PCT - its % and radius.
    uint8_t soulLinkPct=0;float soulLinkRadius=0.f;
    uint32_t snakeTrapDurationMs=0;std::array<uint8_t,2> snakeTrapCounts{};float snakeTrapRadius=0.f;
    float raidStatAuraRadius=0.f;
    uint8_t sealCommandJumps=0; // 4.352 20424's ChainTarget - 1
    bool sealCommandUnleashed=false; // 4.352 20467: EffectWeaponDmg's 0.08 AP + 0.13 spell power
    uint8_t ghoulFrenzyHealPct=0,ghoulFrenzyHastePct=0;uint32_t ghoulFrenzyIntervalMs=0;
    uint8_t demonicEmpowermentPct[3]={};uint32_t demonicEmpowermentMs[3]={}; // 4.358 voidwalker, felguard, imp
    uint32_t nitroBootsSpell=0; // 4.362 spell_item_nitro_boots's success child
    uint8_t castButtonsFirst=0,castButtonsCount=0;bool canBeMultiCast=false; // 4.366 EffectCastButtons, SPELL_ATTR7_CAN_BE_MULTI_CAST
    uint8_t beaconOfLightPct=0;float beaconOfLightRadius=0.f;
    uint8_t auraMasteryPct=0;uint16_t auraMasteryPushbackPct=0;uint32_t auraMasteryImmuneMask=0;std::array<uint32_t,3> auraMasteryMasks{};
    uint16_t killingSpreeIntervalMs=0;uint32_t killingSpreeStrikeSpell=0,killingSpreeOffStrikeSpell=0;float killingSpreeRadius=0.f,killingSpreeBehindDistance=0.f;
    uint8_t divineSacrificePct=0,divineSacrificeMinHpPct=0,divineSacrificeBudgetPct=0;
    float divineSacrificeRadius=0.f;
    // Anti-Magic Zone: the zone's aura (50461), its absorb pct, base amount and radius;
    // the aura's record carries antiMagicZoneAbsorb (no AMS immunity, no runic power).
    uint32_t focusMagicProcSpell=0;
    bool chimeraShot=false;
    uint8_t hammerRighteousCount=0; // 4.345 Hammer of the Righteous: EFFECT_2's count of main-hand DPS // 4.344 Chimera Shot's script effect
    uint8_t vigilanceRedirectPct=0; // 4.343 Vigilance: 59665's percent of the holder's threat to the warrior // 4.342 Focus Magic's 54648 at the mage on the holder's critical spell
    uint32_t antiMagicZoneAura=0,antiMagicZoneBase=0;uint8_t antiMagicZonePct=0;float antiMagicZoneRadius=0.f;bool antiMagicZoneAbsorb=false;
    bool pestilenceProfile=false;
    // the scripted absorbs: 1 spell_pri_power_word_shield (healing power),
    // 2 spell_mage_ice_barrier (damage power); their RealPointsPerLevel;
    // Spell.dbc ExcludeTargetAuraSpell (Weakened Soul); a marker aura's
    // SPELL_AURA_MECHANIC_IMMUNITY mechanics (1 << mechanic).
    // an aura of SpellDuration -1 an item's proc casts (Combat Insight, Oozing Wound, Holy Energy, Surging Power): it lasts
    // while its item is worn (Player::_ApplyItemMods -> RemoveItemDependentAurasAndCasts by the aura's castItem GUID) or until
    // death; itemBoundDummyAmount is its DUMMY's amount per stack (Holy Energy 100), healConsumeAuraSpell the heal that spends it.
    bool itemBoundAura=false;uint32_t itemBoundDummyAmount=0,healConsumeAuraSpell=0;
    // P13 an on-use spell of SPELL_ATTR0_PASSIVE (the Demon Stalker Pendant's Increased Block 10 13675, the Frostfire Circlet's
    // Increase Spell Dam 87 52849, the consumable Glyph of the Penguin's 52648): Player::CastItemUseSpell casts it as any spell, and
    // its aura is a passive one - Unit::RemoveAllAurasOnDeath and RemoveArenaAuras skip it, Aura::CanBeSaved refuses it (gone at
    // logout); without a SpellDuration row Aura::CalcMaxDuration makes it endless (-1).
    bool itemPassiveUse=false;
    // spell_item_oracle_ablutions (59789): by the caster's power type, the ENERGIZE of 59812 (runic power, tenths), 59814
    // (rage, tenths), 59815 (energy) at the caster, or 59813's custom mana of 5 % of the caster's maximum.
    uint16_t ablutionRunicTenths=0,ablutionRageTenths=0,ablutionEnergy=0;uint8_t ablutionManaPct=0;
    uint32_t itemManaDrain=0;uint16_t itemManaDrainPermille=0; // 4.1900 an item's POWER_DRAIN of mana at its target (Mana Drain 27526)
    float areaHealAuraRadius=0; // 4.1900 an item's raid area heal over time held by the explicit ally (Fountain of Light)
    uint8_t itemDurabilityDamage=0,itemDurabilitySlot=255; // 4.1902 SPELL_EFFECT_DURABILITY_DAMAGE at the user: points off the item in that slot
    uint8_t itemExtraAttacks=0; // 4.1900 SPELL_EFFECT_ADD_EXTRA_ATTACKS of an item spell (Hand of Justice)
    uint32_t absorbHitLimit=0; // 4.1900 spell_gen_absorb0_hitlimit1: the most one hit loses to the absorb
    uint8_t scriptedAbsorb=0;float absorbPerLevel=0;uint32_t excludeTargetAuraSpell=0,buffMechanicImmunityMask=0;
    // ExcludeCasterAuraSpell: SPELL_FAILED_CASTER_AURASTATE while the caster
    // holds it (Tiger's Fury under Berserk, 50334).
    uint32_t excludeCasterAuraSpell=0;
    // SPELL_AURA_MOD_HEALING_PCT on the caster, positive (Demon Skin,
    // Demon Armor).
    int16_t buffHealingTakenPct=0;
    // SPELL_AURA_MOD_HEALING_RECEIVED: the caster's heals in the class mask (Grace).
    int16_t buffHealingReceivedPct=0;std::array<uint32_t,3> buffHealingReceivedMask{};
    // a timed MOD_(RANGED_)ATTACK_POWER_OF_STAT_PERCENT of buffApStat (Expose Weakness).
    uint8_t buffMeleeApStatPct=0,buffRangedApStatPct=0,buffApStat=0;
    uint32_t deathGripSpell=0; // 4.731 Death Grip's 49560
    bool customSpellDamageAmount=false; // 4.733 MOD_DAMAGE_DONE the script casts with its own BASE_POINT0 (Incanter's Absorption)
    bool customAbsorbAmount=false; // 4.726 the absorb a script casts with its own BASE_POINT0 (Divine Aegis)
    bool buffArdentDefenderLockout=false; // 4.737 Ardent Defender (66233): the DUMMY the talent's absorb reads before healing again
    uint8_t buffRuneRegenPct=0,buffRuneRegenTypeMask=0; // 4.750 MOD_POWER_REGEN_PERCENT of POWER_RUNE by base rune type (Improved Unholy Presence's 63622)
    uint8_t buffPresenceHealPct=0; // 4.748 Blood Presence's 63611: spell_dk_improved_blood_presence_triggered's heal share
    uint8_t buffDebuffResistPct=0;uint16_t buffDebuffResistDispelMask=0; // 4.742 SPELL_AURA_MOD_DEBUFF_RESISTANCE by dispel type (Sacred Cleansing)
    uint32_t buffImpactStunSpell=0; // 4.739 Impact (64343): the PROC_TRIGGER_SPELL charge Fire Blast spends on its target
    bool buffCheatingDeath=false; // 4.736 Cheating Death (45182): the DUMMY processDummyAuras reads (icon 2109)
    uint8_t buffPeriodicOwnCreateManaPct=0; // 4.725 PERIODIC_ENERGIZE of the owner's create mana a tick (Owlkin Frenzy)
    // spell_warl_create_healthstone (createItemId is the rank's plain
    // stone); a talent's SPELL_AURA_DUMMY only a script reads through
    // Unit::GetDummyAuraEffect(family, icon, effect) (Improved Healthstone).
    bool scriptCreateHealthstone=false;uint16_t scriptDummyIcon=0;
    uint8_t cooldownResetScript=0; // 4.282 1 Cold Snap, 2 Preparation, 3 Readiness
    uint32_t manaPerAbsorbMilli=0; // Zero for ordinary shields; Mana Shield uses DBC multiplier * 1000.
    uint8_t maxAuraStacks=1;
    bool itemEndlessStack=false; // P13 an item aura's endless stacking child, held until death (AzerothCore 4e80596)
    uint16_t npcMaxAuraStacks=1; // P14 a creature aura's StackAmount above 255 (the creature buffs' u16 stacks)
    LocalProcDefinition proc;
    LocalProcDefinition secondaryProc; // Reviewed talent learning two complete passive proc auras.
    uint32_t manaPer5=0; // Fixed mana regeneration while the recipient aura lives.
    uint8_t reactiveManaPer5Slot=255; // 4.400 a reactive shield's MOD_POWER_REGEN effect index (Glyph of Water Mastery)
    bool buffSelfOnly=true;
    uint32_t buffHealth=0,buffArmor=0; // fixed positive, timed stat buffs
    bool itemAreaMarker=false; // 4.197 a consumable's DUMMY aura its area-bound buffs need (spell_area aura_spell)
    bool areaAuraSpell=false; // 4.1608 a spell_area aura (kLocalAreaAuras) the character casts on itself on entering
    uint8_t buffArmorSlot=255; // 4.182 the armor effect index (SPELLMOD_EFFECT1-3 on CalcValue)
    uint32_t passiveHealth=0,passiveArmor=0;
    uint8_t passiveMeleeCritPct=0; // Reviewed weapon-qualified aura 52 melee critical chance.
    // P06  form-boost amounts. AuraEffect::HandleShapeshiftBoosts
    // (SpellAuraEffects.cpp:1350-1445) is the reference's per-form grant table;
    // SpellShapeshiftForm.dbc's stanceSpell[] is not (0 of the nine modelled
    // forms carries one). These carry the boost spells' own DBC amounts rather
    // than a transcribed constant.
    uint16_t passiveAttackPower=0;      // Aura 99, CalcValue's BasePoints + DieSides term.
    float passiveAttackPowerPerLevel=0; // Aura 99, EffectRealPointsPerLevel; clamped by baseLevel/maxLevel.
    uint8_t passiveArmorPenetrationPct=0; // Aura 280, Unit::CalcArmorReducedDamage's bonusPct (Unit.cpp:2239-2267).
    uint8_t furorChancePct=0;   // Furor's SPELL_AURA_DUMMY amount (SpellAuraEffects.cpp:2100-2132).
    uint8_t retainedRage=0;     // Stance/Tactical Mastery's SPELL_AURA_DUMMY amount (:2193-2221), whole rage.
    uint8_t passiveManaRegenInterruptPct=0; // Aura 134: spirit regen retained after spending mana.
    std::array<uint8_t,5> passiveManaRegenStatPct{}; // Aura 219: percent of each stat as mana per five seconds.
    std::array<LocalPassiveCastModifier,3> passiveCastModifiers{};
    uint32_t spellFamily=0;
    std::array<uint32_t,3> spellFamilyFlags{};
    uint8_t passivePushbackPct=0; // Aura 108, spell modifier operation 9 only.
    std::array<uint32_t,3> pushbackSpellMask{};
    bool passive=false;
    bool professionSpecialization=false; // 4.1120 a TRADE_SKILL specialization marker (kLocalProfessionSpecializations)
    uint32_t npcVariantOf=0; // 4.1123 the class spell this creature reading (kLocalNpcClassVariantBit | id) stands for
    // 255 consumes the active class resource; otherwise an explicit power type.
    // kLocalHealthPower (POWER_HEALTH, -2 in Spell.dbc) costs the
    // caster's health.
    uint8_t resourceType = 255;
    LocalRuneCost runeCost{};
    uint16_t runicPowerGain = 0; // Displayed units; SpellRuneCost stores tenths.
    float range = 30;
    std::string name;
    // Imported 3.3.5a metadata. Nonempty unsupportedReason rejects the whole
    // spell, including otherwise supported effects, rather than silently losing them.
    bool clientSpell = false;
    uint32_t iconId = 0, castTimeMs = 0, globalCooldownMs = 0, durationMs = 0;
    uint32_t interruptFlags = 1; // DBC casting flags; legacy catalog casts stop on movement.
    bool noPushback = false; // Spell AttributesEx6 NO_PUSHBACK.
    // Unit::DealDamage (Unit.cpp:1298): damage of a spell with SPELL_ATTR3_TREAT_AS_PERIODIC (0x02000000) or
    // SPELL_ATTR7_DONT_CAUSE_SPELL_PUSHBACK (0x40) neither delays nor aborts the victim's cast or channel.
    bool noCausePushback = false;
    // an effect aimed at TARGET_DEST_CHANNEL_TARGET (76): the spell is the tick of a channel at a destination
    // (Blizzard, Rain of Fire, Hurricane, Volley), whose cast carries SpellCastTargets::HasDstChannel.
    bool dstChannelTarget = false;
    uint32_t visualId = 0, schoolMask = 0;
    uint32_t manaPercent = 0, baseLevel = 1, maxLevel = 0, damageMax = 0, healMax = 0;
    uint8_t snarePercent = 0; // Reviewed NPC movement reduction, strongest effect wins.
    // spell_dk_chains_of_ice_aura: the slow lifted by this much every interval.
    uint8_t snareDecayPct = 0; uint32_t snareDecayIntervalMs = 0;
    // Creature-cast auras on players (generated SmartAI family only):
    // MOD_DECREASE_SPEED as a positive percentage, and MOD_RESISTANCE on
    // armor as CalcValue's base (with the +1 die) and RealPointsPerLevel.
    uint8_t npcSlowPercent = 0;
    int32_t npcArmorAmount = 0, npcArmorAmountMax = 0; // 2.37: any sign, a die range
    float npcArmorPerLevel = 0;
    // MOD_RESISTANCE_PCT on armor (TOTAL_PCT), negative percentage; 2.37 also
    // a bonus (npcArmorPercentWide carries the full range).
    int8_t npcArmorPercent = 0;
    // MOD_BASE_RESISTANCE_PCT (142) on the creature: the percentage of its base (template) resistance in the school
    // mask npcBaseResistanceSchool, taken as a resistance amount at the application (the crystal weaknesses 25177-25183: -100 %).
    int8_t npcBaseResistancePct = 0; uint8_t npcBaseResistanceSchool = 0;
    int16_t npcFlightSpeedPct = 0; bool npcFlightSpeedStacks = false; // 4.1527 MOD_INCREASE_FLIGHT_SPEED / MOD_FLIGHT_SPEED_NOT_STACKING on the hull
    int16_t npcSchoolCostPct = 0; uint8_t npcSchoolCostMask = 0; // 4.1515 MOD_POWER_COST_SCHOOL_PCT on the creature side
    int16_t npcArmorPercentWide = 0;
    // A creature's MOD_STUN (1), MOD_ROOT (2), MOD_FEAR (3), MOD_CONFUSE (4) or
    // MOD_SILENCE (5) on a player; npcBreakOnDamage carries
    // AURA_INTERRUPT_FLAG_TAKE_DAMAGE (any damage removes the control).
    uint8_t npcPlayerControl = 0;
    float npcAreaAuraRadius = 0; // 4.1101 APPLY_AREA_AURA_PARTY / _RAID: the same-faction creatures within it share the aura
    float npcEnemyAreaAuraRadius = 0; // P14 APPLY_AREA_AURA_ENEMY: a bare buff on the creature, its effects on the characters within it
    float npcOwnerAreaAuraRadius = 0; // 4.1443 APPLY_AREA_AURA_PET: the caster's owner within it holds a share of the aura
    uint8_t npcVictimControl = 0; // 4.1094 the explicit target's control beside an area control (localControlKindMask kinds)
    bool npcVictimDamage = false; // P14 the school damage lands on the explicit target alone, the area's knockback / burn on all (62129)
    bool npcVictimWeapon = false; // 4.1533 the weapon strike lands on the explicit target alone, the area's knockback on all
    bool npcBreakOnDamage = false;
    // creature caster profile (generated SmartAI family only). The target
    // shape decides who the cast lands on: 0 one enemy, 1 the caster, 2 the
    // enemies around the caster, 3 the enemies around the target, 4 a cone in
    // front of the caster, 5 the caster and its allies around it, 6 (2.38)
    // the enemies around the spell's destination - the explicit target's
    // position, or the caster's without one (Spell::InitExplicitTargets).
    uint8_t npcTargetShape = 0;
    // destination-only effects. SPELL_EFFECT_SUMMON: the entry, the
    // count (BasePoints for the listed SummonProperties), the properties'
    // category (0 wild, 1 ally, 2 pet) and type, whether the summon takes the
    // summoner's faction (ally / pet / USE_SUMMONER_FACTION), the placement
    // code (local_spell_import.hpp: LocalNpcDest) and the spread radius.
    // SPELL_EFFECT_PERSISTENT_AREA_AURA: a dynamic object of npcGroundRadius at
    // the placement whose aura kinds (the ordinary npc* aura fields of this
    // definition) land on the enemies inside it.
    uint32_t npcSummonEntry = 0;
    uint8_t npcSummonCount = 0, npcSummonCategory = 0, npcSummonType = 0, npcSummonDest = 0, npcGroundDest = 0;
    uint8_t npcSummonCountMax = 0; // 2.75: a rolled count (BasePoints + DieSides) up to this; 0 = npcSummonCount
    bool npcSummonOwnerFaction = false, npcGroundAura = false;
    bool npcGroundAny = false; // P14 TARGET_DEST_DYNOBJ_NONE (88): every living unit inside but the caster, the caster's allies too
    bool npcGroundAlly = false; // F8 TARGET_DEST_DYNOBJ_ALLY / TARGET_UNIT_DEST_AREA_ALLY (29, 31): the units friendly to the caster inside, the caster too
    float npcSummonRadius = 0, npcGroundRadius = 0;
    // SUMMON_PROP_FLAG_PERSONAL_SPAWN (SummonProperties Flags 0x10): a character's summon only that character sees
    // (WorldObject::IsPrivateObject / GetPrivateObjectOwner) - the abbey bell's High Abbot Landgren (48757, properties 492).
    bool npcSummonPersonal = false;
    // P14 further SUMMON effects beside the first (Spell::EffectSummonType per effect, m_destTargets per effect): one summon each
    // of the first one's SummonProperties row, at its own destination code and radius (Minions of Malathrom 3537, Summon Embers 10869).
    std::array<uint32_t, 2> npcExtraSummonEntry{};
    std::array<uint8_t, 2> npcExtraSummonDest{};
    std::array<float, 2> npcExtraSummonRadius{};
    uint8_t npcExtraSummonCount = 0;
    // SUMMON_TYPE_TOTEM (properties type 4): Spell::EffectSummonType's
    // damage override (BasePoints) sets the totem's max and current health;
    // zero keeps the template's own health.
    uint32_t npcSummonHealth = 0;
    // SPELL_ATTR0_ALLOW_CAST_WHILE_DEAD: a dead creature's DEATH rows may cast it.
    bool npcCastableWhileDead = false;
    // Unit::GetMagicHitRedirectTarget's exclusions: SPELL_ATTR0_IS_ABILITY,
    // SPELL_ATTR0_NO_IMMUNITIES or SPELL_ATTR1_NO_REDIRECTION.
    bool npcNoRedirect = false;
    bool npcConeLine = false; // P14 f7 SPELL_ATTR0_CU_CONE_LINE: the cone is the line Position::HasInLine reads (Wing Buffet 37319)
    float npcAreaRadius = 0, npcConeDegrees = 0, npcJumpDistance = 0, npcChainMultiplier = 1;
    uint8_t npcChainTargets = 0, npcMaxTargets = 0;
    bool npcPositive = false, npcChannel = false, npcCosmetic = false, npcScales = false, npcCostScales = false;
    // RealPointsPerLevel of the fixed-percentage auras (CalcValue's level term).
    float npcSlowPerLevel = 0, npcArmorPercentPerLevel = 0;
    // Amounts resolved through CalcValue at application (base with the +1 die,
    // the die range, RealPointsPerLevel, creature scaling where the effect allows it).
    struct NpcAmount { int32_t low = 0, high = 0; float perLevel = 0; bool scales = false; bool set = false; };
    NpcAmount npcDamageTakenFlat, npcDamageTakenPct, npcHealingPct, npcHaste, npcDamagePct, npcDamageFlat, npcAttackPower,
        npcKnockbackZ, npcPeriodicHealAmount, npcHealAmount;
    uint8_t npcDamageTakenSchool = 0, npcDamagePctSchool = 0, npcDamageFlatSchool = 0;
    bool npcProcFrontOnly = false;  // 3.11: the proc asks the attacker to be in front of the owner (Retaliation 22857)
    // SPELL_EFFECT_KNOCK_BACK(_DEST): MiscValue / 10 is the horizontal speed.
    float npcKnockbackSpeedXY = 0;
    // SPELL_EFFECT_INTERRUPT_CAST: the player's cast stops and its school is
    // locked for this spell's duration.
    bool npcInterrupt = false; uint8_t npcInterruptEffect = 255; // 4.579 its effect index (ModSpellDuration effect mask)
    // SPELL_EFFECT_HEALTH_LEECH / SPELL_AURA_PERIODIC_LEECH: the damage dealt
    // times EffectValueMultiplier heals the caster.
    bool npcLeech = false, npcPeriodicLeech = false;
    float npcLeechMultiplier = 0;
    // SPELL_EFFECT_TRIGGER_SPELL / SPELL_AURA_PERIODIC_TRIGGER_SPELL.
    uint32_t npcTriggerSpellId = 0, npcPeriodicTriggerSpellId = 0, npcPeriodicTriggerIntervalMs = 0;
    bool npcPerSecondHealth = false; // P14 f7 the per-second cost is paid from the caster's health (POWER_HEALTH: Reconstruct 10260)
    uint16_t npcPerSecondCost = 0; // 4.1812 Aura::Update's ManaPerSecond of an energy aura on the caster (the hull's vehicle energy pays)
    uint32_t npcTriggerSpellId3 = 0;  // F4r3 a third self / victim trigger of summon-only spells (Rain of Chaos 34237, Winterskorn Frostbolt 37798)
    uint32_t npcTriggerSpellId2 = 0;  // 3.30: a second self trigger of a summon-only spell (Summon Frost Spectres 12642 -> 12671)
    uint32_t npcCasterTriggerSpellId = 0;  // 4.1721 a TRIGGER_SPELL at the caster beside effects of another shape: cast on the caster after the hit
    bool npcAllyParty = false;  // 3.14: the ally area is the caster's party or raid (TARGET_UNIT_SRC_AREA_PARTY / CASTER_AREA_RAID)
    bool npcTriggerAddAura = false;  // 3.12: the trigger is Unit::AddAura at the hit unit - no hit roll (Shadow Flame 22539's DoT)
    uint32_t npcTriggerUnlessAura = 0;  // 3.12: a hit unit carrying this aura is skipped by the trigger (the Onyxia Scale Cloak 22683)
    bool npcTriggerExplicit = false;  // 3.11: the TRIGGER_SPELL had no implicit target - cast once at the explicit target, whatever the area hit (Concussive Shot 22914)
    // SPELL_AURA_LINKED on the creature itself: the spell its holder casts
    // on itself while the aura lasts, and loses with it.
    uint32_t npcLinkedSpellId = 0;
    // creature families. Auras resolved through CalcValue (NpcAmount):
    // MOD_INCREASE/DECREASE_SPEED on the creature (npcSpeed), MOD_RESISTANCE on
    // a magic school (npcResistance / npcResistanceSchool), MOD_CASTING_SPEED_NOT_STACK,
    // MOD_HIT_CHANCE, MOD_DODGE/PARRY/BLOCK_PERCENT, SCHOOL_ABSORB, MOD_INCREASE_HEALTH(_PERCENT),
    // DAMAGE_SHIELD, PROC_TRIGGER_DAMAGE; the immunities as masks; MOD_DISARM.
    NpcAmount npcCritPct; // 2.54 SPELL_AURA_MOD_WEAPON_CRIT_PERCENT on the creature
    NpcAmount npcMeleeTakenPct; // 2.64 SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN_PCT on the creature
    NpcAmount npcSpeed, npcResistance, npcCastSpeed, npcHitChance, npcDodge, npcParry, npcBlock, npcAbsorb, npcMaxHealth,
        npcMaxHealthPct, npcDamageShield, npcProcDamage, npcPowerBurn, npcPowerDrain, npcHealPct, npcEnergize, npcEnergizePct;
    uint8_t npcResistanceSchool = 0, npcAbsorbSchool = 0, npcSchoolImmunity = 0, npcDamageImmunity = 0;
    uint32_t npcMechanicImmunity = 0; // bit per mechanic (1 << MiscValue)
    // 2.48: SPELL_AURA_MECHANIC_IMMUNITY on an enemy shape - the immunity lands
    // on the player (bit per mechanic; MECHANIC_MOUNT alone is admitted) - and
    // the spell's SPELL_ATTR1_IMMUNITY_PURGES_EFFECT (AttributesEx 0x8000,
    // SharedDefines.h:422): the auras the immunity covers are removed as it
    // lands (SpellInfo::ApplyAllSpellImmunitiesTo, SpellInfo.cpp:2529-2537).
    uint32_t npcPlayerMechanicImmunity = 0;
    bool npcImmunityPurges = false;
    // 2.50: the aura states a creature cast requires (AuraStateType): the
    // caster's and the target's (HEALTHLESS_20_PERCENT only) and the one the
    // caster must not carry (FROZEN, FAERIE_FIRE).
    uint8_t npcCasterAuraState = 0, npcTargetAuraState = 0, npcCasterAuraStateNot = 0;
    // SpellInfo::AttributesCu: SINGLE_AURA_STACK (one aura on the target,
    // whatever the caster), REQ_CASTER_BEHIND_TARGET, REQ_TARGET_FACING_CASTER.
    bool npcSingleAuraStack = false, npcRequireBehind = false, npcRequireFacing = false;
    // Spell::CheckPower / TakePower POWER_HEALTH: the creature pays the
    // cost (mana field, npcCostScales applied) from its health, above the cost.
    bool npcHealthCost = false;
    // 2.59: a flat rage / focus / energy cost (raw mana field) against the
    // creature's always-empty pool of that power: castable only at cost 0.
    bool npcEmptyPoolCost = false;
    // 2.59: decodeLocalNpcPowerStub - an undecodable empty-pool spell whose
    // every cast fails Spell::CheckPower; nothing but the failure is modelled.
    bool npcPowerStub = false;
    bool npcDisarm = false, npcHealMax = false, npcCharge = false, npcUtility = false;
    bool npcMaxHealthKeepPct = false; // P14 SPELL_AURA_MOD_INCREASE_HEALTH_2 (230): the flat max health with the percentage kept
    // P14 a creature's HEAL_PCT / ENERGIZE / ENERGIZE_PCT (mana) at characters: EffectHealPct's CountPctFromMaxHealth, EffectEnergize(Pct)
    // of the hit character's mana when it is its active power (Soul Release 41542, Ill Gift 29609, Energy Infusion 44406).
    uint8_t npcPlayerHealPct = 0, npcPlayerEnergizePct = 0; NpcAmount npcPlayerEnergize;
    int32_t npcTargetArmor = 0; // P14 SPELL_AURA_MOD_TARGET_RESISTANCE (physical) on the creature: added to its victims' armor (Unit::CalcArmorReducedDamage)
    int8_t npcAttackPowerPct = 0; // P14 SPELL_AURA_MOD_ATTACK_POWER_PCT on the creature side (Unit::GetTotalAttackPowerValue's multiplier)
    int8_t npcSpellCritTakenPct = 0; uint8_t npcSpellCritTakenMask = 0; // P14F2 MOD_ATTACKER_SPELL_CRIT_CHANCE on the creature itself (38714)
    int8_t npcPlayerAttackerCritPct = 0; // P14F2 MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE on a character: added to a creature swing's crit chance (51584)
    int16_t npcCritDamageBonusPct = 0; // P14F2 MOD_CRIT_DAMAGE_BONUS on the creature itself: its swing's critical damage x (1 + pct / 100) (57524)
    uint32_t npcMechDurMask = 0; int8_t npcMechDurPct = 0; // P14F2 MECHANIC_DURATION_MOD on the creature itself: a bit per mechanic and the percent added to the duration of a hostile spell of that mechanic cast at it (54817)
    int32_t npcMeleeTakenFlat = 0, npcRangedTakenFlat = 0; // P14F2 MOD_MELEE_DAMAGE_TAKEN / MOD_RANGED_DAMAGE_TAKEN on the creature (52891)
    int32_t npcSafeFall = 0, npcCooldownMod = 0; // P14F2 MOD_COOLDOWN on a character: seconds added to its spells' recovery (24818) // P14F2 SPELL_AURA_SAFE_FALL on a character: the yards Player::HandleFall takes off the drop (32474)
    bool npcFeatherFall = false; // P14 SPELL_AURA_FEATHER_FALL on a character: Player::HandleFall deals nothing (10857)
    bool npcDetaunt = false; // P14 SPELL_AURA_MOD_DETAUNT on a character: TAUNT_STATE_DETAUNT toward the aura's caster (39544, 40722)
    bool npcStalked = false; // P14 SPELL_AURA_MOD_STALKED on a character: Unit::IsAlwaysDetectableFor its caster (Assassin's Mark 46459)
    bool npcHealMaxTarget = false, npcPreventsFleeing = false; uint8_t npcEntryDirectEffect = 255; // 4.1807 EffectHealMaxHealth of the target's missing health; the entry slot that heals / energizes
    // SPELL_AURA_PROC_TRIGGER_SPELL / PROC_TRIGGER_DAMAGE: the proc flags
    // (SpellMgr::LoadSpellProcs' entry), chance, charges and triggered spell.
    uint32_t npcProcSpellId = 0, npcProcFlags = 0;
    // 3.15: on a character, the melee proc (npcProcFlags) casting this entry heal (Shadow of Ebonroc).
    uint32_t npcPlayerProcTriggerSpellId = 0;
    uint8_t npcProcChance = 0, npcProcCharges = 0;
    uint32_t npcProcCooldownMs = 0; // 4.1122 spell_proc Cooldown
    bool npcProcCriticalOnly = false; // 4.1325 spell_proc HitMask PROC_HIT_CRITICAL
    uint32_t npcProcHitMask = 0; // P14 spell_proc HitMask PROC_HIT_PARRY (the taken event's hit result)
    uint32_t npcProcPpmMilli = 0; // 4.1461 spell_proc ProcsPerMinute x 1000: the chance is attack time x PPM / 600 percent
    // A control aura spending Spell.dbc proc charges on damage taken
    // (AuraEffect::CheckEffectProc): the chance per damaging hit and charges.
    uint8_t npcProcBreakChance = 0, npcProcBreakCharges = 0;
    // 2.57: the control procs on damage taken (AuraEffect::HandleBreakableCCAuraProc):
    // its amount is the damage it absorbs before it breaks.
    bool npcProcBreaks = false; int32_t npcProcBreakAmount = 0; bool npcProcBreakDirect = false; // 4.1769 PROC_TAKEN_DIRECT alone: periodic damage never procs the break
    // 2.58: the creature's own aura spends its Spell.dbc charges on its melee
    // hits (DONE_MELEE_AUTO_ATTACK 0x4 / DONE_SPELL_MELEE_DMG_CLASS 0x10).
    uint32_t npcDoneMeleeFlags = 0; uint8_t npcDoneMeleeChance = 0, npcDoneMeleeCharges = 0;
    // 2.61: charges spent by the hits the creature takes (proc flags, chance,
    // charges, the spell_proc row's hit mask or 0 for NORMAL | CRITICAL).
    uint32_t npcTakenHitFlags = 0, npcTakenHitMask = 0; uint8_t npcTakenHitChance = 0, npcTakenHitCharges = 0;
    // 2.65: a spell whose effects land on two sides. The hostile definition
    // names its caster part (kLocalNpcCasterPartBit | id), which lands on the
    // caster itself with the hit; the part names the spell it belongs to (its
    // buff and events carry that id).
    uint32_t npcCasterPartSpellId = 0, npcCasterPartOf = 0;
    uint32_t npcChainPartSpellId = 0; // 4.1125 the chained effects alone, at the chain targets after the first
    uint32_t npcPlayerProcVictimHealSpellId = 0, npcPlayerProcVictimHeal = 0; // 4.1130 the character's dealt-melee proc healing the unit it hits
    float npcPlayerProcVictimHealPerLevel = 0; std::array<uint8_t,3> npcPlayerProcVictimHealLevels{}; // its MaxLevel, BaseLevel, SpellLevel
    bool npcPlayerProcVictimHealPct = false; // P14 the heal is a HEAL_PCT: npcPlayerProcVictimHeal % of the unit's maximum health
    NpcAmount npcDamageTakenPct2{}; uint8_t npcDamageTakenSchool2 = 0; // 4.1131 a second MOD_DAMAGE_PERCENT_TAKEN of other schools on the creature side
    NpcAmount npcDamageFlat2{}; uint8_t npcDamageFlatSchool2 = 0; // P14 R5 F1 a second flat MOD_DAMAGE_DONE of other schools on the creature side (Spell 7657)
    NpcAmount npcDamagePct2{}; uint8_t npcDamagePctSchool2 = 0; // 4.1454 a second MOD_DAMAGE_PERCENT_DONE of other schools on the creature side
    NpcAmount npcResistance2{}; uint8_t npcResistanceSchool2 = 0; // P14 F1 round 3 a second MOD_RESISTANCE of other schools on the creature itself (Phase Lasher 22352)
    uint32_t npcCasterAuraSpell = 0, npcTargetAuraSpell = 0, npcExcludeCasterAuraSpell = 0, npcExcludeTargetAuraSpell = 0; // 4.1136 Spell.dbc 24-27
    bool npcProcDamageOnly = false; // 4.1133 spell_proc SpellTypeMask DAMAGE: the spell events proc only when they dealt damage
    NpcAmount npcSelfDamage{}; // 4.1128 school damage the caster takes from its own cast (Shadow Word: Death)
    uint8_t npcAfterCastSelfPct = 0; // P14 spell_mt_phoenix_burn: AfterCast Unit::DealDamage of this % of the caster's maximum health to itself
    NpcAmount npcHolderPeriodic{}; uint32_t npcHolderPeriodicIntervalMs = 0; // 4.1635 a creature-side aura's periodic damage on its holder (Unholy Frenzy)
    float npcHolderLeech = 0; // P14 R6 F1 the aura caster heals this multiple of each holder tick (Void Servant leech 34239)
    bool npcHolderPeriodicPct = false; // P14 the holder's tick is that percentage of its maximum health (PERIODIC_DAMAGE_PERCENT)
    // P14 a channel's own PERIODIC_TRIGGER_SPELL aura whose tick is at TARGET_UNIT_CHANNEL_TARGET (kLocalNpcChannelSelfTicks): the tick
    // is cast at the channel's target (npcCastTargetGuid while the creature channels the spell), not at its victim.
    bool npcPeriodicTriggerAtChannel = false;
    // P14 spell_voa_overcharge_aura (Overcharge 64217, kLocalNpcStackBlast): every npcStackBlastIntervalMs of the creature's own buff, at
    // npcStackBlastStacks stacks or more, the holder casts npcStackBlastSpellId at itself and dies.
    uint32_t npcStackBlastSpellId = 0, npcStackBlastIntervalMs = 0; uint16_t npcStackBlastStacks = 0;
    bool npcPeriodicTriggerAtOnce = false; // 4.1126 the periodic trigger's first tick with the cast (its own TRIGGER_SPELL)
    // SPELL_EFFECT_POWER_BURN / POWER_DRAIN multipliers (EffectValueMultiplier),
    // SPELL_EFFECT_DISPEL (type, count), DISPEL_MECHANIC (mechanic, count),
    // MODIFY_THREAT_PERCENT, KILL_CREDIT2 (entry), CREATE_ITEM (item, count),
    // ADD_EXTRA_ATTACKS.
    float npcPowerBurnMultiplier = 0, npcPowerDrainMultiplier = 0;
    NpcAmount npcPowerBurnRage{}, npcPowerBurnEnergy{}; float npcPowerBurnRageMultiplier = 0, npcPowerBurnEnergyMultiplier = 0; // 4.1461 MiscValue POWER_RAGE / POWER_ENERGY
    // 2.48: npcDispelMechanicCount is 1 when the raw BasePoints is 1 (the first
    // matching aura alone) and 0 for every matching aura (EffectDispelMechanic).
    uint8_t npcDispelType = 0, npcDispelCount = 0, npcDispelMechanic = 0, npcDispelMechanicCount = 0, npcExtraAttacks = 0;
    float npcManaShieldMultiplier = 0; // 4.1363 the absorb is a MANA_SHIELD: mana per point absorbed
    uint8_t npcSplitDamagePct = 0, npcSplitDamageSchool = 0; // P14 SPLIT_DAMAGE_PCT at the explicit ally: the share moved to the aura's caster
    uint32_t npcBondSpellId = 0, npcBondMs = 0; uint8_t npcBondPct = 0, npcBondSchool = 0; // P14 Soulbind: the hit character's split aura on the creature
    uint8_t npcPctMaxHealthDamage = 0; // 4.1374 the hit's damage is this percentage of the target's maximum health
    bool npcInstakillCreature = false; // 4.1371 Scourge Strike: an instakill of a hostile creature, never cast at a character
    uint32_t npcFixateSelfSpell = 0; // 4.1370 spell_gen_fixate's follow-up: its creature-side auras on the caster
    uint32_t npcFixateImmunityMask = 0; int16_t npcFixateHastePct = 0; // 4.1370 the follow-up's mechanic mask and haste
    uint32_t npcFixateMs = 0; // 4.1373 the follow-up's duration (the fixate and the caster's buff)
    bool npcHasteRanged = false; // 4.1362 the character's haste covers the ranged attack too (MOD_MELEE_RANGED_HASTE_2)
    uint64_t npcAllyDispelMechanicMask = 0; // F4 round 4 Spell::EffectDispelMechanic at the allies around the caster (Empower Will 16171): the mechanics of each ally's auras that go
    uint64_t npcSelfDispelMechanicMask = 0; // P14 Spell::EffectDispelMechanic at the caster itself: the mechanics of its own auras that go
    bool npcAllyDispel = false; // 4.1360 the dispel lands on an ally (TARGET_UNIT_TARGET_ALLY / the allies around): its harmful auras go
    uint8_t npcDispelType2 = 0, npcDispelType3 = 0; // 4.1461 the ally dispel's further effects of other types (same count each)
    uint32_t npcAbsorbSpentCastSpellId = 0, npcAbsorbSpentThreshold = 0; // 4.1461 mechanism kind 4: the caster's cast once this much is absorbed
    int16_t npcThreatPct = 0;
    uint32_t npcKillCredit = 0, npcCreateItem = 0;
    // Spell::EffectKillCredit on TARGET_UNIT_SRC_AREA_ENTRY (22, 7) whose
    // implicit-target conditions select players: every player in the radius.
    uint32_t npcAreaKillCredit = 0; float npcAreaKillCreditRadius = 0;
    // P16 INSTAKILL at TARGET_DEST_DB + TARGET_UNIT_DEST_AREA_ENTRY (17, 8) without conditions: every living unit within the
    // radius (2D) of the effect's spell_target_position row dies (npcDestAreaKill); 255 none.
    float npcDestAreaKillRadius = 0; uint8_t npcDestAreaKillEffect = 255;
    // KILL_CREDIT2 on the caster (1, 0): only a player caster gains it -
    // a player invoker, or the player a periodic trigger makes cast it.
    uint32_t npcSelfKillCredit = 0;
    uint32_t npcClearQuests[3] = {0,0,0}; uint8_t npcClearQuestCount = 0; // 4.1414 SPELL_EFFECT_CLEAR_QUEST at a player invoker
    uint32_t npcLearnSpells[3] = {0,0,0}; uint8_t npcLearnSpellCount = 0; // 4.1807 SPELL_EFFECT_LEARN_SPELL at a player invoker's targets
    uint16_t npcSkillStepSkill = 0; uint8_t npcSkillStep = 0; // F3 round 5 SPELL_EFFECT_SKILL_STEP beside the learn effect at a player invoker's targets (Apprentice Fishing 7733)
    uint32_t npcMasterKillCredit = 0; // 4.1180 at TARGET_UNIT_MASTER (the owning character of an ally / pet summon)
    uint32_t npcMasterHealAmount = 0, npcMasterHealIntervalMs = 0; // 4.1649 PERIODIC_HEAL at TARGET_UNIT_MASTER (Stone Healing)
    // spell_hallows_end_trick_or_treat: a treat bag or a costume, then the
    // Tricked or Treated marker, on the hit player (local_holiday.hpp).
    bool npcTrickOrTreat = false;
    bool npcQuestDisguise = false; // 4.1321 spell_q10041_q10040_who_are_they
    // SPELL_AURA_PROC_TRIGGER_SPELL on a player whose trigger is school
    // damage on TARGET_UNIT_CASTER (a curse): the cursed player's melee hits
    // make it hurt itself (npcProcFlags / npcProcChance). The trigger's
    // amount (BasePoints + 1 .. + DieSides), its RealPointsPerLevel with the
    // levels CalcValue reads, and its school.
    uint32_t npcPlayerProcSpellId = 0;
    // P14 round 6 F1b PROC_TRIGGER_DAMAGE on a character (56584 through 56583): the proc's damage lands on the unit the character hits, not on itself.
    bool npcPlayerProcAtVictim = false;
    // P14 round 6 F1b a permanent periodic trigger on the enemies around the caster: each tick casts the triggered area around the holder.
    bool npcPeriodicHolderArea = false;
    // spell_soul_deflection: while this aura lasts on a character, its dealt damage makes the aura's caster cast
    // this spell at it with that damage (Soul Deflection 51009 -> 51011).
    uint32_t npcPlayerDamageMirrorSpellId = 0;
    int32_t npcPlayerProcLow = 0, npcPlayerProcHigh = 0; float npcPlayerProcPerLevel = 0;
    uint16_t npcPlayerProcBaseLevel = 0, npcPlayerProcMaxLevel = 0, npcPlayerProcSpellLevel = 0;
    uint8_t npcPlayerProcSchool = 0;
    bool npcPlayerProcBeastOnly = false; // P14 F6 spell_utgarde_pinnacle_beast_mark: the proc needs a beast attacker with damage (48876, 59237)
    uint8_t npcPlayerProcSchoolMask = 0; // P14 spell_proc SchoolMask: every typed damage taken of these schools procs it (36541); 0xff: the default row (34112)
    /// 3.20 Aura::HandleAuraSpecificMods at the aura's removal (spell_linked_spell
    /// negative trigger, type 0): the character carrying it casts this school
    /// damage on itself when it goes, not by death - Deathbloom 29865 -> 55594.
    /// Its CalcValue terms as npcPlayerProc* read them.
    uint32_t npcRemovalSpellId = 0;
    /// P15 a removal link whose cast is a character phase aura at the holder (the generator's REMOVAL_PHASE_LINKS: Rage of
    /// Jin'arrak 47744 -> On The Other Side 61611): applied when the aura goes, not by death. 0: none.
    uint32_t npcRemovalPhaseSpellId = 0;
    /// 3.21 Spell::EffectAddComboPoints: the creature's combo points on its unit
    /// target (Unit::AddComboPoints) once the target is hit; 0: none.
    uint8_t npcComboPoints = 0;
    /// 3.21 SpellInfo::NeedsComboPoints (SPELL_ATTR1_FINISHING_MOVE_*): an
    /// untriggered cast needs the creature's points and takes them;
    /// npcDurationMaxMs is the SpellDuration maximum Unit::CalcSpellDuration
    /// stretches the aura toward by them (0: the base alone).
    bool npcNeedsComboPoints = false;
    uint32_t npcDurationMaxMs = 0;
    /// P14 SpellEffectInfo::CalcValue's PointsPerComboPoint of a HEAL effect: + this x the caster's combo points
    /// (Unit::GetComboPoints() without a target) - Life Burst 57143. 0: none.
    float npcHealPerCombo = 0.f;
    /// P14 SPELL_AURA_MOD_HEALING_DONE_PERCENT on the creature side (Unit::SpellPctHealingModsDone's
    /// GetTotalAuraMultiplier): the holder's own heals x (100 + this) / 100. 0: none.
    int16_t npcHealingDonePct = 0;
    /// 3.23 AuraEffect::HandlePeriodicDamageAurasTick: a wound the tick that
    /// finds its target at full health removes (Grievous Wound 31956 and its
    /// kin); its permanent aura runs as a day's lease until then.
    bool npcRemovedAtFullHealth = false;
    /// 3.24 SPELL_AURA_DEFLECT_SPELLS on the creature: the chance (percent) a
    /// ranged attack from its front is deflected.
    bool npcKnockbackImmune = false; // 4.1537 EFFECT_IMMUNITY of KNOCK_BACK on the creature itself (a buff of this spell)
    uint8_t npcEnergizePower = 0; // 4.1537 the energize's power: 0 mana, 3 energy (a vehicle hull's kit power)
    int8_t npcReflect = 0; uint8_t npcReflectSchool = 0; // 4.1594 SPELL_AURA_REFLECT_SPELLS(_SCHOOL) on the creature: chance and schools
    bool npcKnockbackVictimOnly = false; // P14 the knockback lands on the explicit target alone, the area on everyone (35499, 37412)
    uint8_t npcReflectCharges = 0; // P14 ProcCharges only a reflected spell spends (spell_proc HitMask PROC_HIT_REFLECT: 34783 / 36096)
    uint8_t npcDispelResist = 0; // 4.1897 SPELL_AURA_MOD_DISPEL_RESIST on the creature (offensive dispels fail by it)
    int8_t npcEnemyDodge = 0; // 4.1897 SPELL_AURA_MOD_ENEMY_DODGE on the creature (its victims' dodge x (1 + amount %))
    int8_t npcDeflect = 0; uint8_t npcSelfDisarmMask = 0; // 4.1499 MOD_DISARM on the creature itself: the buff's disarmMask
    int8_t npcAoeAvoidancePct = 0; uint8_t npcAoeAvoidanceSchool = 0; // 4.1326 SPELL_AURA_MOD_AOE_DAMAGE_AVOIDANCE
    std::array<int8_t,3> npcAttackerHitPct{}; uint8_t npcAttackerSpellHitMask=0; // 4.1382 MOD_ATTACKER_MELEE / RANGED / SPELL_HIT_CHANCE on the creature (the last by school)
    int32_t npcRemovalLow = 0, npcRemovalHigh = 0; float npcRemovalPerLevel = 0;
    uint16_t npcRemovalBaseLevel = 0, npcRemovalMaxLevel = 0, npcRemovalSpellLevel = 0;
    uint8_t npcRemovalSchool = 0;
    // SPELL_AURA_PERIODIC_TRIGGER_SPELL_WITH_VALUE: the triggered spell is
    // cast with every base point set to the aura amount (CastCustomSpell).
    int32_t npcPeriodicTriggerValue = 0; bool npcPeriodicTriggerHasValue = false;
    int32_t npcPeriodicTriggerValueHigh = 0; // 4.1461 the aura amount's die (rolled once at application)
    // a direct trigger with the triggering effect's value (spell_dk_death_coil's CastCustomSpell).
    int32_t npcTriggerValue = 0; bool npcTriggerHasValue = false;
    int32_t npcTriggerValueHigh = 0; // P14 a TRIGGER_SPELL_WITH_VALUE's die: the value rolled between npcTriggerValue and this per cast
    // 2.78: effects on entry-selected creatures (TARGET_UNIT_NEARBY_ENTRY /
    // SRC_AREA_ENTRY whose conditions name creature entries; the targets come
    // from localNpcEntryHitDummies): school damage, a stun or root, a school
    // immunity. The effect index of each (255: none).
    uint8_t npcEntryDamageEffect = 255, npcEntryControlEffect = 255, npcEntryImmunityEffect = 255;
    uint8_t npcEntryControl = 0, npcEntryImmunity = 0, npcEntryDamageSchool = 0;
    // SPELL_EFFECT_KNOCK_BACK on the entry-selected creatures: MiscValue / 10 the horizontal speed, the amount / 10 the
    // vertical one (Spell::EffectKnockBack, Unit::KnockbackFrom the caster); 255: none.
    uint8_t npcEntryJumpEffect = 255; // F3 round 5 SPELL_EFFECT_JUMP at the entry-selected creature (Throat Rip 59008): the caster jumps to it (npcJumpMultiplier)
    uint8_t npcEntryKnockbackEffect = 255; float npcEntryKnockbackSpeedXY = 0; NpcAmount npcEntryKnockbackZ;
    // P14 the knockback effect's TargetA or TargetB is a TARGET_CHECK_ENTRY type (7, 8, 38, 46, 60): Spell::EffectKnockBack skips the
    // vehicle / passenger / boss / knockback-immune / giant checks ("allow entry specific spells to skip those checks").
    bool npcEntryKnockbackCheckEntry = false;
    // P14 the unconditioned any-unit area (the entry table's mode 8): the characters of either faction and their pets within the
    // radius (2D around the caster, no reach) take the area's character effects; npcAreaCreatureVictims is not used (the entry
    // table reaches every creature).
    bool npcAreaAnyUnit = false;
    // P14 Spell::EffectKnockBack on the caster itself (the conditionless TARGET_UNIT_NEARBY_ENTRY's nearest unit:
    // kLocalNpcNearbyEntrySelfKnockbackSpells): MiscValue / 10 and the amount / 10; 255: none.
    uint8_t npcSelfKnockbackEffect = 255; float npcSelfKnockbackSpeedXY = 0; NpcAmount npcSelfKnockbackZ;
    // the creature spell mechanisms (local_npc_spell_mechanisms.inc): the heal-taken removal of a character's
    // debuff; its melee hits taken casting a spell at the holder; its removal, or its StackAmount reached, casting a spell
    // at the holder (as the aura's caster's spell); a creature buff's cleave of a second enemy with that extra attack.
    bool npcHealTakenEnds = false;
    uint32_t npcPlayerProcSelfCastSpellId = 0, npcRemovalSelfCastSpellId = 0, npcMaxStackSpellId = 0, npcCleaveSpellId = 0;
    bool npcRemovalSelfCastUnlessHeld = false; // the removal cast only when the holder does not carry that spell already
    bool npcRemovalSelfCastExpireOnly = false; // the removal cast only at the aura's expiry (AURA_REMOVE_BY_EXPIRE)
    bool npcRemovalSelfCastDispelOnly = false; // 4.1526 the removal cast only after a dispel (AURA_REMOVE_BY_ENEMY_SPELL)
    bool npcRemovalSelfCastHolderSummon = false; // P14 F6 the removal cast is the holder's own summon at any removal, its death too (spell_serpentshrine_cavern_serpentshrine_parasite)
    bool npcRemovalSelfCastDeathOnly = false; // P14 F6 the removal cast only at the holder's death (spell_black_temple_skeleton_shot_aura: the dead holder's Summon Skeleton)
    bool npcRemovalSelfCastChargesOnly = false; // 4.1588 the removal cast only when the charges are spent (spell_mark_of_malice)
    uint32_t npcRemovalCasterSpellId = 0; // 4.1479 mechanism kind 7: the aura's caster's own cast at itself at the removal
    bool npcEntryChannelBound = false; // 4.1350 an UntilRemoved entry control / immunity of a channel: it lasts while the caster channels
    NpcAmount npcEntryDamage;
    bool npcEntryKill = false; // 4.1414 SPELL_EFFECT_INSTAKILL on the entry-selected creature
    bool npcEntryWeapon = false; // 4.1543 SPELL_EFFECT_WEAPON_DAMAGE on the entry-selected creature: the caster's weapon roll plus the amount
    // 3.15: a heal or a health leech on the entry-selected creatures (Spell::EffectHeal / EffectHealthLeech).
    NpcAmount npcEntryHeal, npcEntryLeech;
    float npcEntryLeechMultiplier = 0;
    uint8_t npcEntryHealEffect = 255, npcEntryLeechEffect = 255, npcEntryLeechSchool = 0;
    // 3.16: the spell's auras go to the entry-selected creatures, none to the caster itself.
    bool npcEntryAuraOnly = false;
    // 3.16: Spell::EffectThreat on the entry-selected creatures (the amount of threat for the caster).
    uint8_t npcEntryThreatEffect = 255;
    NpcAmount npcEntryThreat;
    // 3.18: a character debuff's Spell.dbc charges, spent by the typed direct damage the
    // character takes (TAKEN flags) of the school (0: any) - Mark of Shadow.
    uint32_t npcPlayerTakenChargeFlags = 0;
    uint8_t npcPlayerTakenCharges = 0, npcPlayerTakenChargeSchool = 0;
    // spell_warl_seed_of_corruption_generic: EFFECT_1's DUMMY amount the
    // holder's damage taken uses up, then the caster's detonation (32865) at it.
    uint32_t npcSeedAmount = 0, npcSeedDetonationSpellId = 0;
    // 3.17: SPELL_AURA_OBS_MOD_POWER on the creature itself: % of its maximum mana every interval.
    int8_t npcObsModPowerPct = 0;
    uint32_t npcObsModPowerIntervalMs = 0;
    // SPELL_AURA_OBS_MOD_HEALTH on the creature itself: % of its maximum health every interval.
    bool npcAlsoMaster = false; // P14 R5 F1 TargetB TARGET_UNIT_MASTER beside the caster: the owner of a guardian carries the aura too (Spirit Bond 39578)
    int8_t npcObsModHealthPct = 0;
    uint32_t npcObsModHealthIntervalMs = 0;
    uint8_t npcCreateItemCount = 0;
    // 2.39: an instakill of the caster, a stun (1) / root (2) the creature
    // applies to itself, invisibility on itself.
    bool npcInstakillSelf = false, npcInvisible = false;
    bool npcInstakillPlayer = false; // P14 INSTAKILL at TARGET_UNIT_TARGET_ENEMY: the character the cast names dies (Spell::EffectInstaKill; Grasp of Death 32889)
    bool npcInstakillTarget = false; // 4.1670 INSTAKILL at TARGET_UNIT_TARGET_ANY: the creature the cast names dies (itself included)
    uint8_t npcInvisibleType = 0; int32_t npcInvisibleAmount = 0; // 4.98 MOD_INVISIBILITY misc and amount
    // 2.53: SPELL_AURA_MOD_STEALTH on the creature itself (its stealth value), and
    // SPELL_ATTR1_ALLOW_WHILE_STEALTHED (a cast that does not break stealth:
    // Spell::prepare removes AURA_INTERRUPT_FLAG_CAST auras otherwise).
    int32_t npcStealth = 0;
    // 2.54: SPELL_AURA_MOD_TOTAL_STAT_PERCENTAGE on a character, per stat.
    std::array<int8_t,5> npcPlayerStatPct{};
    float npcPlayerStatPctPerLevel=0.f; // 4.1062 EffectRealPointsPerLevel of the stat multiplier (CalcValue)
    // 2.54: SPELL_AURA_PERIODIC_MANA_LEECH (the amount rides periodicDamage).
    bool npcPeriodicManaLeech = false;
    bool npcRemovalCasterDeathOnly = false; // P14 F5r5 kind 22: npcRemovalCasterSpellId is the caster's cast at itself when the holder dies (Consume 25378)
    uint8_t npcMaxStackThreshold = 0; // P14 F5r5 kind 21 (spell_gen_turkey_marker): the stack count at which npcMaxStackSpellId is cast, once, the aura staying
    bool npcPeriodicHealPlayer = false; // P14 F5r5 PERIODIC_HEAL of the ground aura's enemy fill on a character (Quenching Mist 53350): the periodic amount is the heal each tick
    bool npcPeriodicEnergize = false; // F4 round 4 PERIODIC_ENERGIZE of mana on a character: the periodic amount is the mana each tick gives it
    uint8_t npcLeechExtraCount = 0, npcLeechExtraPower[2] = {0, 0}; int32_t npcLeechExtraAmount[2] = {0, 0}; // P14 R5 F1 the further drains of a multi-power leech spell (Howl of the Broken Hills 29304)
    uint8_t npcManaLeechPower = 0; // P14 the leeched power (MiscValue): 0 mana, 1 rage, 3 energy - a character holding that active power (HasActivePowerType)
    bool npcPeriodicPowerBurn = false; // 4.1147 the mana leech burns: damage instead of the caster's gain
    uint32_t npcSendEventId = 0; bool npcSendEventAtUnit = false; // 4.1162 a SEND_EVENT whose event_scripts the realm runs
    // SPELL_EFFECT_TELEPORT_UNITS: the target to a spell_target_position
    // row (same map), or the caster to its target (53) or behind it (65).
    bool npcTeleport = false; uint32_t npcTeleportMap = 0; float npcTeleportX = 0, npcTeleportY = 0, npcTeleportZ = 0, npcTeleportO = 0;
    // 2.67: the spell_target_position row of a TARGET_DEST_DB summon, object or ground aura.
    bool npcDestDb = false; uint32_t npcDestDbMap = 0; float npcDestDbX = 0, npcDestDbY = 0, npcDestDbZ = 0, npcDestDbO = 0;
    uint8_t npcTeleportSelf = 0; float npcTeleportDistance = 0;
    // Spell::EffectTeleUnitsFaceCaster: the destination kind around the
    // caster (kLocalNpcDestRadius / kLocalNpcDestRandom; npcTeleportDistance).
    uint8_t npcTeleportFaceCaster = 0;
    // Spell::EffectTeleportUnits of the unit target to the caster's front
    // or back (kLocalNpcDestFront / kLocalNpcDestBack; npcTeleportDistance).
    uint8_t npcTeleportCasterDest = 0;
    // the caster's own movement, once per cast (kLocalNpcMove*):
    // EffectJump to the unit target, EffectJumpDest / EffectLeap to a
    // destination code (LocalNpcDest) at the effect radius, or
    // EffectTeleportUnits on the caster to its spell_target_position row
    // (npcTeleportMap / X / Y / Z / O). The jump's ValueMultiplier feeds
    // Spell::CalculateJumpSpeeds.
    bool npcMovementArea = false; uint8_t npcMovement = 0, npcMovementDest = 0; float npcMovementRadius = 0, npcJumpMultiplier = 1;
    // TARGET_UNIT_NEARBY_ENEMY (2): the nearest enemy within range at the
    // impact, whatever the explicit target; EffectPullTowards: the target
    // jumps to the caster at this horizontal speed.
    bool npcNearbyEnemy = false; float npcPullSpeedXY = 0; bool npcDeathGrip = false; // P14 spell_dk_death_grip: the pull lands in front of the caster, the target's cast interrupted
    // SPELL_AURA_MOD_SPELL_HIT_CHANCE riding the spell's MOD_HIT_CHANCE
    // amount (the view's hitChancePct also lowers the character's spell hit);
    // SPELL_AURA_PERIODIC_DAMAGE_PERCENT (the periodic amount is a percentage
    // of the target's maximum health at every tick).
    bool npcSpellHitChance = false, npcPeriodicPct = false;
    // creature auras on a character that the runtime reads through the
    // character's view of this spell (its amounts are fixed: no die, no level
    // term, times the view's stacks): MOD_INCREASE_SPEED, SCHOOL_IMMUNITY,
    // MOD_PERCENT_STAT (BASE_PCT per stat), MOD_PACIFY (1) or
    // MOD_PACIFY_SILENCE (2), an any-weapon MOD_WEAPON_CRIT_PERCENT,
    // MOD_SPELL_CRIT_CHANCE, and up to three FORCE_REACTION (faction, rank).
    int16_t npcPlayerSpeedPct = 0; uint8_t npcPlayerSchoolImmunity = 0; std::array<int8_t,5> npcPlayerBaseStatPct{}; std::array<float,5> npcPlayerBaseStatPctPerLevel{}; /* P14 round 6 F1b */
    uint8_t npcPlayerPacify = 0, npcSelfPacify = 0; int8_t npcPlayerCritPct = 0, npcPlayerSpellCritPct = 0, npcPlayerAttackPowerPct = 0, npcAttackerCritPct = 0; /* 4.1390 */ int8_t npcPlayerHealingDonePct = 0; /* 4.1401 */ uint32_t npcPlayerHealAbsorb = 0; uint8_t npcPlayerHealAbsorbSchool = 0; /* 4.1501 SCHOOL_HEAL_ABSORB on a character */
    // auras read through the character's view: MOD_INCREASE_HEALTH (TOTAL_VALUE), MOD_INCREASE_HEALTH_PERCENT
    // (TOTAL_PCT), MOD_POWER_COST_SCHOOL_PCT of the schools in the mask and HASTE_SPELLS; the creature caster's area
    // that leaves its victim out (npcExcludeVictim: kLocalNpcVictimExcludedSpells).
    int32_t npcPlayerMaxHealth = 0; int16_t npcPlayerMaxHealthPct = 0, npcPlayerSchoolCostPct = 0, npcPlayerSpellHastePct = 0;
    int32_t npcPlayerHealingTakenFlat = 0; uint8_t npcPlayerHealingTakenMask = 0; // 4.1505 MOD_HEALING on a character
    uint8_t npcPlayerSchoolCostMask = 0; bool npcExcludeVictim = false, npcRandomThreatTarget = false;
    uint8_t npcEndsBelowHealthPct = 0; // P14 F6 the aura ends at a 2 s check once its holder is at or below this health percent (spell_auchenai_possess)
    float npcRandomNearbyYards = 0.f; // P14 F6 the cast's target is a random unfriendly unit within the yards, the victim left out (kLocalNpcRandomNearbySpells)
    bool npcNearestTargets = false; // 4.1526 kLocalNpcNearestTargetSpells: the nearest MaxAffectedTargets units stay
    bool npcOwnAuraExcluded = false; // P14 kLocalNpcOwnAuraExcludedSpells: the area leaves out the units under the spell's own aura
    uint32_t npcAllyCountAuraId = 0; // P14 kLocalNpcAllyCountStackSpells: the caster's aura set to the allies within npcAreaRadius (the caster too)
    bool npcAllyCountRecast = false; // P14 the aura removed and recast only when the count differs from its stacks
    bool npcThreatResetOnHit = false; // P14 kLocalNpcThreatResetSpells: a unit hit resets every threat of the caster
    bool npcThreatTopOnHit = false; // F6 kLocalNpcThreatTopSpells: one random enemy hit gets 1000000 threat unless the victim holds 100000 (Water Globule New Target 39848)
    uint32_t npcAllyAttackVictimEntry = 0; // P14 kLocalNpcAllyAttackVictimSpells: the allies of this entry within npcAreaRadius attack the caster's victim
    uint32_t npcDamageHealSpellId = 0; uint8_t npcDamageHealProcMask = 0; // 4.1454 kind 5 mechanism (spell_gen_vampiric_touch)
    uint32_t npcStackCastSpellId = 0; // 4.1470 kind 6 mechanism: the aura caster's cast at the holder by the stack count (spell_four_horsemen_mark_aura)
    // kind 20 mechanism (spell_mark_of_kazrogal): the aura caster's cast at a holder whose mana is below the threshold
    // (EFFECT_0's BasePoints + 1), the aura ending with it; npcManaUsersOnly: the area keeps the units whose power is mana.
    uint32_t npcManaBelowCastSpellId = 0, npcManaBelowThreshold = 0; bool npcManaUsersOnly = false;
    bool npcShareDamage = false; // 4.1470 SPELL_ATTR0_CU_SHARE_DAMAGE: the damage split among the units hit (kLocalNpcShareDamageSpells)
    bool npcThreatWipeFew = false; // 4.1479 spell_gahzranka_slam: the units hit lose their threat when fewer than the threat list (kLocalNpcThreatWipeFewSpells)
    // the second TRIGGER_SPELL at the victim (npcTriggerSpellId2 rolled at the victim, Stormstrike 51876) and a second
    // PERIODIC_TRIGGER_SPELL of the first's amplitude on the creature itself (Dark Spin 30502).
    bool npcTrigger2AtTarget = false; uint32_t npcPeriodicTriggerSpellId2 = 0; uint32_t npcPeriodicTriggerIntervalMs2 = 0; // P14 R5 F1 the second effect's amplitude of a hostile periodic pair (0: the first's)
    // a self-cast list script's spells (kLocalNpcSelfCastLists): count picks of them, all in order when count is
    // the number of listed spells.
    std::array<uint32_t,8> npcSelfCastSpells{}; uint8_t npcSelfCastCount = 0;
    bool npcTickRedraw = false;
    bool npcTickValueDoubles = false; // P14 the trigger value x 2^tick number (Overload 29768)
    bool npcAbsorbCharges = false; // P14 F5 kLocalNpcAbsorbCharges: the absorbed hits are counted, the periodic trigger's value x the count (Spell Absorption 41034)
    int32_t npcTickValueStep = 0; // P14 kLocalNpcTickValueSteps: the trigger value grows by this after each tick (Shadow Inferno 39645)
    bool npcHolderWeaponStrike = false; // P14 a harm-on-allies weapon strike: the carrying character's own main hand (22311)
    uint32_t npcPlayerProcAllyHarmSpellId = 0; // P14 a character's proc whose trigger hurts its allies around it (Mark of Darkness 54309 -> 54310) // P14 the tick timing drawn again after every tick (kLocalNpcTickTimings' redraw)
    bool npcSelfCastPerHit = false; // P14 one self cast per unit the spell reached (a self-cast list of count 0)
    // a list cast script's picks (kLocalNpcTickCastLists / kLocalNpcTargetCastLists): mode 1 the target list (count
    // picks at the explicit unit after the spell), 2 the tick list (one pick at the holder per tick; flags 1 at the application
    // too, 2 the previous pick's aura goes first).
    std::array<uint32_t,16> npcListCastSpells{}; uint8_t npcListCastCount = 0, npcListCastMode = 0, npcListCastFlags = 0;
    // a tick list's timing (kLocalNpcTickTimings): the amplitude drawn once per aura in [min, max] ms and the pick's chance
    // in percent; a stack decay script's stacks added at the first application (kLocalNpcStackDecays), one fewer at each tick.
    uint32_t npcTickMinMs = 0, npcTickMaxMs = 0; uint8_t npcTickChance = 100, npcStackDecayStacks = 0;
    uint8_t npcLeaveHealthPct = 0; // 4.1454 SetHitDamage(health - CountPctFromMaxHealth(pct)): spell_gluth_decimate_damage
    struct ForcedReaction { uint16_t faction = 0; uint8_t rank = 0; bool operator==(const ForcedReaction&) const = default; };
    std::array<ForcedReaction,3> npcForcedReactions{}; uint8_t npcForcedReactionCount = 0;
    bool characterForcedReaction = false; // P15 a character's own aura whose npcForcedReactions hold (localPlayerForcedRank)
    bool npcEndlessCharm = false; // P14 R5 F1 the endless character aura is a charm: it ends with its charmer (tickNpcPeriodic)
    bool npcEndlessCharacterAura = false; // 4.1845 an endless FORCE_REACTION on a character: held until removed (kLocalNpcEndlessAuraMs)
    // PERIODIC_MANA_LEECH beside a PERIODIC_DAMAGE of the same amplitude:
    // the mana amount (the damage keeps periodicDamage).
    bool npcManaLeechWithDamage = false; uint32_t npcManaLeechLow = 0, npcManaLeechHigh = 0; float npcManaLeechPerLevel = 0;
    float npcManaLeechMultiplier = 0; // 4.1148 the mana leech's own multiplier beside a periodic damage or health leech
    // TRIGGER_MISSILE at TARGET_DEST_TARGET_ENEMY: the triggered area spell
    // cast at the explicit target's position, once per cast.
    uint32_t npcDestTriggerSpellId = 0;
    uint32_t npcDestTriggerSpellId2 = 0; // F3 round 5 a second missile at the explicit unit's spot (Infernal 33240: the damage area, then the summon)
    // or at a point beside the caster: its destination code (kLocalNpcDest*, 0: the explicit target's position) and the
    // effect radius; the triggered area is centred on that point and the cast needs no enemy target.
    uint8_t npcDestTriggerDest = 0; float npcDestTriggerRadius = 0;
    // F3 round 5 a direct destination area: the spell's own unit areas (TARGET_UNIT_DEST_AREA_ENEMY) and destination effects stand at a point the
    // cast itself picks - its kLocalNpcDest* code and the effect radius (SelectImplicitCasterDestTargets / the nearest enemy character's spot) - not a
    // triggered spell's point; npcSpellEffects puts the point into npcAreaPoint for the whole cast (0: none).
    uint8_t npcDirectDest = 0; float npcDirectDestRadius = 0;
    bool npcStealthed = false, sourceAllowWhileStealthed = false;
    uint8_t npcSelfControl = 0; // 1 stun, 2 root, 3 stoned (4.1113: passive, immune to all), 4 silenced, 5 feared (4.1276)
    bool npcFixate = false; // 4.1113 spell_scholomance_fixate_aura
    uint64_t npcAfterHitPurgeMask = 0; // 4.1115 spell_pri_mana_burn: mechanics removed from the hit unit
    // 2.41: SPELL_EFFECT_SEND_TAXI (the TaxiPath the player target flies),
    // SPELL_EFFECT_FORCE_CAST (the utility / cosmetic spell the target casts on
    // itself), a permanent channel (SpellDuration -1: held until interrupted),
    // SPELL_ATTR1_AURA_STAYS_AFTER_COMBAT (Unit::RemoveEvadeAuras keeps it) and
    // SPELL_ATTR0_PASSIVE (applied without a cast, permanent without a row).
    uint32_t npcSendTaxiPath = 0, npcForceCastSpellId = 0;
    bool npcTriggerGroundValue = false, npcGroundValueSet = false; // P14 F2r6 a TRIGGER_SPELL_WITH_VALUE whose triggered spell is a ground periodic damage (Immolation Arrow 40872 -> 40953); the trigger's copy carries the value in periodicDamage
    int32_t npcForceCastValue = 0, npcForceCastValueHigh = 0; bool npcForceCastHasValue = false; // P14 F2r6 FORCE_CAST_WITH_VALUE's rolled damage (low / high)
    uint8_t npcInterveneRedirectPct = 0, npcInterveneCharges = 0; // 4.1379 a creature's Intervene
    bool npcChannelPermanent = false, sourceAuraStaysAfterCombat = false, npcPassive = false;
    // ChannelInterruptFlags MOVE / TURNING (Unit::IsMovementPreventedByCasting):
    // only such a channel holds the creature's movement.
    bool npcChannelHoldsMovement = false;
    // SPELL_EFFECT_SUMMON_OBJECT_WILD / SUMMON_OBJECT_SLOT1-4: the
    // gameobject_template entry (the catalog's objects.pack), the caster's
    // slot (0: a wild object), the placement code and radius; the object
    // lives for the spell's duration (none: a wild one stays, a slot one
    // leaves with its caster).
    uint32_t npcSummonObjectEntry = 0;
    // F3 the further TRANS_DOOR objects of the same spell (Spell::EffectTransmitted per effect, one destination): placed with the first.
    std::array<uint32_t, 2> npcExtraObjectEntry{};
    uint8_t npcExtraObjectCount = 0;
    uint8_t npcSummonObjectSlot = 0, npcSummonObjectDest = 0;
    float npcSummonObjectRadius = 0;
    uint32_t npcSummonObjectLifetimeMs = 0;  // 3.12: the object's own lifetime when it is not the spell's duration (Lava Bomb 19411's trap)
    // Creature melee specials (DmgClass MELEE): Spell::EffectWeaponDmg's fixed
    // bonus (WEAPON_DAMAGE / _NOSCHOOL / NORMALIZED) as CalcValue inputs, the
    // WEAPON_PERCENT_DAMAGE percentage (0 = none) and whether the percentage
    // effect precedes the bonus effect; SPELL_ATTR0_ON_NEXT_SWING(_NO_DAMAGE)
    // replaces the creature's next main-hand swing. CalcValue's creature
    // scaling covers WEAPON_DAMAGE and NORMALIZED_WEAPON_DMG, not _NOSCHOOL.
    bool npcWeaponEffect = false, npcWeaponScales = false, npcWeaponPercentFirst = false, npcNextSwing = false;
    uint32_t npcWeaponBonus = 0, npcWeaponBonusMax = 0;
    bool npcWeaponBonusNegative = false; // 4.1506 the bonus lowers the strike (Shadow Cleave 29832)
    float npcWeaponBonusPerLevel = 0;
    uint16_t npcWeaponPercent = 0;
    // SPELL_ATTR7_NO_ATTACK_DODGE / _PARRY / _MISS (Unit::MeleeSpellHitResult).
    bool sourceNoAttackDodge = false, sourceNoAttackParry = false, sourceNoAttackMiss = false;
    // P04 control metadata, carried raw from Spell.dbc. `mechanic` is column 3
    // and `effectMechanic` columns 83-85; both were already read as a bare
    // `== 15` for the bleed rule and are now named. `auraInterruptFlags` is
    // column 32 and is carried verbatim, including the four bits the reference's
    // own enumeration does not name, because rejecting a row over a bit the
    // reference never reads would lose real content.
    uint8_t mechanic = 0;
    std::array<uint8_t,3> effectMechanic{};
    uint32_t auraInterruptFlags = 0;
    // SPELL_ATTR3_ALLOW_AURA_WHILE_DEAD (SpellInfo::IsDeathPersistent):
    // Unit::RemoveAllAurasOnDeath keeps the aura (the flasks).
    bool deathPersistent = false;
    // SPELL_ATTR0_ALLOW_WHILE_SITTING: Spell::prepare leaves a sitting
    // caster seated (so does an aura with AURA_INTERRUPT_FLAG_NOT_SEATED).
    bool sourceAllowWhileSitting = false;
    // food and drink. SPELL_AURA_MOD_REGEN: health per 5 s, added to each
    // 2 s regeneration tick out of combat (Player::RegenerateHealth, integer
    // amount * 2000 / 5000). A drink's MOD_POWER_REGEN takes its
    // PERIODIC_DUMMY's amount at that effect's first tick
    // (AuraEffect::UpdatePeriodic): manaPer5 from manaPer5DelayMs of the
    // aura's life on. An item aura's SPELL_AURA_PERIODIC_TRIGGER_SPELL at the
    // caster (Well Fed): itemPeriodicTriggerSpell every itemPeriodicTriggerMs.
    int32_t buffHealthRegenPer5 = 0;
    // SPELL_AURA_MOD_HEALTH_REGEN_IN_COMBAT (Troll's Blood): health per 2 s
    // regeneration tick, in combat too; SPELL_AURA_MOD_INCREASE_SWIM_SPEED (a
    // swim potion: the client's movement) held with its amount.
    int32_t buffHealthRegenInCombat = 0, buffSwimSpeedPct = 0;
    uint32_t manaPer5DelayMs = 0;
    // spell_gen_arena_drink (72623): outside an arena the regeneration runs from
    // the application; in one its ticks of manaPer5DelayMs give 0, 5/3, 4/3, then 1 times it.
    bool arenaDrink = false;
    uint32_t itemPeriodicTriggerSpell = 0, itemPeriodicTriggerMs = 0;
    // the trigger fires once, at the first itemPeriodicTriggerMs of the aura's life (spell_item_noblegarden_chocolate:
    // Well Fed when 14 s or less are left, once - its _buffGiven).
    bool itemPeriodicTriggerOnce = false;
    uint8_t preventionType = 0; // Column 214: what a silence actually prevents.
    // SPELL_ATTR4_DAMAGE_DOESNT_BREAK_AURAS. Carried on the DAMAGING spell: it
    // exempts that spell from breaking a control, never the control itself.
    bool sourceDamageDoesNotBreakAuras = false;
    // 0 none, 1 stun, 2 silence. Only the narrow single-effect, single-target,
    // fixed-duration, non-proc, non-channelled, non-area shape is admitted.
    // (3 is reserved for a taunt aura, local_diminishing.hpp.) 3.98: 5 fear
    // (SPELL_AURA_MOD_FEAR, alone or beside its MOD_INCREASE_SPEED, single or
    // on the enemies around the caster). 3.97: 4 root
    // (SPELL_AURA_MOD_ROOT), alone, beside its periodic damage (Entangling
    // Roots) or on an area beside its damage (Frost Nova).
    uint8_t controlProfile = 0;
    // the control breaks on damage taken: ProcFlags only of the
    // damage-taken kinds at ProcChance 100, no charges (AuraEffect::
    // CheckEffectProc's breakable crowd control).
    bool controlBreakable = false;
    // a breakable control with one ProcCharge (Dragon's Breath): the first
    // damage that procs it spends the charge - the whole aura (its snare too) goes.
    bool controlBreakCharge = false;
    bool controlBreakOnDealt = false; // P13 Heavy Netherweave Net 31368: the damage the controlled unit deals breaks it too
    uint8_t controlBreakCharges = 0; // 4.272 more ProcCharges (M73 Frag Grenade's 2): each damaging proc spends one
    // spell_hun_wyvern_sting: the spell the caster casts at the creature,
    // triggered, as the control leaves it (AfterEffectRemove of the MOD_STUN).
    uint32_t controlRemovalSpell = 0;
    uint8_t controlEffectSlot = 0;
    // P04 immunity and dispel metadata, carried raw from Spell.dbc.
    // `effectMask` has bit k set when column 71+k names any effect: it is what
    // the reference's IsEffect() loop walks (Creature.cpp:2305-2313), so the
    // "immune to all effects" rule can count the real slots rather than the
    // aggregated amounts. `dispelType` is column 2 (DispelType 0-11), the
    // value Unit::IsImmunedToSpell tests against IMMUNITY_DISPEL and the client
    // already resolves for its debuff frame. The three attribute bits are the
    // ones the immunity and resistance predicates read: SPELL_ATTR0_NO_IMMUNITIES
    // (0x20000000, Unit.cpp:9751), SPELL_ATTR2_NO_SCHOOL_IMMUNITIES (0x04000000,
    // Unit.cpp:9634/9792) and SPELL_ATTR4_NO_CAST_LOG (0x1, Unit.cpp:2341).
    uint8_t effectMask = 0;
    uint8_t dispelType = 0;
    bool sourceNoImmunities = false, sourceNoSchoolImmunities = false, sourceNoCastLog = false;
    bool sourceHasteAffectsPeriodic = false; // 3.25 SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC
    bool sourceExtraInitialPeriod = false; // SPELL_ATTR5_EXTRA_INITIAL_PERIOD; human DoT profile fails closed.
    bool sourceNotOnPlayer = false; // SPELL_ATTR5_NOT_ON_PLAYER; never bypass on a human target.
    bool sourceOnlyBattlegrounds=false,sourceNotInArena=false,sourceIgnoreArenaRestrictions=false;
    bool sourceNoReagentCostWithAura=false; // Attr5 bit1: requires actual preparation; never unconditional.
    bool sourceAllowEnteringArena=false,sourceRemoveEnteringArena=false; // Attr4 bit21 / Attr5 bit2.
    uint32_t sourceRecoveryTimeMs=0,sourceCategoryRecoveryTimeMs=0; // Original fields29/30 before normalization/talents.
    bool sourceBinary = false; // reviewed whole-profile CU_BINARY attribution 
    // SPELL_EFFECT_DISPEL (38) admitted in exactly one shape: a magic dispel of
    // a hostile unit target beside a non-dispel effect, where Spell::CheckCast
    // skips the nothing-to-dispel gate (Spell.cpp:6278-6282). `dispelAttempts`
    // is BasePoints + 1 - how many auras EffectDispel would draw. Zero on every
    // other spell; a pure dispel is rejected by name, not carried.
    uint8_t dispelProfile = 0, dispelAttempts = 0;
    // dispelProfile 2: a pure dispel (every effect SPELL_EFFECT_DISPEL),
    // of a friendly (1), hostile (2) or either (3, TARGET_UNIT_TARGET_ANY)
    // unit target; per effect the DispelType (magic 1, curse 2, disease 3,
    // poison 4, enrage 9) and the number of auras it draws (CalcValue).
    uint8_t dispelTarget = 0;
    std::array<uint8_t,3> dispelTypes{}, dispelCounts{};
    // Abolish Poison / Abolish Disease: the friendly dispel beside a
    // SPELL_AURA_PERIODIC_TRIGGER_SPELL on the same friend (`dispelBesideAura`:
    // Spell::CheckCast's NOTHING_TO_DISPEL does not apply, hasNonDispelEffect),
    // and that aura's child - a pure dispel of the friend the caster casts at
    // every amplitude (periodicIntervalMs) of the aura's duration.
    bool dispelBesideAura = false;
    uint32_t periodicDispelSpell = 0;
    // a character's SPELL_EFFECT_PERSISTENT_AREA_AURA: the DynamicObject
    // with its DynObjAura on the enemies inside (`groundAura` 1: PERIODIC_DAMAGE,
    // Consecration and Flamestrike; 2: PERIODIC_DUMMY read by
    // spell_dk_death_and_decay_aura, which casts `groundTriggerSpell` at each).
    // `groundAtTarget`: TARGET_DEST_DYNOBJ_ENEMY at the spell's destination,
    // else TARGET_DEST_CASTER. The amount (CalcValue), the radius, the period;
    // the slot rides periodicEffectSlot.
    // `areaAtTarget`: the area of kind 1 is TARGET_UNIT_DEST_AREA_ENEMY around
    // the destination (Flamestrike's direct damage). This realm's casts carry
    // no ground point: the destination is the explicit unit target, else the
    // caster.
    // 4.52 `areaExplicitEnemy`: that destination is TARGET_DEST_TARGET_ENEMY
    // (Howling Blast) - the cast needs the living hostile unit.
    // 4.108 `groundAura` 3: MOD_DECREASE_SPEED on the enemies inside (Frost Trap Aura).
    uint8_t groundAura = 0;
    uint32_t trapSnareSpell = 0, trapZoneSpell = 0; // 4.108 Frost Trap's 63487: the snare at the unit, the zone at the trap
    bool groundAtTarget = false, areaAtTarget = false, areaExplicitEnemy = false;
    float groundRadius = 0, groundPerLevel = 0;
    uint32_t groundIntervalMs = 0, groundAmount = 0, groundAmountMax = 0, groundTriggerSpell = 0;
    // spell_sha_fire_nova: the child the caster casts at its fire totem.
    uint32_t fireNovaSpell = 0;
    // a timed buff on the caster: MOD_DAMAGE_PERCENT_TAKEN of every school
    // (Shield Wall), MOD_INCREASE_SPEED (Sprint, Dash), MOD_THREAT of a school
    // mask (Righteous Fury).
    int8_t buffDamageTakenPct = 0;
    // spell_gen_damage_reduction_aura: the amount is 68066 on the holder, one aura however many such buffs it holds.
    bool damageReductionAura = false;
    // SPELL_GROUP_STACK_RULE_EXCLUSIVE_HIGHEST group of the MOD_DAMAGE_PERCENT_DONE (1056: Arcane Empowerment, Ferocious Inspiration).
    uint16_t buffDamageDoneGroup = 0;
    // MOD_DAMAGE_PERCENT_TAKEN of some schools only, positive (Sleepy: physical +100 %).
    int16_t buffSchoolTakenPct = 0; uint8_t buffSchoolTakenMask = 0;
    int16_t buffSpeedPct = 0, buffThreatPct = 0, buffBaseArmorPct = 0;
    uint8_t buffThreatSchoolMask = 0;
    // MOD_DECREASE_SPEED on the caster (Dazed 15571, a positive
    // percentage), and the aura whose damage-taken proc casts it (Aspect of
    // the Cheetah's PROC_TRIGGER_SPELL).
    uint8_t buffSlowPct = 0; uint32_t takenDazeSpell = 0;
    // an ADD_FLAT_MODIFIER aura with charges (Recklessness): spell_proc
    // PROC_ATTR_REQ_SPELLMOD - a damaging hit of a spell its modifier affected
    // spends one, the last removes the aura.
    uint8_t spellModCharges = 0; bool spellModCastPhase=false; bool spellModMagic=false; std::array<uint32_t,3> spellModChargeMask{}; /* 4.552 spell_proc mask of a cast-phase charge */ std::array<uint32_t,3> ignoreAuraStateMask{}; /* 4.578 SPELL_AURA_ABILITY_IGNORE_AURASTATE */ bool ignoreAuraStateCombat=false; /* 4.589 its misc 1: reqCombat = false */ uint8_t executeRageKeep=0; /* 4.578 Sudden Death EFFECT1 */ uint32_t procExtraAttackSpell=0; /* 4.580 a charge proc casting ADD_EXTRA_ATTACKS (Reckoning) */ uint8_t shamanisticRagePct=0; uint8_t vampiricEmbracePct=0; /* 4.289 */ uint8_t combustionCharges=0; /* 4.290 */ int16_t buffEnergyRegenPct=0; /* 4.292 */ uint8_t healthPctAtCast=0; /* 4.295 */ uint8_t strikeSelfDodgePct=0; /* 4.303 Ghostly Strike */ uint8_t retainComboPoints=0; /* 4.304 Premeditation */ bool tidalForce=false; /* 4.305 */ uint8_t selfHealMaxPct=0; /* 4.306 Rune Tap */ uint8_t guardianSpiritPct=0; /* 4.307 */ std::array<uint32_t,3> ignoreShapeshiftMask{}; /* 4.308 Shadow Dance */ std::array<uint32_t,3> noReagentMask{}; /* 4.391 SPELL_AURA_NO_REAGENT_USE */ std::array<uint32_t,3> periodicHasteMask{}; /* 4.392 SPELL_AURA_PERIODIC_HASTE */ uint8_t divineStormHealPct=0; /* 4.309 */ uint8_t necropolisHealthPct=0,necropolisAbsorbPct=0; /* 4.310 */ uint8_t conflagratePct=0; /* 4.313 */ uint8_t passiveMountedSpeedPct=0,passiveFlightSpeedPct=0; std::array<std::pair<uint8_t,int8_t>,3> passiveMechanicDuration{}; /* 4.499 three slots */ std::array<std::pair<uint8_t,int8_t>,3> passiveDispelDuration{}; /* 4.502 MOD_AURA_DURATION_BY_DISPEL_NOT_STACK: dispel type, percent */ /* 4.322 On a Pale Horse */ uint8_t concussionApPct=0; /* 4.315 */ uint8_t lavaLashPct=0; /* 4.318 */ uint32_t extraAttackSpell=0;uint8_t extraAttackCharges=0; // 4.288 Blade Flurry, Sweeping Strikes // 4.287 spell_sha_shamanistic_rage // 4.284 its ProcFlags take magic class spells (Cold Blood) // 4.283 spent at the cast (Presence of Mind)
    // Misdirection: SPELL_EFFECT_REDIRECT_THREAT's percentage at the explicit
    // party member, and the hunter's own DUMMY aura with spell_proc's one charge.
    uint8_t threatRedirectPct = 0, threatRedirectCharges = 0;
    // SPLIT_DAMAGE_PCT at a raid member (Hand of Sacrifice): the share of
    // the school mask's damage its caster takes.
    uint8_t splitDamagePct = 0, splitSchoolMask = 0;
    // Intervene: EffectCharge at the explicit raid member and its
    // ADD_CASTER_HIT_TRIGGER (the chance a creature's melee attack on the unit
    // goes to the caster, spell_proc-free, one Spell.dbc charge).
    bool friendlyCharge = false; uint8_t hitRedirectPct = 0, hitRedirectCharges = 0;
    // Greater Blessing of Sanctuary (spell_pal_blessing_of_sanctuary,
    // spell_gen_damage_reduction_aura): 67480's MOD_TOTAL_STAT_PERCENTAGE per
    // stat, and 57319's ENERGIZE_PCT of mana on a dodge, parry or block taken.
    std::array<int8_t,5> buffStatPctEach{}; uint8_t sanctuaryManaPct = 0;
    // P14 a timed SPELL_AURA_MOD_PERCENT_STAT on the character (Unit::HandleStatModifier BASE_PCT; misc -1: every stat) -
    // Mark of Bite 34906's +5 %.
    std::array<int8_t,5> buffBaseStatPct{};
    // Hand of Salvation: PERIODIC_TRIGGER_SPELL_WITH_VALUE of 53055 -
    // the holder's threat percentage on every enemy within the child's radius.
    int8_t salvationThreatPct = 0; uint32_t salvationIntervalMs = 0; float salvationRadius = 0.f;
    // Spell::EffectDistract at TARGET_UNIT_DEST_AREA_ENEMY (Distract): the
    // radius around the destination and the value's seconds.
    uint32_t distractMs = 0; float distractRadius = 0.f;
    // SPELL_EFFECT_PICKPOCKET at the enemy (Pick Pocket).
    bool pickPocket = false;
    bool spellSteal = false, cannotBeStolen = false; // 4.165 Spellsteal; SPELL_ATTR4_CANNOT_BE_STOLEN
    bool pickLock = false; // 4.164 OPEN_LOCK of LOCKTYPE_PICKLOCK at a bag item (Pick Lock)
    // spell_pilgrims_bounty_food_aura: a food's MOD_REGEN (15 % of the caster's
    // maximum health) or 66041's MOD_POWER_REGEN (20 % of its maximum mana), held at the application.
    uint8_t foodMaxPct = 0; bool foodMaxMana = false;
    // P15 a per-application amount: SpellEffectInfo::CalcValue's die roll (BasePoints + irand(1, DieSides)) is made once
    // when the aura is created and held by it. The definition's amount fields carry the minimum (BasePoints + 1); with
    // DieSides above 1 the application rolls an offset 0..DieSides-1 (LocalStatAura::procAmountSnapshot, persisted since
    // Save23) that localStatAuraEffectAmount adds to every positive amount of the definition. Only on a definition without
    // a proc and with a single rolled effect (Sayge's Dark Fortune of Damage: 1-10 %).
    uint16_t amountDieSides = 0;
    uint16_t pickLockSkill = 0; // 4.206 an item's OPEN_LOCK CalcValue: the skeleton key's skill (Spell::CanOpenLock)
    // Detect Traps' passive trap detection amounts (STEALTH_TRAP, INVISIBILITY_TRAP).
    int32_t passiveTrapStealthDetect = 0, passiveTrapInvisDetect = 0;
    // Reincarnation: the passive's self-resurrection spell (21169) and,
    // on that spell, SPELL_EFFECT_SELF_RESURRECT's percentage.
    uint32_t selfResSpell = 0; uint8_t selfResPct = 0;
    uint32_t itemSendTaxiPath = 0; // 4.270 an item's SEND_TAXI at the user (Stormcrow Amulet)
    // a pet food's buff at TARGET_UNIT_PET (Kibler's Bits, Sporeling Snack, Spiced Mammoth Treats):
    // MOD_STAT by stat (0 strength .. 4 spirit) and ENERGIZE of POWER_HAPPINESS on the hunter's pet.
    std::array<int16_t,5> itemPetStat{}; uint32_t itemPetHappiness = 0; bool itemPetBuff = false;
    int16_t itemPetAttackPower = 0; // P13 a timed MOD_ATTACK_POWER at TARGET_UNIT_PET (Devilsaur Tooth's Primal Instinct 50708)
    // P13 Blessing of the Black Book 23720 at TARGET_UNIT_PET: MOD_DAMAGE_DONE (the magic schools of its mask: the pet's spell damage) and
    // MOD_RESISTANCE of SPELL_SCHOOL_MASK_NORMAL (the pet's armor), beside itemPetAttackPower.
    int16_t itemPetSpellDamage = 0, itemPetArmor = 0; uint8_t itemPetSpellDamageMask = 0;
    // spell_item_gnomish_shrink_ray (13006): the use's DUMMY at the enemy casts Grow 13004 at the user (15 %) or Shrink Ray
    // 13003 at the enemy; debuffScalePct an item child's MOD_SCALE below zero at the enemy (13003: -50 %).
    // spell_item_mind_control_cap (13180): the use's DUMMY at the enemy - 95 % the user casts Gnomish Mind Control Cap 13181
    // (MOD_CHARM 30 s) at it, else the creature casts 13181 at the user. enslaveNoPet: a MOD_CHARM without SPELL_ATTR1_DISMISS_PET_FIRST -
    // Spell::CheckCast's SPELL_FAILED_ALREADY_HAVE_SUMMON while the caster has a pet (13181; Enslave Demon and Mind Control dismiss it).
    bool itemMindControlCap = false, enslaveNoPet = false;
    // P4 SPELL_AURA_AOE_CHARM of the enemy creature (AuraEffect::HandleCharmConvert -> Unit::SetCharmedBy CHARM_TYPE_CONVERT: the
    // creature takes the charmer's faction and, without a pet bar, REACT_DEFENSIVE - a following guardian here, enslaveDemon's path;
    // its level cap enslaveMaxLevel); charmConvertPacify the MOD_PACIFY beside it (Critter Bites 57388: it never swings).
    bool charmConvert = false, charmConvertPacify = false;
    // P13 spell_item_reindeer_transformation (25860): the use's DUMMY at the user - while mounted, the MOUNTED auras go and a reindeer
    // mount by the mounted speed is cast (kLocalReindeerMounts). spell_item_teach_language (50243, Weak Alcohol 42259's TRIGGER_SPELL):
    // roll_chance_i(34) the drinker casts Learn Gnomish Binary 50242 (Alliance) / Learn Goblin Binary 50246 (Horde) on itself.
    // spell_item_gnomish_universal_remote (8344): the DUMMY at the unit casts urand(0, 2)'s Control Machine 8345 (MOD_POSSESS: the user
    // possesses the creature, its level at most itemPossessMaxLevel), Mobility Malfunction 8346 (MOD_ROOT) or Target Lock 8347 (THREAT).
    bool itemReindeer = false, itemTeachLanguage = false, itemUniversalRemote = false; uint8_t itemPossessMaxLevel = 0;
    // the item scripts this realm runs by name (kLocalItemScript*): the AzerothCore SpellScript of an item's DUMMY /
    // SCRIPT_EFFECT, read from its own Spell.dbc row, its children decoded beside it (localItemScriptChildren).
    uint8_t itemScript = 0;
    uint32_t itemScriptDamageMin = 0, itemScriptDamageMax = 0, itemScriptQuest = 0; uint8_t itemScriptPctMin = 0, itemScriptPctMax = 0; // P13 kLocalItemScriptReaverBuster
    // AuraEffect::HandleAuraDummy at the aura's apply: roll_chance_i(itemApplyChancePct) the holder casts
    // itemApplyChanceSpell on itself, triggered (Rocket Blast 39850: 20 % Rocket Boots Malfunction 51581).
    uint32_t itemApplyChanceSpell = 0; uint8_t itemApplyChancePct = 0;
    // a self control an item script casts on its user that damage ends: HandleBreakableCCAuraProc of an amount 0 (Net-o-Matic
    // 16566's root) or AURA_INTERRUPT_FLAG_TAKE_DAMAGE (the Six Demon Bag's Polymorph 14621).
    bool itemSelfControlBreaks = false;
    bool itemShrinkRay = false; int8_t debuffScalePct = 0; uint8_t debuffScaleSlot = 255;
    bool itemBuffWithPet = false; // the self buff's TargetB TARGET_UNIT_PET (70728 / 70840): the holder's pet takes its MOD_DAMAGE_PERCENT_DONE too
    bool itemPetHeal = false; // P13 an item's one HEAL at TARGET_UNIT_PET (Heal Pet 18386): heal / healMax land on the controlled pet
    float energizePartyRadius = 0; // 4.937 the mana ENERGIZE at TARGET_UNIT_CASTER_AREA_PARTY (Spellsurge's 27996)
    uint32_t selfResFlatHealth = 0, selfResFlatMana = 0; // 4.267 EffectSelfResurrect's flat case (damage < 0: -damage health, MiscValue mana)
    // Enslave Demon: MOD_CHARM's highest target level and the charmed
    // demon's MOD_MELEE_HASTE / MOD_CASTING_SPEED_NOT_STACK penalties.
    uint32_t possessEyeEntry = 0; // 4.375 Eye of Kilrogg: the puppet the channel (profile 21) steers
    uint8_t possessLevelPerLevel = 0; // 4.372 Mind Control: the level cap's RealPointsPerLevel (channelProfile 20)
    uint8_t enslaveMaxLevel = 0; int8_t enslaveMeleeHastePct = 0, enslaveCastHastePct = 0;
    // P13 the effect slot of enslaveMeleeHastePct (Enslave Demon 1, Mind Control 2): its MECHANIC_SLOW_ATTACK is stripped there.
    uint8_t enslaveMeleeHasteSlot = 255;
    // Lightwell: the SUMMON_TYPE_LIGHTWELL creature, the Lightwell Renew
    // spell_pri_lightwell casts at its clicker and Lightwell Charges' charges;
    // on the renew itself, spell_pri_lightwell_renew's damage break.
    uint32_t lightwellEntry = 0, lightwellRenewSpell = 0; uint8_t lightwellCharges = 0; bool lightwellRenew = false;
    // a summoning ritual: the portal object, its distance before the
    // caster and the table's lifetime (the ritual spell's duration).
    uint32_t ritualObjectEntry = 0, ritualTableDurationMs = 0; float ritualPlaceDistance = 0.f;
    bool disarmTrap = false; // 4.172 Disarm Trap (1842)
    // Aspect of the Viper's DUMMY (SpellInfoCorrections EFFECT_2):
    // spell_hun_ascpect_of_the_viper's mana on a damaging hit.
    bool viperManaProc = false;
    // Prayer of Mending: the parent's TRIGGER_SPELL_WITH_VALUE (the aura it
    // puts on the raid member, the value it carries) and the aura's
    // RAID_PROC_FROM_CHARGE_WITH_VALUE (its charges, jump radius and heal spell).
    uint32_t mendingAuraSpell = 0, mendingValue = 0, mendingHealSpell = 0; uint8_t mendingCharges = 0; float mendingRadius = 0.f;
    // Reviewed classless preparation effects: Aura72 percent and Aura73 flat,
    // indexed by school. Flat values retain source power units (rage tenths).
    std::array<int32_t,7> preparationPowerCostFlat{},preparationPowerCostPct{};
    bool snareZeroHealingMarker = false; // Frostbolt aura 118 has exactly zero modifier.
    uint32_t periodicDamage = 0, periodicDamageMax = 0, periodicIntervalMs = 0;
    float periodicDamagePerLevel = 0;
    uint32_t periodicHeal = 0, periodicHealMax = 0;
    float periodicHealPerLevel = 0;
    uint16_t debuffDispelImmuneMask = 0; // P4 an item debuff's DISPEL_IMMUNITY (aura 41): the dispel types (1 << type) it strips and keeps off
    uint16_t itemManaLeechFlat = 0; float itemManaLeechMultiplier = 0; // P4 an item strike's flat mana leech beside its damage over time (Soul Breaker)
    uint32_t itemCasterPeriodicHeal = 0; // P4 an item strike's heal over time at its caster beside the damage over time (Skullforge Brand)
    uint32_t itemBladeWardingSpell = 0; // P13 spell_gen_blade_warding (64440): the parry's 64442 at the attacker, x the stacks
    uint32_t itemCasterPeriodicHealMs = 0; // P13 its amplitude beside a direct damage (Bloodfang 23580; else periodicIntervalMs)
    bool healingSelfOnly = false;
    float minRange = 0, damagePerLevel = 0, healPerLevel = 0;
    // The next rank of this ability. the implementation (P04): filled from the reference's
    // `spell_ranks` table (SpellMgr::LoadSpellRanks, the authority the
    // reference actually reads) and, for a spell absent from it, from the
    // client's SkillLineAbility.SupercededBySpell column or a reviewed profile.
    // Retail replaces a rank rather than stacking it, and so does this - which
    // is what keeps a level-eighty spellbook the size of a spellbook.
    uint32_t supercededBySpell = 0;
    // SpellInfo::GetFirstRankSpell()->Id: the first rank of this spell's chain
    // (spell_ranks, Talent.dbc rank 1, or the root of the linked chain), or the
    // spell's own id when it is unranked. SpellInfo::IsRankOf compares these;
    // the group tables are keyed by them. Zero only on a hand-built definition.
    uint32_t firstRankSpell = 0;
    // P04 stacking inputs, carried raw from Spell.dbc: columns 71-73 `Effect`
    // and 95-97 `EffectApplyAuraName` (what LoadSpellSpecific's food / drink,
    // polymorph, charm and tracker arms and CanStackWith's periodic arm read),
    // SPELL_ATTR1_NO_THREAT (AttributesEx 0x400, SharedDefines.h:417, the elemental-shield arm),
    // SPELL_ATTR1_IS_CHANNELED | IS_SELF_CHANNELED (AttributesEx 0x44, SharedDefines.h:409/:413) and
    // SPELL_ATTR3_DOT_STACKING_RULE (AttributesEx3 0x80, SharedDefines.h:488, "stack separately for
    // each caster").
    std::array<uint8_t,3> sourceEffect{};
    std::array<uint16_t,3> effectAura{};
    bool sourceNoThreat = false, sourceChanneled = false, sourceDotStackingRule = false;
    // SPELL_ATTR0_ABILITY / TRADESPELL (2.37). 3.84: Unit::ModSpellCastTime at
    // the pin reads the DmgClass instead (local_cast_speed.hpp); SPELL_ATTR0_
    // IS_ABILITY alone and StartRecoveryCategory (Spell.dbc 205) decide
    // Spell::TriggerGlobalCooldown's haste.
    bool sourceAbilityOrTrade = false, sourceAbility = false;
    uint32_t globalCooldownCategory = 0;
    // P05 shared combat inputs , carried raw from Spell.dbc and from the
    // reference's computed custom attributes (the source audit):
    // column 39 `SpellLevel`, the flat initial threat of a cast
    // (Spell::HandleThreatSpells, Spell.cpp:5779-5780);
    // SPELL_ATTR0_NO_ACTIVE_DEFENSE (Attributes 0x200000, SharedDefines.h:391 -
    // "cannot be dodged, parried or blocked", Unit::MeleeSpellHitResult :3354,
    // Unit::isSpellBlocked :3266); SPELL_ATTR3_COMPLETELY_BLOCKED (AttributesEx3
    // 0x8, :484, the full block of MeleeSpellHitResult :3351);
    // SPELL_ATTR3_SUPPRESS_TARGET_PROCS (AttributesEx3 0x20000, :498, "No initial
    // aggro", HandleThreatSpells :5764); SPELL_ATTR0_CU_DIRECT_DAMAGE, which
    // SpellMgr::LoadSpellInfoCustomAttributes derives from a school, weapon or
    // heal effect (SpellMgr.cpp:3341-3347) and which cancels the full block
    // (:3351); SPELL_ATTR0_CU_NO_INITIAL_THREAT, derived from the tracking /
    // ranged-haste / possess-pet / invisibility-detect / water-breathing auras
    // (:3293-3299), the drain / burn / leech / heal-pct / energize / create-item
    // effects (:3350-3358) and the hunter aspects (:3499-3502).
    uint16_t spellLevel = 0;
    // Spell::prepare's m_auraScaleMask covers every effect: each one an
    // APPLY_AURA / APPLY_AREA_AURA_PARTY / RAID, a SpellLevel, not channelled,
    // and none of SPELL_ATTR0_COOLDOWN_ON_EVENT, SPELL_ATTR2_ALLOW_LOW_LEVEL_BUFF,
    // SPELL_ATTR3_ONLY_PROC_ON_CASTER (SpellInfo::GetAuraRankForLevel).
    bool sourceAuraScaling = false;
    // Spell.dbc Reagent / ReagentCount: the items Spell::CheckItems asks
    // for and Spell::TakeReagents destroys (a zero item is an empty slot).
    std::array<uint32_t,8> reagentItems{};
    std::array<uint16_t,8> reagentCounts{};
    bool sourceNoActiveDefense = false, sourceCompletelyBlocked = false, sourceSuppressTargetProcs = false;
    bool sourceDirectDamage = false, sourceNoInitialThreat = false;
    // P05  line of sight: SPELL_ATTR2_IGNORE_LINE_OF_SIGHT (AttributesEx2
    // 0x4, SharedDefines.h:446) or SPELL_ATTR5_ALWAYS_AOE_LINE_OF_SIGHT
    // (AttributesEx5 0x04000000, SharedDefines.h:581) - either lets a cast past
    // the line-of-sight test at Spell.cpp:6092-6093.
    bool sourceIgnoreLineOfSight = false;
    // P06  SPELL_ATTR0_ONLY_OUTDOORS (Attributes 0x8000,
    // SharedDefines.h:385), the gate Spell::CheckCast applies to a player caster
    // at Spell.cpp:5902-5904. Set on exactly two of the nine modelled form
    // spells: Travel Form 783 and Ghost Wolf 2645.
    bool sourceOnlyOutdoors = false;
    uint16_t areaGroupId = 0; // 4.993 AreaGroupId (Spell.dbc column 224): SpellInfo::CheckLocation
    bool sourceNotInRaid = false; // 4.994 SPELL_ATTR6_NOT_IN_RAID_INSTANCES (AttributesEx6 0x800)
    bool sourceCanTargetUntargetable = false; // P14 SPELL_ATTR6_CAN_TARGET_UNTARGETABLE (AttributesEx6 0x01000000): reaches a not-selectable unit
    // P05  range, facing and target-attribute inputs.
    // `sourceRangeFlags` is SpellRange.dbc's Flags column (Spell.h:100-102:
    // 0 default, 1 melee, 2 ranged), which Spell::CheckRange branches on for
    // the melee reach and the completion leniency (Spell.cpp:7332-7396).
    // `sourceFacingFlags` is Spell.dbc column 19, FacingCasterFlags; bit 0 is
    // SPELL_FACING_FLAG_INFRONT (SpellDefines.h:136) and makes the cast fail
    // with SPELL_FAILED_UNIT_NOT_INFRONT unless the caster has the target in a
    // pi arc or is inside its boundary radius (Spell.cpp:7360).
    // `targetCreatureType` is Spell.dbc column 17, the mask
    // SpellInfo::CheckTargetCreatureType compares against
    // Unit::GetCreatureTypeMask (SpellInfo.cpp:1906-1919, refused at :1819-1825).
    // `sourceOnlyPeacefulTargets` is SPELL_ATTR1_ONLY_PEACEFUL_TARGETS
    // (AttributesEx 0x100, SharedDefines.h:415), refused as
    // SPELL_FAILED_TARGET_AFFECTING_COMBAT (SpellInfo.cpp:1694-1695).
    uint8_t sourceRangeFlags = 0, sourceFacingFlags = 0;
    uint32_t targetCreatureType = 0;
    bool sourceOnlyPeacefulTargets = false;
    uint32_t mountCreatureId = 0, mountDisplayId = 0, mountSpeedPercent = 0;
    bool itemMount = false; // P13 an item's on-use mount (decodeClientGroundMount itemUse): no riding rank of the spell's own, the item's gates alone
    // a flying mount: MOD_INCREASE_MOUNTED_FLIGHT_SPEED's amount, SPELL_ATTR4_ONLY_FLYING_AREAS
    // and SPELL_ATTR7_IGNORES_COLD_WEATHER_FLYING_REQUIREMENT.
    uint32_t mountFlightSpeedPercent = 0; bool mountOnlyFlyingAreas = false, mountIgnoresColdWeather = false;
    // Package 12. SPELL_ATTR0_CANT_USED_IN_COMBAT (Attributes 0x10000000):
    // Spell::CheckCast answers SPELL_FAILED_AFFECTING_COMBAT at the start and
    // again when the cast completes.
    bool sourceNotInCombat = false;
    // SPELL_EFFECT_TALENT_SPEC_SELECT (162), Activate Primary / Secondary Spec:
    // the talent group the cast activates, plus one (Spell::EffectActivateSpec
    // calls Player::ActivateSpec(damage - 1)). Zero on every other spell.
    uint8_t talentSpecSelect = 0;
    // A glyph's own passive aura (GlyphProperties.dbc SpellId): the glyph it
    // belongs to. It is live while that glyph sits in a socket of the active
    // talent group and is never learned, trained or cast.
    uint16_t glyphId = 0;

    std::string iconPath, unsupportedReason;
};
/// 3.54 whether the effect slot carries a hostile area aura amount (the
/// SPELLMOD_EFFECT1-3 of SpellEffectInfo::CalcValue).
inline bool localDebuffSlot(const LocalSpellDefinition& d,uint8_t slot) {
    return (d.debuffAttackPower&&d.debuffAttackPowerSlot==slot)||(d.debuffMeleeHastePct&&d.debuffHasteSlot==slot)||
           (d.debuffHitChancePct&&d.debuffHitChanceSlot==slot)||(d.debuffArmorPct&&d.debuffArmorSlot==slot)||
           (d.debuffResistance&&d.debuffResistanceSlot==slot)||(d.debuffStatFlat&&d.debuffStatSlot==slot)||(d.debuffDamageTakenPct&&d.debuffDamageTakenSlot==slot)||
           (d.debuffHealingPct&&d.debuffHealingSlot==slot)||(d.debuffMechanicTakenPct&&d.debuffMechanicTakenSlot==slot)||
           (d.debuffRangedAttackerAp&&d.debuffRangedAttackerApSlot==slot)||(d.debuffRangedHastePct&&d.debuffRangedHasteSlot==slot)||
           (d.debuffDamageTakenFlat&&d.debuffDamageTakenFlatSlot==slot)|| // 4.23
           (d.debuffDamageDoneFlat&&d.debuffDamageDoneFlatSlot==slot)|| // 4.280
           (d.debuffDetectRange&&d.debuffDetectRangeSlot==slot)|| // 4.27
           (d.debuffCastSpeedPct&&d.debuffCastSpeedSlot==slot)|| // 4.28
           (d.debuffDisarmMask&&d.debuffDisarmSlot==slot)||
           (d.debuffFromCasterPct&&d.debuffFromCasterSlot==slot)|| // 4.52
           (d.debuffSpellCritTakenPct&&d.debuffSpellCritTakenSlot==slot)|| // 4.697
           (d.debuffAttackerCritPct&&d.debuffAttackerCritSlot==slot)|| // 4.701
           (d.debuffSpellHitTakenPct&&d.debuffSpellHitTakenSlot==slot); // 4.713
}
/// 3.56 whether the spell carries any hostile aura of applyCharacterDebuff.
inline bool localHasCharacterDebuff(const LocalSpellDefinition& d) {
    return d.debuffAttackPower||d.debuffMeleeHastePct||d.debuffHitChancePct||d.debuffArmorPct||d.debuffResistance||d.debuffStatFlat||d.debuffDamageTakenPct||d.debuffDamageTakenFlat||
           d.debuffHealingPct||d.debuffMechanicTakenPct||d.debuffRangedAttackerAp||d.debuffRangedHastePct||d.debuffDetectRange||d.debuffCastSpeedPct||
           d.debuffFromCasterPct||d.debuffDisarmMask||d.debuffDamageDoneFlat||d.markOfBloodCharges||d.debuffSpellCritTakenPct||d.debuffAttackerCritPct||d.debuffSpellHitTakenPct||d.debuffDispelImmuneMask; // P4 aura 41, 4.52, Disarm, 4.280, 4.328, 4.697, 4.701, 4.713
}
/// 3.65 a periodic damage effect: its amount may be all RealPointsPerLevel
/// (Frost Fever and Blood Plague: base -1, one die, 0.32 / 0.394 per level).
inline bool localHasPeriodicDamage(const LocalSpellDefinition& d) {
    return d.periodicDamage||(d.periodicEffectSlot<3&&d.periodicIntervalMs&&d.periodicDamagePerLevel>0.f);
}
/// 3.58 SpellInfo::GetAllEffectsMechanicMask: the spell's and its effects' mechanics.
/// 3.91 spell_dk_death_and_decay_aura (-43265): every tick the caster casts
/// 52212 at each unit with the aura's amount; spell_dk_death_and_decay (52212)
/// adds Glyph of Death and Decay's 20 %.
inline constexpr uint32_t kLocalDeathAndDecayDamageSpell = 52212, kLocalGlyphOfDeathAndDecay = 58629;
inline uint32_t localSpellMechanicMask(const LocalSpellDefinition& d) {
    uint32_t mask=0;
    for(const auto m:{d.mechanic,d.effectMechanic[0],d.effectMechanic[1],d.effectMechanic[2]})if(m&&m<32)mask|=1u<<m;
    return mask;
}
/// 3.55 Creature::IsSpellProhibited: a school of the mask still locked.
template<class Npc> bool localNpcSchoolLocked(const Npc& n,uint32_t schoolMask) {
    for(unsigned i=0;i<7;++i)if((schoolMask>>i&1u)&&n.npcSchoolLockMs[i])return true;
    return false;
}
struct LocalQuestObjective {
    // 2.62: Event is QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT's Explored state,
    // set by Player::AreaExploredOrEventHappens (SmartAI actions 15 / 26); its
    // text is the quest's AreaDescription.
    // 2.72: Object is a gameobject the character uses (GOOBER,
    // Player::KillCreditGO); entry is the object entry, text its name.
    // P15 Pvp is quest_template.RequiredPlayerKills (Player::KilledPlayerCredit -> KilledPlayerCreditForQuest, PlayerQuest.cpp): count is
    // the kills asked, entry the quest's own zone (QuestSortID, GetZoneOrSort: the kill counts only while the killer stands in it).
    enum class Type : uint8_t { Kill = 0, Collect = 1, Talk = 2, Script = 3, Event = 4, Object = 5, Pvp = 6 };
    Type type = Type::Kill;
    uint32_t entry = 0;
    uint16_t count = 1;
    std::string text; // Authored label for script objectives; no invented NPC ID.
};
/// 4.1565 a quest's objective capacity: AzerothCore's QUEST_OBJECTIVES_COUNT (4) creatures/objects plus
/// QUEST_ITEM_OBJECTIVES_COUNT (6) items plus the explore event (was 4: kill quests with a provided item and an
/// explore flag were refused). The catalog, the authored content and the progress reader share it.
inline constexpr size_t kLocalMaxQuestObjectives = 11;
struct LocalQuestReputationReward {
    uint32_t factionId = 0;
    int32_t valueId = 0;       // QuestFactionReward.dbc column selector.
    int32_t overrideValue = 0; // hundredths, as stored by quest_template.
};
/// 3.31 an effect of the quest's RewardSpell at the player (Player::RewardQuest
/// casts it after the quest is rewarded): 2 SPELL_EFFECT_QUEST_COMPLETE (the
/// quest in the log: AreaExploredOrEventHappens; else, when CanTakeQuest holds
/// - its race, class and level gates here - SetRewardedQuest), 3
/// SPELL_EFFECT_KILL_CREDIT (KilledMonsterCredit of the entry), 4
/// SPELL_EFFECT_QUEST_CLEAR (out of the log and the rewarded history).
struct LocalQuestRewardEffect {
    uint8_t kind = 0, minLevel = 0, maxLevel = 0;
    uint32_t value = 0, races = 0, classes = 0;
};
inline constexpr uint8_t kLocalQuestRewardComplete = 2, kLocalQuestRewardKillCredit = 3, kLocalQuestRewardClear = 4,
    kLocalQuestRewardStampOutBonfire = 5, // 4.1095 npc_midsummer_bonfire::SpellHit: SetPvP(true) on the caster
    kLocalQuestRewardRemoveAura = 6, // 4.1196 spell_scripts REMOVE_AURA (14) of a forced SCRIPT_EFFECT: the aura leaves the character
    kLocalQuestRewardSetReputation = 7, // 4.1417 spell_gen_oracle_wolvar_reputation: value the faction, races the standing set unless higher
    kLocalQuestRewardDiscoverTaxi = 8, // 4.1722 SPELL_EFFECT_DISCOVER_TAXI: value the taxi node the character learns
    kLocalQuestRewardCompleteCatalog = 9; // P15 SPELL_EFFECT_QUEST_COMPLETE of a catalog quest: its own full CanTakeQuest gate
struct LocalQuestDefinition {
    uint32_t id = 0, giverEntry = 0, turnInEntry = 0, prerequisite = 0;
    uint32_t allowableRaces = 0, allowableClasses = 0, requiredSkill = 0;
    uint16_t requiredSkillValue = 0; // 2.74 RequiredSkillPoints (SatisfyQuestSkill)
    // RewardSpell (LEARN_SPELL): the spells the reward teaches.
    std::vector<uint32_t> rewardLearnSpells;
    // a profession specialization reward (LEARN_SPELL of a TRADE_SKILL spell beside UNLEARN_SPECIALIZATION
    // of the others): learned into the recipe book, the others removed (Spell::EffectUnlearnSpecialization).
    uint32_t rewardSpecialization=0;std::vector<uint32_t> rewardUnlearnSpecializations;
    std::vector<LocalQuestRewardEffect> rewardSpellEffects;  // 3.31 the reward spell's other effects
    uint32_t rewardCastSpell = 0; // 4.1069 a buff RewardSpell cast on the character at the reward
    // the SourceSpellID cast at the acceptance (Player::AddQuest): its SEND_TAXI path, its LEARN_SPELL spells.
    uint32_t sourceTaxiPath = 0; std::vector<uint32_t> sourceLearnSpells;
    uint32_t sourceComplete = 0; // 4.1410 the SourceSpellID's QUEST_COMPLETE at the accepting character
    // the SourceSpellID's CREATE_ITEM for the accepting character (the Sholazar companions' summoning items).
    struct SourceItem { uint32_t itemId = 0; uint16_t count = 1; };
    std::vector<SourceItem> sourceItems;
    uint32_t sourceSelfAura = 0; // 4.1332 the SourceSpellID's own self aura (kLocalQuestSourceAuras)
    bool sourceBrewfestRam = false; // 4.1549 the SourceSpellID Rental Racing Ram (43883: the realm's Brewfest ram state)
    // the SourceSpellID's delayed teleport of the character (Test of Faith): the destination and the delay.
    uint32_t sourceTeleportMap = 0, sourceTeleportDelayMs = 0; float sourceTeleportX = 0, sourceTeleportY = 0, sourceTeleportZ = 0, sourceTeleportO = 0;
    bool rewardBind = false; uint32_t rewardBindMap = 0; float rewardBindX = 0, rewardBindY = 0, rewardBindZ = 0, rewardBindO = 0; // 4.1400
    bool rewardTeleport = false; uint32_t rewardTeleportMap = 0; float rewardTeleportX = 0, rewardTeleportY = 0, rewardTeleportZ = 0, rewardTeleportO = 0; // 4.1400
    uint16_t rewardRidingSkill = 0; // 4.1211 the class mount quests' riding rank (75..300)
    uint32_t sourceSummonEntry = 0, sourceSummonDurationMs = 0; // 4.1206 the SourceSpellID's SUMMON of an escort port
    // the SourceSpellID's FORCE_CAST of a SUMMON_CATEGORY_VEHICLE summon at its spell_target_position (Pushed Too Far's
    // Stormcrest Eagle): placed there and boarded by the accepting character.
    uint32_t sourceVehicleEntry = 0, sourceVehicleMap = 0, sourceVehicleDurationMs = 0; float sourceVehicleX = 0, sourceVehicleY = 0, sourceVehicleZ = 0, sourceVehicleO = 0;
    // P15 the SourceSpellID's FORCE_CAST of a SUMMON_TYPE_MINIPET summon at TARGET_DEST_DB (Khu'nok Will Know's Orphaned Mammoth
    // Calf): a companion following the accepting character, placed at the destination (map 0xffff: at the character).
    uint32_t sourceCompanionEntry = 0, sourceCompanionMap = 0, sourceCompanionDurationMs = 0; float sourceCompanionX = 0, sourceCompanionY = 0, sourceCompanionZ = 0, sourceCompanionO = 0;
    uint32_t requiredMinRepFaction = 0, requiredMaxRepFaction = 0;
    int32_t requiredMinRepValue = 0, requiredMaxRepValue = 0;
    // quest_template.RequiredFactionId/Value 1..2: both are minimum
    // standing requirements and coexist with the addon min/max gates.
    std::array<uint32_t, 2> requiredReputationFactions{};
    std::array<int32_t, 2> requiredReputationValues{};
    uint8_t minLevel = 1;
    std::string title, description;
    // the dialog texts (patch_quest_texts.py): QuestDescription, LogDescription, quest_request_items'
    // CompletionText and quest_offer_reward's RewardText, their client tokens raw (localQuestTextExpand).
    std::string details, objectivesText, progressText, rewardText;
    uint32_t xp = 0, money = 0, rewardItem = 0;
    uint16_t rewardCount = 0;
    std::vector<LocalQuestObjective> objectives;
    // Legacy rewardItem/rewardCount is the first guaranteed reward. These
    // optional lists extend old content without changing character saves.
    std::vector<LocalItemStack> additionalRewards; // up to three more guaranteed items
    std::vector<LocalItemStack> rewardChoices;     // choose exactly one of up to six
    std::vector<LocalQuestReputationReward> reputationRewards; // up to five source rewards
    LocalQuestChainGate chainGate; // Immutable companion; no save/pack wire change.
    // quest_template.StartItem / quest_template_addon.ProvidedItemCount:
    // given at acceptance (Player::GiveQuestSourceItem), taken on abandonment
    // unless `startItemKeep` (TakeQuestSourceItem: the item starts this quest
    // and is one of its required items).
    LocalItemStack startItem{};
    bool startItemKeep = false;
    // quest_template.ItemDrop1-4: destroyed with the reward
    // (Player::RewardQuest); a count of 65535 takes every copy.
    std::vector<LocalItemStack> itemDrops;
    // 2.70: a quest an item begins (item_template.StartQuest) has no giver
    // (giverEntry 0); the item is destroyed at acceptance unless `starterItemKeep`
    // (Player::AddQuestAndCheckCompletion: a required item with a MaxCount).
    uint32_t starterItemId = 0;
    bool starterItemKeep = false;
    // QUEST_SPECIAL_FLAGS_REPEATABLE (no daily/weekly flag): taken again
    // after the reward, which is not recorded in the completed history.
    bool repeatable = false;
    // QUEST_FLAGS_DAILY (1) / QUEST_FLAGS_WEEKLY (2) of a repeatable
    // quest: taken once per reset period (SatisfyQuestDay / SatisfyQuestWeek).
    uint8_t resetKind = 0;
    // a quest pool (pool_quest / pool_template): of its members, `poolMax`
    // are offered in each reset period (PoolMgr::ChangeDailyQuests); the
    // content marks the others idle for the current period.
    // RewardMailTemplateId: the letter the ender sends at the reward
    // (MailTemplate.dbc subject and body, mail_loot_template items). Zero
    // templateId: none.
    struct RewardMail {
        uint32_t templateId = 0, delaySeconds = 0;
        std::string subject, body;
        std::vector<LocalItemStack> items;
    } rewardMail;
    uint32_t poolId = 0;
    uint8_t poolMax = 0;
    std::vector<uint32_t> poolMembers;
    mutable bool poolIdle = false;
    mutable bool wgIdle = false; // 4.1265 npc_wg_quest_giver: an attacker / defender quest of the other side now
    // 2.70: a negative RewardMoney, paid with the reward.
    uint32_t moneyCost = 0;
    // 2.71: a quest-giver gameobject entry starts / ends the quest
    // (giverEntry / turnInEntry 0); an object ender needs no objective.
    uint32_t giverObject = 0, turnInObject = 0;
    // GameEventMgr::UpdateEventQuests: a game_event_creature_quest /
    // game_event_gameobject_quest starter offers the quest only while this
    // world event runs (0: always).
    uint32_t giverEvent = 0;
    // QUEST_SPECIAL_FLAGS_NO_REP_SPILLOVER: its reputation spills to no
    // other faction (ModifyReputation's noSpillover).
    bool noRepSpillover = false;
    // areatrigger_involvedrelation: entering one of these areas
    // (AreaTrigger.dbc: a sphere, or a box turned by boxO) explores the quest
    // (Player::AreaExploredOrEventHappens).
    struct ExploreTrigger { uint32_t mapId = 0; float x = 0, y = 0, z = 0, radius = 0, boxX = 0, boxY = 0, boxZ = 0, boxO = 0; };
    std::vector<ExploreTrigger> exploreTriggers;
};
/// 2.72 AreaTrigger containment (Player::IsInAreaTriggerRadius): a sphere of
/// the radius, or the box of its sizes turned by its orientation.
inline bool localInExploreTrigger(const LocalQuestDefinition::ExploreTrigger& t, uint32_t mapId, float x, float y, float z) {
    if (mapId != t.mapId) return false;
    const float dx = x - t.x, dy = y - t.y, dz = z - t.z;
    if (t.radius > 0) return dx * dx + dy * dy + dz * dz <= t.radius * t.radius;
    const float c = std::cos(-t.boxO), s = std::sin(-t.boxO);
    const float rx = dx * c - dy * s, ry = dx * s + dy * c;
    return std::abs(rx) <= t.boxX * .5f && std::abs(ry) <= t.boxY * .5f && std::abs(dz) <= t.boxZ * .5f;
}
inline size_t localQuestRewardCount(const LocalQuestDefinition& q) {
    return (q.rewardItem ? 1u : 0u) + q.additionalRewards.size();
}
inline LocalItemStack localQuestRewardAt(const LocalQuestDefinition& q,size_t index) {
    if(q.rewardItem) {if(!index)return {q.rewardItem,q.rewardCount};--index;}
    return index<q.additionalRewards.size()?q.additionalRewards[index]:LocalItemStack{};
}
inline bool validLocalQuestRewards(const LocalQuestDefinition& q) {
    if(bool(q.rewardItem)!=bool(q.rewardCount) || q.additionalRewards.size()>3 ||
       (!q.rewardItem && !q.additionalRewards.empty()) || q.rewardChoices.size()>6)return false;
    if(q.reputationRewards.size()>5)return false;
    for(const auto& r:q.additionalRewards)if(!r.itemId || !r.count)return false;
    for(const auto& r:q.rewardChoices)if(!r.itemId || !r.count)return false;
    for(const auto& r:q.reputationRewards)if(!r.factionId || r.valueId < -9 || r.valueId > 9)return false;
    return true;
}
/// One gameobject_loot_template row. `chance` is a percentage; a grouped row
/// with chance 0 is an equal-chance member of its group (LootMgr.cpp).
struct LocalGameObjectLootRow {
    uint32_t itemId=0;
    float chance=100;
    uint8_t group=0;
    uint16_t minCount=1,maxCount=1;
    bool questRequired=false;
    // creature loot: a reference_loot_template row (itemId 0) that is
    // processed maxCount times when its chance (or its group) picks it.
    uint32_t reference=0;
    // the row's loot condition set (local_creature_loot.hpp localLootConditions; 0 none): LootItem::AllowedForPlayer.
    uint32_t condition=0;
    bool operator==(const LocalGameObjectLootRow&) const = default;
};
struct LocalNpcDefinition {
    uint32_t id = 0, displayId = 0, health = 40, damage = 4, armor = 0, xp = 50, money = 0;
    uint32_t requiredReputationFaction = 0;
    uint8_t requiredReputationRank = 0;
    uint8_t level = 1;
    uint32_t faction = 0, unitFlags = 0;
    // creature_template.npcflag: which services this NPC offers. Zero in a
    // catalog built before the field was imported, which is why flight-master
    // identification also has a proximity fallback - see LocalTravelNetwork.
    uint32_t npcFlags = 0;
    std::string name;
    // Optional server-authored gossip. These strings do not live in client MPQs.
    std::string gossipText, subname;
    bool hostile = false, questGiver = false;
    // 2.65: CREATURE_FLAG_EXTRA_TRIGGER (the catalog also sets
    // UNIT_FLAG_NOT_SELECTABLE, as Creature::InitEntry does): shown to players
    // with its invisible model, never a threat holder.
    bool trigger = false;
    // CREATURE_TYPE_CRITTER (patch_critter_catalog.py): streamed only into the roster slots other creatures leave free.
    bool critter = false;
    // creature_template KillCredit1/2: the entries a kill of this
    // creature also credits (Player::KilledMonster). Zero: none.
    std::array<uint32_t,2> killCredit{};
    float respawnSeconds = 30, aggroRadius = 0;
    std::vector<LocalItemStack> loot;
    // 2.96: the rolled creature_loot_template of an encounter boss
    // (LootTemplate::Process) and the reference templates it names; when set,
    // it replaces `loot`.
    std::vector<LocalGameObjectLootRow> lootTable;
    std::map<uint32_t, std::vector<LocalGameObjectLootRow>> lootRefs;
    // Explicit catalog stock overrides the compiled per-NPC npc_vendor table.
    // Empty uses the matching upstream merchant's exact stock, never generic
    // item categories. See local_services.hpp for unsupported purchase gates.
    std::vector<uint32_t> vendorItems;
    // What a trainer teaches, when a catalog states it outright rather than
    // leaving it to be read out of the subname. A SkillLine id and a class id
    // 1-11; zero means fall back to the transcription beside the code.
    uint16_t trainerSkill = 0;
    uint8_t trainerClass = 0;
    // P04 creature template immunity: the creature_immunities set this template
    // points at through creature_template.CreatureImmunitiesId, reduced to the
    // two columns that intersect any admitted spell (SchoolMask, 7 bits, and
    // MechanicsMask, 64 bits; the source audit section
    // 6.5 measured DispelTypeMask, Effects, Auras, ImmuneAoE and ImmuneChain to
    // intersect nothing). Creature::LoadTemplateImmunities applies them with the
    // placeholder spell id UINT32_MAX (Creature.cpp:2251), which is how the
    // reference tells template immunity from aura immunity. Zero on a creature
    // without a set, and on any catalog built before the field existed.
    uint8_t immuneSchoolMask = 0;
    uint64_t immuneMechanicsMask = 0;
    // the set's other lists (patch_creature_combat_catalog.py): Effects
    // and Auras, which Creature::LoadTemplateImmunities applies as
    // IMMUNITY_EFFECT and IMMUNITY_STATE (Unit::IsImmunedToSpellEffect) - the
    // taunt immunity of bosses (ATTACK_ME 114, MOD_TAUNT 11) - and ImmuneAoE,
    // which WorldObjectSpellAreaTargetCheck reads to leave the creature out of
    // every area search. Empty on a catalog built before the fields existed.
    std::bitset<165> immuneEffects;
    std::bitset<317> immuneAuras;
    bool immuneAoE = false;
    // creature_classlevelstats.attackpower (UNIT_MOD_ATTACK_POWER's
    // BASE_VALUE, Creature::SelectLevel) and creature_template.DamageModifier:
    // what Creature::CalculateMinMaxDamage turns a change of attack power into,
    // (delta / 14) x 2.0 x DamageModifier on the catalog's 2.0 s swing, the
    // total floored at zero (Unit::GetTotalAttackPowerValue).
    uint32_t attackPower = 0;
    float damageModifier = 1.f;
    // P04 creature_template_resistance, one value per school in the
    // UNIT_FIELD_RESISTANCES order 1..6: holy, fire, nature, frost, shadow,
    // arcane (ObjectMgr.cpp:764-808 into CreatureTemplate::resistance). Negative
    // rows are clamped to zero at compile time, so the uint32 wrap of
    // Unit::GetResistance cannot arise here. Zero without a row.
    std::array<uint16_t,6> resistances{};
    // P05  UNIT_FIELD_COMBATREACH and UNIT_FIELD_BOUNDINGRADIUS, as
    // Creature::SetObjectScale derives them (Creature.cpp:3536-3550):
    // creature_model_info for the chosen display id, scaled by that model row's
    // DisplayScale. `combatReach` is what Unit::IsWithinCombatRange,
    // Unit::GetMeleeRange and Spell::CheckRange add to every range test
    // (Unit.cpp:766-803, Spell.cpp:7301-7396); `boundingRadius` is what
    // Unit::IsWithinBoundaryRadius compares against, floored at MIN_MELEE_REACH
    // (Unit.cpp:820-828), which is the facing check's own escape. Zero on a
    // catalog built previously; localCreatureCombatReach() then substitutes
    // the reference's own DEFAULT_WORLD_OBJECT_SIZE.
    float combatReach = 0, boundingRadius = 0;
};
/// creature_template.npcflag bits, as the server writes them. The catalog is
/// the authority whenever it carries the field; when it does not, the
/// transcription in local_service_npcs_generated.inc stands in - see
/// localEffectiveNpcFlags() in local_services.hpp, which is the only place
/// these should be read from a definition.
inline constexpr uint32_t kLocalNpcFlagTrainer = 0x00000010u;
inline constexpr uint32_t kLocalNpcFlagTrainerClass = 0x00000020u;
inline constexpr uint32_t kLocalNpcFlagTrainerProfession = 0x00000040u;
inline constexpr uint32_t kLocalNpcFlagVendor = 0x00000080u;
inline constexpr uint32_t kLocalNpcFlagVendorAmmo = 0x00000100u;
inline constexpr uint32_t kLocalNpcFlagVendorFood = 0x00000200u;
inline constexpr uint32_t kLocalNpcFlagVendorPoison = 0x00000400u;
inline constexpr uint32_t kLocalNpcFlagVendorReagent = 0x00000800u;
inline constexpr uint32_t kLocalNpcFlagRepair = 0x00001000u;
inline constexpr uint32_t kLocalNpcFlagInnkeeper = 0x00010000u;
inline constexpr uint32_t kLocalNpcFlagBanker = 0x00020000u;
inline constexpr uint32_t kLocalNpcFlagBattlemaster = 0x00100000u;
inline constexpr uint32_t kLocalNpcFlagSpiritHealer = 0x00004000u; // 4.872
inline constexpr uint32_t kLocalNpcFlagAuctioneer = 0x00200000u;

/// Below this height a character has left the world rather than gone somewhere
/// low, and the authority puts them back. The lowest real ground in 3.3.5a is
/// a few hundred units above sea level's zero at worst, so this leaves the
/// whole of the playable world - including the deepest instance floors - well
/// clear of it, and only catches a fall with nothing under it.
inline constexpr float kLocalWorldFloorZ = -2000.0f;
/// 4.1495 GridTerrainData.h MIN_HEIGHT: Map::GetMinHeight's answer where no grid terrain data is loaded. The realm has
/// no terrain (the renderer owns it), so this is the void line for every cell - deviation: with map files the
/// reference uses each cell's own lower plane, which lies higher. The lowest creature spawn of the 3.3.5a world data
/// is z -348 (Northrend), so nothing playable lies below it.
inline constexpr float kLocalVoidMinHeight = -500.0f;
/// 4.1495 FALL_TO_VOID in EnviromentalDamage (DAMAGE_EXHAUSTED 0 ... DAMAGE_FIRE 5, DAMAGE_FALL_TO_VOID 6).
inline constexpr uint8_t kLocalEnvironmentFallToVoid = 6;

/// What the owner's own client reports about how its character is moving.
///
/// The authority owns positions and rules; it does not own terrain. There is no
/// height map, no collision and no liquid in this realm - the renderer holds all
/// three, because it has to draw them - so these two bits are the only way the
/// host can tell a character dropping through the air from one walking down a
/// hill, or one that hit water from one that hit stone. Retail draws the line in
/// exactly the same place: the client sets MOVEMENTFLAG_FALLING and the server
/// keeps the fall height and deals the damage.
///
/// Falling means airborne *and* descending, so the apex of a jump is where a
/// fall starts and a jump on the spot measures no drop at all.
///
/// These arrive with a reported position and are trusted exactly as far: the
/// authority still owns the measurement, the curve and the health, so a client
/// that lies about them can spare itself a fall it had coming and can do
/// nothing whatever to anybody else.
inline constexpr uint8_t kLocalMovementFalling = 0x01;
inline constexpr uint8_t kLocalMovementInLiquid = 0x02;
inline constexpr uint8_t kLocalMovementIndoors = 0x04;
// Player::UpdateUnderwaterState: the head below a water surface (UNDERWATER_INWATER) and the body in magma
// (UNDERWATER_INLAVA), from the client's liquid heights and types.
inline constexpr uint8_t kLocalMovementUnderwater = 0x08;
inline constexpr uint8_t kLocalMovementInLava = 0x10;
// Unit::ProcessTerrainStatusUpdate's liquid aura: bits 5-7 name the LiquidType.dbc row with a SpellId the
// character swims in (localLiquidAuraSlot), so the host applies its spell as long as the character stays in it.
inline constexpr uint8_t kLocalMovementLiquidAuraShift = 5, kLocalMovementLiquidAuraMask = 0xE0;
inline constexpr uint8_t kLocalMovementMask = kLocalMovementFalling | kLocalMovementInLiquid | kLocalMovementIndoors | kLocalMovementUnderwater | kLocalMovementInLava |
    kLocalMovementLiquidAuraMask;
/// The LiquidType.dbc rows (build 12340) whose SpellId the character holds while swimming in them: Naxxramas Slime
/// 21 (28801), Coilfang Raid Water 41 (37025), Hyjal Past Water 61 (42201), Lake Wintergrasp Water 81 (36444), CoA
/// Black Magma 121 and Chamber Magma 141 (57634). Slot zero is no such liquid.
struct LocalLiquidAura { uint32_t liquid, spell; };
inline constexpr std::array<LocalLiquidAura,6> kLocalLiquidAuras{{{21,28801},{41,37025},{61,42201},{81,36444},{121,57634},{141,57634}}};
// slot 7, beyond the auras: the character swims in dark water (MAP_LIQUID_TYPE_DARK_WATER, an ocean chunk
// with the MH2O Deep attribute), which no liquid with a SpellId shares.
inline constexpr uint8_t kLocalLiquidDarkWaterSlot = 7;
inline uint8_t localLiquidAuraSlot(uint32_t liquidType) {
    for(size_t i=0;i<kLocalLiquidAuras.size();++i)if(kLocalLiquidAuras[i].liquid==liquidType)return uint8_t(i+1);
    return 0;
}

/// 4.1546 Fall damage: Player::HandleFall, now in local_environment_rules.hpp (localFallDamage(LocalFallInput)). The
/// earlier transcription gated at 14.57 units with the safe fall already off the height; upstream gates the raw drop
/// at MIN_FALL_DMG_DIST (13.48) and only the formula subtracts the safe fall.

/// Any of the five merchant bits. A creature with one of them sells something.
inline constexpr uint32_t kLocalNpcFlagAnyVendor =
    kLocalNpcFlagVendor | kLocalNpcFlagVendorAmmo | kLocalNpcFlagVendorFood |
    kLocalNpcFlagVendorPoison | kLocalNpcFlagVendorReagent;

// Authored vehicle weapon profiles. Effects are independent of rider stats.
inline constexpr size_t kLocalVehicleAbilities=6;
inline constexpr uint32_t kLocalVehicleNpcCastAbility=0xFFFFFFFFu; // 4.1427
// the duration a creature's endless character aura (npcEndlessCharacterAura) holds with: no countdown, a REMOVE_AURA row or death ends it.
inline constexpr uint32_t kLocalNpcEndlessAuraMs=0x7fffffffu;
// Digging for Treasure Ping (51420): the DUMMY at TARGET_DEST_CASTER / TARGET_UNIT_DEST_AREA_ENTRY of the Glinting Dirt
// (its implicit-target condition, 28362) within 5 yd; Rainspeaker Treasures: See Invisibility's periodic tick at the character.
inline constexpr uint32_t kLocalTreasurePingSpell=51420u, kLocalTreasurePingEntry=28362u;
inline constexpr float kLocalTreasurePingRadius=5.f;
// the invoker casts the runtime applies as the character's own imported aura (the generator's PLAYER_QUEST_AURA_CASTS).
inline constexpr uint32_t kLocalPlayerQuestAuraCasts[]={52214u,50735u, // 4.1641 Frenzyheart Chicken: See Invisibility
    47118u,47150u,47317u,47406u, // 4.1772 the Image of Drakuru's sight auras (MOD_INVISIBILITY_DETECT 7, the Drakuru bunnies' SPELLHIT)
    71450u}; // P14 F6 r5 the Crown Parcel Service Uniform (the clerks' gossip option 10976: kLocalServiceUniform, local_spell_import.hpp)
// P14 F7r5 (the generator's CREATURE_BUFF_CASTS / INVOKER_HIT_DUMMY_SUMMONS): a creature's friendly aura at another creature through TARGET_UNIT_TARGET_ANY
// (Avenging Rage 46305, Rain of Darkness 52149), and a character's summon whose DUMMY at the explicit target is heard by its SPELLHIT row (Gift of the Lich King 58915).
inline constexpr uint32_t kLocalCreatureBuffCasts[]={46305u,52149u};
inline constexpr uint32_t kLocalInvokerHitDummySummons[]={58915u};
// P14 F7r5 (the generator's INVOKER_PARTY_AURA_CASTS): a character's party-area stat aura an invoker cast makes (Spirit of Zandalar 24425).
// P14 F7r6 a stun aura the invoker casts at itself (Dummy Stun 41528, Overlord Mor'ghor's list 2313900): the row owner's aura on the character.
inline constexpr uint32_t kLocalInvokerSelfAuraCasts[]={41528u};
inline constexpr uint32_t kLocalInvokerPartyAuraCasts[]={24425u};
inline bool localInvokerPartyAuraCast(uint32_t spell){return std::find(std::begin(kLocalInvokerPartyAuraCasts),std::end(kLocalInvokerPartyAuraCasts),spell)!=std::end(kLocalInvokerPartyAuraCasts);}
// P14 F7r5 (the generator's CREATURE_TICK_HIT_CASTS): a periodic trigger aura at a creature whose first tick the victim's SPELLHIT row hears (Grip of the Scourge 60212).
inline constexpr uint32_t kLocalCreatureTickHitCasts[]={60212u};
inline bool localCreatureTickHitCast(uint32_t spell){return std::find(std::begin(kLocalCreatureTickHitCasts),std::end(kLocalCreatureTickHitCasts),spell)!=std::end(kLocalCreatureTickHitCasts);}
inline bool localNpcCreatureBuffCast(uint32_t spell){return std::find(std::begin(kLocalCreatureBuffCasts),std::end(kLocalCreatureBuffCasts),spell)!=std::end(kLocalCreatureBuffCasts);}
inline bool localInvokerHitDummySummon(uint32_t spell){return std::find(std::begin(kLocalInvokerHitDummySummons),std::end(kLocalInvokerHitDummySummons),spell)!=std::end(kLocalInvokerHitDummySummons);}
// Strip Detect Drakuru (a 3 s DUMMY at the character, SpellDuration 27): spell_linked_spell's removal at its fade
// (-47122 -> -47118, type 0) takes the matching Envision aura - the strip's own effect is nothing else (generator STRIP_FADE_REMOVALS).
// NOT KEPT: an early end of the strip (death, cancel) - the sight aura goes at the strip's full 3 s.
struct LocalStripFadeRemoval { uint32_t strip, envision, durationMs; };
inline constexpr LocalStripFadeRemoval kLocalStripFadeRemovals[]={{47122u,47118u,3000u},{47308u,47150u,3000u},{47403u,47317u,3000u},{48417u,47406u,3000u}};
// an invoker cast conditioned on a quest taken (conditions 17, CONDITION_QUESTTAKEN): Understanding Ravenspeech 37466
// (Whispers of the Raven God 10607) - the invoker holding the quest gets the triggered 37642, the aura the Prophecy objects'
// SmartAI conditions read (generator PLAYER_QUEST_TAKEN_AURA_CASTS). NOT SHOWN: 37466's TRACK_RESOURCES (the client's minimap).
// a creature's cast at itself whose script puts the aura on every character of a zone (spell_gen_rallying_cry_of_the_
// dragonslayer: Stormwind City 1519, Orgrimmar 1637 on Kalimdor) at most at the level (spell_gen_disabled_above_63).
struct LocalZoneBuffCast { uint32_t spell, zone, kalimdorZone; uint8_t maxLevel; };
inline constexpr LocalZoneBuffCast kLocalZoneBuffCasts[]={{22888u,1519u,1637u,63u}};
// P14 F5r5 a creature's cast at itself whose ally area (TARGET_UNIT_SRC_AREA_ALLY) carries only character conditions: the characters within `radius` yards that
// are Horde (CONDITION_TEAM), at least `minRank` with faction `faction` (CONDITION_REPUTATION_RANK, rank bits 4-7 = 240) and at most `maxLevel`
// (CONDITION_LEVEL) take the aura (generator ZONE_BUFF_CASTS; Warchief's Blessing 16609: Herald of Thrall).
struct LocalAllyBuffCast { uint32_t spell, faction; uint8_t minRank, maxLevel; float radius; bool horde; };
inline constexpr LocalAllyBuffCast kLocalAllyBuffCasts[]={{16609u,76u,4,63,100.f,true}};
// P14 a creature's CAST at its invoker of a buff the character holds as its own imported aura (the generator's PLAYER_BUFF_CASTS):
// WATER_BREATHING, MOD_INCREASE_SWIM_SPEED, WATER_WALK, FEATHER_FALL. NOT kept: the creature's cast bar and power cost.
inline constexpr uint32_t kLocalNpcPlayerBuffCasts[]={30430u,31319u,45328u,52909u,30424u,34906u}; // P14 Mark of Bite 34906
struct LocalPlayerQuestTakenAuraCast { uint32_t spell, quest, aura; };
inline constexpr LocalPlayerQuestTakenAuraCast kLocalPlayerQuestTakenAuraCasts[]={{37466u,10607u,37642u}};
inline constexpr uint32_t kLocalDrakeHuntSpell=46620u; // P15 Red Dragonblood (spell_q11919_q11940_drake_hunt_aura)
inline constexpr uint32_t kLocalBraziersHitSpell=45724u; // 4.1434 Braziers Hit! (spell_braziers_hit)
inline constexpr uint32_t kLocalVehicleScriptedAbility=0xFFFFFFFDu; // 4.1436 a ported SpellScript: creditEntry the script id (local_vehicle_scenes.inc)
// P14 a bar spell's CasterAuraSpell on the hull (Spell::CheckCast: SPELL_FAILED_CASTER_AURASTATE), taken at the cast when consume
// (spell_linked_spell spell -> -aura): Snorri's Throw Snowball 56753 needs Gather Snow 56750 (scripted ability 37).
struct LocalVehicleCasterAura { uint32_t spell, aura; bool consume; };
inline constexpr LocalVehicleCasterAura kLocalVehicleCasterAuras[]={{56753u,56750u,true}};
inline constexpr const LocalVehicleCasterAura* localVehicleCasterAura(uint32_t spell){
    for(const auto& a:kLocalVehicleCasterAuras)if(a.spell==spell)return &a;
    return nullptr;}
inline constexpr uint32_t kLocalVehicleDeliveryAbility=0xFFFFFFFEu; // 4.1430 a delivery: creditEntry for the driver (local_vehicle_quests.hpp)
// a destination ability: the driver's ground point (the client's targeting circle, LocalRealmCommand::dest); the hull
// jumps there (creditEntry & kLocalVehicleDestinationJump: Spell::EffectJumpDest) and / or casts the impact spell there
// (creditEntry & kLocalVehicleDestinationImpactMask, the creature spell runtime's area at the point).
inline constexpr uint32_t kLocalVehicleDestinationAbility=0xFFFFFFFCu;
inline constexpr uint32_t kLocalVehicleDestinationJump=0x80000000u, kLocalVehicleDestinationImpactMask=0x00FFFFFFu;
// P16 the Icecrown gunship cannons (Alliance 36838, Horde 36839): scripted abilities 30 Cannon Blast and 31 Incinerating Blast,
// TARGET_DEST_TRAJ missiles whose destination the driver picks like a destination ability's (SelectImplicitTrajTargets reads the
// client's point); their heat is the hull's energy.
inline constexpr bool localIgbCannonHull(uint32_t entry){return entry==36838u||entry==36839u;}
inline constexpr bool localIgbCannonScript(uint32_t script){return script==30u||script==31u;}
// P14 scripted ability 34: Kartak's Boulder Throw 52272 (TARGET_UNIT_DEST_AREA_ENEMY at the explicit destination, Targets
// TARGET_FLAG_DEST_LOCATION: the client asks for a ground point).
inline constexpr bool localVehicleDestScript(uint32_t script){return localIgbCannonScript(script)||script==34u;}
// The client's targeting circle for an ability: a destination ability's, or the gunship cannons' and Boulder Throw's.
inline constexpr bool localVehicleAbilityGroundTargeted(uint32_t hitEntry,uint32_t creditEntry){
    return hitEntry==kLocalVehicleDestinationAbility||(hitEntry==kLocalVehicleScriptedAbility&&localVehicleDestScript(creditEntry));}
// P14 a missile whose impact is a ground aura (the generator's GROUND_IMPACT_ABILITY): Spell::EffectTriggerMissileSpell's
// PERSISTENT_AREA_AURA of PERIODIC_DAMAGE at the landing point - the runtime's vehicle ground zone ticks the ability's damage
// on the driver's enemies within its areaRadius every amplitude for the duration; without a projectile the zone is at the hull
// at once (PERSISTENT_AREA_AURA at TARGET_SRC_CASTER, Stormhoof's 56897). creditEntry: the amplitude in ms above
// kLocalVehicleGroundTickShift, below it the duration in kLocalVehicleGroundDurationUnitMs (Blight Bomb 48211, Incendiary
// Rocket 66541).
inline constexpr uint32_t kLocalVehicleGroundImpactAbility=0xFFFFFFFBu;
inline constexpr uint32_t kLocalVehicleGroundTickShift=16, kLocalVehicleGroundDurationUnitMs=100;
inline constexpr uint32_t localVehicleGroundTickMs(uint32_t credit){return credit>>kLocalVehicleGroundTickShift;}
inline constexpr uint32_t localVehicleGroundDurationMs(uint32_t credit){return (credit&0xFFFFu)*kLocalVehicleGroundDurationUnitMs;}
inline constexpr bool validLocalVehicleGroundTiming(uint32_t credit){
    const uint32_t tick=localVehicleGroundTickMs(credit),duration=localVehicleGroundDurationMs(credit);
    return tick>=100&&tick<=60000&&duration>=tick&&duration<=600000;
}
inline constexpr size_t kLocalMaxVehicleGroundZones=64;
// P14 the Flame Leviathan siege vehicles (boss_flame_leviathan.cpp). Passenger Loaded (62340): the Salvaged Demolisher's marker
// while a character rides its catapult seat - Hurl Boulder 62306 and Hurl Pyrite 62490 want it absent
// (ExcludeCasterAuraSpell), Throw Passenger 62324 present (CasterAuraSpell).
inline constexpr uint32_t kLocalPassengerLoadedSpell=62340u;
inline constexpr uint32_t kLocalPassengerLoadedExcluded[]={62306u,62490u};
// A launch's POWER_BURN of a seat creature's energy: Hurl Pyrite's Remove Pyrite 62474 at TARGET_UNIT_PASSENGER_1 (the
// Demolisher Mechanic Seat), 5 energy.
struct LocalVehicleSeatBurn { uint32_t spell; uint8_t seat; uint32_t amount; };
inline constexpr LocalVehicleSeatBurn kLocalVehicleSeatBurns[]={{62490u,1u,5u}};
inline const LocalVehicleSeatBurn* localVehicleSeatBurn(uint32_t spell){for(const auto& b:kLocalVehicleSeatBurns)if(b.spell==spell)return &b;return nullptr;}
struct LocalVehicleAbility {
    uint32_t spellId=0,powerCost=0,cooldownMs=0,damage=0,repair=0;
    uint8_t seatMask=0;
    float range=0;
    float projectileSpeed=0,projectileGravity=0,projectileRadius=.5f;
    uint32_t projectileLifetimeMs=0;
    uint32_t castTimeMs=0;
    float areaRadius=0;
    uint8_t schoolMask=kLocalVehiclePhysicalSchool;
    LocalVehiclePowerType powerType=LocalVehiclePowerType::Energy;
    bool interruptOnMove=true;
    // a quest ability: the nearest living creature of hitEntry within range hears the DUMMY (SmartAI SPELLHIT),
    // the driver gains KilledMonsterCredit(creditEntry).
    uint32_t hitEntry=0,creditEntry=0;
    // hitEntry kLocalVehicleNpcCastAbility: the hull casts spellId as a creature casts its own spells
    // (Impl::vehicleNpcCast) - creditEntry 1: at the driver's target, 0: at itself.
    // creditEntry 2: a possessed creature's ported bar spell (Impl::possessAbility).
    // P14 creditEntry 4: an ability at TARGET_UNIT_VEHICLE - the vehicle the seat rides casts it at itself (vehicle_base_row).
    // P14 creditEntry 5: a positive spell at TARGET_UNIT_TARGET_ALLY - at the driver's targeted friendly creature, else the hull.
};
struct LocalVehicleKit {
    uint32_t id=0,maxPower=0,regenPerSecond=0; // 4.1505 a Mana kit: regenPerSecond is the mana per 2 s tick
    LocalVehiclePowerType powerType=LocalVehiclePowerType::Energy; // 4.1505 Mana when an ability pays mana (catalog load)
    float minPitch=-1.4f,maxPitch=1.4f,muzzleHeight=1.5f;
    std::array<LocalVehicleAbility,kLocalVehicleAbilities> abilities{};
};
inline constexpr size_t kLocalMaxVehicleProjectiles=16;
struct LocalVehicleProjectile {
    uint32_t id=0,spellId=0,mapId=0,instanceId=0,phaseMask=0,remainingMs=0;
    uint64_t sourceGuid=0,ownerGuid=0;
    float x=0,y=0,z=0,vx=0,vy=0,vz=0,gravity=0;
    // Authority only; never decoded from a guest command or a save.
    uint64_t sourceEpoch=0;
    uint32_t damage=0;
    float radius=0,traveled=0,maxRange=0,areaRadius=0;
    uint8_t schoolMask=kLocalVehiclePhysicalSchool;
    uint32_t groundTiming=0; // P14 authority only: a ground impact's creditEntry (kLocalVehicleGroundImpactAbility), 0 a direct hit
};
inline constexpr size_t kLocalMaxVehicleCasts=16;
struct LocalVehicleCast {
    uint64_t sourceGuid=0,ownerGuid=0,targetGuid=0;
    uint32_t spellId=0,remainingMs=0,totalMs=0,mapId=0,instanceId=0,phaseMask=0;
    uint8_t slot=0,seat=0;
    // P14 the hull's Vehicle.dbc id and bar entry (localVehicleBarEntry): a summoned hull has no catalog spawn row to find its
    // kit by, so the view names it (localVehicleCastAbility).
    uint32_t hullEntry=0,hullVehicleId=0;
    // Authority-only lifecycle and launch snapshots. The LAN deck omits these.
    uint64_t sourceEpoch=0,targetEpoch=0;
    uint32_t ownerPositionRevision=0;
    float sourceX=0,sourceY=0,sourceZ=0,sourceOrientation=0,aimYaw=0,aimPitch=0;
    // P14 (authority-only) a destination ability's ground point, kept for the end of its cast bar.
    bool hasDest=false;float destX=0,destY=0,destZ=0;
};
// 2.39: a spawn's default movement (creature.MovementType / wander_distance,
// creature_addon.path_id) and one waypoint_data node of a patrol path.
struct LocalSpawnMotion {
    uint8_t movementType = 0;   // 1 random within wanderDistance, 2 the waypoint path
    uint16_t currentWaypoint = 0;
    float wanderDistance = 0;
    uint32_t pathId = 0;
};
struct LocalWaypointNode {
    float x = 0, y = 0, z = 0, orientation = 0;
    bool hasOrientation = false, smooth = false;
    uint32_t delayMs = 0;
    uint8_t moveType = 0;       // 0 walk, 1 run, 2 land, 3 takeoff
    uint16_t id = 0;            // waypoint_data.point (MovementInform's data)
};
struct LocalNpcSpawn {
    uint32_t id = 0, entry = 0, mapId = 0;
    float x = 0, y = 0, z = 0, orientation = 0;
    // Zero required/excluded masks mean unphased.  These are evaluated per
    // player, so LAN peers in different phases can receive different NPC decks.
    uint32_t requiredPhaseMask = 0, excludedPhaseMask = 0;
    // 5.4: optional authority-owned scripted vehicle attached to this spawn.
    // vehicleId is the script-visible identity; seats are 0..seatCount-1.
    uint32_t vehicleId = 0;
    uint8_t vehicleSeatCount = 0, vehicleControllerSeat = 0;
    std::array<std::array<float,3>,8> vehicleSeatOffsets{};
    // 2.39: the default movement (creature.MovementType: 1 random within
    // wanderDistance of the spawn, 2 the creature_addon path starting at
    // currentWaypoint) the catalog's motion table carries.
    uint8_t movementType = 0;
    uint16_t currentWaypoint = 0;
    float wanderDistance = 0;
    uint32_t pathId = 0;
};
inline constexpr size_t kLocalMaxNpcSnares = 8;
// the players one cast can reach: a chain heal's three, a party area's
// members (a raid's forty at most).
inline constexpr size_t kLocalMaxAreaPlayers = 40;
inline constexpr size_t kLocalMaxNpcControls = 4;
inline constexpr size_t kLocalMaxNpcBuffs = 16;
// Four diminishing groups are reachable from the admitted spells; eight leaves
// headroom without pretending to the reference's twenty-one.
inline constexpr size_t kLocalMaxNpcDiminishing = 8;
// Named for the two places the importer already compared against a bare number.
inline constexpr uint8_t kLocalMechanicSilenced = 9;
// SPELL_PREVENTION_TYPE_SILENCE. Read from the spell being prevented.
inline constexpr uint8_t kLocalPreventionSilence = 1;
// SPELL_PREVENTION_TYPE_PACIFY (UNIT_FLAG_PACIFIED: SPELL_FAILED_PACIFIED).
inline constexpr uint8_t kLocalPreventionPacify = 2;
inline constexpr uint8_t kLocalMechanicStunned = 12;
inline constexpr uint8_t kLocalMechanicBleed = 15;
// AURA_INTERRUPT_FLAG_TAKE_DAMAGE. The reference's rule 1 is binary: no
// threshold and no chance, and it fires before the zero-damage early-out.
inline constexpr uint32_t kLocalAuraInterruptTakeDamage = 0x2u;
// SpellAuraInterruptFlags a creature's own auras answer to (SpellDefines.h).
inline constexpr uint32_t kLocalAuraInterruptHitBySpell = 0x1u, kLocalAuraInterruptCast = 0x4u, kLocalAuraInterruptMove = 0x8u,
    kLocalAuraInterruptTurning = 0x10u, kLocalAuraInterruptMeleeAttack = 0x1000u, kLocalAuraInterruptSpellAttack = 0x2000u,
    kLocalAuraInterruptDirectDamage = 0x01000000u, kLocalAuraInterruptLeaveCombat = 0x80000000u;
inline constexpr size_t kLocalMaxNpcDamageAuras = 8;
// spell_warl_drain_soul: SPELL_WARLOCK_CREATE_SOULSHARD (43836, CREATE_ITEM
// 6265), SPELL_WARLOCK_GLYPH_OF_DRAIN_SOUL_AURA (58070) and its MiscValue.
inline constexpr uint32_t kLocalCreateSoulshardSpell = 43836, kLocalSoulShardItem = 6265, kLocalGlyphOfDrainSoulAura = 58070;
inline constexpr uint32_t kLocalGlyphOfDrainSoulPct = 12;
// spell_pal_lay_on_hands: rank 1 and Glyph of Divinity's aura.
inline constexpr uint32_t kLocalLayOnHandsR1 = 633, kLocalGlyphOfDivinityAura = 54939;
// Berserk (spell_dru_berserk), Tiger's Fury's ExcludeCasterAuraSpell.
inline constexpr uint32_t kLocalBerserkAura = 50334;
// SPELL_PRIEST_GLYPH_OF_CIRCLE_OF_HEALING.
inline constexpr uint32_t kLocalGlyphOfCircleOfHealingAura = 55675;
inline constexpr uint32_t kLocalGlyphOfWildGrowthAura = 62970; // 4.53 spell_dru_wild_growth: 6 targets
// spell_ranks: Holy Shock (20473), its damage (25912) and heal (25914) by rank.
struct LocalHolyShockRank { uint32_t spell, damage, heal; };
inline constexpr LocalHolyShockRank kLocalHolyShockRanks[] = {
    {20473,25912,25914},{20929,25911,25913},{20930,25902,25903},{27174,27176,27175},
    {33072,33073,33074},{48824,48822,48820},{48825,48823,48821}};
inline const LocalHolyShockRank* localHolyShockRank(uint32_t spell) {
    for(const auto& r:kLocalHolyShockRanks)if(r.spell==spell)return &r;
    return nullptr;
}
// spell_ranks: Penance (47540), its damage channel (47758) and heal channel (47757) by rank.
struct LocalPenanceRank { uint32_t spell, damageChannel, healChannel; };
inline constexpr LocalPenanceRank kLocalPenanceRanks[] = {
    {47540,47758,47757},{53005,53001,52986},{53006,53002,52987},{53007,53003,52988}};
inline const LocalPenanceRank* localPenanceRank(uint32_t spell) {
    for(const auto& r:kLocalPenanceRanks)if(r.spell==spell)return &r;
    return nullptr;
}
// the hunter traps' GAMEOBJECT_TYPE_TRAP templates (gameobject_template
// at the pin, every one type 6 with data2 diameter 5, data3 its spell, data4
// trap type 1 - gone after its cast -, data5 cooldown 0, data6 autoCloseTime 0
// - the hunter trap search of GameObject::Update - and data7 startDelay 1 s).
struct LocalHunterTrapObject { uint32_t entry=0, spell=0, displayId=0; };
inline constexpr LocalHunterTrapObject kLocalHunterTrapObjects[] = {
    {164638,13797,3074},{164872,14298,3074},{164873,14299,3074},{164874,14300,3074},{164875,14301,3074},{181030,27024,3074},
    {189318,49053,3074},{189319,49054,3074},
    {164839,13812,3072},{164879,14314,3072},{164880,14315,3072},{181031,27026,3072},{189321,49064,3072},{189322,49065,3072},
    {2561,3355,3071},{164876,14308,3071},{164877,14309,3071},{164639,63487,3073},{183957,45145,7205},{193771,60210,3071}};
// the GAMEOBJECT_TYPE_SPELLCASTER templates (22) a trainer spell's
// TRANS_DOOR places (the mage's portals), from generate_npc_spell_profiles.py.
// and those of the consumables' TRANS_DOOR (a SPELLCASTER whose spell
// creates an item, a GENERIC decoration), from generate_item_spellcaster_objects.py.
// a trainer spell's SUMMONING_RITUAL object and the SPELLCASTER table its
// ritual spell places (tools/local_realm/generate_ritual_objects.py).
struct LocalRitualObject { uint32_t entry=0, displayId=0; float size=1.f; uint32_t participants=0, grouped=0, ritualSpell=0,
    table=0, tableDisplay=0; float tableSize=1.f; uint32_t tableSpell=0, charges=0, partyOnly=0;
    // go_soulwell: the healthstone by the owner's Improved Healthstone rank.
    uint32_t soulwell=0; std::array<uint32_t,3> stones{}; float tableDistance=0.f; uint32_t tableLifetimeMs=0; };
inline constexpr LocalRitualObject kLocalRitualObjects[] = {
#include "game/local_ritual_objects_generated.inc"
};
inline const LocalRitualObject* localRitualObject(uint32_t entry) {
    for(const auto& o:kLocalRitualObjects)if(o.entry==entry)return &o;
    return nullptr;
}
/// 4.171 the ritual whose table (a Soulwell) is this object.
inline const LocalRitualObject* localRitualTable(uint32_t entry) {
    for(const auto& o:kLocalRitualObjects)if(o.table==entry)return &o;
    return nullptr;
}
inline constexpr uint32_t kLocalPrismaticSocketEnchant = 3729; // P13 SpellItemEnchantment 3729: ITEM_ENCHANTMENT_TYPE_PRISMATIC_SOCKET (the Eternal Belt Buckle's)
inline constexpr uint32_t kLocalDisarmTrapSpell = 1842; // 4.172 Spell::EffectOpenLock's trap arm
inline constexpr uint32_t kLocalImprovedHealthstoneR1 = 18692, kLocalImprovedHealthstoneR2 = 18693; // go_soulwell
struct LocalPortalObject { uint32_t entry=0, spell=0, displayId=0, charges=0, partyOnly=0, allowMounted=0, type=22; float size=0.f; };
inline constexpr LocalPortalObject kLocalPortalObjects[] = {
#include "game/local_portal_objects_generated.inc"
#include "game/local_item_spellcaster_objects_generated.inc"
};
inline const LocalPortalObject* localPortalObject(uint32_t entry) {
    for(const auto& o:kLocalPortalObjects)if(o.entry==entry)return &o;
    return nullptr;
}
// the consumable objects' SCRIPT_EFFECT spells: what they cast at the
// user, triggered (spell_scripts SCRIPT_COMMAND_CAST_SPELL, or
// Spell::EffectScriptEffect's 61263 arm) - the feasts' Refreshment.
struct LocalObjectScriptCast { uint32_t spell=0; std::array<uint32_t,3> casts{}; };
inline constexpr LocalObjectScriptCast kLocalObjectScriptCasts[] = {
#include "game/local_object_script_casts_generated.inc"
};
inline const LocalObjectScriptCast* localObjectScriptCast(uint32_t spell) {
    for(const auto& o:kLocalObjectScriptCasts)if(o.spell==spell)return &o;
    return nullptr;
}
// a looted chest's linked trap (GameObject::Use CHEST: GetLinkedTrap()->Use(user) - the trap casts its
// spell at the looter): the reviewed TBC herb traps. Dreaming Glory 28698 (spell_scripts CAST_SPELL 28694 on the
// target), Netherbloom 28702 (spell_gen_netherbloom: 25 % a random pollen 28703-28707 unless one is held) and
// Mana Thistle 28718 (its own ENERGIZE at the looter).
// P16 radius > 0: the trap's spell is an area at TARGET_SRC_CASTER around the trap (GameObject::CastSpell's trigger at the object):
// applied at every character within the radius (+ its combat reach, WorldObject::IsWithinDist3d) in line of sight, the looter too.
struct LocalChestTrapCast { uint32_t trapSpell=0; uint8_t chancePct=100; bool exclusive=false; std::array<uint32_t,5> casts{}; uint8_t count=0; float radius=0; };
inline constexpr LocalChestTrapCast kLocalChestTrapCasts[] = {
    {28698u, 100, false, {28694u, 0u, 0u, 0u, 0u}, 1},
    {28702u, 25, true, {28703u, 28704u, 28705u, 28706u, 28707u}, 5},
    {28718u, 100, false, {28718u, 0u, 0u, 0u, 0u}, 1},
    // the Brightly Colored Egg's Easter Egg Trap: spell_summon_noblegarden_bunny_controller's CheckCast passes
    // roll_chance_i(5), then the hit player casts Noblegarden Bunny (61734) on itself (EFFECT_1's invisible
    // controller 32784 carries nothing the realm shows).
    {61712u, 5, false, {61734u, 0u, 0u, 0u, 0u}, 1},
    // the lockbox traps (GAMEOBJECT_TYPE_TRAP data3 at the looter): Touch of Zanzil (the Duskwood Chest, Gallywix's
    // Lockbox: MOD_STAT -15 agility; P13 held by the looter, chestTrapAura) and Haunted (Davil's Libram: its periodic trigger of the
    // serverside 17694; P13 held by the looter, its 17694 from spell_dbc - local_server_summon_spells_generated.inc).
    {9991u, 100, false, {9991u, 0u, 0u, 0u, 0u}, 1},
    {18347u, 100, false, {18347u, 0u, 0u, 0u, 0u}, 1},
    // the Strange Lockbox Agility Trap (177793): 19727, MOD_INCREASE_SWIM_SPEED -50 % at the looter (Trial of the
    // Sea Lion 30 / 272's Half Pendant of Aquatic Agility). P13 held by the looter (chestTrapAura).
    {19727u, 100, false, {19727u, 0u, 0u, 0u, 0u}, 1},
    // P16 the Magenta Cap Clusters' trap (128196, Uldaman; patch_instance_catalog INSTANCE_CHEST_TRAP_SPELLS): Magenta Cap
    // Sickness 10136 at the looter (MOD_STAT -10 all stats, 150-250 nature damage). P13 held by the looter with the damage (chestTrapAura).
    {10136u, 100, false, {10136u, 0u, 0u, 0u, 0u}, 1},
    // P16 Warpwood Pod - Root's trap (179527, linked to the Warpwood Pods 179526 of Dire Maul; patch_instance_catalog
    // INSTANCE_CHEST_TRAP_SPELLS): 22800 at the user (MOD_ROOT and PERIODIC_DAMAGE, TARGET_UNIT_TARGET_ENEMY, 8 s).
    {22800u, 100, false, {22800u, 0u, 0u, 0u, 0u}, 1},
    // P16 the Karazhan Sealed Tomes' traps (181831 / 181842 / 181844 of the tomes 181833 / 181841 / 181843; patch_instance_catalog
    // INSTANCE_CHEST_TRAP_SPELLS): 30765 / 30763 / 30766 (MOD_STAT -50 intellect / agility / spirit, 2 min) at every unit within
    // 10 yd of the trap (TARGET_UNIT_SRC_AREA_ENTRY, SpellRadius 10, no conditions row). Deviation: characters alone - a creature
    // within it changes nothing (Creature::UpdateStats returns true, StatSystem.cpp:1034), a pet is not reached.
    {30763u, 100, false, {30763u, 0u, 0u, 0u, 0u}, 1, 10.f},
    {30765u, 100, false, {30765u, 0u, 0u, 0u, 0u}, 1, 10.f},
    {30766u, 100, false, {30766u, 0u, 0u, 0u, 0u}, 1, 10.f},
    // P16 the Stratholme Supply Crates' Plague Mist (trap 175537 of the crates 176309; patch_instance_catalog INSTANCE_CHEST_TRAP_SPELLS):
    // 16432 at every enemy within 10 yd of the trap (TARGET_UNIT_SRC_AREA_ENEMY), the looter its original caster. Deviation, as the
    // Sealed Tomes': characters alone (GameObject::CastSpell's trigger of faction 14 finds the characters; their pets are not reached).
    {16432u, 100, false, {16432u, 0u, 0u, 0u, 0u}, 1, 10.f},
};
inline const LocalChestTrapCast* localChestTrapCast(uint32_t trapSpell) {
    for(const auto& t:kLocalChestTrapCasts)if(t.trapSpell==trapSpell)return &t;
    return nullptr;
}
// the profession specializations (SpellEffect TRADE_SKILL alone): Blacksmithing's Weaponsmith / Armorsmith
// and its masters, Leatherworking's Dragonscale / Elemental / Tribal, Tailoring's Spellfire / Mooncloth / Shadoweave,
// Engineering's Gnomish / Goblin, Alchemy's masteries.
inline constexpr uint32_t kLocalProfessionSpecializations[] = {9787u, 9788u, 10656u, 10658u, 10660u, 17039u, 17040u, 17041u, 20219u, 20222u,
                                                              26797u, 26798u, 26801u, 28672u, 28675u, 28677u};
inline bool localChestTrapChild(uint32_t spell) {
    for(const auto& t:kLocalChestTrapCasts)for(uint8_t k=0;k<t.count;++k)if(t.casts[k]==spell)return true;
    return false;
}
inline bool localObjectScriptCastTarget(uint32_t spell) {
    for(const auto& o:kLocalObjectScriptCasts)for(const auto cast:o.casts)if(cast&&cast==spell)return true;
    return false;
}
// spell_item_feast: the feast's SCRIPT_EFFECT is Unit::TextEmote of its
// "prepares a feast" broadcast text - nothing but a chat line.
// P15 and the Bountiful Feast's (66476): a SCRIPT_EFFECT nothing handles.
inline bool localFeastSpell(uint32_t id) { return id==57301||id==57426||id==58465||id==58474||id==66476; }
inline constexpr uint32_t kLocalObjectTypeSpellcaster = 22;
inline constexpr uint32_t kLocalObjectTypeSummoningRitual = 18; // 4.170
inline constexpr uint32_t kLocalObjectTypeMeetingStone = 23; // 4.368
inline constexpr uint32_t kLocalRecentlyBandagedSpell = 11196; // 4.155 spell_gen_bandage
// spell_pri_lightwell's Lightwell creatures and their Lightwell Renew
// ranks, Lightwell Charges (59907), Glyph of Lightwell (55673, +20 % healing,
// its EFFECT_0 value) and the creatures' one creature_template_model display.
struct LocalLightwellRank { uint32_t entry, renew; };
inline constexpr LocalLightwellRank kLocalLightwellRanks[] = {
    {31897,7001},{31896,27873},{31895,27874},{31894,28276},{31893,48084},{31883,48085}};
inline const LocalLightwellRank* localLightwellRank(uint32_t entry) {
    for(const auto& r:kLocalLightwellRanks)if(r.entry==entry)return &r;
    return nullptr;
}
inline constexpr uint32_t kLocalLightwellChargesSpell = 59907, kLocalGlyphOfLightwell = 55673, kLocalLightwellDisplay = 27769;
inline constexpr int32_t kLocalGlyphOfLightwellPct = 20;
// the glyph auras only a spell script reads (local_glyph_import.hpp).
inline bool localScriptReadGlyph(uint32_t spell) {
    switch(spell){case 55456:case 55675:case 55673:case 58070:case 58059:case 62970:
        case 55692:case 55682:case 56826: // 4.174 Smite, Shadow Word: Death, Steady Shot
        case 57862:case 57958:case 57979: // 4.175 Thorns, Blessing of Might / Wisdom
        case 56369: // 4.175 Fire Blast
        case 58382: // 4.177 Victory Rush
        case 56372: // 4.188 Ice Block (spell_mage_glyph_of_ice_block)
        case 55672: // 4.188 Power Word: Shield (Aura::HandleAuraSpecificMods)
        case 55440: // 4.188 Healing Wave (spell_sha_glyph_of_healing_wave)
        case 56841: // 4.190 Arcane Shot (spell_hun_glyph_of_arcane_shot)
        case 63310: // 4.444 Shadowflame (63311 at the target hit)
        case 58677: // 4.940 Death's Embrace (spell_proc of 47633's heal: 58679, 20 runic power)
        case 56364: // 4.446 Remove Curse (60803 at the target)
        case 70937: // 4.900 Eternal Water (spell_mage_summon_water_elemental: the permanent elemental)
        case 63280: // 4.918 Totem of Wrath (spell_sha_totem_of_wrath: 63283 at 30 % of the totem's aura)
        case 54821: // 4.447 Rake (54820 at the creature hit)
        case 58104: // 4.448 Enduring Victory (Victorious +5 s)
        case 58033: // 4.449 Safe Fall (+10 safe-fall height)
        case 56820: // 4.450 Crippling Poison (+20 % proc chance)
        case 59289: // 4.452 Ghost Wolf (1 % health every 5 s in the form)
        case 63312: // 4.453 Soul Link (+5 % damage split)
        case 55445: // 4.454 Windfury Weapon (+2 % proc chance)
        case 54810: // 4.460 Frenzied Regeneration (+20 % healing taken during it)
        case 55451: // 4.458 Flametongue Weapon (+2 % spell crit per imbued hand)
        case 55439: // 4.455 Earthliving Weapon: +5 on the passives' ProcChance 100 - spell_sha_earthliving_weapon's CheckProc rolls its own 20 %, so no effect
        case 58228: // 4.441 Shadowfiend (58227 mana when it is killed)
        case 63093: // 4.440 Mirror Image (65047, a fourth image)
        case 56845: // 4.438 Freezing Trap (61394 as the trap's freeze ends)
        case 58039: // 4.437 Blurred Speed (61922 water walking with Sprint)
        case 58386: // 4.436 Overpower (68051 on a parried melee attack)
        case 62259: // 4.435 Death Grip (cooldown reset on an XP kill)
        case 54937: // 4.434 Holy Light (54968 around the target)
        case 55689: // 4.433 Shadow (61792 on a non-periodic magic critical)
        case 54925: // 4.432 Seal of Command (68082 on Judgement of Command's hit)
        case 58357: // 4.431 Heroic Strike (PROC_TRIGGER_SPELL_WITH_VALUE 58362 on a critical strike)
        case 54754: // 4.190 Rejuvenation (spell_dru_glyph_of_rejuvenation)
        case 56800:case 54815:case 54845:case 58642: // 4.193 Backstab, Shred, Starfire, Scourge Strike (duration scripts)
        case 55680: // 4.192 Prayer of Healing (spell_pri_glyph_of_prayer_of_healing)
        case 63279: // 4.192 Earth Shield (spell_sha_earth_shield::CalculateAmount)
        case 58388: // 4.191 Devastate (EffectWeaponDmg ModStackAmount)
        case 55677: // 4.191 Dispel Magic (spell_pri_glyph_of_dispel_magic; its trigger column names the heal)
        case 59336: // 4.188 Death Strike: EffectWeaponDmg reads EFFECT_1, which the glyph lacks (inert)
        case 58657:case 59332: // 4.187 Plague Strike, Blood Strike (SpellEffects.cpp EffectWeaponDmg)
        // a DUMMY no reference code or table reads (socketable, inert there too):
        // Trueshot Aura, the Forest Lynx, the Bear Cub, the Black Wolf, Envenom.
        case 56842:case 58133:case 58136:case 58134:case 64199:
        case 54824:case 56235:case 62971: // 4.402 Swiftmend, Conflagrate (keep the aura), Nourish (spell_dru_nourish)
        case 56377:case 63248: // 4.403 Ice Lance (SpellDamageBonusDone), Pain Suppression (Spell::CheckCasterAuras)
        case 54832: // 4.404 Innervate (spell_dru_glyph_of_innervate -> 54833)
        case 56216:case 63332: // 4.846 Siphon Life (spell_warl_siphon_life +25 %), Unholy Blight (+40 % of the periodic)
        case 56250:case 56247: // 4.846 Succubus (spell_warl_seduction), Voidwalker (spell_warl_voidwalker_pet_passive)
        case 56805:case 55685:case 59307: // 4.846 Vigor (+10 energy with the talent), Spirit of Redemption (+6 s), Corpse Explosion (+5 yd)
        case 56367:case 57870: // 4.847 Mana Gem (+40 % Replenish Mana), Mend Pet (57894: 2 % happiness a tick)
        case 52648: // 4.847 the Penguin (4.991 the sheep's model 26452)
        case 54938:case 54924:case 56856: // 4.848 Avenging Wrath (Hammer of Wrath -50 % cooldown in it), Spiritual Attunement (+2 %), the Hawk (+6 % Quick Shots)
        case 56374: // 4.849 Icy Veins (the slows off at its cast)
        case 56847:case 54831: // 4.849 Frost Trap (+2 yd), Hurricane (20 % slow; its DOT modifier finds no periodic damage)
        case 57856:case 58079: // 4.870 Aquatic Form, Unending Breath: the swim speed Unit::UpdateSpeed reads (the client's movement)
        case 58038: // 4.856 Vanish (the Vanish aura's speed +30 %, its synthesized child)
        case 58081: // 4.856 Kilrogg (the eye moves 50 % faster: client steering, PossessMove bound)
        case 56218: // 4.846 Corruption (spell_proc 56218: a Corruption tick, its own 4 %, Shadow Trance)
        case 63320: // 4.405 Life Tap (spell_warl_glyph_of_life_tap -> 63321)
        case 58375: // 4.406 Blocking (spell_warr_glyph_of_blocking -> 58374)
        case 63057: // 4.407 Barkskin (spell_dru_glyph_of_barkskin -> 63058)
        case 58625:case 63225: // 4.408 Icebound Fortitude, Salvation (damage taken scripts)
        case 55441:case 56819: // 4.410 Mana Tide (spell_sha_mana_tide_totem), Preparation (spell_rog_preparation)
        case 63086: // 4.412 Raptor Strike (spell_proc -> 63087)
        case 58616: // 4.413 Heart Strike (spell_proc -> 58617)
        case 58372: // 4.414 Hamstring (spell_proc -> 58373)
        case 58620: // 4.415 Chains of Ice (spell_proc -> 58621)
        case 59327: // 4.416 Rune Tap (spell_proc -> 59754)
        case 58364: // 4.418 Revenge (spell_proc -> 58363)
        case 63335: // 4.419 Howling Blast (spell_proc -> Frost Fever)
        case 56375: // 4.420 Polymorph (spell_mage_glyph_of_polymorph)
        case 55681: // 4.417 Shadow Word: Pain (spell_proc -> 71132, SpellEffects 1 % create mana)
        case 55687:return true;default:return false;} // 4.178 Shadow Word: Pain (Mind Flay)
}
inline constexpr uint32_t kLocalGlyphOfIceBlock = 56372, kLocalGlyphOfPowerWordShield = 55672, kLocalGlyphOfHealingWave = 55440, kLocalGlyphOfArcaneShot = 56841, kLocalGlyphOfRejuvenation = 54754, kLocalGlyphOfDispelMagic = 55677, kLocalGlyphOfDevastate = 58388, kLocalGlyphOfEarthShield = 63279, kLocalGlyphOfPrayerOfHealing = 55680; // 4.188-4.192
inline constexpr uint32_t kLocalGlyphOfBackstab = 56800, kLocalGlyphOfShred = 54815, kLocalGlyphOfStarfire = 54845, kLocalGlyphOfScourgeStrike = 58642; // 4.193
inline constexpr uint32_t kLocalGlyphOfPlagueStrike = 58657, kLocalGlyphOfBloodStrike = 59332; // 4.187
inline constexpr uint32_t kLocalGlyphOfFireBlast = 56369, kLocalGlyphOfVictoryRush = 58382, kLocalGlyphOfShadowWordPain = 55687; // 4.175, 4.177, 4.178
inline constexpr uint32_t kLocalGlyphOfThorns = 57862, kLocalGlyphOfBlessingOfMight = 57958, kLocalGlyphOfBlessingOfWisdom = 57979; // 4.175
inline constexpr uint32_t kLocalGlyphOfSmite = 55692, kLocalGlyphOfShadowWordDeath = 55682, kLocalGlyphOfSteadyShot = 56826; // 4.174
inline constexpr uint32_t kLocalReincarnationPassive = 20608, kLocalReincarnationSpell = 21169, kLocalGlyphOfRenewedLife = 58059; // 4.167
// ObjectDefines.h INTERACTION_DISTANCE: GameObject::GetInteractionDistance of a SPELLCASTER.
inline constexpr float kLocalObjectInteractionDistance = 5.5f;
inline constexpr float kLocalHunterTrapRadius = 2.5f;             // data2 5 / 2
inline constexpr uint32_t kLocalHunterTrapStartDelayMs = 1000;    // data7 1 s
inline const LocalHunterTrapObject* localHunterTrapObject(uint32_t entry) {
    for(const auto& t:kLocalHunterTrapObjects)if(t.entry==entry)return &t;
    return nullptr;
}
inline constexpr size_t kLocalMaxNpcStormstrikeAuras = 8;
struct LocalNpcStormstrikeAura {
    uint32_t spellId=17364,remainingMs=0;
    uint64_t casterGuid=0;
    uint8_t charges=4;
    uint32_t casterRevision=0; // Authority-only encounter lifecycle.
};
// a character's SPELL_AURA_MOD_TAUNT on a creature (authority-only):
// ThreatManager::TauntUpdate gives the caster of the last applied taunt the
// taunt state, which ReselectVictim prefers over any threat.
struct LocalNpcTaunt {
    uint64_t casterGuid=0, order=0;
    uint32_t spellId=0, remainingMs=0;
    bool operator==(const LocalNpcTaunt&) const = default;
};
inline constexpr size_t kLocalMaxNpcTaunts=16;
struct LocalNpcSnare {
    uint32_t spellId=0, remainingMs=0;
    uint64_t casterGuid=0;
    uint8_t percent=0;
    uint32_t casterRevision=0; // Authority-only: travel cancels the old encounter effect.
    // Authority-only: a slow its aura lifts every interval (Chains of Ice).
    uint8_t decayPct=0;uint32_t decayIntervalMs=0,decayElapsedMs=0;
    uint8_t critForCasterPct=0; // 4.776 Authority-only: the aura's MOD_CRIT_CHANCE_FOR_CASTER (Point of No Escape)
};
// P04: a control applied to an owned creature. Transient authority and LAN
// state, never character-save data, exactly like LocalNpcSnare. UNIT_STATE_ROOT
// is deliberately absent: the reference keeps root outside UNIT_STATE_CONTROLLED
// and a rooted unit still swings, casts and turns, so root is not a control
// this list models.
// Root: SPELL_AURA_MOD_ROOT - the creature holds its place, still swings and casts.
// Fear: SPELL_AURA_MOD_FEAR - the creature stops attacking and casting and
// runs from the fright source (FleeingMovementGenerator).
enum class LocalNpcControlKind : uint8_t { Stun=0, Silence=1, Root=2, Fear=3, Confuse=4, PacifySilence=5 }; // 4.95 PacifySilence: Hex
struct LocalNpcControl {
    uint32_t spellId=0, remainingMs=0;
    uint64_t casterGuid=0;
    uint32_t casterRevision=0; // Authority-only: travel cancels the old encounter effect.
    uint8_t kind=0;            // LocalNpcControlKind
    // the model its transform chose at the application (replicated).
    uint32_t transformDisplayId=0;
    // Authority-only: a breakable crowd control (the spell's damage-taken
    // ProcFlags) and the damage it still absorbs before AuraEffect::
    // HandleBreakableCCAuraProc removes it.
    bool breakable=false;
    uint32_t breakDamage=0;
    uint8_t breakCharges=0; // 4.272 ProcCharges above one left (Aura::ConsumeProcCharges: the aura goes at 0)
    // Authority-only: ConfusedMovementGenerator's start, its current
    // waypoint and pause, and a polymorph's Creature::RegenerateHealth timer.
    float confuseX=0,confuseY=0,confuseZ=0,confuseGoalX=0,confuseGoalY=0;
    uint32_t confuseWaitMs=0,confuseRegenMs=0;
    bool confuseAnchored=false,confuseMoving=false;
    uint8_t critForCasterPct=0; // 4.776 Authority-only: the aura's MOD_CRIT_CHANCE_FOR_CASTER (Point of No Escape)
};
struct LocalNpcThreatView {
    uint64_t viewerGuid=0,amount=0;
    uint32_t rawBasisPoints=0;uint16_t scaledBasisPoints=0;uint8_t status=0;bool present=false;
};
struct LocalNpcThreat { uint64_t guid=0,amount=0; bool operator==(const LocalNpcThreat&) const = default; };
inline constexpr size_t kLocalMaxNpcThreat=100;
/// P20 LAN268 a creature's threat list as AzerothCore's ThreatManager::SendThreatListToClients writes it to every client in
/// range: the current victim (SMSG_HIGHEST_THREAT_UPDATE's new highest) and the entries in the sorted order (highest first),
/// each amount in thousandths of a threat point (LocalNpcThreat).
struct LocalNpcThreatList { uint64_t victim=0; std::vector<LocalNpcThreat> entries; bool operator==(const LocalNpcThreatList&) const = default; };
/// A creature aura from a creature cast (a self-buff, an ally's heal-over-time):
/// AuraEffect::CalculateAmount resolved once at application, x stacks.
struct LocalNpcBuff {
    uint32_t spellId=0,remainingMs=0,durationMs=0;
    uint64_t casterGuid=0;
    uint16_t stacks=1; // P14 LAN264: up to the spell's StackAmount (Drain Power 54315: 999)
    uint16_t dispelImmuneMask=0; // P4 authority-only: a held DISPEL_IMMUNITY's types (1 << dispel type), never on the wire
    int32_t hastePct=0,damagePct=0,damageFlat=0,attackPower=0,damageTakenFlat=0,damageTakenPct=0,healingPct=0;
    int32_t targetArmor=0; // P14 SPELL_AURA_MOD_TARGET_RESISTANCE (physical): the victim's armor change of the creature's hits (54678)
    int32_t attackPowerPct=0; // P14 SPELL_AURA_MOD_ATTACK_POWER_PCT on the creature: UNIT_MOD_ATTACK_POWER's TOTAL_PCT (50318)
    uint8_t damagePctSchool=0,damageFlatSchool=0,damageTakenSchool=0;
    int32_t damageTakenPct2=0;uint8_t damageTakenSchool2=0; // 4.1131
    int32_t damagePct2=0;uint8_t damagePctSchool2=0; // 4.1454
    int32_t damageFlat2=0;uint8_t damageFlatSchool2=0; // P14 R5 F1
    int16_t schoolCostPct=0;uint8_t schoolCostMask=0; // 4.1515 MOD_POWER_COST_SCHOOL_PCT
    int16_t flightSpeedPct=0;bool flightSpeedStacks=false; // 4.1527 the hull's flight speed aura
    int16_t healingDonePct=0; // P14 (authority-only) MOD_HEALING_DONE_PERCENT: the holder's own heals x (100 + this) / 100
    bool procCriticalOnly=false; // 4.1325 a critical hit alone procs it
    uint32_t procHitMask=0; // P14 the taken event's hit result the proc requires (PROC_HIT_PARRY 0x20)
    bool perSecondHealth=false; // P14 f7 npcPerSecondHealth: the holder's own health pays it
    uint16_t perSecondCost=0; // 4.1812 the holder's own aura's ManaPerSecond (npcPerSecondCost): the hull pays it each second or the aura goes
    uint32_t procPpmMilli=0; // 4.1461 ProcsPerMinute x 1000 (Aura::CalcProcChance) instead of procChance
    bool procDamageOnly=false; // 4.1133 the spell's second damage-taken multiplier (Intangible Presence 36513)
    uint32_t periodicTriggerSpellId2=0; // 4.1454 a second periodic trigger at the same tick
    uint32_t holderDamage=0,holderIntervalMs=0,holderNextMs=0; uint8_t holderSchool=0; // 4.1635 (authority-only) the periodic damage the holder takes
    uint32_t stackBlastNextMs=0; // P14 (authority-only) spell_voa_overcharge_aura's next tick (the definition's npcStackBlast*)
    float holderLeech=0; // P14 R6 F1 (authority-only) the share of each holder tick the aura's caster heals (PERIODIC_LEECH on a creature holder)
    bool holderPct=false; // P14 (authority-only) holderDamage is a percentage of the holder's maximum health
    uint32_t periodicHeal=0,periodicIntervalMs=0,periodicNextMs=0,periodicTriggerSpellId=0;
    int32_t periodicTriggerValue=-1; // 4.1461 the WITH_VALUE aura's amount rolled at application (-1: the spell's fixed one)
    uint32_t absorbSpentCast=0,absorbSpentThreshold=0,absorbedTotal=0; // 4.1461 mechanism kind 4 (AfterEffectAbsorb's sum)
    bool absorbCounts=false;uint32_t absorbCharges=0; // P14 F5 kLocalNpcAbsorbCharges: the hits this absorb aura took (Chaotic Charge)
    int8_t obsModPowerPct=0; // 3.17: % of the creature's maximum mana every periodicIntervalMs (Evocation)
    int8_t obsModHealthPct=0; // 4.1443: % of the creature's maximum health every periodicIntervalMs (Frigid Absorbtion)
    bool channelBound=false; // 4.1350 it goes when its caster stops channeling the spell
    int16_t scalePct=0; // (authority-only) a character's MOD_SCALE debuff (Shrink Ray 13003): Unit::RecalculateObjectScale's term
    uint32_t transformDisplayId=0; // P13 (authority-only) an item's TRANSFORM at the creature (Turkey Feathers 61781): the model while it holds
    float manaShieldMultiplier=0; // 4.1363 (authority-only) a MANA_SHIELD absorb: mana per point absorbed
    uint32_t periodicHitSpellId=0; // 4.1358 (authority-only) each tick the holder hears this spell from the caster (SpellHit)
    uint32_t periodicCreateItemId=0;bool periodicKill=false; // 4.1415 (authority-only) the tick gives the caster this item, then the holder dies
    bool indefinite=false;
    // 2.37 (authority-only; the wire carries the presentation row above):
    // movement speed, magic resistance, cast speed, hit chance, dodge/parry/
    // block, the remaining absorb, immunities, max health, the damage shield
    // and the proc definition of the aura.
    int32_t speedPct=0,resistance=0,castSpeedPct=0,hitChancePct=0,dodgePct=0,parryPct=0,blockPct=0,maxHealth=0,maxHealthPct=0;
    bool maxHealthKeepPct=false; // P14 SPELL_AURA_MOD_INCREASE_HEALTH_2 (230): HandleAuraModIncreaseMaxHealth keeps the health percentage both ways
    int32_t statFlat=0; // 4.1897 a character's MOD_STAT debuff (a creature's combat reads no stat)
    uint8_t dispelResistPct=0; // 4.1897 SPELL_AURA_MOD_DISPEL_RESIST
    int8_t enemyDodgePct=0; // 4.1897 SPELL_AURA_MOD_ENEMY_DODGE (the holder's victims' dodge multiplier)
    int32_t deflectPct=0; // 3.24 the deflection chance (4.1594: SPELL_AURA_DEFLECT_SPELLS is 287; 28 is REFLECT_SPELLS)
    uint8_t reflectCharges=0; // P14 the charges a reflected spell spends (npcReflectCharges): the aura goes at the last
    int8_t reflectPct=0; uint8_t reflectSchool=0; // 4.1594 SPELL_AURA_REFLECT_SPELLS (28: every school) / _SCHOOL (74: its misc schools)
    int8_t aoeAvoidancePct=0; uint8_t aoeAvoidanceSchool=0; // 4.1326 MOD_AOE_DAMAGE_AVOIDANCE
    int32_t attackerMeleeHitPct=0,attackerRangedHitPct=0,attackerSpellHitPct=0; uint8_t attackerSpellHitMask=0; // 4.1382 MOD_ATTACKER_*_HIT_CHANCE
    uint8_t markOfBloodCharges=0;uint8_t markOfBloodPct=0;uint32_t markOfBloodSpell=0; // 4.328 Mark of Blood's charges and heal (61607)
    uint8_t interveneCharges=0,interveneRedirectPct=0; // 4.1379 a creature's Intervene on its ally (npcMeleeRedirectNpc)
    int32_t fromCasterPct=0; // 4.52 SPELL_AURA_MOD_DAMAGE_FROM_CASTER (the caster's own spells)
    uint8_t critForCasterPct=0; // 4.820 MOD_CRIT_CHANCE_FOR_CASTER (Master Poisoner's 45176)
    int32_t spellCritTakenPct=0;uint8_t spellCritTakenSchool=0; // 4.697 SPELL_AURA_MOD_ATTACKER_SPELL_CRIT_CHANCE
    int32_t attackerCritPct=0; // 4.701 SPELL_AURA_MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE
    int16_t critDamageBonusPct=0; // P14F2 a creature's own MOD_CRIT_DAMAGE_BONUS
    uint32_t mechDurMask=0;int8_t mechDurPct=0; // P14F2 a creature's own MECHANIC_DURATION_MOD (Unit::ModSpellDuration)
    int32_t meleeTakenFlat=0,rangedTakenFlat=0; // P14F2 a creature's own MOD_MELEE_DAMAGE_TAKEN / MOD_RANGED_DAMAGE_TAKEN
    int32_t spellHitTakenPct=0;uint8_t spellHitTakenSchool=0; // 4.713 SPELL_AURA_MOD_ATTACKER_SPELL_HIT_CHANCE
    uint32_t removalHeal=0;  // 4.52 Haunt: what the holder heals its caster with when it goes
    int32_t detectRange=0; // 4.27 SPELL_AURA_MOD_DETECT_RANGE (yards)
    uint8_t disarmMask=0; // Disarm / Dismantle: UNIT_FLAG_DISARMED, UNIT_FLAG2_DISARM_OFFHAND / _RANGED
    uint32_t absorbRemaining=0,damageShield=0,procSpellId=0,procFlags=0,procDamage=0,mechanicImmunity=0;
    uint8_t resistanceSchool=0,absorbSchool=0,schoolImmunity=0,damageImmunity=0,damageShieldSchool=0,procSchool=0,procChance=0,procCharges=0;
    int32_t resistance2=0;uint8_t resistanceSchool2=0; // P14 F1 round 3 the second MOD_RESISTANCE effect's amount and schools (creature buffs only)
    uint8_t splitPct=0,splitSchool=0; // P14 SPELL_AURA_SPLIT_DAMAGE_PCT (authority-only): the share of the hits of its schools its caster takes
    bool procFrontOnly=false; // 3.11 Retaliation: only an attacker in front procs it
    uint32_t procCooldownMs=0; uint64_t procReadyAtMs=0; // 4.1122 spell_proc Cooldown (authority clock)
    // 2.39 (authority-only): a self stun (1) / root (2), invisibility.
    uint8_t selfControl=0;
    bool invisible=false;
    uint8_t invisibleType=0; int32_t invisibility=0; // 4.98 m_invisibility type and value
    bool addonAura=false; // 4.1323 Creature::LoadCreaturesAddon's aura (its invisibility holds where spell_area detects it)
    // 2.53 (authority-only): the stealth value of a MOD_STEALTH buff.
    int32_t stealth=0;
    bool stealthed=false;
    int32_t critPct=0; // 2.54 (authority-only)
    // a paladin's judgement on the creature (authority-only): 1 Light, 2
    // Wisdom (their PPM 15 proc on whoever damages it), 3 Justice
    // (SPELL_AURA_PREVENTS_FLEEING); the percentage the proc restores.
    uint8_t judgementKind=0,judgementPct=0;
    // 3.54 (authority-only): a character's hostile aura on the creature carries
    // the SPELL_GROUP_STACK_RULE_EXCLUSIVE_SAME_EFFECT group of its haste
    // (Thunder Clap, 1059): only the group's strongest counts
    // (Unit::GetHighestExclusiveSameEffectSpellGroupValue).
    uint32_t sameEffectGroup=0;
    // 3.56 (authority-only): SPELL_AURA_MOD_RESISTANCE_PCT on armor, and the
    // EXCLUSIVE_SAME_EFFECT groups of it and of damageTakenPct (Sunder Armor /
    // Expose Armor 1015, Faerie Fire / Curse of Weakness 1019, Curse of the
    // Elements 1101): only each group's strongest counts
    // (Unit::GetTotalAuraMultiplier).
    int32_t armorPct=0;
    uint32_t armorGroup=0,damageTakenGroup=0;
    int32_t meleeTakenPct=0; // 2.64 (authority-only): MOD_MELEE_DAMAGE_TAKEN_PCT
    // 3.58 (authority-only): SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_PERCENT of
    // one mechanic (Mangle: bleed, 15).
    int32_t mechanicTakenPct=0;uint8_t mechanicTaken=0;
    // 3.59 (authority-only): SPELL_AURA_RANGED_ATTACK_POWER_ATTACKER_BONUS.
    int32_t rangedAttackerAp=0;
    // 3.65 (authority-only): SPELL_AURA_MOD_RANGED_HASTE (Frost Fever) - every
    // one applies (AuraEffect::HandleAuraModRangedHaste has no group rule).
    int32_t rangedHastePct=0;
    uint32_t doneMeleeFlags=0; uint8_t doneMeleeChance=0, doneMeleeCharges=0; // 2.58 (authority-only)
    uint32_t takenHitFlags=0, takenHitMask=0; uint8_t takenHitChance=0, takenHitCharges=0; // 2.61 (authority-only)
    uint32_t takenHitCastSpell=0; // P14 R5 F8 the holder's self-stun the last taken-hit charge casts at itself (Debilitating Spray 33731 -> Stun 36254 on the Nether Beast)
    uint32_t formSwapSec=0,formLast=0; uint8_t formLastSchool=0; // P14 F6 spell_botanica_shift_form_aura's swap time (s), last form, last school (authority-only)
    bool operator==(const LocalNpcBuff&) const = default;
};
/// The sum of one creature-buff field over the creature's live buffs
/// (Unit::GetTotalAuraModifier for MOD_DODGE/PARRY/BLOCK_PERCENT, MOD_HIT_CHANCE).
template<class Npc> int32_t localNpcBuffTotal(const Npc& n,int32_t LocalNpcBuff::*field) {
    int32_t sum=0;for(const auto& b:n.npcBuffs)if(b.remainingMs||b.indefinite)sum+=b.*field;return sum;
}
// P20 LAN269 one LootItem of a corpse's loot window: the item, its count and LootItem::is_looted.
struct LocalCorpseLootSlot { uint32_t itemId = 0, count = 0; bool taken = false; bool operator==(const LocalCorpseLootSlot&) const = default; };
// P20 LAN269 a corpse's loot state, captured before a loot transaction and restored when its save fails.
struct LocalCorpseLootState {
    uint64_t npc = 0; bool lootable = false, skinnable = false, opened = false, freeForAll = false;
    uint32_t money = 0; std::vector<LocalCorpseLootSlot> slots;
};
// P20 LAN270 the Loot of every other source Player::SendLoot opens (AzerothCore 4e80596): a chest's or a gathering node's
// (GameObject::loot), a fishing bobber's, an opened container's or a salvaged item's (Item::loot), a living creature's
// pickpocketing loot and a skinned corpse's skinning loot (Creature::loot). `guid` the loot's guid (the object, the
// creature, or an item guid of its own for an item's loot), `owner` the character it was filled for (OWNER_PERMISSION; a
// chest's ALL_PERMISSION is the owner's too here), `type` the LootType it is sent as, `kind` which DoLootRelease ends it.
inline constexpr uint8_t kLocalLootStoreChest = 1, kLocalLootStoreFishing = 2, kLocalLootStoreContainer = 3,
    kLocalLootStorePickpocket = 4, kLocalLootStoreSkinning = 5, kLocalLootStoreSalvage = 6;
struct LocalLootStore {
    uint64_t guid = 0, owner = 0; uint8_t type = 1, kind = 0; uint32_t money = 0; std::vector<LocalCorpseLootSlot> slots;
    uint32_t itemId = 0; bool unlocked = false; // the container (an unlocked copy of a locked one) Item::loot belongs to
    uint32_t fishingHole = UINT32_MAX;          // the fishing hole of a LOOT_FISHINGHOLE catch (its AddUse at the release)
    uint64_t fishingPool = 0;                   // P15c or the Pool of Blood (its transient object guid)
    bool operator==(const LocalLootStore&) const = default;
};
struct LocalLootStoresState { std::map<uint64_t,LocalLootStore> stores; std::map<uint64_t,std::pair<uint64_t,uint32_t>> windows; };
struct LocalRealmNpc {
    uint64_t combatEpoch=0; // Authority-only identity of this NPC encounter.
    LocalNpcThreatView playerThreat;
    bool viewerVehicleCombat=false; // Per-viewer LAN fact; never attributed as player threat.
    std::array<LocalNpcThreat,kLocalMaxNpcThreat> threat{}; // Authority-only, thousandths of threat.
    std::vector<LocalHealingAuraView> damageAuras; // Authority-derived periodic damage views.
    std::vector<LocalNpcSnare> snares; // Transient; replicated, never character-save data.
    std::vector<LocalNpcTaunt> taunts; // 3.54 authority-only, transient.
    uint64_t fixateGuid = 0; uint32_t fixateMs = 0; // 4.1113 ThreatManager::FixateTarget, authority-only, transient
    // Creature::ProhibitSpellSchool (authority-only, transient): the time
    // each school stays locked after Spell::EffectInterruptCast; a creature
    // casts no untriggered spell with a locked school (Spell::CheckCast's
    // IsSpellProhibited: any school of the spell's mask).
    std::array<uint32_t,7> npcSchoolLockMs{};
    // SPELL_AURA_MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE of an enemy area
    // aura around a totem (Totem of Wrath's 30708), the highest one in reach;
    // authority-only, recomputed every tick.
    int8_t attackerCritPct=0; // 4.1390 any sign (the creature's own MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE)
    std::vector<LocalNpcControl> controls; // Transient; replicated, never character-save data.
    uint32_t distractMs=0; // 4.82 MotionMaster::MoveDistract (Distract): authority-only, transient.
    uint64_t pickpocketRestoreMs=0; // 4.161 Creature::lootPickPocketRestoreTime on the authority clock: authority-only, transient.
    std::vector<LocalNpcDiminishing> diminishing; // Authority-only; neither saved nor replicated.
    std::vector<LocalNpcStormstrikeAura> stormstrikeAuras;
    uint64_t guid = 0, targetGuid = 0, lootOwner = 0;
    // Authority-only cohort captured at death. Only lootOwner is sent over LAN;
    // new group members cannot acquire an earlier corpse's reservation.
    std::vector<uint64_t> lootCandidates; // 4.866 up to a raid's forty
    bool lootFreeForAll = false; // 4.862 FREE_FOR_ALL: any of the death-time cohort may loot
    // authority-only: the loot an encounter boss's table rolled at its
    // death (Creature::generateLoot); taken whole by its looter.
    std::vector<LocalItemStack> rolledLoot;
    bool lootRolled = false; // 4.1057 the corpse's loot came from its rolled table (rolledLoot); authority-only
    uint32_t lootMoney = 0; // 4.1011 the corpse's Loot::gold, rolled at death
    // P20 LAN269 authority-only: the corpse's Loot::items as its first opening (Player::SendLoot) left them for the looter -
    // the round-robin share after Group::GroupLoot / MasterLoot took the over-threshold items - each LootItem::is_looted.
    std::vector<LocalCorpseLootSlot> lootSlots;
    bool lootOpened = false;
    uint8_t spawnMode = 0; // 4.1049 Map::GetSpawnMode: the instance's difficulty (1 heroic); authority-only
    uint32_t difficultyEntry = 0; // 4.1047 Creature::InitEntry's difficulty_entry_1 in a heroic instance (0 the normal template); authority-only
    uint32_t entry = 0, displayId = 0, mapId = 0, instanceId = 0, health = 0, maxHealth = 0;
    float x = 0, y = 0, z = 0, orientation = 0;
    uint8_t level = 1;
    std::string name;
    bool hostile = false, aggressive = false, questGiver = false, dead = false, lootable = false;
    bool skinnable = false; // 4.966 UNIT_FLAG_SKINNABLE (Creature::AllLootRemovedFromCorpse)
    // Set when this NPC serves a taxi node, and which one. Resolved on the
    // authority when the NPC is spawned; replicated so a LAN guest can open
    // the flight list without its own copy of the network.
    bool flightMaster = false;
    uint32_t taxiNodeId = 0;
    /// Set when this NPC runs an auction house. Resolved on the authority from
    /// the catalog's npcflag, replicated so a guest sees the same auctioneers.
    bool auctioneer = false, banker = false, battlemaster = false;
    bool petitioner = false, tabardDesigner = false; // 4.962 UNIT_NPC_FLAG_PETITIONER / TABARDDESIGNER
    bool npcSpiritServicesKnown=false,npcSpiritHealer=false,npcSpiritGuide=false;
    // Effective UNIT_NPC_FLAG_GOSSIP replicated alongside SmartAI services.
    bool npcGossipFlag=false;
    // Only the canonical BG guide factory sets this cosmetic channel state.
    // Not an AI cast, resurrection ticket, spell effect or service-bit guess.
    bool bgSpiritChannel=false;
    uint32_t npcEmoteState=0; bool npcEmoteStateSet=false; // 4.1086 SMART_ACTION_SET_EMOTE_STATE's UNIT_NPC_EMOTESTATE (else the addon's)
    // SmartAI's Mount / Dismount, Equip / LoadEquipment (UNIT_VIRTUAL_ITEM_SLOT_ID) and SetScale (OBJECT_FIELD_SCALE_X).
    uint32_t npcMountOverride=0; bool npcMountSet=false, npcEquipSet=false; std::array<uint32_t,3> npcEquipOverride{}; float npcScale=0;
    // SmartAI's UNIT_FIELD_BYTES_1 (byte 0 the stand state) and UNIT_DYNAMIC_FLAGS.
    uint32_t npcBytes1=0, npcDynamicFlags=0; bool npcBytes1Set=false;
    /// The rest of the services this NPC offers, resolved on the authority the
    /// same way and replicated for the same reason: a guest that decided for
    /// itself could offer training the host would refuse.
    bool vendor = false, repairer = false, classTrainer = false,
         professionTrainer = false, innkeeper = false;
    /// Which categories of goods a merchant carries, packed by
    /// localVendorCategories(). Zero on anything that is not a merchant.
    uint8_t vendorCategories = 0;
    /// What a trainer teaches: a SkillLine id for a profession trainer, a class
    /// id 1-11 for a class trainer. Zero when the NPC's own subname named
    /// something this realm does not model, in which case it teaches nothing.
    uint16_t trainerSkill = 0;
    uint8_t trainerClass = 0;
    // Static deck passengers retain model-local offsets on both host and guest.
    // These are transient world actors, not additional saved characters.
    uint32_t transportEntry = 0;
    float transportX = 0, transportY = 0, transportZ = 0, transportOrientation = 0;
    // P16 a static passenger of an instance's motion transport (MotionTransport::CreateNPCPassenger: the Icecrown
    // gunships' crews) - an ordinary creature of the instance, not an inert deck figure, whose home is these hull-local
    // coordinates and which the hull carries as it moves. Authority only: guests see its world position.
    uint32_t deckTransportEntry = 0;
    float deckX = 0, deckY = 0, deckZ = 0, deckOrientation = 0;
    // Internal authority simulation values; never accepted from a client.
    uint32_t spawnId = 0;
    uint32_t scriptActorId = 0; // Transient authored actor; never saved or client-created.
    uint32_t scriptLifetimeMs = 0;
    bool scriptActorRetired = false; // Hidden tombstone, pruned only at a stable tick boundary.
    uint32_t requiredPhaseMask = 0, excludedPhaseMask = 0;
    uint32_t vehicleId = 0;
    // the template whose spells make the hull's bar when a script swapped them (LAN 254;
    // spell_q12726_song_of_wind_and_water: Haiphoon's drains toggle the water and wind forms' spells). 0: its own entry.
    uint32_t vehicleBarEntry = 0;
    uint8_t vehicleSeatCount = 0, vehicleControllerSeat = 0;
    std::array<std::array<float,3>,8> vehicleSeatOffsets{}; // Immutable authority cache; clients follow owner positions.
    uint32_t vehiclePower=0,vehicleGlobalCooldownMs=0;
    std::array<uint32_t,kLocalVehicleAbilities> vehicleCooldownMs{};
    // spell_gen_vehicle_scaling's Gear Scaling on the hull while its controlling seat is taken (authority-only):
    // the percent of its healing taken, damage done and maximum health, and the maximum health it scales.
    uint16_t vehicleGearScalingPct=0;uint32_t vehicleGearBaseHealth=0;
    std::array<std::array<float,2>,8> vehicleAim{}; // Per-seat hull-relative yaw / pitch, radians.
    uint32_t vehicleRegenRemainder=0; // Authority-only fractional power, thousandths (4.1505 a mana hull: ms into its tick).
    uint32_t vehicleManaIdleMs=kLocalVehicleManaUseWaitMs; // 4.1505 authority-only: ms since the hull last spent mana (capped)
    uint64_t escortOwner = 0; // Authority-only route reservation.
    float homeX = 0, homeY = 0, homeZ = 0, attackTimer = 0, respawnTimer = 0;
    float npcHasteApplied = 1; // 3.15 runtime only: the haste multiplier the swing timers were last scaled with (npcRescaleSwingTimers)
    // 2.38: the spawn position (Creature::GetRespawnPosition); the home moves
    // along an escort path, the spawn does not. Authority-only.
    float spawnX = 0, spawnY = 0, spawnZ = 0, spawnOrientation = 0;
    uint32_t npcCastingSpellId=0,npcCastRemainingMs=0,npcSpellTimerMs=0,npcSpellReturnMs=0;
    uint64_t npcCastTargetGuid=0;
    bool npcSpellTimerInitialized=false,npcSpellLaunched=false,npcSpellReflected=false,npcSpellReflectReturn=false,npcSpellMissed=false,npcSpellResisted=false,npcSpellDeflected=false;
    // Further SmartAI rows of the script owner (row 0 uses npcSpellTimerMs)
    // and the rows already run (SmartScriptHolder::runOnce).
    std::vector<uint32_t> npcSpellExtraTimers;
    LocalSmartRowMask npcSpellDoneMask{}; // 2.75: 64 rows per owner; 4.1726 128
    // SmartScript state: the event phase, the last invoker (mLastInvoker), the
    // running timed action list and the two SmartAI switches. Authority-only.
    uint8_t smartPhase=0;
    uint64_t smartInvoker=0;
    uint32_t smartListId=0,smartListTimer=0;
    uint8_t smartListIndex=0,smartListTimerType=0;
    bool npcCombatMove=true,npcAutoAttack=true;
    // SMART_ACTION_EVADE / CALL_FOR_HELP requested by the script this tick.
    bool smartEvadeRequested=false,smartCallForHelpEmote=false;
    float smartCallForHelpRange=0;
    // A channel in progress: the spell stays in npcCastingSpellId with
    // npcChanneling set; the creature neither moves nor swings meanwhile.
    bool npcChanneling=false;
    uint32_t npcChannelRemainingMs=0;
    // P20 LAN273 Spell::SendInterrupted of the creature's cast (SMSG_SPELL_FAILURE / SMSG_SPELL_FAILED_OTHER to its set): a
    // counter the cancel advances and the spell it cancelled (LocalGameplay::Impl::npcCastInterrupted), on the NPC snapshot.
    uint8_t npcCastFailSerial=0;
    uint32_t npcCastFailSpell=0;
    // Buffs the creature carries from its own or an ally's SmartAI casts.
    std::vector<LocalNpcBuff> npcBuffs;
    // SmartAI state (authority-only): SET_REACT_STATE (255 = template
    // default), UNIT_FIELD_FLAGS bits set by the script, SET_FACTION (0 =
    // template), SET_INVINCIBILITY_HP_LEVEL, SET_HEALTH_REGEN, DISABLE_EVADE,
    // SET_SIGHT_DIST / SET_COMBAT_DISTANCE, ADD/REMOVE_IMMUNITY, extra
    // attacks queued by SPELL_EFFECT_ADD_EXTRA_ATTACKS, the pending DIE and
    // FORCE_DESPAWN delays and the respawn override of a forced despawn.
    uint8_t npcReactState=255;
    uint32_t npcUnitFlags=0,npcFactionOverride=0,npcInvincibleHp=0,npcSightDistance=0,npcCombatDistance=0;
    bool npcTamed=false; // 4.1297 charmed by a quest tame (spell_hun_taming_the_beast) until it despawns
    bool npcRegenDisabled=false,npcEvadeDisabled=false,npcHomeReached=true;
    uint8_t npcSchoolImmunity=0,npcDamageImmunity=0,npcExtraAttacks=0;
    // Creature::SetCanDualWield / DualWieldMode: 0 the template's
    // (CREATURE_FLAG_EXTRA_USE_OFFHAND_ATTACK enables), 1 enabled, 2 disabled;
    // the off-hand swing timer (UnitAI::DoMeleeAttackIfReady).
    uint8_t npcDualWield=0;
    float npcOffhandTimer=0;
    /// 3.25 a script's own UNIT_MOD_CAST_SPEED (SetFloatValue; Moorabi's Mojo
    /// Frenzy): multiplies the cast speed auras' factor (1: none).
    float npcCastSpeedScript=1.f;
    uint32_t npcMechanicImmunity=0,npcDieDelayMs=0,npcDespawnDelayMs=0,npcDespawnRespawnSeconds=0,npcCorpseDelayOverride=0;
    uint32_t npcCorpseMs=0; // 4.1032 Creature::m_corpseRemoveTime as the time left; never saved
    uint32_t npcDefenseReactiveMs=0; // 4.1063 REACTIVE_DEFENSE: AURA_STATE_DEFENSE for 4 s after a dodge, parry or block; never saved
    std::vector<uint32_t> npcSpellImmunity;
    bool npcDiePending=false,npcDespawnPending=false;
    uint32_t npcRaiseDeadEntry=0; // P14 F5 spell_dtk_raise_dead_aura: the creature summoned in this corpse's place when its despawn fires
    uint64_t persuadedBy=0; // 4.1233 spell_chapter2_persuasive_strike: the character its 48 s death credits (GroupEventHappens 12720)
    // The script's copy of UNIT_FIELD_FLAGS replaces the template's once it
    // touched them; a forced despawn hides the corpse until the respawn;
    // SET_EVENT_FLAG_RESET(0) keeps the phase across OnReset.
    bool npcUnitFlagsOverride=false,npcDespawned=false,smartPhaseResetDisabled=false;
    uint32_t npcUnitFlags2=0; // 4.1114 SET/REMOVE_UNIT_FLAG type 1 (UNIT_FIELD_FLAGS_2), authority-only
    // SMART_ACTION_UPDATE_TEMPLATE: the entry the SmartAI was initialized
    // with (0: the current entry). Creature::UpdateEntry keeps the AI.
    uint32_t smartScriptEntry=0;
    // COMBAT_STOP this tick: the creature leaves combat without an evade;
    // FLEE_FOR_ASSIST requested this tick (Creature::DoFleeToGetAssistance).
    bool smartCombatStopped=false,smartFleeRequested=false,smartFleeEmote=false;
    uint32_t smartFleeTimedMs=0; // 4.1245 SMART_ACTION_FLEE's requested fleeTime
    // STORE_TARGET_LIST / SET_COUNTER / CREATE_TIMED_EVENT state.
    std::vector<std::pair<uint32_t,std::vector<uint64_t>>> smartStoredTargets;
    std::vector<std::pair<uint32_t,uint32_t>> smartCounters;
    // SmartAI::aiDataSet (SetData / GetData, INC_DATA): kept through an
    // evade, cleared when the AI is created and at a respawn.
    std::vector<std::pair<uint32_t,uint32_t>> smartData;
    struct SmartTimedEvent { uint32_t id=0,timerMs=0,repeatMinMs=0,repeatMaxMs=0; uint8_t chance=100; bool once=false; };
    std::vector<SmartTimedEvent> smartTimedEvents;
    // summons (TempSummon, authority-only): the summoner's guid, the
    // TempSummonType (0 = not a summon), the timer and lifetime, the spell
    // that made it; a dead summon keeps its corpse for npcCorpseRemainingMs;
    // npcUnsummoned marks a removed summon until the stable tick boundary
    // prunes it. smartSummons is SmartScript's own summon list.
    uint64_t npcSummoner=0;
    // 4.1499 (authority-only) Unit::GetPetGUID: the controllable guardian a creature's own spell summoned
    // (SummonProperties SUMMON_CATEGORY_PET or SUMMON_TYPE_PET, Guardian::Guardian), TARGET_UNIT_PET's unit.
    uint64_t npcGuardianPet=0;
    uint64_t npcPossessedBy=0; // 4.1428, 4.1669 on the wire (LAN257) the character possessing it (local_possess.inc)
    uint32_t bossPulseMs=0; // 3.02 BossAI SetCombatPulseDelay(5): ms to the next DoZoneInCombat
    uint8_t npcSummonType=0;
    uint64_t npcPrivateOwner=0; // 4.1766 a personal spawn's owner, the only character that sees it (WorldObject::SetPrivateObjectOwner)
    uint32_t npcSummonTimerMs=0,npcSummonLifetimeMs=0,npcSummonSpellId=0,npcCorpseRemainingMs=0;
    bool npcUnsummoned=false,npcSummonOwned=false; // owned: an ally / pet summon, gone with its summoner's death
    bool npcDispelEffectImmune=false; // 4.1900 ApplySpellImmune(IMMUNITY_EFFECT, SPELL_EFFECT_DISPEL) by a script: a character's hostile dispel draws nothing
    bool npcCompanion=false; // 4.1209 a character's companion (SUMMON_TYPE_MINIPET): its summoner the owner it follows
    std::vector<uint64_t> smartSummons;
    // movement (MotionMaster's active slot, authority-only): 0 idle, 1 a
    // point (MOVE_TO_POS / MOVE_FORWARD, the id MOVEMENTINFORM carries), 2 an
    // escort path, 3 random movement around the home, 4 following a unit,
    // 5 a jump (EFFECT_MOTION_TYPE); the goal, the walk flag (SET_RUN 0),
    // SET_ROOT, SET_VISIBILITY(0).
    uint8_t npcMotion=0;
    float npcMotionX=0,npcMotionY=0,npcMotionZ=0,npcMotionSpeed=0;
    uint32_t npcMotionId=0,npcRandomDistance=0;
    bool npcWalking=false,npcRooted=false,npcHidden=false;
    // P20 the movement flags a script holds on the creature (authority-only): SmartAI::SetFly's Unit::SetCanFly, SET_FLY's
    // Unit::SetDisableGravity, SmartAI::SetSwim's Creature::SetSwim and SET_HOVER's Unit::SetHover - `npcScriptMoveMask` the
    // MovementFlags bits held (kLocalMoveCanFly / DisableGravity / Swimming / Hover), `npcScriptMoveFlags` their values. The
    // next Creature::UpdateMovementFlags (a relocation, the respawn) re-derives them (LocalGameplay::Impl::npcScriptMoveRelocated).
    uint32_t npcScriptMoveFlags=0,npcScriptMoveMask=0;
    // SmartAI escort state (SMART_ESCORT_*): the path, the point being moved
    // to (1-based), the escort flags, the forced movement (0 own, 1 walk,
    // 2 run), the pause timer, the quest, the despawn time, the invoker check.
    uint32_t escortPathId=0,escortPauseMs=0,escortQuestId=0,escortInvokerCheckMs=0;
    uint16_t escortIndex=0; uint8_t escortMovement=0; // P15 uint16: a path past 255 points (the generator's MAX_SMART_PATH_POINTS; Shattrath Saul 19270 walks 299)
    bool escortActive=false,escortPaused=false,escortForcedPause=false,escortReached=false,escortRepeat=false,escortReturning=false;
    // SmartAI::SetDespawnTime / StartDespawn: 0 none, 1 armed, 2 counting, 3 hidden.
    uint8_t smartDespawnState=0;
    uint32_t smartDespawnMs=0;
    // SmartAI::SetFollow: the unit, distance, angle, the arrival creature
    // entry (INTERACTION_DISTANCE, alive state), the credit and its type.
    uint64_t followGuid=0;
    bool followMoving=false; // 3.04 FollowMovementGenerator: moving towards the spot (MovementInform on arrival)
    float followDistance=0,followAngle=0;
    uint32_t followEndEntry=0,followCredit=0,followArrivedTimerMs=1000,followCheckMs=0;
    uint8_t followCreditType=0;
    bool followArrivedAlive=true;
    // default movement generators. RandomMovementGenerator: the wander
    // distance, the current one of the 12 destination points (12 = the
    // initial position), the move count and the next-move timer.
    // WaypointMovementGenerator (waypoint_data): the path, the node moved
    // to, repeat, the node delay, an explicit pause (MOVEMENT_PAUSE), the
    // stall flags and the loaded path id (Creature::m_path_id).
    // 2.39: SET/ADD/REMOVE_NPC_FLAG (cleared at respawn: JUST_RESPAWNED
    // restores the template's flags), Unit::SetSpeed rates (SET_MOVEMENT_SPEED).
    uint32_t npcFlagsOverride=0;
    bool npcFlagsOverridden=false;
    float npcRunSpeedRate=1.f,npcWalkSpeedRate=1.f;
    // Creature::_playerDamageReq / _damagedByPlayer: the damage players,
    // their pets and vehicles dealt (capped at the remaining health) must
    // reach half the max health, with a player among the attackers, for the
    // death to reward (loot, experience, quest credit); reset at the respawn.
    uint32_t npcPlayerDamage=0;
    // SET_GOSSIP_MENU (Creature::SetGossipMenuId; the template's menu
    // returns at the respawn).
    uint32_t npcGossipMenuOverride=0;
    bool npcGossipMenuOverridden=false;
    bool npcDamagedByPlayer=false;
    uint8_t npcDefaultMotion=0; // 1 random, 2 waypoint path
    float npcWanderDistance=0,npcRandomCenterX=0,npcRandomCenterY=0,npcRandomCenterZ=0;
    uint8_t npcRandomPoint=12,npcRandomMoveCount=0;
    bool npcRandomInit=false,npcRandomMoving=false;
    std::array<uint8_t,12> npcRandomFactors{};
    uint32_t npcRandomNextMoveMs=0;
    uint32_t patrolPathId=0,patrolLoadedPath=0,patrolDelayMs=0,patrolPauseMs=0;
    uint16_t patrolNode=0,patrolStartNode=0;
    bool patrolRepeat=true,patrolReached=true,patrolStalled=false,patrolHasBeenStalled=false,patrolDone=false,patrolPaused=false,patrolMoving=false;
    // SmartScript's text timer (TALK duration -> TEXT_OVER) and delayed talks.
    uint32_t smartTextTimerMs=0,smartTalkerEntry=0;
    uint8_t smartTextGroup=0;
    bool smartTextTimerActive=false;
    struct SmartPendingTalk { uint32_t delayMs=0; uint8_t group=0; uint64_t talker=0,target=0; };
    std::vector<SmartPendingTalk> smartPendingTalks;
    // SmartAI range mode (SetMainSpell / SetCurrentRangeMode): a caster in
    // range mode chases only to npcAttackDistance and swings only inside melee
    // range. Chosen once per spawn from the first COMBAT_MOVE row; SMART_ACTION_CAST
    // results change it and it survives evades, as in the pinned SmartAI.
    bool npcRangeMode=false,npcRangeInit=false;
    float npcAttackDistance=0;
    // Creature mana for SmartAI casts (Creature::InitStatsForLevel/Regenerate):
    // authority-only, rebuilt on spawn, never saved or replicated.
    bool npcManaReady=false;
    uint32_t npcMana=0,npcMaxMana=0,npcManaRegenMs=2000,npcSinceManaUseMs=5000,npcCastManaCost=0;
    // Unit::m_comboTarget / m_comboPoints of a creature (AddComboPoints,
    // ClearComboPoints), its REACTIVE_OVERPOWER timer and whether the cast in
    // progress takes the points (Spell::m_needComboPoints): authority-only,
    // never saved or replicated.
    uint64_t npcComboTarget=0;uint8_t npcComboPoints=0;uint32_t npcOverpowerMs=0;bool npcCastTakesCombo=false;
    // CURRENT_MELEE_SPELL: a queued next-swing special and the target it was cast at.
    uint32_t npcNextSwingSpellId=0;uint64_t npcNextSwingTargetGuid=0;
    // Spell::AddUnitTarget decides a melee special's hit result at launch; a
    // missile carries it to impact (0 = not rolled, else outcome + 1).
    uint8_t npcSpellMeleeOutcome=0;
    // Original SmartAI speech: authority-only, never saved or replicated.
    bool talkEngaged=false, smartTimersReady=false;
    uint64_t talkOnceMask=0;
    uint32_t talkKillCooldownMs=0;
    std::vector<std::pair<uint8_t,uint32_t>> smartTimers; // ownerIndex -> remaining ms
    // FLEE_FOR_ASSIST: 1 seek assistance, 2 timed flee, 3 distracted after the call.
    uint8_t fleeMode=0;
    uint32_t fleeMs=0;
    float fleeX=0, fleeY=0, fleeZ=0;
    uint64_t assistTargetGuid=0; // CallAssistance: attack this victim when the delay ends
    uint32_t assistDelayMs=0;
    // Creature::m_AlreadyCallAssistance and m_assistanceTimer (the
    // periodic CallAssistance of a creature in combat).
    bool npcAssistCalled=false;
    uint32_t npcAssistTimerMs=0;
    // Solo-Balance companion scaling (local_solo_balance.hpp; not AzerothCore): set while the creature counts as scaled
    // for the single-player realm's character, and the max health the scaling added (taken off again, keeping the
    // health percentage, when it ends). Authority-only and transient; a respawn or a template change starts unscaled.
    // The instance rule (soloInstance) scales by the instance's own factors, kept here in permille; the open-world rule
    // records x1.15 / x1.5. soloHealthBonus is the signed change of max health (negative inside an instance).
    bool soloScaled=false;
    bool soloInstance=false;
    int64_t soloHealthBonus=0;
    uint32_t soloHealthPermille=0,soloDamagePermille=0;
};
/// Unit::RecalculateObjectScale - the native scale (a script's SetObjectScale, else 1) plus the held MOD_SCALE
/// auras' percentage of 1.0, at least 0.1; without such an aura the override as it stands (0: the native scale).
inline float localNpcShownScale(const LocalRealmNpc& n) {
    int32_t pct=0;
    for(const auto& b:n.npcBuffs)if(b.remainingMs||b.indefinite)pct+=b.scalePct;
    if(!pct)return n.npcScale;
    return std::max(0.1f,(n.npcScale>0.f?n.npcScale:1.f)+float(pct)/100.f);
}
/// 4.991 the model a creature shows: the latest control's transform (Polymorph, Hex), else P13 an item aura's TRANSFORM it holds
/// (Turkey Feathers 61781: npcBuffs' transformDisplayId), else Unit::RestoreDisplayId's native one.
inline uint32_t localNpcShownDisplay(const LocalRealmNpc& n) {
    uint32_t shown=n.displayId;
    for(const auto& b:n.npcBuffs)if((b.remainingMs||b.indefinite)&&b.transformDisplayId)shown=b.transformDisplayId;
    for(const auto& a:n.controls)if(a.remainingMs&&a.transformDisplayId)shown=a.transformDisplayId;
    return shown;
}
/// 4.1580 the template whose kit is the hull's bar (LocalWorldContent::vehicleKitFor).
inline uint32_t localVehicleBarEntry(const LocalRealmNpc& n){return n.vehicleBarEntry?n.vehicleBarEntry:n.entry;}

// A realm command may commit gameplay and still fail its atomic character
// save. The caller checkpoints this authority-only world slice before execute
// and restores it when that wider transaction rolls back.
/// 2.87 a quest reward letter the realm has yet to put into the recipient's
/// mailbox (LocalRealm::deliverQuestMails).
// an item script's emote (and rolls) by its user, for the realm's chat.
struct LocalItemScriptEmoteEvent { uint64_t player = 0; uint32_t spell = 0; uint8_t gender = 0; };
struct LocalPendingQuestMail {
    uint64_t recipient = 0;
    uint32_t questId = 0;
    std::string sender, subject, body;
    std::vector<LocalItemStack> items;
};
struct LocalPendingScriptKill {
    uint64_t playerGuid=0;
    // A creature entry, or (2.62) kLocalPendingQuestEvent | a quest id: the
    // quest's Explored event, credited in the same ordered commit.
    uint32_t npcEntry=0;
    uint64_t xp=0;
    uint32_t count=1;
};
inline constexpr uint32_t kLocalPendingQuestEvent=0x80000000u;
// with kLocalPendingQuestEvent: Player::FailQuest of the quest instead (npc_escortAI::JustDied).
inline constexpr uint32_t kLocalPendingQuestFail=0x40000000u;
struct LocalStatueEventCheckpoint {
    uint32_t instanceId=0, phase=0;
    std::vector<uint32_t> events;
};
struct LocalScriptActionCheckpoint {
    std::vector<LocalRealmNpc> npcs;
    std::vector<LocalScriptDialogue> dialogues;
    std::vector<LocalPendingScriptKill> pendingKills;
    uint64_t dialogueRevision = 0, overwrittenDialogues = 0, nextNpcEpoch = 0;
    std::vector<LocalPvpScoreCheckpoint> pvpScores;
    std::vector<LocalStatueEventCheckpoint> statueEvents; // rollback only, not save/LAN
    std::shared_ptr<const void> gameObjectRuntime; // opaque rollback-only authority snapshot
};
// Opaque synchronous PET-runtime rollback, not a whole-world transaction.
// Retains epochs, pending pet casts/missiles, NPC threat, RNG and observations.
class LocalGameplayAuthorityCheckpoint {
    friend class LocalGameplay;
    std::shared_ptr<const void> snapshot_;
    const void* owner_ = nullptr;
};
struct LocalMailboxSite {uint64_t guid=0;uint32_t mapId=0;float x=0,y=0,z=0,orientation=0;};
enum class LocalGameObjectKind : uint8_t { Script, Door, Chest, Resource, Decorative, Chair, QuestGiver, Goober, Button };
/// Shared lifecycle. Status 3 is a pooled spawn that the pool currently keeps
/// absent (AzerothCore PoolMgr keeps only max_limit members spawned).
inline constexpr uint8_t kLocalGameObjectReady=0, kLocalGameObjectOpen=1, kLocalGameObjectDepleted=2, kLocalGameObjectDormant=3;
struct LocalGameObjectState {
    uint32_t id=0, revision=1;
    uint8_t status=0; // Ready/closed=0, open=1, depleted=2, pooled-dormant=3.
    uint32_t remainingMs=0;
    bool operator==(const LocalGameObjectState&) const = default;
};
/// A transient presentation cue emitted by authoritative GameObject SmartAI.
/// It is not saved object state: the realm reliably fans the ephemeral cue out
/// to current viewers, and it has no gameplay effect.
// Static cues carry the authored 32-bit object id; transient cues carry the
// complete summon GUID so low-id collisions cannot address another object.
struct LocalGameObjectAnimation {
    uint32_t mapId=0,instanceId=0;uint64_t objectId=0;uint32_t animationId=0;
    uint32_t remainingMs=5000; // presentation lifetime, never persisted
};
inline constexpr size_t kLocalMaxGameObjectLootRows=192;
inline constexpr size_t kLocalMaxNpcLootStacks=50; // 4.1569 a catalog NPC's fixed loot: MAX_NR_LOOT_ITEMS 18 + MAX_NR_QUEST_ITEMS 32 (was 16)
inline constexpr size_t kLocalMaxSharedLootRows=2048; // 4.1119 a chest table carried once (oloot.pack)
inline constexpr size_t kLocalMaxGameObjectToolItems=8;
inline constexpr uint8_t kLocalMaxChairSlots=32;
// Authored open-world objects. A shared spawn has one state across visible phases.
struct LocalGameObject {
    uint32_t id=0, entry=0, displayId=0, mapId=0;
    std::string name;
    float x=0,y=0,z=0,orientation=0,scale=1,useRadius=5;
    uint32_t requiredPhaseMask=0,excludedPhaseMask=0,requiredScriptId=0,requiredQuestId=0;
    int32_t requiredValue=0;
    LocalGameObjectKind kind=LocalGameObjectKind::Script;
    std::vector<LocalItemStack> loot;
    uint32_t money=0,respawnMs=0,requiredSkillId=0,requiredSkill=0,toolItemId=0;
    // Reviewed original chests/resources: rolled loot, alternative tools
    // (TotemCategory members), GO_FLAG_INTERACT_COND quest-loot gating, a
    // non-consumable chest and the pool that owns this spawn.
    std::vector<LocalGameObjectLootRow> lootTable;
    // the reference_loot_template rows the table's reference rows name (rolled as a creature's loot).
    std::map<uint32_t, std::vector<LocalGameObjectLootRow>> lootRefs;
    uint32_t chestTrapSpell=0; // 4.1118 its linked trap's spell, cast at the looter (kLocalChestTrapCasts)
    bool smartLoot=false; // 4.1717 a catalog chest whose installed SmartGameObjectAI hears its loot state (queueGoLootState)
    // a linked trap whose spell summons wild creatures at the trap: the entry, how many, their duration.
    uint32_t trapSummonEntry=0, trapSummonDurationMs=0; uint8_t trapSummonCount=0, trapSummonChancePct=100; // 4.1195 its chance
    // P16 a summon spell whose effects name different creatures (Summon Zul'Farrak Zombies 10247): the creature of each
    // summon, 0 for trapSummonEntry.
    uint32_t trapSummonEntries[3]={0,0,0};
    uint32_t trapSummonEntryAt(uint8_t i) const {return i<3&&trapSummonEntries[i]?trapSummonEntries[i]:trapSummonEntry;}
    // P16 each summon's chance (a SpellScript's PreventHitDefaultEffect roll: Summon Zul'Farrak Zombies), 0 = always.
    uint8_t trapSummonChances[3]={0,0,0};
    // P16 a trap summon spell_gen_random_target32 moves (the Warpwood Pods' Spore 22821 / Summon 22803): GetNearPosition(this
    // radius, a random angle) from the trap instead of at it; 0 at the trap.
    float trapSummonRadius=0;
    bool trapSummonSkipped(uint8_t i,uint32_t roll99) const {return i<3&&trapSummonChances[i]&&roll99>=trapSummonChances[i];}
    uint32_t useEventId=0; // 4.1164 a goober's data2 / a chest's data6 event (sEventScripts, the user the source)
    LocalItemDefinition::UseEvent useSpell; // 4.1186 a catalog goober's data10 spell: its effects at the user (applyUseEffects)
    std::vector<uint32_t> toolItemIds;
    bool questLootOnly=false, persistent=false;
    uint32_t poolId=0;
    // GAMEOBJECT_TYPE_CHAIR: data0 slots and data1 height (low/medium/high).
    uint8_t chairSlots=0, chairHeight=0;
    uint32_t createItemId=0; uint16_t createItemCount=0; // 4.1347 a goober's data10 CREATE_ITEM at the user
    uint32_t createCostItemId=0; uint16_t createCostCount=0; // 4.1742 the create spell's reagent (go_fel_crystalforge: 10 Apexis Shards)
    uint32_t useNeedItemId=0; uint16_t useNeedItemCount=0; // 4.1762 a SPELLCASTER's spell cast condition (CONDITION_ITEM, carried, not taken)
    // 2.71: a catalog quest chest (qobjects.pack). It has no shared state:
    // each character depletes it for itself until it respawns, not saved.
    bool catalogObject=false;
    // GAMEOBJECT_TYPE_QUESTGIVER: the quests it starts and ends.
    std::vector<uint32_t> questStarts, questEnds;
    // GAMEOBJECT_TYPE_GOOBER: usable only while this quest is incomplete (data1).
    uint32_t questGate=0;
    // 2.40: a scripted GAMEOBJECT_TYPE_QUESTGIVER may open a gossip menu
    // without creature npcflags; only the catalog's GO owner pack sets this.
    uint32_t gossipMenuId=0;
    // 2.73: a holiday object stands only while this game_event runs.
    uint32_t eventId=0;
    // or while one of these further game_events runs (several positive memberships: GameEventMgr::
    // GameEventUnspawn keeps it while another of its events is active, hasGameObjectActiveEventExcept).
    std::vector<uint16_t> extraEventIds;
    // 2.97: an object of an instance map (iobjects.pack): every instance
    // keeps its own state. Doors and buttons start open or closed as the
    // spawn says, carry their template flags (GO_FLAG_*) and auto-close time,
    // and a character may use them by hand only when `playerUsable`.
    bool instanceObject=false, initialOpen=false, playerUsable=false;
    // gameobject.spawnMask of an instance spawn that not every mode of its map loads (bit = the difficulty):
    // 0 for one in every mode. Impl::instanceObjectInMode.
    uint8_t spawnMask=0;
    // a chest of a negative creature-style spawntimesecs (GameObject::m_spawnedByDefault false): absent from the
    // instance until a script respawns it (Impl::smartObjectRespawn, DoRespawnGameObject).
    bool initiallyDespawned=false;
    // an open-world spawn a SmartAI row reaches, carried as an instance object of the
    // open world (instance 0): its state is the world's, never saved (a restart respawns it).
    bool worldObject=false;
    // A door the realm can open (by hand or an installed creature row) blocks
    // while closed; any other door is shown but lets characters through.
    bool blocking=false;
    uint32_t flags=0, autoCloseMs=0;
    // 3.07: the key item its lock asks for (Lock.dbc LOCK_KEY_ITEM), carried
    // by the character using it (Spell::EffectOpenLock with the key).
    uint32_t keyQuestId=0;bool keyConsume=false; // 4.1407 the key's own spell: QUEST_COMPLETE (and the key spent)
    uint32_t keyItemId=0;
    bool simonCluster=false; // 4.1744 go_simon_cluster: a press heard by the nearest Simon Game Bunny (simonClusterUse)
    bool ribbonPole=false; // 4.1800 Midsummer's Ribbon Pole: its use starts the dance (ribbonPoleUse, local_holiday.hpp)
    bool blastenheimerCannon=false; // 4.1819 a Darkmoon Blastenheimer cannon: its use is the launch (blastenheimerCannonUse)
    // a holiday music doodad (go_midsummer_music 1, go_pirate_day_music 2): holidayMusicTick plays its music.
    // go_bells 3 (holidayBellTick), go_brewfest_music 4 (holidayMusicTick by the object's area).
    uint8_t musicScript=0;
    bool wondervoltTrap=false; // 4.1814 the PX-238 Winter Wondervolt TRAP (spell_winter_wondervolt_trap): wondervoltTick
    bool flamesScript=false; // 4.1814 go_flames on a world event's fire: flamesTick
    bool heatScript=false; // 4.1825 go_heat (flamesTick as well: Heat 7902, 20-25 fire at the players within 3 yd)
    // P16 a tilted instance spawn's whole rotation (gameobject.rotation0-3: x, y, z, w - GameObject::m_localRotation, sent as
    // UPDATEFLAG_ROTATION's packed quaternion); all zero for one drawn by its orientation alone.
    float rotation[4]={0,0,0,0};
    bool hasRotation() const {return rotation[0]!=0||rotation[1]!=0||rotation[2]!=0||rotation[3]!=0;}
};
inline constexpr uint32_t kLocalInstanceObjectIdBit=0x20000000u;
/// 2.71: a catalog quest object's id carries this bit above its spawn guid.
inline constexpr uint32_t kLocalQuestObjectIdBit=0x40000000u;
inline constexpr uint64_t kLocalStoredObjectBit=1ull<<62; // F7 a placed object kept in a creature's stored target list (STORE_TARGET_LIST)
inline constexpr uint32_t kLocalGoFlagInUse=0x1, kLocalGoFlagLocked=0x2, kLocalGoFlagInteractCond=0x4, kLocalGoFlagNotSelectable=0x10;
/// 2.97 (Save49, LAN114): an instance object whose state left its spawn's -
/// open or closed, the loot state GameObject::UseDoorOrButton sets
/// (activated until ResetDoorOrButton), the GO_FLAG_* the scripts changed and
/// the auto-close countdown.
struct LocalInstanceObjectState {
    uint32_t instanceId=0, id=0, revision=1;
    bool open=false, activated=false;
    uint32_t flags=0, remainingMs=0;
    // GameObject::SetPhaseMask by a script (SMART_ACTION_SET_INGAME_PHASE_MASK on the object): the object's phase
    // now, 0 its spawn's (gameobject.phaseMask). Not saved: the reference keeps it in memory only.
    uint32_t phaseMask=0;
    bool operator==(const LocalInstanceObjectState&) const = default;
};
/// Original SMART_ACTION_TALK rows (tools/local_realm/compile_creature_talk.py).
enum class LocalCreatureTalkEvent : uint8_t { Aggro=1, Kill=2, Death=3, QuestAccept=4, QuestReward=5,
    UpdateIc=6, UpdateOoc=7, HealthPct=8 };
enum class LocalCreatureSmartAction : uint8_t { Talk=1, FleeForAssist=2 };
/// creature_text.Type values, which are the ChatMsg ids the client prints.
inline constexpr uint8_t kLocalChatMonsterSay=12, kLocalChatMonsterYell=14, kLocalChatMonsterWhisper=15,
    kLocalChatMonsterEmote=16, kLocalChatRaidBossEmote=41, kLocalChatRaidBossWhisper=42,
    kLocalChatTextEmote=11; // P14 CHAT_MSG_TEXT_EMOTE (creature_text Type 11): the say range (GetRangeForChatType's default)
/// 2.75: creature_text lines up to four chat lines long (CreatureTextMgr sends
/// the whole text; the local chat path carries 255 bytes per message).
inline constexpr size_t kLocalMaxCreatureTextBytes=1020;
inline bool localCreatureWhisper(uint8_t chatType){return chatType==kLocalChatMonsterWhisper||chatType==kLocalChatRaidBossWhisper;}
struct LocalCreatureTalkLine { std::string text; uint8_t chatType=kLocalChatMonsterSay; float weight=100; uint32_t soundId=0; /* 4.1084 SoundEntries.dbc */ uint32_t emoteId=0; /* 4.1085 Emotes.dbc */ };
struct LocalCreatureTalkRule {
    int64_t owner=0;          // >0 creature entry, <0 spawn guid script
    uint32_t entry=0, questId=0, cooldownMinMs=0, cooldownMaxMs=0;
    LocalCreatureTalkEvent event=LocalCreatureTalkEvent::Aggro;
    uint8_t chance=100, ownerIndex=0; // ownerIndex: bit in LocalRealmNpc::talkOnceMask
    bool once=false, keepOnEvade=false, invokerTarget=false, withEmote=false;
    LocalCreatureSmartAction action=LocalCreatureSmartAction::Talk;
    // Timed events: UPDATE_IC/OOC initial+repeat, HEALTH_PCT range+repeat.
    uint32_t initialMinMs=0, initialMaxMs=0, repeatMinMs=0, repeatMaxMs=0;
    uint8_t minPct=0, maxPct=100;
    std::vector<LocalCreatureTalkLine> lines;
};
inline constexpr size_t kLocalMaxCreatureTalkRules=4096;
/// A creature_text group the generated SmartAI family's TALK action names
/// (2.37; compile_creature_talk.py's textGroups): the talker's entry and the
/// group id with its weighted lines.
struct LocalCreatureTextGroup {
    uint32_t entry=0;
    uint8_t group=0;
    std::vector<LocalCreatureTalkLine> lines;
};
inline constexpr size_t kLocalMaxCreatureTextGroups=16384;
/// World.conf defaults used by Creature::DoFleeToGetAssistance / CallAssistance.
inline constexpr float kLocalFleeAssistanceRadius=30.f, kLocalAssistanceRadius=10.f;
inline constexpr uint32_t kLocalAssistanceDelayMs=2000, kLocalFleeDelayMs=7000, kLocalSeekAssistanceTimeoutMs=10000;
/// 3.03 CreatureFamilyAssistancePeriod (the periodic CallAssistance).
inline constexpr uint32_t kLocalAssistancePeriodMs=3000;
/// CreatureTextMgr listen ranges (ListenRange.Say / .TextEmote / .Yell); a
/// whisper goes to its target wherever it stands on the map (SendChatPacket).
inline float localCreatureTalkRange(uint8_t chatType) {
    if(localCreatureWhisper(chatType))return 1.0e9f;
    return chatType==kLocalChatMonsterYell?300.f:chatType==kLocalChatRaidBossEmote?1000.f:25.f;
}
/// Race/class/gender placeholders the client expands in creature text.
std::string localExpandCreatureText(const std::string& text,const LocalRealmPlayer* target);
/// 2.75: a creature line longer than one chat message, split at spaces into
/// messages of at most 255 bytes (never inside a UTF-8 sequence).
std::vector<std::string> localSplitCreatureText(const std::string& text);
struct LocalChairSeat {
    uint32_t objectId=0,mapId=0;
    uint8_t slot=0,standState=0;
    float x=0,y=0,z=0,orientation=0;
};
/// AzerothCore pool_template/pool_gameobject with equal member chances.
struct LocalGameObjectPool {
    uint32_t id=0, maxActive=1;
    std::vector<uint32_t> members; // sorted object IDs
};
inline constexpr size_t kLocalMaxGameObjectPools=256;
inline constexpr size_t kLocalMaxGameObjects=1024;
inline bool localGameObjectStateful(LocalGameObjectKind kind) {
    return kind==LocalGameObjectKind::Door || kind==LocalGameObjectKind::Chest || kind==LocalGameObjectKind::Resource;
}
/// Player::SkillGainChance for gathering (Player.cpp UpdateGatherSkill):
/// grey at required+100, green +50, yellow +25, otherwise orange; returned in
/// thousandths with the default rates 0/25/75/100 %.
inline uint32_t localGatherSkillChance(uint32_t current,uint32_t required) {
    if(current>=required+100)return 0;
    if(current>=required+50)return 250;
    if(current>=required+25)return 750;
    return 1000;
}
/// GameObject::Use GAMEOBJECT_TYPE_CHAIR slot geometry: slots lie on the line
/// through the object orthogonal to its facing, `size` apart and centred.
inline std::array<float,2> localChairSlotPosition(const LocalGameObject& object,uint8_t slot) {
    const float relative=object.scale*float(slot)-object.scale*float(object.chairSlots-1)/2.f;
    const float orthogonal=object.orientation+1.57079632679f;
    return {object.x+relative*std::cos(orthogonal),object.y+relative*std::sin(orthogonal)};
}
/// Stand state UNIT_STAND_STATE_SIT_LOW_CHAIR(4) + chair height.
inline uint8_t localChairStandState(const LocalGameObject& object) { return uint8_t(4+std::min<uint8_t>(object.chairHeight,2)); }
/// Nearest free slot, skipping slots another character occupies (within 0.1
/// yards, as GameObject::Use does). Returns -1 when every slot is taken.
template<class Occupied>
inline int localChairNearestFreeSlot(const LocalGameObject& object,float px,float py,Occupied&& occupied) {
    if(object.kind!=LocalGameObjectKind::Chair || !object.chairSlots)return -1;
    int best=-1;float lowest=std::numeric_limits<float>::max();
    for(uint8_t slot=0;slot<object.chairSlots;++slot) {
        const auto pos=localChairSlotPosition(object,slot);
        if(occupied(pos[0],pos[1]))continue;
        const float d=std::hypot(px-pos[0],py-pos[1]);
        if(d<=lowest){lowest=d;best=slot;}
    }
    return best;
}
/// LootTemplate::Process for one gameobject loot id and one looter. Ungrouped
/// rows roll independently; each group yields at most one row: explicitly
/// chanced rows first against one 0-100 roll, then a uniform equal-chance row.
/// Quest rows reach only a player who still needs that item.
template<class Rng,class NeedsItem>
inline std::vector<LocalItemStack> localRollGameObjectLoot(const std::vector<LocalGameObjectLootRow>& rows,Rng& rng,NeedsItem&& needs) {
    std::vector<LocalItemStack> out;
    const auto chance=[&]{return std::uniform_real_distribution<float>(0.f,100.f)(rng);};
    const auto emit=[&](const LocalGameObjectLootRow& row) {
        if(row.questRequired && !needs(row.itemId))return;
        const auto count=uint16_t(std::uniform_int_distribution<uint32_t>(row.minCount,std::max(row.minCount,row.maxCount))(rng));
        for(auto& stack:out)if(stack.itemId==row.itemId){stack.count=uint16_t(std::min<uint32_t>(65535,stack.count+count));return;}
        LocalItemStack stack;stack.itemId=row.itemId;stack.count=count;out.push_back(stack);
    };
    uint8_t maxGroup=0;
    for(const auto& row:rows) {
        if(row.group){maxGroup=std::max(maxGroup,row.group);continue;}
        if(row.chance>=100.f || chance()<row.chance)emit(row);
    }
    for(uint32_t group=1;group<=maxGroup;++group) {
        std::vector<const LocalGameObjectLootRow*> explicitRows,equalRows;
        for(const auto& row:rows)if(row.group==group)(row.chance>0?explicitRows:equalRows).push_back(&row);
        if(explicitRows.empty()&&equalRows.empty())continue;
        const LocalGameObjectLootRow* picked=nullptr;
        if(!explicitRows.empty()) {
            float roll=chance();
            for(const auto* row:explicitRows) {
                if(row->chance>=100.f){picked=row;break;}
                roll-=row->chance;
                if(roll<0){picked=row;break;}
            }
        }
        if(!picked && !equalRows.empty())
            picked=equalRows[std::uniform_int_distribution<size_t>(0,equalRows.size()-1)(rng)];
        if(picked)emit(*picked);
    }
    return out;
}
inline bool validLocalGameObjectLootTable(const std::vector<LocalGameObjectLootRow>& rows,size_t maxRows=kLocalMaxGameObjectLootRows) {
    if(rows.size()>maxRows)return false;
    std::set<std::pair<uint8_t,uint32_t>> seen;
    for(const auto& row:rows) {
        if(!row.itemId || !std::isfinite(row.chance) || row.chance<0 || row.chance>100 || (!row.group && row.chance<=0) ||
           !row.minCount || row.maxCount<row.minCount || !seen.insert({row.group,row.itemId}).second)return false;
    }
    return true;
}
/// 2.96 LootTemplate::Process (LootMgr.cpp) for a creature's loot. Ungrouped
/// rows roll their chance; a reference row that passes processes its
/// reference_loot_template maxCount times. Each group yields at most one row:
/// explicitly chanced rows against one 0-100 roll, else a uniform
/// equal-chanced row, skipping an item the loot already holds from that group
/// (LootGroupInvalidSelector: an equippable item once, any other three times).
/// Loot::AddItem keeps at most 16 items and 32 quest items; a quest row reaches
/// only a looter who still needs the item.
using LocalLootReferences=std::map<uint32_t,std::vector<LocalGameObjectLootRow>>;
/// 4.1859 `allowed(condition set)`: LootItem::AllowedForPlayer's conditions for the looter - a conditioned row is rolled
/// as any other (it still takes its group's pick) and kept only when the looter meets it; without a predicate a
/// conditioned row never reaches the loot.
template<class Rng,class NeedsItem,class Equippable,class Allowed>
inline std::vector<LocalItemStack> localRollCreatureLoot(const std::vector<LocalGameObjectLootRow>& rows,const LocalLootReferences& refs,
                                                         Rng& rng,NeedsItem&& needs,Equippable&& equippable,Allowed&& allowed) {
    struct Drop { uint32_t itemId=0; uint8_t group=0; uint16_t count=0; bool quest=false; uint32_t condition=0; };
    std::vector<Drop> drops;
    const auto chance=[&]{return std::uniform_real_distribution<float>(0.f,100.f)(rng);};
    const auto add=[&](const LocalGameObjectLootRow& row) {
        const auto same=std::count_if(drops.begin(),drops.end(),[&](const Drop& d){return d.quest==row.questRequired;});
        if(size_t(same)>=(row.questRequired?32u:16u))return;
        const auto count=uint16_t(std::uniform_int_distribution<uint32_t>(row.minCount,std::max(row.minCount,row.maxCount))(rng));
        drops.push_back({row.itemId,row.group,count,row.questRequired,row.condition});
    };
    std::function<void(const std::vector<LocalGameObjectLootRow>&,unsigned)> process;
    const auto reference=[&](const LocalGameObjectLootRow& row,unsigned depth) {
        const auto it=refs.find(row.reference);
        if(it==refs.end()||depth>=8)return;
        for(uint32_t i=0;i<row.maxCount;++i)process(it->second,depth+1);
    };
    process=[&](const std::vector<LocalGameObjectLootRow>& table,unsigned depth) {
        uint8_t maxGroup=0;
        for(const auto& row:table) {
            if(row.group){maxGroup=std::max(maxGroup,row.group);continue;}
            if(!(row.chance>=100.f || chance()<row.chance))continue;
            if(row.reference)reference(row,depth);else add(row);
        }
        for(uint32_t group=1;group<=maxGroup;++group) {
            const auto invalid=[&](const LocalGameObjectLootRow& row) {
                if(row.reference)return false;
                const auto found=std::count_if(drops.begin(),drops.end(),[&](const Drop& d){return d.itemId==row.itemId&&d.group==row.group;});
                return equippable(row.itemId)?found>=1:found>=3;
            };
            std::vector<const LocalGameObjectLootRow*> explicitRows,equalRows;
            for(const auto& row:table)if(row.group==group&&!invalid(row))(row.chance>0?explicitRows:equalRows).push_back(&row);
            const LocalGameObjectLootRow* picked=nullptr;
            if(!explicitRows.empty()) {
                float roll=chance();
                for(const auto* row:explicitRows) {
                    if(row->chance>=100.f){picked=row;break;}
                    roll-=row->chance;
                    if(roll<0){picked=row;break;}
                }
            }
            if(!picked && !equalRows.empty())
                picked=equalRows[std::uniform_int_distribution<size_t>(0,equalRows.size()-1)(rng)];
            if(!picked)continue;
            if(picked->reference)reference(*picked,depth);else add(*picked);
        }
    };
    process(rows,0);
    std::vector<LocalItemStack> out;
    for(const auto& d:drops) {
        if(d.quest && !needs(d.itemId))continue;
        if(d.condition && !allowed(d.condition))continue;
        const auto it=std::find_if(out.begin(),out.end(),[&](const LocalItemStack& s){return s.itemId==d.itemId;});
        if(it!=out.end()){it->count=uint16_t(std::min<uint32_t>(65535,it->count+d.count));continue;}
        LocalItemStack stack;stack.itemId=d.itemId;stack.count=d.count;out.push_back(stack);
    }
    return out;
}
template<class Rng,class NeedsItem,class Equippable>
inline std::vector<LocalItemStack> localRollCreatureLoot(const std::vector<LocalGameObjectLootRow>& rows,const LocalLootReferences& refs,
                                                         Rng& rng,NeedsItem&& needs,Equippable&& equippable) {
    return localRollCreatureLoot(rows,refs,rng,std::forward<NeedsItem>(needs),std::forward<Equippable>(equippable),[](uint32_t){return false;});
}
/// 2.96: a creature loot table and its references - item rows name an item,
/// reference rows (item 0) a known reference processed 1..255 times.
inline bool validLocalCreatureLootTable(const std::vector<LocalGameObjectLootRow>& rows,const LocalLootReferences& refs,size_t maxRows=kLocalMaxGameObjectLootRows) {
    const auto table=[&](const std::vector<LocalGameObjectLootRow>& t) {
        if(t.empty()||t.size()>maxRows)return false;
        for(const auto& row:t) {
            if(!std::isfinite(row.chance) || row.chance<0 || row.chance>100 || (!row.group && row.chance<=0) ||
               !row.minCount || row.maxCount<row.minCount)return false;
            if(row.reference ? (row.itemId || row.questRequired || !refs.count(row.reference)) : !row.itemId)return false;
        }
        return true;
    };
    if(!table(rows))return false;
    for(const auto& [id,t]:refs)if(!id||!table(t))return false;
    return true;
}
inline uint64_t localGameObjectGuid(uint32_t id) { return 0xf110000100000000ULL | uint64_t(id); }
/// 2.71: the object id of a local gameobject guid, 0 for any other guid.
inline uint32_t localGameObjectIdOfGuid(uint64_t guid) {
    return (guid & 0xffffffff00000000ULL) == 0xf110000100000000ULL ? uint32_t(guid) : 0;
}
/// 4.1601 WorldObject::InSamePhase of a creature and a placed object: their phase masks (a creature's spawn mask, the
/// object's gameobject.phaseMask; 1 when unset) share a bit - the IsWithinDistInMap a SmartAI object search applies.
inline bool localNpcSharesObjectPhase(const LocalRealmNpc& n,const LocalGameObject& o) {
    const uint32_t npc=n.requiredPhaseMask?n.requiredPhaseMask:1u,object=o.requiredPhaseMask?o.requiredPhaseMask:1u;
    return (npc&object)!=0;
}
/// 4.1793 WorldObject::InSamePhase of a character and an object whose phase a script may have changed: `phaseMask` is
/// the object's current mask (LocalInstanceObjectState::phaseMask; 0 its spawn's gameobject.phaseMask).
inline bool localGameObjectPhaseVisible(const LocalGameObject& object,const LocalRealmPlayer& player,uint32_t phaseMask=0) {
    return phaseMask?localPhaseVisible(player.phaseMask,phaseMask,0):localPhaseVisible(player.phaseMask,object.requiredPhaseMask,object.excludedPhaseMask);
}
inline bool localGameObjectVisible(const LocalGameObject& object,const LocalRealmPlayer& player,uint32_t phaseMask=0) {
    // 2.97: an instance object stands in every copy of its map.
    // and in its spawn's phase (WorldObject::InSamePhase: gameobject.phaseMask). An open-world script object
    // (4.1103 worldObject, instance 0) stands for the characters of the open world - before 4.1601 it never counted as
    // visible there, so localGameObjectUsable refused the 4.1103 / 4.1538 open-world goobers and buttons.
    // 4.1793 `phaseMask`: the instance object's phase a script set (0 the spawn's).
    if(object.instanceObject)return (object.worldObject?!player.instanceId:player.instanceId!=0) && object.mapId==player.mapId &&
        localGameObjectPhaseVisible(object,player,phaseMask);
    return !player.instanceId && object.mapId==player.mapId &&
        localPhaseVisible(player.phaseMask,object.requiredPhaseMask,object.excludedPhaseMask);
}
// the worn enchantments' MOD_SKILL of a skill (local_item_enchant.hpp).
int32_t localItemEnchantSkillBonus(const LocalRealmPlayer& player,uint32_t skill);
inline bool localGameObjectUsable(const LocalGameObject& object,const LocalRealmPlayer& player,uint32_t phaseMask=0) {
    if(object.kind==LocalGameObjectKind::Decorative || !localGameObjectVisible(object,player,phaseMask) || player.dead || player.ghost || !player.health ||
       player.vehicleGuid || player.flight.active || player.transportEntry || player.castingSpellId || player.attackTarget ||
       !localScriptConditionMatches(player,object.requiredScriptId,object.requiredValue))return false;
    // Range first: most of the ~900 placed objects are far away every frame.
    const float dx=object.x-player.x,dy=object.y-player.y,dz=object.z-player.z;
    if(!std::isfinite(dx+dy+dz) || dx*dx+dy*dy+dz*dz>object.useRadius*object.useRadius)return false;
    if(object.requiredSkillId && std::none_of(player.professions.begin(),player.professions.end(),[&](const auto& skill){
        // Player::GetSkillValue: the base value plus the temporary bonus.
        return skill.skillId==object.requiredSkillId && uint32_t(skill.current)+uint32_t(localItemEnchantSkillBonus(player,skill.skillId))>=object.requiredSkill;
    }))return false;
    if((object.toolItemId || !object.toolItemIds.empty()) && std::none_of(player.inventory.begin(),player.inventory.end(),[&](const auto& item){
        return item.count && (item.itemId==object.toolItemId ||
            std::find(object.toolItemIds.begin(),object.toolItemIds.end(),item.itemId)!=object.toolItemIds.end());
    }))return false;
    if(object.requiredQuestId && std::none_of(player.quests.begin(),player.quests.end(),[&](const auto& quest){
        return quest.id==object.requiredQuestId && quest.status==LocalQuestStatus::Active;
    }))return false;
    return true;
}
// Package 12: glyphs. GlyphProperties.dbc (ID, SpellId, TypeFlags,
// SpellIconId) and GlyphSlot.dbc (ID, TypeFlags, Order) from the player's own
// client data; `type` 0 is a major glyph or socket, 1 a minor one.
struct LocalGlyphDefinition {
    uint16_t id = 0;
    uint32_t spellId = 0, iconId = 0;
    uint8_t type = 0;
};
inline constexpr size_t kLocalGlyphSockets = 6; // MAX_GLYPH_SLOT_INDEX
// The talent-based spells one talent group can hold aside: a talent's own
// spell and the trainer ranks hanging off it. 71 points never reach it.
inline constexpr size_t kLocalMaxTalentGroupSpells = 64;
struct LocalGlyphSocketDefinition {
    uint16_t slotId = 0; // GlyphSlot.dbc ID, PLAYER_FIELD_GLYPH_SLOTS_1 + order - 1
    uint8_t type = 0;
};
// One glyph item (item_template class 16, see local_glyph_items_generated.inc)
// with its on-use spell resolved against Spell.dbc: the SPELL_EFFECT_APPLY_GLYPH
// MiscValue, the cast time, the interrupt flags and the combat attribute. A
// nonempty unsupportedReason refuses the item at the socket.
struct LocalGlyphItem {
    uint32_t itemId = 0, spellId = 0, allowableClasses = 0, castTimeMs = 0, interruptFlags = 0;
    uint16_t glyphId = 0;
    uint8_t classId = 0, requiredLevel = 0;
    bool consume = true, notInCombat = false;
    std::string unsupportedReason;
};
// Dual Talent Specialization as the client's Spell.dbc teaches it: 63680 Teach
// Learn Talent Specialization Switches (SPELL_EFFECT_LEARN_SPELL x2) and 63624
// Learn a Second Talent Specialization (SPELL_EFFECT_TALENT_SPEC_COUNT), which
// PlayerGossip.cpp casts for GOSSIP_OPTION_LEARNDUALSPEC.
struct LocalDualSpecContent {
    bool ready = false;
    uint8_t specCount = 0;
    std::vector<uint32_t> taughtSpells;
    uint8_t minimumLevel = 40; // CONFIG_MIN_DUALSPEC_LEVEL
};
// Everything setGlyphContent installs, as importClientGlyphs builds it.
struct LocalGlyphContent {
    std::vector<LocalGlyphDefinition> glyphs;
    std::array<LocalGlyphSocketDefinition,kLocalGlyphSockets> sockets{};
    bool socketsReady=false;
    std::vector<LocalGlyphItem> items;
    LocalDualSpecContent dualSpec;
};
struct LocalWorldContent {
    mutable bool mailboxSitesReady=false;
    mutable uint32_t mailboxMap=0;
    mutable float mailboxX=0,mailboxY=0,mailboxZ=0;
    mutable std::vector<LocalMailboxSite> mailboxSites;
    uint32_t fingerprint = 0;
    std::string sourcePath;
    std::vector<LocalItemDefinition> items;
    // All corrected SpellInfo rows contribute, not just admitted class spells.
    std::vector<uint32_t> arenaAllowedEnchantments;
    bool arenaEnchantmentsReady=false;
    std::vector<LocalSpellDefinition> spells;
    // Immutable installed-content index: talent ID, rank, spell ID. No player cache.
    bool talentIndexReady=false;
    std::vector<std::array<uint32_t,3>> talentSpellIndex;
    // glyphs and dual specialization (setGlyphContent). Sorted by id /
    // itemId. `glyphSockets` is indexed by socket (GlyphSlot.dbc Order - 1).
    std::vector<LocalGlyphDefinition> glyphs;
    std::array<LocalGlyphSocketDefinition,kLocalGlyphSockets> glyphSockets{};
    bool glyphSocketsReady=false;
    std::vector<LocalGlyphItem> glyphItems;
    LocalDualSpecContent dualSpec;
    // ItemLimitCategory.dbc (setItemLimitCategories), sorted by id.
    std::vector<LocalItemLimitCategory> itemLimitCategories;
    const LocalItemLimitCategory* itemLimitCategory(uint32_t id) const {
        auto it=std::lower_bound(itemLimitCategories.begin(),itemLimitCategories.end(),id,[](const auto& l,uint32_t v){return l.id<v;});
        return it!=itemLimitCategories.end()&&it->id==id?&*it:nullptr;
    }
    // ItemExtendedCost.dbc (setItemExtendedCosts), sorted by id.
    std::vector<LocalItemExtendedCost> itemExtendedCosts;
    const LocalItemExtendedCost* itemExtendedCost(uint32_t id) const {
        auto it=std::lower_bound(itemExtendedCosts.begin(),itemExtendedCosts.end(),id,[](const auto& l,uint32_t v){return l.id<v;});
        return it!=itemExtendedCosts.end()&&it->id==id?&*it:nullptr;
    }
    // TotemCategory.dbc (setTotemCategories), sorted by id.
    std::vector<LocalTotemCategory> totemCategories;
    const LocalTotemCategory* totemCategory(uint32_t id) const {
        auto it=std::lower_bound(totemCategories.begin(),totemCategories.end(),id,[](const auto& l,uint32_t v){return l.id<v;});
        return it!=totemCategories.end()&&it->id==id?&*it:nullptr;
    }
    const LocalGlyphDefinition* glyph(uint16_t id) const {
        auto it=std::lower_bound(glyphs.begin(),glyphs.end(),id,[](const auto& g,uint16_t v){return g.id<v;});
        return it!=glyphs.end()&&it->id==id?&*it:nullptr;
    }
    const LocalGlyphItem* glyphItem(uint32_t itemId) const {
        auto it=std::lower_bound(glyphItems.begin(),glyphItems.end(),itemId,[](const auto& g,uint32_t v){return g.itemId<v;});
        return it!=glyphItems.end()&&it->itemId==itemId?&*it:nullptr;
    }
    // Sorted by spellId, like every other definition list here.
    std::vector<LocalRecipe> recipes;
    std::vector<LocalQuestDefinition> quests;
    bool questChainCatalogRequired = false;
    std::map<uint32_t, LocalQuestChainGate> questChainGates;
    // Authored state/phase transitions keyed by quest ID or NPC entry. They are
    // immutable content; only their results live in the character save.
    std::vector<LocalScriptTrigger> scriptTriggers;
    std::vector<LocalScriptTimerAction> scriptTimerActions;
    std::vector<LocalScriptAction> scriptActions;
    std::vector<LocalScriptArea> scriptAreas;
    std::vector<LocalGameObject> gameObjects;
    std::vector<LocalGameObjectPool> gameObjectPools;
    // Sorted by (owner, event); guid-scripted spawns ignore their entry rules.
    std::vector<LocalCreatureTalkRule> creatureTalk;
    std::vector<LocalCreatureTextGroup> creatureTextGroups; // sorted by (entry, group)
    const LocalCreatureTextGroup* creatureText(uint32_t entry,uint8_t group) const {
        auto it=std::lower_bound(creatureTextGroups.begin(),creatureTextGroups.end(),std::pair<uint32_t,uint8_t>{entry,group},
            [](const auto& a,const auto& key){return a.entry!=key.first?a.entry<key.first:a.group<key.second;});
        return it!=creatureTextGroups.end()&&it->entry==entry&&it->group==group?&*it:nullptr;
    }
    std::vector<uint32_t> creatureGuidScripts;
    std::vector<LocalEscortRoute> escortRoutes;
    // Immutable shared schedules; mutable lifecycle belongs to LocalRealm and
    // is persisted once for the authority rather than once per character.
    std::vector<LocalWorldEventSchedule> worldEvents;
    std::vector<LocalVehicleKit> vehicleKits;
    std::vector<LocalNpcDefinition> npcs;
    std::vector<LocalNpcSpawn> spawns;
    // 2.39: waypoint_data paths of a content file without a catalog (tests);
    // the catalog's paths.pack is the source otherwise.
    std::map<uint32_t,std::vector<LocalWaypointNode>> waypointPaths;
    // 2.41: summoned object templates a test defines (the catalog's objects.pack otherwise).
    std::map<uint32_t,LocalObjectTemplate> objectTemplates;
    // 2.40: the gossip tables of a test content (the catalog carries them otherwise).
    std::map<uint32_t,LocalGossipMenu> gossipMenus;
    std::map<uint32_t,LocalGossipText> gossipTexts;
    std::map<uint32_t,LocalGossipOwner> gossipOwners;
    LocalRealmPlayer start;
    bool classResources = false, clientStarterSpells = false;
    std::string spellDiagnostic;
    std::shared_ptr<LocalWorldCatalog> catalog;
    // Lazy definitions have stable addresses and fixed cache caps. Spawn rows
    // remain on disk and are fetched only for active regions.
    mutable std::map<uint32_t, LocalItemDefinition> itemCache;
    mutable std::map<uint32_t, LocalSpellDefinition> spellCache;
    mutable std::map<uint32_t, LocalQuestDefinition> questCache;
    // the quest reset periods the authority last set (0: no clock) and
    // the pool members they leave idle.
    mutable uint32_t questResetDay = 0, questResetWeek = 0, questResetMonth = 0; // 4.1726 month
    void refreshQuestPools() const;
    mutable std::map<uint32_t, LocalNpcDefinition> npcCache;
    // O(1) id -> slot indexes over the sorted spells / npcs / items
    // vectors (a binary search over several-KB rows touched a new cache line
    // and page per probe, thousands of times per tick). Built lazily; a slot
    // is checked against its row's id on every lookup, so a re-sorted or
    // grown vector falls back to the search and rebuilds.
    mutable std::vector<uint32_t> spellSlots,npcSlots,itemSlots;
    mutable std::map<uint32_t, std::vector<uint32_t>> npcQuestCache;
    mutable std::map<uint32_t, std::vector<uint32_t>> objectQuestCache;
    // 2.71: the catalog quest chests read so far (ids carry bit 30).
    mutable std::map<uint32_t, LocalGameObject> questObjectCache;
    mutable std::string catalogError;
    const LocalVehicleKit* vehicleKit(uint32_t id) const;
    /// 4.1580 the bar of a hull of template `entry` on Vehicle.dbc id `id`: the template's own kit
    /// (kLocalVehicleEntryKitBit | entry, patch_vehicle_catalog.py's VEHICLE_ENTRY_KIT_BIT) when another template of
    /// that id makes another bar, else the id's kit.
    const LocalVehicleKit* vehicleKitFor(uint32_t id,uint32_t entry) const;
    const LocalEscortRoute* escortRoute(uint32_t id) const;
    const LocalWorldEventSchedule* worldEvent(uint32_t id) const;
    const LocalGameObject* gameObject(uint32_t id) const;
    const LocalGameObjectPool* gameObjectPool(uint32_t id) const;
    const LocalScriptAction* scriptAction(uint32_t id) const;
    const LocalGameObject* nearbyGameObject(const LocalRealmPlayer& player) const;
    /// 2.71: the catalog quest chests within `radius` (2D) of a point, nearest first.
    std::vector<const LocalGameObject*> questObjectsNear(uint32_t mapId, float x, float y, float radius) const;
    // 2.97: the instance maps' objects near a point (catalog iobjects).
    std::vector<const LocalGameObject*> instanceObjectsNear(uint32_t mapId, float x, float y, float radius) const;
    // 2.98: every instance object of a map (authored ones, then the catalog's).
    std::vector<const LocalGameObject*> instanceObjectsOnMap(uint32_t mapId) const;
    const LocalItemDefinition* item(uint32_t id) const;
    const LocalSpellDefinition* spell(uint32_t id) const;
    const LocalRecipe* recipe(uint32_t spellId) const;
    const LocalQuestDefinition* quest(uint32_t id) const;
    const LocalNpcDefinition* npc(uint32_t id) const;
    std::vector<LocalQuestDefinition> questsForNpc(uint32_t entry) const;
    std::vector<LocalQuestDefinition> questsForObject(uint32_t entry) const;
};
/// Whether an active quest still needs this item (collect objective below its
/// count). Mirrors Player::HasQuestForItem for quest loot and INTERACT_COND.
bool localPlayerNeedsQuestItem(const LocalRealmPlayer& player,const LocalWorldContent& content,uint32_t itemId);
/// Whether a creature entry's creature_loot_template (its lootid, LOOT_MODE_DEFAULT rows, and the reference tables
/// they reach, a bounded walk) holds the item at a positive chance - the playerbots' collect-quest picker.
bool localCreatureDropsItem(uint32_t entry,uint32_t itemId);
/// Base usability plus GO_FLAG_INTERACT_COND quest-loot gating.
bool localGameObjectUsable(const LocalGameObject& object,const LocalRealmPlayer& player,const LocalWorldContent& content,uint32_t phaseMask=0); // 4.1793 phaseMask
const LocalVehicleAbility* localVehicleCastAbility(const LocalVehicleCast& cast,const LocalWorldContent& content);
bool validLocalVehicleCastView(const LocalVehicleCast& cast,const LocalWorldContent& content);
inline std::array<float,3> localVehicleSeatPosition(const LocalRealmNpc& vehicle,uint8_t seat) {
    std::array<float,3> result{vehicle.x,vehicle.y,vehicle.z};
    if(seat>=vehicle.vehicleSeatCount || seat>=8)return result;
    const auto& offset=vehicle.vehicleSeatOffsets[seat];const float c=std::cos(vehicle.orientation),s=std::sin(vehicle.orientation);
    result[0]+=offset[0]*c-offset[1]*s;result[1]+=offset[0]*s+offset[1]*c;result[2]+=offset[2];
    return result;
}
// P14 Vehicle::AddPassenger's UNIT_FLAG_NOT_SELECTABLE (Vehicle.cpp:407): the Vehicle.dbc seats flagged
// VEHICLE_SEAT_FLAG_PASSENGER_NOT_SELECTABLE after SpellInfoCorrections' seat edits (tools/local_realm/generate_vehicle_seat_flags.py).
inline constexpr uint32_t kLocalBreakShieldSpell = 62626; // P14 Shield-Breaker (2K): spell_gen_break_shield's EFFECT_1 by id
/// P14 the creature spells whose SCRIPT_EFFECT takes one Defend layer of the hit unit: spell_gen_break_shield's EFFECT_1 (Shield-Breaker
/// 62626 / 65147, Necrocution 63233) and spell_gen_mounted_charge's EFFECT_2 (Charge 63003 / 63010) - npc_spell_scripts.py's ROW_SCRIPTS.
inline constexpr bool localDefendLayerBreakSpell(uint32_t id) {return id==kLocalBreakShieldSpell||id==65147u||id==63233u||id==63003u||id==63010u;}
struct LocalVehicleUnselectableSeats { uint32_t vehicleId, seatMask; };
inline constexpr LocalVehicleUnselectableSeats kLocalVehicleUnselectableSeats[] = {
#include "game/local_vehicle_unselectable_seats_generated.inc"
};
inline bool localVehicleSeatUnselectable(uint32_t vehicleId,uint8_t seat) {
    if(seat>=8)return false;
    const auto* end=std::end(kLocalVehicleUnselectableSeats);
    const auto* it=std::lower_bound(std::begin(kLocalVehicleUnselectableSeats),end,vehicleId,[](const auto& r,uint32_t v){return r.vehicleId<v;});
    return it!=end&&it->vehicleId==vehicleId&&(it->seatMask>>seat&1u);
}
struct LocalTradeItem {uint32_t item=0;uint16_t count=0,sourceCount=0;uint8_t bag=0;bool operator==(const LocalTradeItem&)const=default;};
struct LocalGraveyardSite {
    uint32_t id = 0, mapId = 0, raceMask = 0, zoneId = 0; // zero mask: neutral sanctuary
    float x = 0, y = 0, z = 0, orientation = 0;
};
inline constexpr float kLocalCorpseReclaimRadius = 10.0f;
inline bool localCanReclaimCorpse(const LocalRealmPlayer& p) {
    if (!p.dead || !p.ghost || !p.corpseValid || p.mapId != p.corpseMapId ||
        p.instanceId != p.corpseInstanceId) return false;
    const float dx=p.x-p.corpseX,dy=p.y-p.corpseY,dz=p.z-p.corpseZ;
    return std::isfinite(dx+dy+dz) && dx*dx+dy*dy+dz*dz <= kLocalCorpseReclaimRadius*kLocalCorpseReclaimRadius;
}
/// 4.34 Player::clearResurrectRequestData.
/// 4.167 Player::GetResurrectionSpellId's Reincarnation arm: the passive known,
/// its spell off cooldown, the Ankh (its reagent) owned or Glyph of Renewed
/// Life active. Null when there is no self-resurrection.
const LocalSpellDefinition* localSelfResSpell(const LocalRealmPlayer& p,const LocalWorldContent& c);
inline void localClearResurrectOffer(LocalRealmPlayer& p) {
    p.resurrectGuid=0;p.resurrectMapId=p.resurrectInstanceId=p.resurrectHealth=p.resurrectMana=0;
    p.resurrectX=p.resurrectY=p.resurrectZ=0;
}
inline void localCaptureCorpse(LocalRealmPlayer& p) {
    if(p.dead)p.runicPowerTenths=0;
    if (!p.dead || p.corpseValid) return;
    // Player::setDeathState(JUST_DIED) clears a resurrection offered before.
    localClearResurrectOffer(p);
    p.corpseValid=true;p.ghost=false;p.corpseMapId=p.mapId;p.corpseInstanceId=p.instanceId;
    p.corpseZoneId=p.zoneId;p.corpseX=p.x;p.corpseY=p.y;p.corpseZ=p.z;p.corpseOrientation=p.orientation;
}
// P20 the logout phases of LocalRealmPlayer::logoutPhase: refused (LogoutResult set), counting the twenty seconds, complete
// (SMSG_LOGOUT_COMPLETE: LogoutPlayer), cancelled (SMSG_LOGOUT_CANCEL_ACK).
inline constexpr uint8_t kLocalLogoutNone = 0, kLocalLogoutRefused = 1, kLocalLogoutCounting = 2, kLocalLogoutComplete = 3,
    kLocalLogoutCancelled = 4, kLocalLogoutInstant = 1, kLocalLogoutHeld = 2;
inline constexpr double kLocalLogoutSeconds = 20.0; // WorldSession::ShouldLogOut: _logoutTime + 20
// P20 LAN268 a kill notice joins the owner's log under the next serial; the oldest falls out.
inline void localPushKillRecord(LocalRealmPlayer& p, LocalKillRecord record) {
    if (!++p.killLogSerial) ++p.killLogSerial;
    record.serial = p.killLogSerial;
    std::rotate(p.killLog.begin(), p.killLog.begin() + 1, p.killLog.end());
    p.killLog.back() = record;
}
enum class LocalAction : uint8_t {
    Attack = 1, StopAttack, CastSpell, AcceptQuest, TurnInQuest, Loot, EquipItem,
    UseItem, Respawn, Interact, EnterPortal, LeaveInstance, AbandonQuest = 13,
    UnequipItem = 14, CancelCast = 15, CompleteIntro = 16,
    // Travel. TakeFlight carries the destination node in `id`; BoardTransport
    // carries the transport's gameobject entry there.
    TakeFlight = 17, BoardTransport = 18, LeaveTransport = 19,
    // Auction house. The board lives beside the gameplay rules rather than in
    // them, so LocalRealm handles these three rather than LocalGameplay::execute.
    // BuyoutAuction and BidAuction carry the listing in `id`, and BidAuction the
    // bid in `target`; ListAuction carries the item in `id` and the count in
    // `target`.
    BuyoutAuction = 20, BidAuction = 21, ListAuction = 22,
    // Merchants, repair and training. Merchant commands name the selected NPC
    // and the authority validates that exact nearby service; legacy zero-GUID
    // callers resolve the nearby service. A client cannot trade on the
    // far side of the world or buy training from something that is not a
    // trainer. `id` names the item, spell or skill; `target` carries the stack
    // size for the two merchant actions and nothing for the rest.
    SellToVendor = 23, BuyFromVendor = 24, RepairEquipment = 25,
    LearnSpell = 26, LearnProfession = 27, TrainProfessionRank = 28,
    // Innkeepers. SetHome binds to the innkeeper the player is standing at;
    // ReturnHome works anywhere, on a cooldown.
    SetHome = 29, ReturnHome = 30,
    // Trade skills. LearnRecipe is bought from the profession trainer the
    // player is standing at and carries the recipe in `id`; CraftItem needs no
    // trainer and carries the recipe the character already knows.
    LearnRecipe = 31, CraftItem = 32, CancelAuction = 33, Dismount = 34, BuybackItem = 35,
    BankDeposit = 36, BankWithdraw = 37, UnlearnProfession = 38, BankMove = 39,
    PartyInvite = 40, PartyAccept = 41, PartyDecline = 42, PartyLeave = 43, PartyRemove = 44, PartyPromote = 45,
    BankDepositSlot = 46, // bag slot -> bank slot; same snapshot fields as BankMove.
    ReadyStart=47, ReadyAnswer=48, TradeRequest=49, TradeOpen=50, TradeOffer=51,
    TradeMoney=52, TradeAccept=53, TradeUnaccept=54, TradeCancel=55,
    MailSend=56, MailTakeMoney=57, MailTakeItem=58, MailReturn=59, MailDelete=60, MailRead=61,
    BackpackMove=62, BankWithdrawSlot=63, BankDepositFromSlot=64,
    TrainRiding=65, DiscoverTaxi=66, LearnTalent=67, ResetTalents=68, CancelStatAura=69, CancelForm=70,
    // P03/D1: the owner retires their own summon. Acquisition remains a real
    // cast; P07 still owns stables and the rest of the lifecycle.
    DismissPet=71,
    // P07 : CMSG_PET_ACTION. `target` names the pet and `id` carries the
    // packed action word the client already builds - `(type << 24) | action`,
    // include/game/pet_action.hpp - so the authority and the connected-server
    // path speak one encoding. Commands 0-3 and reactions 0-2 are accepted and
    // everything else is refused, which is HandlePetActionHelper's `default:`.
    PetAction=72,
    ReclaimCorpse=74,
    PetSpellAutocast=73, // Pet GUID, spell id and explicit bid 0/1.
    EnterVehicle=75, ExitVehicle=76, UseGameObject=77, SwitchVehicleSeat=78, VehicleAbility=79, VehicleAim=80,
    // 2.40 (LAN109): a gossip option chosen at the creature in `target` (`bid`
    // the menu id, `id` the option id); a text emote (`id` the TextEmotes.dbc
    // id) performed at the creature in `target` (SmartAI's RECEIVE_EMOTE).
    GossipSelect=81, TextEmote=82,
    // 2.89 (LAN112): inscribe the glyph item `id` into socket `bid`
    // (CMSG_USE_ITEM with its glyph index); clear socket `bid` (CMSG_REMOVE_GLYPH).
    ApplyGlyph=83, RemoveGlyph=84,
    // 2.96 (LAN113): CMSG_RESET_INSTANCES - no fields.
    ResetInstances=85,
    // 3.72 (LAN119): CMSG_STANDSTATECHANGE - `id` the stand state (0 stand,
    // 1 sit, 3 sleep, 8 kneel).
    StandStateChange=86,
    // 3.82 (LAN120): CMSG_TOTEM_DESTROYED - `id` the summon slot 1-4.
    DestroyTotem=87,
    // 4.34 (LAN121): CMSG_RESURRECT_RESPONSE - `target` the offering caster,
    // `id` 1 to accept, 0 to decline.
    ResurrectResponse=88,
    // Host-authenticated queues; never carries party members, rating,
    // map coordinates, teams, winners or rewards from a guest.
    BattlegroundJoin=89, BattlegroundQueueLeave=90, BattlegroundAnswer=91,
    BattlegroundEntryFailed=92, // own expected match and position revision only
    UseBattlegroundFlag=93, // authenticated actor and current world-owned target GUID only
    CancelBattlegroundAura=94, // spell + current match/life/application nonce, never a client effect
    ArenaTeamCreate=95, ArenaTeamInvite=96, ArenaTeamAccept=97, ArenaTeamDecline=98,
    ArenaTeamLeave=99, ArenaTeamRemove=100, ArenaTeamPromote=101, ArenaTeamDisband=102,
    ArenaTeamRoster=103, // Request/cancel an authenticated, private roster snapshot by team id.
    UseBattlegroundNode=104, // Current Arathi Basin banner GUID only; host resolves node/team.
    GossipClose=105, // Close only the owner's current target/menu/revision.
    BuyStableSlot=106, // Stable master GUID only; host resolves slot/price/owner.
    // CMSG_SELF_RES - no fields; the authority resolves the spell.
    SelfRes=107,
    // CMSG_SUMMON_RESPONSE - id 1 accepts, 0 declines the pending summon.
    SummonResponse=108,
    // the steered puppet's position (destX/Y/Z, vehicleAimYaw its facing) while an
    // Eye of Kilrogg channel lasts (CMSG_MOVE_* from the possessed mover).
    PossessMove=109,
    // CMSG_PET_LEARN_TALENT - target the pet, id the talent, bid the 0-based rank.
    LearnPetTalent=110,
    // duels: DuelRequest (spell 7266 at the player in `target`), DuelAccept / DuelCancel (CMSG_DUEL_ACCEPTED /
    // CMSG_DUEL_CANCELLED) of the duel in `id`.
    DuelRequest=111, DuelAccept=112, DuelCancel=113,
    // guilds (CMSG_GUILD_*): the name or text in `guildText` - the new guild's name, the invitee, the member to
    // remove, promote, demote or make leader, the message of the day.
    GuildCreate=114, GuildInvite=115, GuildAccept=116, GuildDecline=117, GuildLeave=118, GuildRemove=119,
    GuildPromote=120, GuildDemote=121, GuildLeader=122, GuildMotd=123, GuildDisband=124,
    // MSG_RANDOM_ROLL: `id` the minimum, `bid` the maximum (at most 10000).
    RandomRoll=125,
    // MSG_RAID_TARGET_UPDATE: `target` the unit, `id` the icon 0-7 (8 clears the unit's icon).
    RaidMark=126,
    // CMSG_GUILD_SET_PUBLIC_NOTE / CMSG_GUILD_SET_OFFICER_NOTE: `guildText` the member's name, a newline, the note.
    GuildPublicNote=127, GuildOfficerNote=128,
    // the guild bank at the vault in `target`: CMSG_GUILD_BANK_BUY_TAB, CMSG_GUILD_BANK_DEPOSIT_MONEY /
    // CMSG_GUILD_BANK_WITHDRAW_MONEY (`id` the copper), CMSG_GUILD_BANK_UPDATE_TAB (`guildText` tab, name, icon on lines).
    GuildBankBuyTab=129, GuildBankDepositMoney=130, GuildBankWithdrawMoney=131, GuildBankTabInfo=132,
    // CMSG_GUILD_BANK_SWAP_ITEMS between a backpack cell and a bank slot: `id` the item, `bid` the backpack cell
    // (deposit), `buyout` tab << 8 | slot, `durationMinutes` the count (0 the whole stack); a withdrawal stores it where it fits.
    GuildBankDepositItem=133, GuildBankWithdrawItem=134,
    // CMSG_LOOT_METHOD (`id` the method, `bid` the threshold) and CMSG_LOOT_ROLL (`id` the roll, `bid` the vote).
    LootMethod=135, LootRollVote=136,
    // CMSG_SOCKET_GEMS at the worn item of equipment slot `id`: `bid`, `buyout`, `durationMinutes` the gem item
    // for sockets 1-3 (0: that socket unchanged).
    SocketGems=137,
    // CMSG_GROUP_RAID_CONVERT; CMSG_GROUP_CHANGE_SUB_GROUP (`target`, `id` the subgroup 0-7);
    // CMSG_GROUP_SWAP_SUB_GROUP (`target` and `bid` | `buyout` << 32 the other); CMSG_GROUP_ASSISTANT_LEADER (`target`, `id` 1/0).
    RaidConvert=138, RaidSubGroup=139, RaidSwapSubGroup=140, RaidAssistant=141,
    // Disenchant / Prospecting / Milling (`bid` 0/1/2) at the backpack item `id`.
    SalvageItem=142,
    // a fishing cast (`id` the spell) with the bobber's water point (destX/Y/Z, hasDest) the client's liquid level gave.
    FishCast=143,
    // CMSG_SPIRIT_HEALER_ACTIVATE at the spirit healer `serviceNpcGuid`.
    SpiritResurrect=144,
    // GameObject::Use of the barber chair `target`; CMSG_ALTER_APPEARANCE (`id` the hair style row, `bid` the hair
    // colour, `buyout` the facial hair row, `durationMinutes` the skin colour row or 0).
    BarberChair=145, AlterAppearance=146,
    // CMSG_SET_TITLE (`id` the CharTitles bit_index, 0 none).
    SetTitle=147,
    // the Dungeon Finder (LFGHandler.cpp): CMSG_LFG_JOIN (`id` the roles, `guildText` the dungeon
    // entries separated by commas), CMSG_LFG_LEAVE, CMSG_LFG_SET_ROLES (`id` the roles), CMSG_LFG_PROPOSAL_RESULT
    // (`target` the proposal, `id` 1 to accept), CMSG_LFG_SET_BOOT_VOTE (`id` 1 for yes), CMSG_LFG_TELEPORT
    // (`id` 1 out of the dungeon), CMSG_LFG_PLAYER_LOCK_INFO_REQUEST.
    LfgJoin=148, LfgLeave=149, LfgSetRoles=150, LfgProposalResult=151, LfgBootVote=152, LfgTeleport=153, LfgLockInfo=154,
    // CMSG_TOGGLE_PVP (`id` 0 toggles, 1 clears, 2 sets PLAYER_FLAGS_IN_PVP) and the guest's own zone and
    // area (`id`, `target`; CMSG_ZONEUPDATE / the area the client stands in), which only a guest sends.
    TogglePvp=155, ReportArea=156,
    // charters (PetitionsHandler.cpp): CMSG_PETITION_BUY at the petitioner `target` (`id` the client index, 1-3
    // the arena charters, `guildText` the name), CMSG_OFFER_PETITION (`id` the petition, `target` the player),
    // CMSG_PETITION_SIGN / MSG_PETITION_DECLINE / CMSG_TURN_IN_PETITION (`id`), MSG_PETITION_RENAME (`id`, `guildText`).
    PetitionBuy=157, PetitionOffer=158, PetitionSign=159, PetitionDecline=160, PetitionTurnIn=161, PetitionRename=162,
    // SPELL_EFFECT_SKINNING (the Skinning spell, or Herb Gathering / Mining / Engineering on a creature that
    // skins with them) on the skinnable corpse `target` (Spell::CheckCast, Spell::EffectSkinning).
    SkinCreature=163,
    // CMSG_DESTROYITEM - `id` the backpack cell (1-24), `target` the count, `bid` / `buyout` the
    // expected item and stack count of that cell.
    DestroyItem=164,
    // CMSG_GUILD_ADD_RANK (guildText the name), CMSG_GUILD_DEL_RANK, CMSG_GUILD_RANK (guildText
    // "rank\nname\nrights\ngold\n" and the six tabs' "rights slots" pairs).
    GuildAddRank=165, GuildDelRank=166, GuildSetRank=167,
    // CMSG_GUILD_INFO_TEXT (guildText the text), CMSG_SET_GUILD_BANK_TEXT (guildText "tab\ntext").
    GuildInfoText=168, GuildBankTabText=169,
    // CMSG_SET_FACTION_ATWAR / CMSG_SET_FACTION_INACTIVE: `id` the faction, `bid` the flag (0x2 at war,
    // 0x20 inactive), `buyout` 1 to set it, 0 to clear it.
    SetFactionFlag=170,
    // a bag into bag slot `bid` (0-3) from cell `id` - 1 (CMSG_AUTOEQUIP_ITEM / SWAP_INV_ITEM to slots 19-22), and
    // a bag slot `id` (0-3) emptied into cell `bid` - 1 (0: the first free one).
    EquipBag=171, UnequipBag=172,
    // CMSG_PUSHQUESTTOPARTY (`id` the quest) and the shared quest's answer (`id`, `bid` 1 accept / 0 decline).
    QuestPush=173, QuestShareAnswer=174,
    // CMSG_BUY_BANK_SLOT at the banker `serviceNpcGuid`; a bag from cell `id` - 1 into bank bag slot `bid`
    // (0-6), and bank bag slot `id` emptied into cell `bid` - 1 (0: the first free one).
    BuyBankSlot=175, EquipBankBag=176, UnequipBankBag=177,
    // CMSG_PET_RENAME: `target` the hunter pet, `guildText` its new name.
    PetRename=178,
    // CMSG_CANCEL_TEMP_ENCHANTMENT: `id` the hand (0 main, 1 off).
    CancelTempEnchant=179,
    // CMSG_REPORT_PVP_AFK: `target` the reported battleground teammate.
    ReportPvpAfk=180,
    PetAbandon=181, // 4.1037 CMSG_PET_ABANDON: target pet GUID
    StablePet=182, UnstablePet=183, // 4.1037 CMSG_STABLE_PET / CMSG_UNSTABLE_PET: target stable master, id the pet number
    ShowAppearance=184, // 4.1040 CMSG_SHOWING_HELM / CMSG_SHOWING_CLOAK: id the hidden bits (1 helm, 2 cloak)
    OptOutOfLoot=185, // 4.1041 CMSG_OPT_OUT_OF_LOOT: id 1 to pass on group loot
    InstanceExtend=186, // 4.1042 CMSG_SET_SAVED_INSTANCE_EXTEND: id the raid map, bid 1 to extend
    InstanceLockResponse=187, // 4.1043 CMSG_INSTANCE_LOCK_RESPONSE: bid 1 to accept the bind
    TradeEnchant=188, // 4.1045 a cast at the trade partner's TRADE_SLOT_NONTRADED item: target the enchanting recipe, id the trade, bid its revision
    SetDungeonDifficulty=189, // 4.1047 CMSG_SET_DUNGEON_DIFFICULTY: id 0 normal, 1 heroic; 4.1051 bid 1: the raid difficulty, id 0-3
    SaveGuildEmblem=190, // 4.1071 MSG_SAVE_GUILD_EMBLEM at a tabard designer: guildText "style color borderStyle borderColor background"
    MasterLootGive=191, // 4.1492 CMSG_LOOT_MASTER_GIVE: id the master-loot item, target the receiving group member
    HearthAndResurrect=192, // 4.1665 CMSG_HEARTH_AND_RESURRECT (WorldSession::HandleHearthAndResurrect): no argument
    // CMSG_SEARCH_LFG_JOIN / CMSG_SEARCH_LFG_LEAVE (HandleLfrSearchJoinOpcode / LeaveOpcode): id the raid dungeon.
    LfrSearchJoin=193, LfrSearchLeave=194,
    // P20 CMSG_LOGOUT_REQUEST / CMSG_LOGOUT_CANCEL (WorldSession::HandleLogoutRequestOpcode / HandleLogoutCancelOpcode): no argument.
    LogoutRequest=195, LogoutCancel=196,
    // P20 LAN268 CMSG_LFD_PARTY_LOCK_INFO_REQUEST (WorldSession::HandleLfgPartyLockInfoRequestOpcode): no argument.
    LfgPartyLockInfo=197,
    // P20 LAN269 the loot window: CMSG_LOOT (target the corpse), CMSG_AUTOSTORE_LOOT_ITEM (target the corpse, id the loot
    // slot), CMSG_LOOT_MONEY and CMSG_LOOT_RELEASE (target the corpse) - WorldSession::HandleLootOpcode,
    // HandleAutostoreLootItemOpcode, HandleLootMoneyOpcode, HandleLootReleaseOpcode.
    LootOpen=198, LootItem=199, LootMoney=200, LootRelease=201,
    // P20 LAN269 CMSG_BATTLEFIELD_MGR_QUEUE_INVITE_RESPONSE / ENTRY_INVITE_RESPONSE (id the battle, bid 1 to accept) and
    // CMSG_BATTLEFIELD_MGR_EXIT_REQUEST (id the battle) - WorldSession::HandleBfQueueInviteResponse / HandleBfEntryInviteResponse
    // / HandleBfExitRequest.
    BfQueueInviteResponse=202, BfEntryInviteResponse=203, BfExitRequest=204,
    // P20 LAN270 the client's loot windows (`id` 1 on, 0 off): with them on, every loot source - chests and gathering
    // nodes, containers, fishing, pickpocketing, skinning, disenchanting / prospecting / milling - opens its Loot in a
    // window as Player::SendLoot does (SMSG_LOOT_RESPONSE), taken with LootItem / LootMoney and closed with LootRelease;
    // off (bots, scripted callers) each source keeps its one-step loot-all, as the corpse's Loot command does.
    LootWindows=205,
    // P13 LAN271 CMSG_WRAP_ITEM (WorldSession::HandleWrapItemOpcode): `id` the wrapping paper (an ITEM_FLAG_IS_WRAPPER item),
    // `bid` the item to wrap (its first unworn, unwrapped stack in the bags).
    WrapItem=206,
};
/// The highest action a client may send. Anything above it is rejected at the
/// wire rather than reaching the rules, so adding an action here is a
/// deliberate act and a forgotten one is inert instead of dangerous.
inline constexpr LocalAction kLocalActionMax = LocalAction::WrapItem; // 4.1665, 4.1898, P20, P20 LAN268, P20 LAN269, P20 LAN270, P13 LAN271
inline constexpr bool localPetitionAction(LocalAction a){return a>=LocalAction::PetitionBuy&&a<=LocalAction::PetitionRename;} // 4.962
inline constexpr bool localPartyAction(LocalAction a){return (a>=LocalAction::PartyInvite&&a<=LocalAction::PartyPromote)||(a>=LocalAction::RaidConvert&&a<=LocalAction::RaidAssistant);} // 4.866
inline constexpr bool localLfgAction(LocalAction a){return (a>=LocalAction::LfgJoin&&a<=LocalAction::LfgLockInfo)||a==LocalAction::LfrSearchJoin||a==LocalAction::LfrSearchLeave||a==LocalAction::LfgPartyLockInfo;} // 4.917, 4.1898, P20 LAN268
inline constexpr bool localGuildAction(LocalAction a){return (a>=LocalAction::GuildCreate&&a<=LocalAction::GuildDisband)||(a>=LocalAction::GuildPublicNote&&a<=LocalAction::GuildBankWithdrawItem)||(a>=LocalAction::GuildAddRank&&a<=LocalAction::GuildBankTabText)||a==LocalAction::SaveGuildEmblem;}
// Group::GroupLoot / NeedBeforeGreed: one item of a corpse up for a roll among the group members who were
// there - each a vote (255 none yet, ROLL_PASS 0, ROLL_NEED 1, ROLL_GREED 2) and its 1-100 roll; the highest need, else
// the highest greed, wins (Group::CountTheRoll), at the last vote or the 60 s countdown.
struct LocalLootRoll {
    uint32_t id = 0; uint64_t npc = 0; uint32_t itemId = 0; uint16_t count = 0; bool needBeforeGreed = false;
    std::array<uint64_t,kLocalGroupMaxMembers> players{}; std::array<uint8_t,kLocalGroupMaxMembers> votes=[]{std::array<uint8_t,kLocalGroupMaxMembers> v{};v.fill(255);return v;}(); std::array<uint8_t,kLocalGroupMaxMembers> rolls{};
    uint32_t remainingMs = 60000; bool done = false; uint64_t winner = 0; uint8_t winType = 0, winRoll = 0; uint32_t lingerMs = 0;
    // ROLL_FLAG_TYPE_DISENCHANT: the item has a DisenchantID and the best enchanter among the roll's players
    // reaches its RequiredDisenchantSkill (Group::GroupLoot's m_maxEnchantingSkill); vote 3 ROLL_DISENCHANT.
    bool disenchant = false;
    bool operator==(const LocalLootRoll&) const = default;
};
inline constexpr uint32_t kLocalLootRollMs = 60000;
// Group::MasterLoot: an over-threshold item of a corpse held for the master looter (LootItem::is_blocked) until
// HandleLootMasterGiveOpcode hands it to a group member; `party` the corpse's group, `looters` its allowedGUIDs.
struct LocalMasterLootItem {
    uint32_t id = 0, party = 0, itemId = 0; uint64_t npc = 0; uint16_t count = 0; std::vector<uint64_t> looters;
    bool operator==(const LocalMasterLootItem&) const = default;
};
struct LocalEncounterCredit { uint32_t encounter = 0, mapId = 0, instanceId = 0; }; // 4.917
struct LocalRealmCommand { LocalAction action = LocalAction::StopAttack; uint64_t target = 0; uint32_t id = 0; uint32_t bid = 0, buyout = 0, durationMinutes = 0; uint64_t serviceNpcGuid = 0; uint16_t auctionCount = 1; uint16_t bankSourceCount = 0, bankDestinationCount = 0;
    float vehicleAimYaw=0,vehicleAimPitch=0;
    // TARGET_FLAG_DEST_LOCATION: the ground point a destination spell is cast at.
    float destX=0,destY=0,destZ=0;bool hasDest=false;
    std::string mailRecipient,mailSubject,mailBody,arenaTeamName;
    std::string guildText; // 4.852
    std::vector<LocalTradeItem> mailAttachments;
};

// Deliberately bounded local simulation. This is a standalone ruleset, not an
// AzerothCore replacement claiming complete retail scripts or WoW formulas.
struct LocalParty;
struct LocalRealmPet;
struct LocalItemGuardianScript;
struct LocalPetSpellBook;
struct LocalItemUseSpell;
struct LocalWsgRuntime;
struct LocalWsgSpellMetadata;
class LocalArathiBasin;
class LocalEyeOfTheStorm;
class LocalStrandOfTheAncients;
class LocalIsleOfConquest;
class LocalWintergrasp;
enum class LocalWgTeam : uint8_t;
class LocalAlteracValley;
enum class LocalAbClick : uint8_t;
struct LocalDangerZone {
    uint32_t mapId, instanceId, spellId;
    float x, y, z, radius;
};

class LocalGameplay {
public:
    static constexpr size_t MaxInventory = 192 /* 4.1004 16 + 4 bags x 36 cells, 4.1007 + the 32-slot keyring */, MaxQuests = 32, MaxNpcs = 128, MaxInstances = 128;
    // Deferred kill facts stay bounded. A full queue rejects a lethal hit
    // before the NPC death is published, so credit can never be discarded.
    static constexpr size_t MaxPendingScriptKills = 256;
    // Authority-owned, transient single-target healing effects. Recasts replace
    // an existing rank rather than consuming another slot.
    static constexpr size_t MaxPeriodicHeals = 256, MaxPeriodicHealsPerTarget = 8;
    // A spellbook and a recipe book, per character.
    //
    // Owner progress uses bounded multipart snapshots. These caps also bound
    // save parsing, memory use and reassembly; see local_realm.cpp's packet budget.
    // the recipe book covers AzerothCore (which keeps no cap): the largest legal book is the two
    // biggest primaries (Jewelcrafting 558 + Leatherworking 529 importable recipes on the 12340 DBCs) plus
    // the secondaries (Cooking 173, First Aid 10) = 1270; 1536 leaves room for the rest. The save and the
    // owner progress already count recipes with a u16, so only this bound moves (no layout change).
    static constexpr size_t MaxSpells = 192, MaxRecipes = 1536;
    // Cooldowns are bounded separately because only the handful of abilities
    // actually cooling down are ever present; sizing this with the spellbook
    // would have spent 384 bytes a packet on entries that are never sent.
    static constexpr size_t MaxCooldowns = 16;
    // Two primaries and the secondaries, plus headroom for a client whose
    // SkillLine.dbc lists more secondary skills than 3.3.5a's three. Solo-Balance's
    // MaxPrimaryTradeSkill = 11 needs all eleven primaries beside the secondaries
    // (cooking, first aid, fishing, lockpicking): 16. Only the bound moves - the
    // save and the owner progress already carry a count byte and the progress
    // budget counts the bound - so neither layout changes.
    static constexpr size_t MaxProfessions = 16;
    /// How far a merchant, trainer or innkeeper reaches. The same eight yards
    /// every other conversation in this realm uses.
    static constexpr float ServiceRange = 8.0f;
    /// Seconds between uses of the innkeeper's return. Retail's hearthstone is
    /// thirty minutes in 3.3.5a; this is the same rule with the same purpose -
    /// a way home that cannot replace travelling.
    static constexpr float HearthCooldownSeconds = 1800.0f;
    // Independent corruption/transport bound, not an active-log restriction.
    static constexpr size_t MaxCompletedQuests = 65536;
    LocalGameplay();
    ~LocalGameplay();
    LocalGameplay(LocalGameplay&&) noexcept;
    LocalGameplay& operator=(LocalGameplay&&) noexcept;
    // Authority persistence integration for single-target aura replacement.
    // Queried only on transfer/reset, never used as a combat actor roster.
    void setAuraOwnerProvider(std::function<std::vector<LocalRealmPlayer*>()> provider);
    // Synchronous host checkpoint: finish/freeze only, no storage relocation.
    void setPvpLifecycleObserver(std::function<void(uint64_t)> observer);
    bool loadContent(const std::string& path, std::string& error);
    const std::vector<LocalGameObjectState>& gameObjectStates() const;
    const LocalGameObjectState* gameObjectState(uint32_t id) const;
    std::vector<LocalGameObjectAnimation> takeGameObjectAnimations();
    bool validateGameObjectStates(const std::vector<LocalGameObjectState>& states) const;
    bool restoreGameObjectStates(const std::vector<LocalGameObjectState>& states);
    const LocalGameObject* nearbyGameObject(const LocalRealmPlayer& player) const;
    /// Deterministic loot/pool rolls for tests; the authority seeds from time.
    void seedGameObjectRandom(uint32_t seed);
    bool loadCatalog(const std::string& directory, std::string& error);
    /// P05 line of sight . Optional: a realm with no collision pack
    /// installed answers every line-of-sight test with "visible", which is how
    /// every build up to the implementation behaved and how this one ships. A pack that does
    /// load folds its fingerprint into the content fingerprint, because two
    /// peers whose packs differ would disagree about which casts land.
    bool loadCollision(const std::string& directory, std::string& error);
    const LocalCollisionData* collision() const;
    /// The suite and the extractor author tiles rather than reading them.
    void adoptCollisionTile(LocalCollisionTile tile);
    bool setStarterSpells(const std::vector<LocalSpellDefinition>& spells, const std::string& diagnostic, std::string& error);
    /// 2.89: glyph tables, glyph items and Dual Talent Specialization; after
    /// setStarterSpells, whose definitions the glyph auras and the switch
    /// spells are.
    bool setGlyphContent(const LocalGlyphContent& glyphs, std::string& error);
    bool setItemLimitCategories(const std::vector<LocalItemLimitCategory>& rows, std::string& error); // 3.81
    bool setTotemCategories(const std::vector<LocalTotemCategory>& rows, std::string& error); // 3.82
    bool setItemExtendedCosts(const std::vector<LocalItemExtendedCost>& rows, std::string& error); // 4.963
    // Player::GetMaxPersonalArenaRatingRequirement(minarenaslot): the host's arena
    // teams answer max(min(personal, team rating)) over the slots from `minSlot` up.
    void setPersonalArenaRatingProvider(std::function<uint32_t(uint64_t,uint32_t)> provider);
    bool setAreaTriggers(const std::vector<LocalAreaTriggerVolume>& volumes, std::string& error);
    const std::vector<LocalAreaTriggerVolume>& areaTriggers() const;
    bool setGraveyards(const std::vector<LocalGraveyardSite>& sites, std::string& error);
    const std::vector<LocalGraveyardSite>& graveyards() const;
    bool setFactionTemplates(const std::vector<LocalFactionTemplate>& rows,
                             const std::array<uint32_t, 12>& raceTemplates, std::string& error);
    bool setFactionReputationBases(const std::vector<LocalFactionReputationBase>& rows, std::string& error);
    const std::vector<LocalFactionReputationBase>& factionReputationBases() const;
    const std::vector<LocalFactionTemplate>& factionTemplates() const;
    const std::array<uint32_t, 12>& raceFactionTemplates() const;
    // Shared attackability/aggression query for presentation; resolves the
    // same NPC and faction templates once rather than three times.
    struct NpcDisposition { bool attackable = false; bool aggressive = false; };
    NpcDisposition npcDisposition(const LocalRealmPlayer& player, const LocalRealmNpc& npc) const;
    int localCharmerRelation(const LocalRealmPlayer& player, const LocalRealmNpc& npc, const LocalFactionTemplate* npcFaction) const; // 4.1061
    const LocalFactionTemplate* localControlledVehicleFaction(const LocalRealmPlayer& player) const; // 4.1460
    bool npcVisibleTo(const LocalRealmPlayer& player, const LocalRealmNpc& npc) const;
    bool canAttack(const LocalRealmPlayer& player, const LocalRealmNpc& npc) const;
    /// 2.71: whether the character emptied this catalog quest chest and it
    /// has not respawned yet.
    bool questObjectDepleted(uint64_t playerGuid, uint32_t id) const;
    /// 2.73: whether a game_event (plain id) is active on this realm, and
    /// whether a catalog object stands now (its event, if any, is active).
    bool worldEventActive(uint32_t eventId) const;
    /// A quest object stands: its holiday runs (2.73) and (3.08) it has not
    /// despawned (an object script's FORCE_DESPAWN / GO_JUST_DEACTIVATED).
    bool questObjectPresent(const LocalGameObject& object) const;
    /// 3.08: the open world's despawned quest objects on a map (id, ms until
    /// each returns) for the guests; a guest's copy of them.
    std::vector<std::pair<uint32_t,uint32_t>> despawnedWorldObjects(uint32_t mapId) const;
    void setRemoteDespawnedWorldObjects(std::vector<uint32_t> ids);
    uint64_t worldObjectsRevision() const;
    bool npcFactionHostile(const LocalRealmPlayer& player, const LocalRealmNpc& npc) const;
    /// 4.1852 Unit::GetReactionTo of the creature toward the character (0 hated .. 7 exalted);
    /// Player::GetNPCIfCanInteractWith refuses at REP_UNFRIENDLY (2) and below.
    int npcReactionRank(const LocalRealmPlayer& player, const LocalRealmNpc& npc) const;
    bool isAggressive(const LocalRealmPlayer& player, const LocalRealmNpc& npc) const;
    bool insidePortal(uint32_t portalId, const LocalRealmPlayer& player) const;
    std::vector<LocalRealmPortal> portals() const;

    // --- Instances ----------------------------------------------------------
    /// Install the client's Map.dbc rows. Without them the realm falls back to
    /// the catalog's own instance flag exactly as it did before, so this is
    /// additive: it can only make more of the client's dungeons reachable.
    bool setClientMaps(std::vector<LocalMapDefinition> maps, std::string& error);
    bool setGameObjectDisplayBounds(std::vector<LocalGameObjectDisplayBounds> rows, std::string& error);
    const std::vector<LocalGameObjectDisplayBounds>& gameObjectDisplayBounds() const;
    bool setWsgSpellMetadata(const std::array<LocalWsgSpellMetadata,5>& rows,std::string& error);
    bool setArenaAllowedEnchantments(const std::vector<uint32_t>& rows,std::string& error);
    const std::array<LocalWsgSpellMetadata,5>& wsgSpellMetadata() const;
    /// 4.1498 a hash of the compiled-in generated script tables (SmartAI rows and lists, creature, area-trigger, smart
    /// trigger and instance ports, the ports' spells): two builds with one catalog but different generated scripts
    /// simulate differently, so LAN admission folds it into its content fingerprint.
    static uint32_t generatedScriptFingerprint();
    const std::vector<LocalMapDefinition>& clientMaps() const;
    const LocalMapDefinition* clientMap(uint32_t mapId) const;
    /// Whether this map holds private/shared instances, from either source.
    bool instanceMap(uint32_t mapId) const;

    // --- Services -----------------------------------------------------------
    /// Install the client's SkillLine.dbc rows. Only professions and secondary
    /// skills are kept; everything else a trainer could theoretically teach is
    /// a class ability, a weapon skill or a language, none of which this realm
    /// models. Empty rows leave the built-in fourteen in place.
    bool setSkillLines(const std::vector<LocalSkillLine>& lines, std::string& error);
    const std::vector<LocalSkillLine>& skillLines() const;
    /// QuestFactionReward.dbc rows 1 (gains) and 2 (losses), columns 1..10.
    /// Values are whole reputation points; quest_template overrides remain in
    /// hundredths and win when present.
    bool setQuestFactionRewards(const std::array<int32_t,10>& gains,
                                const std::array<int32_t,10>& losses);
    /// The qualifying NPC of a kind the player is standing at, or nullptr.
    const LocalRealmNpc* serviceNpc(const LocalRealmPlayer& player, uint32_t npcFlag, uint64_t npcGuid = 0) const;
    /// 4.1887 AuctionHouseMgr::GetAuctionHouseEntryFromFactionTemplate for an auctioneer: its faction template
    /// (a SmartAI SET_FACTION override, else the creature template's) picks the Alliance (2), Horde (6) or neutral (7)
    /// house by the template's ourMask (localAuctionHouseFor). An NPC without a known template gets the neutral house.
    uint8_t auctionHouseFor(const LocalRealmNpc& npc) const;
    /// What the merchant the player is standing at sells. Empty away from one.
    std::vector<uint32_t> vendorStock(const LocalRealmPlayer& player, uint64_t npcGuid = 0) const;
    int32_t vendorRemaining(const LocalRealmPlayer& player, uint32_t itemId, uint64_t npcGuid = 0) const;
    // Financial commands can roll back stock along with bags/gold if the
    // atomic character save fails.
    LocalVendorInventory vendorInventorySnapshot() const;
    void restoreVendorInventory(LocalVendorInventory snapshot);
    std::vector<LocalVendorStockRecord> savedVendorStock() const;
    bool restoreVendorStock(const std::vector<LocalVendorStockRecord>& records);
    /// Abilities the class trainer the player is standing at can teach them.
    std::vector<uint32_t> trainableSpells(const LocalRealmPlayer& player, uint64_t npcGuid = 0) const;
    /// 3.39 Trainer::SendSpells' Available abilities of the class trainer: a
    /// reference class trainer offers its trainer_spell rows (each rank after
    /// the one before, at ReqLevel) at MoneyCost less the reputation discount;
    /// a trainer without one the highest reached rank at the local price.
    struct TrainerSpellOffer { uint32_t spellId = 0, cost = 0, level = 0; };
    std::vector<TrainerSpellOffer> trainerSpellOffers(const LocalRealmPlayer& player, uint64_t npcGuid = 0) const;
    // a flight's cost at the flight master after its GetReputationPriceDiscount.
    uint32_t flightCost(const LocalRealmPlayer& player, uint64_t npcGuid, uint32_t routeCost) const;
    // WorldSession::HandlePetRename on the owner's hunter pet: its petNumber, or 0 with `error`.
    uint32_t renamePet(uint64_t owner, uint64_t petGuid, const std::string& name, std::string& error);
    // the characters whose Inactive debuff expired in a battleground (LeaveBattleground), taken once.
    std::vector<uint64_t> takeAfkEjections();
    std::vector<LocalItemScriptEmoteEvent> takeItemScriptEmotes(); // 4.1222
    /// 4.1037 Pet::LoadPetFromDB of the stable's current hunter pet beside its owner (CMSG_UNSTABLE_PET).
    bool summonStablePet(LocalRealmPlayer& owner, const std::vector<LocalRealmPlayer*>& players);
    /// 4.1045 TradeData::SetSpell: why the enchanter's recipe cannot go on the partner's non-traded item (empty: it can).
    std::string tradeEnchantRefusal(const LocalRealmPlayer& enchanter, const LocalItemStack& target, uint32_t recipeSpell) const;
    /// At the trade's completion: the enchantment in the item's PERM_ENCHANTMENT_SLOT, then the enchanter's reagents
    /// and skill (Spell::EffectEnchantItemPerm of the cast the trade carried).
    void enchantTradeTarget(LocalItemStack& target, uint32_t recipeSpell) const;
    bool consumeTradeEnchant(LocalRealmPlayer& enchanter, uint32_t recipeSpell, std::string& error);
    /// Install the trade-skill recipes read from the client's own
    /// SkillLineAbility.dbc and Spell.dbc. Without them no profession can be
    /// practised and the trainer says so, rather than inventing recipes.
    bool setRecipes(std::vector<LocalRecipe> recipes, std::string& error);
    /// Recipes the profession trainer the player is standing at can teach them
    /// now: their skill line, within their current skill, not already known.
    std::vector<uint32_t> trainableRecipes(const LocalRealmPlayer& player, uint64_t npcGuid = 0) const;
    /// 3.38 Trainer::SendSpells' Available recipes of the profession trainer:
    /// a reference trainer (creature_default_trainer) offers its trainer_spell
    /// rows at MoneyCost less the reputation discount; a trainer without one
    /// (authored content) every client recipe of its skill within the
    /// character's skill, at the local price.
    struct TrainerRecipeOffer { uint32_t spellId = 0, cost = 0; uint16_t requiredSkill = 0; };
    std::vector<TrainerRecipeOffer> trainerRecipeOffers(const LocalRealmPlayer& player, uint64_t npcGuid = 0) const;
    /// 3.38 the profession rank a profession trainer teaches next for `skill`
    /// (step 1: the profession itself): its trainer_spell row's price, level
    /// and skill requirement and whether Trainer::GetSpellState finds it
    /// Available; `reference` false for a trainer without reference rows,
    /// whose local schedule applies. `why` says what refuses it.
    struct TrainerRankOffer { uint32_t spellId = 0, cost = 0, level = 0, requiredSkill = 0; uint16_t cap = 0; bool available = false, reference = false; std::string why; };
    std::optional<TrainerRankOffer> trainerRankOffer(const LocalRealmPlayer& player, uint64_t npcGuid, uint32_t skill) const;
    /// Recipes the character knows and currently has the reagents for.
    std::vector<uint32_t> craftableRecipes(const LocalRealmPlayer& player) const;

    // --- Travel -------------------------------------------------------------
    // Client taxi data, supplied by the application after the MPQs are open.
    // Without it flights and transports simply do not exist; nothing else in
    // the simulation depends on them.
    bool setTravelNetwork(std::vector<LocalTaxiNode> nodes,
                          std::vector<LocalTaxiPath> paths,
                          std::vector<LocalTaxiWaypoint> waypoints,
                          std::string& error);
    /// Adopt an already-parsed network. Starting a realm builds a fresh
    /// gameplay object, and the client's taxi rows are read once before that
    /// happens; this is how they survive it without being re-parsed.
    void useTravelNetwork(const LocalTravelNetwork& network);
    const LocalTravelNetwork& travel() const;
    double transportTime() const;
    void setTransportTime(double seconds);
    void advanceTransportTime(double seconds);
    // P16 the instance scripts' motion transports (the Icecrown gunships) as the authority runs them, and a LAN guest's
    // copy of the host's deck (advanced locally between decks by advanceTransportTime).
    const std::vector<LocalMotionTransport>& motionTransports() const;
    void setRemoteMotionTransports(std::vector<LocalMotionTransport> hulls);
    // Nodes this player can currently fly to from the flight master they are
    // talking to, already filtered by what they have discovered.
    std::vector<uint32_t> flightDestinations(const LocalRealmPlayer& player,
                                             uint32_t fromNode) const;
    // Where every transport is, as of the last tick.
    const std::vector<LocalTransportState>& transports() const;
    // Mark a node discovered. Returns true when it was new.
    static bool discoverTaxiNode(LocalRealmPlayer& player, uint32_t nodeId);
    const std::vector<LocalInstanceState>& instances() const;
    const std::vector<LocalPvpInstance>& pvpInstances() const;
    // Supported native producer counters only, not a complete transported
    // scoreboard or reward/rating journal. Unrecognized matches return null.
    const std::vector<LocalPvpScoreRow>* pvpScores(uint64_t match) const;
    std::vector<LocalPvpScoreCheckpoint> pvpScoreCheckpoint() const;
    void restorePvpScoreCheckpoint(std::vector<LocalPvpScoreCheckpoint> checkpoint);
    bool reservePvpInstance(uint64_t match,uint32_t map,bool arena,
                            std::vector<LocalPvpMember> members,uint32_t& instance,std::string& error);
    bool releasePvpInstance(uint64_t match,const std::vector<LocalRealmPlayer*>& players,std::string& error);
    bool departPvpInstance(uint64_t match,const LocalRealmPlayer& exited,std::string& error);
    /// Host lifecycle authority only. Guests cannot grant Active combat.
    bool setPvpMatchActive(uint64_t match,bool active);
    // Safe host reconciliation only, never inside a damage/aura callback.
    // An inactive, matching world/roster lease is required; no healing here.
    bool stopPvpParticipantCombat(uint64_t match,LocalRealmPlayer& player);
    // duels: the host's active pairs, the defeats their damage produced (loser, winner), and the end of a duel's
    // combat between its two players (their attacks and the auras they hold from each other).
    void setDuelPairs(std::vector<std::pair<uint64_t,uint64_t>> pairs);
    std::vector<std::pair<uint64_t,uint64_t>> takeDuelLosses();
    void setMountedDuelPairs(std::vector<std::pair<uint64_t,uint64_t>> pairs); // 4.1669
    std::vector<std::pair<uint64_t,uint64_t>> takeMountedDuelRequests(); // 4.1669 challenger, challenged
    // the open and just-finished loot rolls; a member's vote (CMSG_LOOT_ROLL).
    const std::vector<LocalLootRoll>& lootRolls() const;
    bool voteLootRoll(uint64_t player,uint32_t roll,uint8_t vote,const std::vector<LocalRealmPlayer*>& players,std::string& result);
    // MASTER_LOOT: the master looter's view, CMSG_LOOT_MASTER_GIVE, and the held items for a save rollback.
    LocalMasterLootView masterLootView(uint64_t master) const;
    bool giveMasterLoot(uint64_t master,uint32_t id,uint64_t target,const std::vector<LocalRealmPlayer*>& players,std::string& result);
    std::vector<LocalMasterLootItem> masterLootSnapshot() const;
    void restoreMasterLoot(std::vector<LocalMasterLootItem> items);
    // P20 LAN269 the loot window a character has open (Player::GetLootGUID and the LootView it was sent), and a corpse's loot
    // state for a save rollback.
    LocalLootWindowView lootWindowView(uint64_t player) const;
    LocalCorpseLootState corpseLootState(uint64_t npc) const;
    void restoreCorpseLoot(const LocalCorpseLootState& state);
    // P20 LAN270 every non-corpse Loot and every open window, for a loot transaction's save rollback.
    LocalLootStoresState lootStoresState() const;
    void restoreLootStores(LocalLootStoresState state);
    void endDuelCombat(LocalRealmPlayer& a,LocalRealmPlayer& b);
    void achievementEvent(LocalRealmPlayer& p,uint32_t type,uint32_t misc1,uint64_t misc2=0); // 4.876 AchievementMgr::UpdateAchievementCriteria
    bool setBattlegroundResurrectionInterval(uint32_t seconds);
    bool prepareBattlegroundObjectives(uint64_t match,std::string& error);
    bool prepareArathiBasinObjectives(uint64_t match,std::string& error);
    const LocalArathiBasin* arathiBasinObjectives(uint64_t match) const;
    LocalAbClick useArathiBasinNode(LocalRealmPlayer& player,size_t nodeIndex,
                                    const std::vector<LocalRealmPlayer*>& players);
    LocalAbClick useArathiBasinNodeObject(LocalRealmPlayer& player,uint64_t object,
                                          const std::vector<LocalRealmPlayer*>& players);
    bool prepareEyeOfTheStormObjectives(uint64_t match,std::string& error); // 4.903
    bool prepareArenaObjectives(uint64_t match,std::string& error); // 4.924
    // the outdoor PvP world states (OutdoorPvP::FillInitialWorldStates and the capture point's slider) a
    // character sees; empty outside an outdoor PvP zone.
    std::vector<std::pair<uint32_t,uint32_t>> outdoorWorldStates(uint64_t guid) const;
    // Wintergrasp: the battlefield's rules (set up on the first tick with a random defender), a restart with
    // the given defender and clock, and a vehicle impact's building damage.
    const LocalWintergrasp* wintergraspState() const;
    // Sun's Reach Reclamation (local_suns_reach.inc): the saved phase, subphases and counters; a restore restarts
    // the phase's internal events at the next tick (WorldState::Load).
    LocalSunsReachState sunsReachState() const;
    bool restoreSunsReachState(const LocalSunsReachState& state);
    void setupWintergrasp(LocalWgTeam defender,uint32_t timerMs);
    bool damageWintergraspBuildings(LocalRealmPlayer& source,uint32_t spellId,float x,float y,float z,const std::vector<LocalRealmPlayer*>& players);
    const LocalEyeOfTheStorm* eyeOfTheStormObjectives(uint64_t match) const;
    bool useEyeOfTheStormFlag(LocalRealmPlayer& player,uint64_t object,const std::vector<LocalRealmPlayer*>& players,std::string& result);
    bool prepareAlteracValleyObjectives(uint64_t match,std::string& error,bool weekend=false); // 4.909
    const LocalAlteracValley* alteracValleyObjectives(uint64_t match) const;
    // Strand of the Ancients: firstAttackers 0/1 fixes the first attackers, otherwise urand(0, 1).
    bool prepareStrandOfTheAncientsObjectives(uint64_t match,std::string& error,int firstAttackers=-1);
    const LocalStrandOfTheAncients* strandOfTheAncientsObjectives(uint64_t match) const;
    bool useStrandOfTheAncientsObject(LocalRealmPlayer& player,uint64_t object,const std::vector<LocalRealmPlayer*>& players,std::string& result);
    /// 4.945 the Massive Seaforium Charge placed by an active Strand of the Ancients member.
    bool placeStrandOfTheAncientsCharge(LocalRealmPlayer& player,const std::vector<LocalRealmPlayer*>& players,std::string& result);
    bool damageStrandOfTheAncientsGates(LocalRealmPlayer& source,uint32_t spellId,float x,float y,float z);
    /// 4.949 Isle of Conquest (BattlegroundIC): the banners, gates, keep creatures and the rules; a banner click.
    bool prepareIsleOfConquestObjectives(uint64_t match,std::string& error);
    const LocalIsleOfConquest* isleOfConquestObjectives(uint64_t match) const;
    bool useIsleOfConquestBanner(LocalRealmPlayer& player,uint64_t object,const std::vector<LocalRealmPlayer*>& players,std::string& result);
    bool placeIsleOfConquestCharge(LocalRealmPlayer& player,uint32_t item,const std::vector<LocalRealmPlayer*>& players,std::string& result); // 4.950
    bool damageIsleOfConquestGates(LocalRealmPlayer& source,uint32_t spellId,float x,float y,float z,const std::vector<LocalRealmPlayer*>& players); // 4.950
    bool useAlteracValleyBanner(LocalRealmPlayer& player,uint64_t object,const std::vector<LocalRealmPlayer*>& players,std::string& result);
    bool configureBattlegroundRewards(uint64_t match,uint8_t bracketMaxLevel,std::string& error,bool random=false); // 4.968 random
    bool finishBattlegroundObjectives(uint64_t match,uint8_t winner,
                                      const std::vector<LocalRealmPlayer*>& players={});
    const LocalWsgRuntime* battlegroundObjectives(uint64_t match) const;
    bool battlegroundObjectVisible(uint64_t object,uint32_t phaseMask) const;
    bool useBattlegroundFlag(LocalRealmPlayer& player,uint64_t object,const std::vector<LocalRealmPlayer*>& players,std::string& result);
    bool prepareBattlegroundSpiritGuides(uint64_t match,std::string& error);
    void setPvpResurrectionReadyProvider(std::function<bool(uint64_t)> provider);
    // the ItemExtendedCost row an offer of this merchant asks for, or null for coin only.
    const LocalItemExtendedCost* vendorExtendedCost(const LocalRealmPlayer& p, uint32_t itemId, uint64_t npcGuid = 0,
                                                    bool* goldToo = nullptr) const;
    std::optional<LocalBgResurrectionStatus> battlegroundResurrectionStatus(
        const LocalRealmPlayer& player,uint64_t guide) const;
    bool queueBattlegroundResurrection(const LocalRealmPlayer& player,uint64_t guide,std::string& error);
    bool combatActive(const LocalRealmPlayer& player) const;
    /// 4.368 the player whose Meeting Stone Summon waits for this one; zero for none.
    uint64_t summonOfferFor(uint64_t target) const;
    bool mountCanFly(const LocalRealmPlayer& p) const; // 4.373
    void projectPetTalents(LocalRealmPlayer& p) const; // 4.382
    bool setHumanRatingRatios(std::vector<LocalHumanRatingRatio> rows,std::string& error);
    const std::vector<LocalHumanRatingRatio>& humanRatingRatios() const;
    std::optional<float> humanResilienceBonus(const LocalRealmPlayer& player,unsigned school=0) const;
    bool playerCanAttack(const LocalRealmPlayer& source,const LocalRealmPlayer& target) const; // P20 IsValidAttackTarget
    LocalUnitMovement npcMovementView(const LocalRealmNpc& n) const; // P20 LAN267 the SMSG_SPLINE_MOVE_* / SPLINE_SET_*_SPEED state
    /// Authority integration only; no generic portal/guest command grants PvP entry.
    bool transferToPvp(LocalRealmPlayer& player,uint64_t match,const LocalPvpLocation& site,std::string& error);
    bool applyPvpPreparation(LocalRealmPlayer& player,uint64_t match,std::string& error);
    // Dungeon Finder: the auras LFGMgr places by itself (AddAura / a
    // triggered CastSpell: 71328 Dungeon Cooldown, 71041 Dungeon Deserter,
    // 72221 Luck of the Draw), TeleportPlayer into the group's instance of a
    // map and back to the entry point, and RewardQuest of a Dungeon Finder
    // quest (QUEST_SPECIAL_FLAGS_DF_QUEST: once per daily reset period).
    std::vector<LocalEncounterCredit> takeEncounterCredits(); // Map::UpdateEncounterState's completed encounters
    bool addFinderAura(LocalRealmPlayer& player,uint32_t spell,uint32_t durationMs);
    bool removeFinderAura(LocalRealmPlayer& player,uint32_t spell);
    static bool hasAura(const LocalRealmPlayer& player,uint32_t spell);
    bool teleportToFinderDungeon(LocalRealmPlayer& player,uint32_t mapId,float x,float y,float z,float orientation,
                                 const std::vector<LocalRealmPlayer*>& players,std::string& error,uint8_t difficulty=0);
    /// 4.1053 PlayerIsPermBoundToInstance: a permanent bind to the map at that difficulty (its save's).
    bool permanentlyBound(uint64_t guid,uint32_t mapId,uint8_t difficulty) const;
    // LFGMgr::UpdateRaidBrowser: the permanent bind of that map and difficulty (its instance id and
    // GetCompletedEncounterMask), false without one.
    bool permanentBind(uint64_t guid,uint32_t mapId,uint8_t difficulty,uint32_t& instanceId,uint32_t& encounterMask) const;
    bool teleportToEntryPoint(LocalRealmPlayer& player,std::string& error);
    // Player::SummonIfPossible's relocation, and a party companion (playerbot) summoned to its leader in the open
    // world through it (never into an instance: teleportToFinderDungeon carries the group's binding).
    void summonRelocate(LocalRealmPlayer& player,uint32_t mapId,uint32_t instanceId,float x,float y,float z,float o,
                        const std::vector<LocalRealmPlayer*>& players);
    bool summonCompanion(LocalRealmPlayer& player,const LocalRealmPlayer& leader,float x,float y,float z,
                         const std::vector<LocalRealmPlayer*>& players,std::string& result);
    bool finderQuestDoneToday(const LocalRealmPlayer& player,uint32_t questId) const;
    bool rewardFinderQuest(LocalRealmPlayer& player,uint32_t questId,std::string& error);
    void reconcileArenaEntryPeriodicAuras(uint64_t match,const std::vector<LocalRealmPlayer*>& players);
    bool transferFromPvp(LocalRealmPlayer& player,uint64_t match,const LocalPvpLocation& site,std::string& error);
    bool restoreInstances(const std::vector<LocalInstanceState>& instances, std::string& error);
    // 2.96 (Save48): the instance creatures' pending respawns; restore after
    // restoreInstances (every row names a bound instance).
    static constexpr size_t MaxInstanceRespawns = 8192;
    // 2.97 (Save49, LAN114): the instance objects' states.
    static constexpr size_t MaxInstanceObjectStates = 4096;
    LocalInstanceObjectState instanceObjectState(uint32_t instanceId, uint32_t id) const;
    // InstanceScript::GetBossState; the rows a viewer of the instance needs
    // (the changed objects and the DoorData doors its bosses moved).
    uint8_t instanceBossState(uint32_t instanceId, uint32_t bossId) const;
    // InstanceScript::GetData of a tracked type (its initial value until set).
    uint32_t instanceData(uint32_t instanceId, uint32_t type) const;
    // P16 InstanceScript::IsEncounterInProgress with the instance scripts' overrides (raid entry, the resurrection guard).
    bool instanceEncounterInProgress(uint32_t instanceId, const std::vector<LocalRealmPlayer*>& players);
    // the instance clock: the local day counted from 1970-01-01 at
    // Instance.ResetTimeHour, and the seconds into that day (the realm reads
    // the console's calendar). Global resets and their warnings follow it.
    void setInstanceClock(uint32_t day, uint32_t secondOfDay);
    // Player::Satisfy for the map's access rules: empty when the player
    // may enter, else the refusal the reference prints.
    std::string instanceAccessDenied(const LocalRealmPlayer& player, uint32_t mapId, const std::vector<LocalRealmPlayer*>& players, uint8_t difficulty = 0) const;
    // the reference's Instance.IgnoreLevel config (default off): the
    // level range of the access rules is not checked.
    void setInstanceIgnoreLevel(bool ignore);
    std::vector<LocalInstanceEntryTime> instanceEntryTimes() const;
    bool restoreInstanceEntryTimes(const std::vector<LocalInstanceEntryTime>& rows, std::string& error);
    static constexpr size_t MaxInstanceEntryTimes = 1024;
    std::vector<LocalInstanceObjectState> instanceObjectStatesFor(uint32_t instanceId) const;
    std::vector<LocalInstanceObjectState> instanceObjectStates() const;
    uint64_t instanceObjectsRevision() const;
    bool validInstanceObjectStates(const std::vector<LocalInstanceObjectState>& rows, bool bound) const;
    bool restoreInstanceObjectStates(const std::vector<LocalInstanceObjectState>& rows, std::string& error);
    std::vector<LocalInstanceRespawnState> instanceRespawns() const;
    bool restoreInstanceRespawns(const std::vector<LocalInstanceRespawnState>& rows, std::string& error);
    static bool validCharacterOptions(uint8_t race, uint8_t classId, uint8_t gender);
    const LocalWorldContent& content() const;
    void refreshInventoryObjectives(LocalRealmPlayer& player);
    bool refreshInventoryObjectives(LocalRealmPlayer& player,
                                    const std::vector<LocalRealmPlayer*>& authorityPlayers,
                                    std::string& error);
    void useContent(std::shared_ptr<LocalWorldContent> content);
    std::shared_ptr<LocalWorldContent> sharedContent() const;
    bool validatePlayer(const LocalRealmPlayer& player, std::string& error) const;
    /// Player::LoadFromDB's recovery (local_entry_recovery.hpp): drop or clamp what the installed content no longer has,
    /// relocate a position that cannot be entered, and as a last resort keep only the core data, so validatePlayer
    /// accepts the result. A profile validCharacterOptions refuses is left as it is.
    LocalEntryRepair repairPlayer(LocalRealmPlayer& player);
    /// Player::RelocateToHomebind: the instance entrance, the map's nearest graveyard, the home, the race/class start, the
    /// content start - the first `acceptable` place (the content start when none is). Returns its label.
    std::string relocatePlayerToSafety(LocalRealmPlayer& player, const LocalEntryPlaceFilter& acceptable = {}) const;
    /// Bring a player to the state the shipped rules derive for it.
    ///
    /// `forcedLevel` (0 = the catalog's own starting level) applies only to a
    /// fresh character, and applies BEFORE the spellbook, the resource type and
    /// the health/mana pools are derived, because all three are read off
    /// `player.level`. Writing a level over a finished level-1 character
    /// instead would leave every one of them stale.
    void initializePlayer(LocalRealmPlayer& player, bool fresh, uint8_t forcedLevel = 0);
    bool execute(LocalRealmPlayer& player, const LocalRealmCommand& command,
                 const std::vector<LocalRealmPlayer*>& players, std::string& result);
    bool moveVehicle(LocalRealmPlayer& player, uint32_t mapId, float x, float y, float z,
                     float orientation, uint8_t movement);
    /// Forced detach always releases the seat, even if an exit script fails.
    bool detachVehicle(LocalRealmPlayer& player);
    bool tick(float seconds, const std::vector<LocalRealmPlayer*>& players);
    /// Solo-Balance (local_solo_balance.hpp; not AzerothCore): only LocalRealm in single-player state hands this a
    /// switched-on value with its own character's guid; the default (and any LAN session) keeps every rule off.
    void setSoloBalance(const LocalSoloBalance& balance);
    const LocalSoloBalance& soloBalance() const;
    /// The realm's world config under Solo-Balance (AzerothCore worldserver.conf semantics, realm-wide as there):
    /// MaxPrimaryTradeSkill (11 with the profession option, else 2), Rate.XP.Kill / .Quest / .Explore (0.82 with the
    /// experience option, else 1.0) and SkillGain.Crafting / .Gathering / .Weapon / .Defense (5 with the rate option, else 1).
    size_t maxPrimaryProfessions() const;
    float experienceRate() const;
    uint16_t skillGainStep() const;
    // Atomically install the authenticated session roster (never saved/client supplied).
    bool setPartyMembership(const std::vector<LocalParty>& parties);
    // Restore the consumed corpse reservation after a failed atomic realm save.
    void restoreLootable(uint64_t guid, bool lootable);
    const std::vector<LocalVehicleProjectile>& vehicleProjectiles() const;
    void setRemoteVehicleProjectiles(std::vector<LocalVehicleProjectile> shots);
    // 2.41: the summoned game objects (the authority's own, or the deck a
    // guest received); their template comes from the viewer's catalog.
    std::vector<LocalTransientObjectView> transientObjects() const;
    // Effective authority or replicated flags; unknown GUIDs return nullopt.
    std::optional<uint32_t> transientObjectFlags(uint64_t guid) const;
    uint64_t transientObjectsRevision() const;
    void setRemoteTransientObjects(std::vector<LocalTransientObjectView> objects);
    bool objectTemplate(uint32_t entry, LocalObjectTemplate& result) const;
    const std::vector<LocalVehicleCast>& vehicleCasts() const;
    void setRemoteVehicleCasts(std::vector<LocalVehicleCast> casts);
    const std::vector<LocalRealmNpc>& npcs() const;
    void setRemoteNpcs(std::vector<LocalRealmNpc> npcs);
    // Owned creatures. Authority state; a guest receives them like NPCs and
    // never creates one, and a save restores only what validLocalPets accepts.
    const std::vector<LocalRealmPet>& pets() const;
    void setRemotePets(std::vector<LocalRealmPet> pets);
    bool restorePets(std::vector<LocalRealmPet> pets, std::string& error);
    const LocalRealmPet* controlledPet(uint64_t ownerGuid) const;
    /// P4 the auras a pet holds from its own reflected spells (local_pet_held_auras.inc: kind 1 silence, 2 periodic damage, 3 armour %,
    /// 4 cast speed %, 5 melee haste %), read-only.
    struct PetHeldAuraView { uint32_t spell=0,remainingMs=0; uint8_t kind=0,stacks=1,dispel=0; int32_t amount=0; };
    std::vector<PetHeldAuraView> petHeldAuras(uint64_t petGuid) const;
    // Realm authority binds its durable PetStable identity to exactly this
    // actor. Never allocates numbers or accepts a foreign/duplicate identity.
    bool bindControlledPetNumber(uint64_t ownerGuid, uint64_t actorGuid, uint32_t petNumber);
    // Synchronous durable save receipt: never overwrites a changed/replaced actor.
    bool commitControlledPetSpellSave(uint64_t ownerGuid,uint64_t actorGuid,uint64_t epoch,
        const LocalPetSpellBook& expected,LocalPetSpellBook committed);
    // Called only for a newly created controlled actor, including timed casts.
    // A Realm supplies durable identity; standalone authored gameplay need not.
    void setPetBirthAuthority(std::function<bool(LocalRealmPlayer&, LocalRealmPet&)> authority);
    /// 4.122 Player::RemovePet's save of a hunter pet into the durable stable.
    /// 4.128 SPELL_AURA_OPEN_STABLE (Call Stabled Pet) held by this character.
    bool hasOpenStableAura(uint64_t guid) const;
    void setPetRetireAuthority(std::function<void(uint64_t,const LocalRealmPet&,LocalPetSaveSlot)> authority);
    void setPetRecallAuthority(std::function<std::optional<LocalStablePetInfo>(LocalRealmPlayer&,uint32_t)> authority);
    void setPetSpellMetadataResolver(std::function<std::optional<bool>(uint32_t)> resolver);
    /// 4.1652 Map::GetHeight (local_ground_height.hpp): the authority's sampler of its loaded terrain and WMO floors.
    /// Unset - or a spot outside the host's loaded scene - leaves every query at the height it was asked with.
    void setGroundSampler(LocalGroundSampler sampler);
    // Map::GetZoneAndAreaId from the client's own map data (local_map_area.hpp); unset or unknown: callers keep
    // their behaviour from before (a character's reported area, the nearest character's report for a creature).
    void setAreaResolver(LocalAreaResolver resolver);
    const LocalGroundSampler& groundSampler() const;
    /// P20 Map::GetLiquidData for the creatures (local_liquid.hpp): the host's ADT liquid; unset or unknown is dry ground.
    void setLiquidSampler(LocalLiquidSampler sampler);
    const LocalLiquidSampler& liquidSampler() const;
    /// The height a creature placed at (x, y, z) on mapId stands at; z where the ground is unknown.
    float groundZ(uint32_t mapId, float x, float y, float z) const;
    /// 4.1659 Map::isInLineOfSight / getObjectHitPos from the authority's loaded WMO collision (local_line_of_sight.hpp):
    /// asked for maps no installed collision pack covers. Unset, or a spot outside the host's loaded scene, stays visible.
    void setLineOfSightSampler(LocalLineOfSightSampler sampler);
    const LocalLineOfSightSampler& lineOfSightSampler() const;
    /// 4.1899 PathGenerator::CalculatePath for creature movement (local_navmesh.hpp): the chase, following and MovePoint
    /// walk the path it answers. Unset, or an answer without a usable path (tiles not built, no client data there),
    /// keeps the straight step from before.
    void setPathSampler(LocalPathSampler sampler);
    const LocalPathSampler& pathSampler() const;
    void collectDangerZones(std::vector<LocalDangerZone>& zones) const;
    /// 4.1896 the dynamic tree (DynamicMapTree, Map.cpp:1568-1579): the authority's game objects whose collision is
    /// enabled (GameObject::EnableCollision: GO_STATE_READY - a closed door, a spawned chest) tested with their display's
    /// model. Unset, no game object blocks a line of sight, as before.
    void setObjectLineOfSightSampler(LocalObjectLineOfSightSampler sampler);
    const LocalObjectLineOfSightSampler& objectLineOfSightSampler() const;
    bool setPetSpellSourceCatalog(const std::vector<LocalPetSpellSourceInfo>& rows,std::string& error);
    const std::vector<LocalPetSpellSourceInfo>& petSpellSourceCatalog() const;
    std::optional<LocalPetSpellSourceInfo> petSpellSourceInfo(uint32_t id) const;
    LocalGameplayAuthorityCheckpoint petRuntimeCheckpoint() const;
    bool restorePetRuntimeCheckpoint(const LocalGameplayAuthorityCheckpoint& checkpoint);
    // Recent authority health changes. Observation only; not saved or replicated.
    std::vector<LocalCombatEvent> combatEvents() const;
    std::vector<LocalUnitNotice> unitNotices() const; // P20 LAN268 the authority's notice window (UnitNotices)
    // The newest sequence of each window (0 when empty), so a per-frame poll need not copy it.
    uint64_t latestCombatEventSequence() const;
    uint64_t latestUnitNoticeSequence() const;
    // P20 LAN268 Item::SetEnchantment's SendEnchantmentLog of an enchantment the realm applied outside the rules (a trade).
    void recordEnchantmentLog(const LocalRealmPlayer& owner,uint64_t caster,uint32_t item,uint32_t before,uint32_t after,bool permanent);
    uint64_t overwrittenCombatEvents() const;
    // Applies the complete immutable action list to one staged copy of the
    // world. No actor or dialogue is visible unless every action preflights.
    bool executeScriptActions(const std::vector<uint32_t>& actionIds,
                              const std::vector<LocalRealmPlayer*>& scope,
                              std::string& error);
    bool executeScriptActions(const std::vector<uint32_t>& actionIds,
                              const std::vector<LocalRealmPlayer*>& viewers,
                              const std::vector<LocalRealmPlayer*>& authorityPlayers,
                              std::string& error);
    LocalScriptActionCheckpoint scriptActionCheckpoint() const;
    void restoreScriptActionCheckpoint(LocalScriptActionCheckpoint checkpoint);
    static bool validPendingScriptKills(const std::vector<LocalPendingScriptKill>& kills);
    const std::vector<LocalPendingScriptKill>& pendingScriptKills() const;
    /// 2.87: the reward letters of the quests rewarded since the last call.
    std::vector<LocalPendingQuestMail> takePendingQuestMails();
    bool restorePendingScriptKills(std::vector<LocalPendingScriptKill> kills);
    const std::vector<LocalScriptDialogue>& scriptDialogues() const;
    // gossip: the texts and menus of the loaded content / catalog for the
    // dialogue page; a guest fills the option texts of a received page from
    // its own catalog; the realm reports the active game events for the
    // ACTIVE_EVENT gossip conditions.
    bool gossipTextFor(uint32_t textId, LocalGossipText& out) const;
    bool gossipMenuFor(uint32_t menuId, LocalGossipMenu& out) const;
    void resolveGossipOptions(LocalGossipState& state) const;
    void setActiveWorldEvents(std::vector<uint32_t> ids);
    // each character's LFG group dungeon (LFGMgr::GetDungeon of its group; the host's finder feeds it every frame):
    // npc_coren_direbrew::CanBeSeen.
    void setLfgDungeons(std::vector<std::pair<uint64_t,uint32_t>> dungeons);
    // each world event's activation count (the game_event id, its cycle).
    void setWorldEventCycles(std::vector<std::pair<uint32_t,uint32_t>> cycles);
    /// 2.85: the current daily and weekly quest reset periods (local days
    /// from 06:00, weeks from Thursday 06:00, since 1970); zero: no clock.
    void setQuestResetPeriods(uint32_t day, uint32_t week, uint32_t month = 0); // 4.1726 month: QUEST_SPECIAL_FLAGS_MONTHLY
    /// 2.78: the zone and area (AreaTable ids, from the terrain) a player
    /// stands in; the phase auras of the catalog's spell_area rows follow them.
    void setPlayerArea(uint64_t guid,uint32_t zoneId,uint32_t areaId);
    /// 2.78: the phase spells (spell_area) a player carries now.
    std::vector<uint32_t> playerPhaseSpells(uint64_t guid) const;
    bool setRemoteScriptDialogues(std::vector<LocalScriptDialogue> dialogues);
    uint64_t overwrittenScriptDialogues() const;
private:
    bool tickBattlegroundResurrections(float seconds,const std::vector<LocalRealmPlayer*>& players);
    std::optional<LocalBgResurrectionStatus> battlegroundResurrectionStatusFor(
        const LocalRealmPlayer& player,uint64_t guide,bool requireProximity) const;
    // Run one player command while the caller still owns any combat-stack
    // references. The public execute() wrapper drains resulting immutable kill
    // facts only after this implementation has completely unwound.
    bool enterInstanceAt(LocalRealmPlayer& player, uint32_t mapId, float x, float y, float z, float o, const std::string& name,
                         bool privateMode, const std::vector<LocalRealmPlayer*>& players, std::string& result);
    bool executeUnsettled(LocalRealmPlayer& player, const LocalRealmCommand& command,
        const std::vector<LocalRealmPlayer*>& players, std::string& result);
    // P20 LAN269 CMSG_LOOT / CMSG_AUTOSTORE_LOOT_ITEM / CMSG_LOOT_MONEY / CMSG_LOOT_RELEASE (LocalAction::LootOpen .. LootRelease).
    bool executeLootWindow(LocalRealmPlayer& player, const LocalRealmCommand& command,
        const std::vector<LocalRealmPlayer*>& players, std::string& result);
    // Apply queued XP, objective credit and authored kill actions at a point
    // where no combat iterator retains an NPC reference. Returns whether any
    // queued fact committed; refused facts remain queued for a later boundary.
    bool settlePendingScriptKills(const std::vector<LocalRealmPlayer*>& players,
        const std::set<uint64_t>* playerFilter=nullptr);
    bool detachVehicleScoped(LocalRealmPlayer& player,const std::vector<LocalRealmPlayer*>& players);
    bool executeScriptActionsScoped(const std::vector<uint32_t>& actionIds,
        const std::vector<LocalRealmPlayer*>& viewers,
        const std::vector<LocalRealmPlayer*>& authorityPlayers,std::string& error);
    bool executeVehicleAbility(LocalRealmPlayer& player,const LocalRealmCommand& command,
        const std::vector<LocalRealmPlayer*>& players,std::string& result,
        bool finishing=false,const LocalVehicleCast* pending=nullptr);
    bool canDamageVehicleArea(const LocalRealmNpc& primary,const LocalRealmNpc& hull,LocalRealmPlayer& owner,
        uint32_t raw,uint8_t schoolMask,float centerX,float centerY,float centerZ,
        float radius,const std::vector<LocalRealmPlayer*>& players);
    bool damageVehicleArea(LocalRealmNpc& primary,LocalRealmNpc& hull,LocalRealmPlayer& owner,
        uint32_t raw,uint32_t spell,uint8_t schoolMask,float centerX,float centerY,float centerZ,
        float radius,const std::vector<LocalRealmPlayer*>& players);
    // P4 spell_item_mind_amplify_dish's DUMMY hit (Gnomish Mind Control Cap 13180, Mind Amplification Dish 67799).
    void itemMindControlScript(LocalRealmPlayer& player,uint64_t npcGuid,const LocalSpellDefinition& spell,const std::vector<LocalRealmPlayer*>& players);
    // castItem: the consumable whose on-use spell this is (Player::CastItemUseSpell).
    bool executeCastSpell(LocalRealmPlayer& player, const LocalRealmCommand& command,
        const std::vector<LocalRealmPlayer*>& players, std::string& result, bool finishing, bool swingCast=false,
        const LocalItemUseSpell* castItem=nullptr);
    bool executeCastSpellBody(LocalRealmPlayer& player, const LocalRealmCommand& command,
        const std::vector<LocalRealmPlayer*>& players, std::string& result, bool finishing, bool swingCast,
        const LocalItemUseSpell* castItem); // 4.926 executeCastSpell without the PvP flag's assist rule
    // P4 / P13 an endless guardian's own AI cast (localItemGuardianScript), cast from its owner.
    void guardianScriptCast(LocalRealmPet& summon, LocalRealmPlayer& owner, const LocalItemGuardianScript& script,
        const std::vector<LocalRealmPlayer*>& players);
    // Spell::EffectTeleportUnits of a TARGET_DEST_DB teleport on the character
    // (the Teleport spells; a portal object's spell at its user).
    void teleportBySpell(LocalRealmPlayer& player, const LocalSpellDefinition& spell, const std::vector<LocalRealmPlayer*>& players);
    // GameObject::Use of a summoned GAMEOBJECT_TYPE_SPELLCASTER (a mage's portal).
    bool useTransientObject(LocalRealmPlayer& player, uint64_t guid, const std::vector<LocalRealmPlayer*>& players, std::string& result, uint64_t selection = 0);
    struct Impl;
    bool executeUnchecked(LocalRealmPlayer& player,const LocalRealmCommand& command,
        const std::vector<LocalRealmPlayer*>& players,std::string& result);
    std::unique_ptr<Impl> impl_;
    friend struct LocalGameplayRuntimeTestAccess;
};
} // namespace wowee::game
