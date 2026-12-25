#pragma once
// Hallow's End: the innkeepers' Trick or Treat (AzerothCore 3.3.5,
// src/server/scripts/Events/hallows_end.cpp, spell_hallows_end_trick_or_treat
// on 24751, EFFECT_0 SCRIPT_EFFECT on the hit player): the caster casts
// roll_chance_i(50) ? Trick (24714) : Treat (24715), then Tricked or Treated
// (24755) on the player.
//   Treat (24715): SPELL_EFFECT_CREATE_ITEM of the Treat Bag (20393).
//   Trick (24714): SCRIPT_EFFECT without a script at the pin (the costume
//   script spell_hallows_end_trick is bound to 24720 and 24750) - nothing.
//   Tricked or Treated (24755): SPELL_AURA_DUMMY for one hour,
//   SPELL_ATTR3_DEATH_PERSISTENT; the innkeepers' gossip option requires its
//   absence (condition 1, negated).
// tools/tests/test_holiday_costumes.py checks these ids against the pin.
#include <cstdint>

namespace wowee::game {

inline constexpr uint32_t kLocalTrickOrTreatSpell = 24751, kLocalTreatItem = 20393, kLocalTrickedOrTreatedSpell = 24755;
// spell_q10041_q10040_who_are_they: Who Are They: Cast from Questgiver (SCRIPT_EFFECT) makes the hit player
// cast Male / Female Shadowy Disguise (TRANSFORM, by Player::getGender) and Shadowy Disguise (FORCE_REACTION 988,
// which the quests' SourceSpell reaction row already holds) on itself, triggered.
// spell_brewfest_reveler_transform::OnApply: the reveler's faction by its TRANSFORM (0: not a reveler's).
inline uint32_t localBrewfestRevelerFaction(uint32_t spell) {
    switch (spell) {
        case 43907: case 43914: case 43915: case 43916: case 43917: return 1935;   // Horde
        case 44003: case 44004: case 44096: return 35;                             // friendly
        case 43908: case 43909: case 43910: case 43911: case 43912: case 43913: case 44094: case 44337: case 44338: return 1934;
        default: return 0;
    }
}
inline constexpr uint32_t kLocalQuestDisguiseSpell = 48917, kLocalQuestDisguiseMale = 38080, kLocalQuestDisguiseFemale = 38081;
// the scripts whose SCRIPT_EFFECT makes the hit player cast its own disguise by gender: Who Are They (4.1321) and
// spell_gen_dalaran_disguise's Sunreaver / Silver Covenant Disguise (69672 -> 70974 male / 70973 female, 69673 -> 70972 /
// 70971: a timed TRANSFORM of the player).
struct LocalGenderDisguise { uint32_t trigger, male, female; };
inline constexpr LocalGenderDisguise kLocalGenderDisguises[] = {
    {kLocalQuestDisguiseSpell, kLocalQuestDisguiseMale, kLocalQuestDisguiseFemale}, {69672u, 70974u, 70973u}, {69673u, 70972u, 70971u}};
inline const LocalGenderDisguise* localGenderDisguise(uint32_t trigger) {
    for(const auto& g:kLocalGenderDisguises)if(g.trigger==trigger)return &g;
    return nullptr;
}
inline constexpr uint32_t kLocalTrickedOrTreatedMs = 3600000;
// Love is in the Air's Pilfering Perfume (24541 Horde / 24656 Alliance): the Crown Parcel Service Uniform
// (the quests' SourceSpellID; spell_gen_aura_service_uniform's goblin models by gender) and the Crown Chemical Co.
// Contraband crate it carries (spell_linked_spell -71450 -> -71459: gone with the uniform).
inline constexpr uint32_t kLocalServiceUniform = 71450, kLocalServiceUniformMale = 31002, kLocalServiceUniformFemale = 31003;
inline constexpr uint32_t kLocalChemicalContraband = 71459;
// the items a carried item's kill proc creates: Player::ApplyItemObtainSpells keeps the holder's
// ITEM_SPELLTRIGGER_ON_NO_DELAY_USE aura (the Lovely Charm Collector's Kit 49661: 69510, PROC_TRIGGER_SPELL on PROC_FLAG_KILL
// with PROC_ATTR_REQ_EXP_OR_HONOR's experience target, 34 %) whose triggered spell (69511, CONDITION_ACTIVE_EVENT 8 - Love is
// in the Air) creates the item (the Lovely Charm 49655) on the killer.
struct LocalKillProcItem { uint32_t holderItem, createdItem, worldEvent, chancePct; };
inline constexpr LocalKillProcItem kLocalKillProcItems[] = {{49661u, 49655u, 8u, 34u}};
// Midsummer's Ribbon Pole (181605; Events/midsummer.cpp spell_midsummer_ribbon_pole): GameObject::Use casts its data10
// Ribbon Pole Periodic Visual (45406, PERIODIC_DUMMY every 3 s, no duration) on the user. Each tick, with a Ribbon Pole
// Debug Target (17066) within 10 yd, Ribbon Dance (29175: MOD_XP_PCT 10, 3 min) is cast on the dancer - or, held already,
// grows by 3 min up to 60 min; without one the dance ends (SetDuration(1)). Deviations: the three channel visuals
// (29705 / 29726 / 29727), the pole's linked trap (181604: one more debug target at the foot of the pole, 29708), the
// target's fireworks, flame rings and dancing flames, and the 58934 achievement criterion are not kept.
inline constexpr uint32_t kLocalRibbonPole = 181605, kLocalRibbonPoleDebugTarget = 17066, kLocalRibbonDance = 29175;
inline constexpr uint32_t kLocalRibbonPoleTickMs = 3000, kLocalRibbonDanceStepMs = 180000, kLocalRibbonDanceCapMs = 3600000;

// the Darkmoon Faire's Blastenheimer 5000 Ultra Cannons (gameobject_template 180452 Mulgore, 180515 Elwynn, 186560
// Terokkar; GAMEOBJECT_TYPE_GOOBER, data6 cooldown 5 s), all SQL at the pin - no C++ script:
//   GameObject::Use: the SmartGameObjectAI's GossipHello (a timed event, 3 s later SEND_GO_CUSTOM_ANIM - not kept), then the
//   user casts the goober spell (data10) Cannon Prep at itself: 24743 / 24832 / 42825 (spell_dbc / Spell.dbc: TRANSFORM to
//   24417 "Invisible Man - No Weapons", MOD_DISARM, a PERIODIC_TRIGGER_SPELL of no spell every 5 s; 5 s, duration index 28).
//   spell_linked_spell type 1 (on hit) Cannon Prep 24754 (spell_dbc: MOD_STUN, 6 s, duration index 32) and the Cannon Prep
//   teleport 24730 / 24831 / 42826 (TELEPORT_UNITS to its spell_target_position row: into the barrel).
//   spell_linked_spell -24743 / -24832 / -42825 (the aura's removal): the user casts Fire Cannon 24731 / 42868 - a
//   SCRIPT_EFFECT (no script) at TARGET_UNIT_NEARBY_ENTRY, conditions (13, mask 3): the nearest Faire Cannon Trigger 15218.
//   Its SmartAI SPELLHIT(24731 / 42868): CAST Magic Wings 24742 / 42867 at the invoker, triggered - FEATHER_FALL (18 s / 10 s)
//   and KNOCK_BACK from the trigger (Spell::EffectKnockBack: speedXY MiscValue 500 / 10, speedZ the damage / 10 - 429 + 1d71
//   or 499 + 1d81; nothing while rooted).
// Deviations: the custom animation, MOD_DISARM and the empty periodic trigger are not kept; the trigger's SmartAI row is
// carried here, not through the generator's profiles; the invisible trigger itself is not placed - Fire Cannon's nearest one
// (each faire's map holds one, beside its cannon) stands in by its spawn position (creature 137685 / 247002 / 247001).
struct LocalBlastenheimerCannon {
    uint32_t object, prepSpell, stunSpell, fireSpell, wingsSpell;
    uint32_t mapId; float x, y, z, o;          // the prep teleport's spell_target_position row
    float triggerX, triggerY;                   // the Faire Cannon Trigger's spawn (the knockback's source)
    int32_t wingsBase; uint32_t wingsDie;       // Magic Wings' KNOCK_BACK damage (base points, die sides)
};
inline constexpr uint32_t kLocalFaireCannonTrigger = 15218, kLocalCannonPrepMs = 5000, kLocalCannonStun = 24754;
inline constexpr float kLocalCannonWingsSpeedXY = 50.f; // MiscValue 500 x 0.1
inline constexpr LocalBlastenheimerCannon kLocalBlastenheimerCannons[] = {
    {180452u, 24743u, kLocalCannonStun, 24731u, 24742u, 1u, -1325.87f, 86.6842f, 129.79f, 3.51259f, -1324.94f, 87.0497f, 429, 71u},
    {180515u, 24832u, kLocalCannonStun, 24731u, 24742u, 0u, -9570.82f, -18.9837f, 62.9345f, 4.98f, -9571.f, -18.f, 429, 71u},
    {186560u, 42825u, kLocalCannonStun, 42868u, 42867u, 530u, -1742.13f, 5456.01f, -12.427f, 4.6f, -1742.f, 5457.f, 499, 81u},
};
inline const LocalBlastenheimerCannon* localBlastenheimerCannon(uint32_t object) {
    for (const auto& c : kLocalBlastenheimerCannons) if (c.object == object) return &c;
    return nullptr;
}

// P15 npc_midsummer_bonfire / MidsummerPlayerScript (Events/midsummer.cpp): BonfireStateStore, one stamped-out flag per
// (map, zone, team) - the zone ids are AreaDefines.h's, the team 0 Alliance / 1 Horde - and the faction bonfire objects
// (GoBonfireAlliance / GoBonfireHorde) whose 10 yd neighbour trigger (16592) takes that team. Every flag starts lit
// (InitBonfire's Ignite) and is not saved, as in AzerothCore. The city bonfires (GoBonfireCity) only light.
// npc_midsummer_bonfire_despawner (16606) only removes the temporary Midsummer Bonfire spell focus objects (181371) near it;
// the realm places none of those (nor Ignite's campfire focus 181377), so it has nothing to remove.
struct LocalMidsummerBonfireKey { uint32_t mapId, zone; uint8_t team; };
inline constexpr LocalMidsummerBonfireKey kLocalMidsummerBonfireStore[] = {{0u,1u,0},{0u,3u,1},{0u,4u,0},{0u,8u,1},{0u,10u,0},{0u,11u,0},{0u,12u,0},{0u,28u,0},{0u,33u,0},{0u,33u,1},{0u,38u,0},{0u,40u,0},{0u,44u,0},{0u,45u,0},{0u,45u,1},{0u,46u,0},{0u,46u,1},{0u,47u,0},{0u,47u,1},{0u,85u,1},{0u,130u,1},{0u,267u,0},{0u,267u,1},{1u,14u,1},{1u,15u,0},{1u,15u,1},{1u,17u,1},{1u,141u,0},{1u,148u,0},{1u,215u,1},{1u,331u,0},{1u,331u,1},{1u,357u,0},{1u,357u,1},{1u,400u,1},{1u,405u,0},{1u,405u,1},{1u,406u,1},{1u,440u,0},{1u,440u,1},{1u,618u,0},{1u,618u,1},{1u,1377u,0},{1u,1377u,1},{530u,3430u,1},{530u,3433u,1},{530u,3483u,0},{530u,3483u,1},{530u,3518u,0},{530u,3518u,1},{530u,3519u,0},{530u,3519u,1},{530u,3520u,0},{530u,3520u,1},{530u,3521u,0},{530u,3521u,1},{530u,3522u,0},{530u,3522u,1},{530u,3523u,0},{530u,3523u,1},{530u,3524u,0},{530u,3525u,0},{571u,65u,0},{571u,65u,1},{571u,66u,0},{571u,66u,1},{571u,67u,0},{571u,67u,1},{571u,394u,0},{571u,394u,1},{571u,495u,0},{571u,495u,1},{571u,2817u,0},{571u,2817u,1},{571u,3537u,0},{571u,3537u,1},{571u,3711u,0},{571u,3711u,1}};
inline constexpr uint32_t kLocalMidsummerBonfiresAlliance[] = {187564u,187914u,187916u,187917u,187919u,187920u,187921u,187922u,187923u,187924u,187925u,187926u,187927u,187928u,187929u,187930u,187931u,187932u,187933u,187934u,187935u,187936u,187937u,187938u,187939u,187940u,187941u,187942u,187943u,187944u,187945u,187946u,194032u,194035u,194036u,194038u,194040u,194044u,194045u,194049u};
inline constexpr uint32_t kLocalMidsummerBonfiresHorde[] = {187559u,187947u,187948u,187949u,187950u,187951u,187952u,187953u,187954u,187955u,187956u,187957u,187958u,187959u,187960u,187961u,187962u,187963u,187964u,187965u,187966u,187967u,187968u,187969u,187970u,187971u,187972u,187973u,187974u,187975u,194033u,194034u,194037u,194039u,194042u,194043u,194046u,194048u};
inline constexpr uint32_t kLocalFireFestivalHoliday = 341, kLocalBonfiresBlessing = 45444, kLocalStampOutBonfire = 45437,
    kLocalBurningBlossom = 23247, kLocalMidsummerBonfireTrigger = 16592;
inline constexpr float kLocalTossFuelRange = 40.f; // Toss Fuel on Bonfire 28806: SpellRange 5 (its nearby entry's search)
/// P15 Elune's Blessing (8868, the Lunar Festival): npc_firework (World/npcs_special.cpp), npc_omen and npc_giant_spotlight
/// (Kalimdor/zone_moonglade.cpp). The rocket clusters' items, their SUMMON spell and the cluster creature it places on a
/// Cluster Launcher (TARGET_DEST_NEARBY_ENTRY; conditions 180772 / 180859 / 180869 / 180874; SpellRange 5: 40 yd).
struct LocalLunarRocketCluster { uint32_t item, spell, cluster; };
inline constexpr LocalLunarRocketCluster kLocalLunarRocketClusters[] = {
    {21571u, 26304u, 15872u}, {21574u, 26325u, 15874u}, {21576u, 26327u, 15873u}, {21577u, 26328u, 15876u}, {21578u, 26329u, 15877u},
    {21714u, 26488u, 15911u}, {21716u, 26490u, 15912u}, {21718u, 26517u, 15914u}, {21744u, 26521u, 15918u}};
inline const LocalLunarRocketCluster* localLunarRocketCluster(uint32_t item) {
    for (const auto& r : kLocalLunarRocketClusters) if (r.item == item) return &r;
    return nullptr;
}
inline bool localLunarRocketClusterSpell(uint32_t spell) {
    for (const auto& r : kLocalLunarRocketClusters) if (r.spell == spell) return true;
    return false;
}
/// The two Cluster Launchers (180874, Lunar Festival game event 7 spawns 230 / 231) within 100 yd of omenSummonPos - the
/// only ones whose clusters can call Omen; the other launchers' clusters are fireworks only (not carried).
struct LocalClusterLauncher { float x, y, z, o; };
inline constexpr LocalClusterLauncher kLocalOmenClusterLaunchers[] = {{7531.66f, -2851.23f, 458.51f, 0.f}, {7561.15f, -2872.45f, 460.87f, 0.f}};
inline constexpr float kLocalOmenSummonPos[4] = {7558.993f, -2839.999f, 450.0214f, 4.46f};
inline constexpr float kLocalClusterLauncherRange = 40.f;
inline constexpr uint32_t kLocalLunarFestivalEvent = 7, kLocalOmen = 15467, kLocalMinionOfOmen = 15466, kLocalGiantSpotlight = 15902,
    kLocalEluneTrapBuff = 180876, kLocalEluneTrapCredit = 180877, kLocalElunesBlessingAura = 26393, kLocalElunesBlessingQuest = 8868;
/// P15 npc_sayge (World/npcs_special.cpp): Sayge's Dark Fortunes (2 h, SpellDuration 367) and the Darkmoon Faire Fortune
/// (23765: CREATE_ITEM 19422).
inline constexpr uint32_t kLocalSaygeDamage = 23768, kLocalSaygeResistance = 23769, kLocalSaygeArmor = 23767, kLocalSaygeSpirit = 23738,
    kLocalSaygeIntellect = 23766, kLocalSaygeStamina = 23737, kLocalSaygeStrength = 23735, kLocalSaygeAgility = 23736,
    kLocalSaygeFortuneItem = 19422;
/// P15 spell_gen_crab_disguise (Events/midsummer.cpp): the Orb of the Crawler's Crab Disguise (35237 -> 46337, An Innocent
/// Disguise 11891) - FORCE_REACTION with the Blackfathom faction (88) at friendly, TRANSFORM to 3812, 3 min; its OnApply
/// SetFaction(FACTION_BLACKFATHOM 88), OnRemove RestoreFaction.
inline constexpr uint32_t kLocalOrbOfTheCrawler = 35237, kLocalCrabDisguise = 46337, kLocalFactionBlackfathom = 88;
/// P15 spell_midsummer_juggling_torch / spell_midsummer_torch_catch (Events/midsummer.cpp): the Juggling Torch (34599, Throw
/// Torch 45819 at the clicked ground within 40 yd) flies by its distance (Juggle Torch self / slow / medium / fast, under 3 /
/// 10 / 25 yd / beyond) and lands as Torch Catch (45644, the players within 3 yd of the point); a catcher who has done the
/// Torch Catching quest (11657 / 11923) casts Give Torch (45280: a Juggling Torch back, Torch Juggler's CAST_SPELL2).
inline constexpr uint32_t kLocalJugglingTorch = 34599, kLocalGiveTorch = 45280;
/// P15 spell_love_in_air_perfume_immune (Events/love_in_air.cpp): the Perfume Neutralizer (49351 -> Perfume Immune 68529)
/// and the Cologne Neutralizer (49352 -> Cologne Immune 68530), 5 min on the user; while held, ApplySpellImmune of the
/// Crown Chemical Co. fight's perfume (Alluring Perfume Spray 68607, Perfume Passive Damage 68641, 68927) or cologne
/// (Cologne Spray 68948, Cologne Passive Damage 68947, 68934) spells.
inline constexpr uint32_t kLocalPerfumeNeutralizer = 49351, kLocalCologneNeutralizer = 49352, kLocalPerfumeImmune = 68529,
    kLocalCologneImmune = 68530, kLocalNeutralizerMs = 300000;
/// P15 npc_minigob_manabonk (Northrend/zone_dalaran.cpp): Manabonked (61834 - TRANSFORM to 16372, 30 s) and the letter's
/// item, The Mischief Maker (44817, mail_loot_template 264).
inline constexpr uint32_t kLocalManabonked = 61834, kLocalMischiefMaker = 44817, kLocalDalaranZone = 4395;
/// The store index of (map, zone, team), or -1 (BonfireStateStore.find).
inline int localMidsummerBonfireSlot(uint32_t mapId, uint32_t zone, uint8_t team) {
    for (int i = 0; i < int(sizeof(kLocalMidsummerBonfireStore) / sizeof(kLocalMidsummerBonfireStore[0])); ++i) {
        const auto& k = kLocalMidsummerBonfireStore[i];
        if (k.mapId == mapId && k.zone == zone && k.team == team) return i;
    }
    return -1;
}
/// The team of a faction bonfire object (InitBonfire: 0 Alliance, 1 Horde), else -1.
inline int localMidsummerBonfireTeam(uint32_t object) {
    for (const auto e : kLocalMidsummerBonfiresAlliance) if (e == object) return 0;
    for (const auto e : kLocalMidsummerBonfiresHorde) if (e == object) return 1;
    return -1;
}

} // namespace wowee::game
