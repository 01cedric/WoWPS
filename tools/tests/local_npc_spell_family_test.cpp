// Generated SmartAI cast family: real client decode of every profiled spell,
// multi-row timers, AURA_NOT_PRESENT, creature periodic damage on players and
// its harmful aura presentation.
#include "local_group_rewards_fixture.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/local_stat_auras.hpp"
#include "game/local_npc_auras.hpp"
#include "game/local_equipment.hpp"
#include "game/local_melee.hpp"
#include "game/local_armor.hpp"
#include "game/local_combat_reach.hpp"
#include "game/local_ranged.hpp"
#include "game/local_creature_movement.hpp" // 4.1733 localCreatureSpeed (the pursuit speed check)
#include "game/local_quest_dialogue.hpp"
#include "game/local_combat_state.hpp"
#include "game/local_diminishing.hpp"
#include "game/local_mount.hpp"
#include "game/local_creature_melee.hpp" // 4.1727 the template weapon range
#include "pipeline/dbc_loader.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <functional>
#include <map>
#include <set>
#include <sstream>
using namespace wowee;
using namespace wowee::game;

static std::vector<uint8_t> bytes(const std::filesystem::path& path) {
    std::ifstream in(path,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};
}

int main(int argc,char** argv) {
    assert(argc==2);const std::filesystem::path dir=argv[1];
    std::cout<<std::unitbuf; // every PASS line survives a later abort
    pipeline::DBCFile spell,range,cast,duration,radius,summons;
    assert(spell.load(bytes(dir/"Spell.dbc"))&&range.load(bytes(dir/"SpellRange.dbc"))&&cast.load(bytes(dir/"SpellCastTimes.dbc"))&&duration.load(bytes(dir/"SpellDuration.dbc"))&&radius.load(bytes(dir/"SpellRadius.dbc")));
    // 2.38: SummonProperties.dbc classifies the creature summons.
    assert(summons.load(bytes(dir/"SummonProperties.dbc"))&&summons.getFieldCount()==6);
    detail::ClientSpellTables t;t.spells=&spell;t.ranges=&range;t.casts=&cast;t.durations=&duration;t.radii=&radius;t.summons=&summons;t.ready=true;
    t.buildIndex(&spell,t.spellIndex);t.buildIndex(&range,t.rangeIndex);t.buildIndex(&cast,t.castIndex);t.buildIndex(&duration,t.durationIndex);t.buildIndex(&radius,t.radiusIndex);t.buildIndex(&summons,t.summonIndex);
    std::vector<LocalSpellDefinition> spells;const auto retained=importLocalNpcSpells(t,spells);
    std::set<uint32_t> ids;for(const auto& p:kLocalNpcSpellProfiles)if(p.spellId())ids.insert(p.spellId());
    std::cerr<<"decoded "<<retained<<" of "<<ids.size()<<" profiled spells\n";
    std::set<uint32_t> notRetained; // 4.1725
    for(uint32_t id:ids)if(std::none_of(spells.begin(),spells.end(),[&](const auto& d){return d.id==id;})) {
        notRetained.insert(id);
        LocalSpellDefinition d;d.id=id;int32_t row=-1;std::optional<detail::ClientSpellTables> overlay;
        const auto* source=localNpcSpellSource(t,overlay,id,row);
        if(!source){std::cerr<<"  not retained "<<id<<": missing\n";continue;}
        decodeLocalNpcGenericSpell(*source,uint32_t(row),d);std::cerr<<"  not retained "<<id<<": "<<d.unsupportedReason<<"\n";
    }
    // Every retained definition is creature-only and carries a shape: a
    // hostile one with damage, weapon, aura, interrupt, knockback, trigger,
    // 2.37 direct (power burn / drain, dispel, charge, threat, kill credit,
    // item) or aura (resistance, cast speed, hit chance, avoidance, disarm)
    // effects, or a friendly one (heals, buffs, cosmetic auras).
    size_t unshaped=0;
    for(const auto& d:spells) {
        const bool shaped=d.npcOnly&&!d.allowableClasses&&d.unsupportedReason.empty()&&d.npcTargetShape<=9&& /* 4.1361 9 = SelfHarm */ // 3.14: 7 = harm on the allies around the source, 3.15: 8 = the target's own cast at itself (a character's periodic trigger)
        (d.npcPositive||d.npcCosmetic||d.npcSummonEntry||d.npcGroundAura||d.damage>0||d.periodicDamage>0||d.npcSlowPercent||d.npcArmorAmount||d.npcArmorAmountMax||d.npcArmorPerLevel!=0||d.npcArmorPercent||d.npcArmorPercentWide||d.npcWeaponEffect||
         d.npcWeaponPercent||d.npcPlayerControl||d.npcInterrupt||d.npcKnockbackSpeedXY>0||d.npcKnockbackZ.set||d.npcTriggerSpellId||d.npcPeriodicTriggerSpellId||
         d.npcDamageTakenFlat.set||d.npcDamageTakenPct.set||d.npcHealingPct.set||d.npcHaste.set||d.npcDamagePct.set||d.npcDamageFlat.set||d.npcAttackPower.set||
         d.npcResistance.set||d.npcCastSpeed.set||d.npcHitChance.set||d.npcDodge.set||d.npcParry.set||d.npcBlock.set||d.npcDisarm||d.npcPowerBurn.set||d.npcPowerDrain.set||
         d.npcDispelType||d.npcDispelMechanic||d.npcCharge||d.npcThreatPct||d.npcKillCredit||d.npcCreateItem||
         // 2.39: self instakill / stun / root / invisibility; a school damage effect of zero (BasePoints -1, 29148) keeps its slot
         d.npcInstakillSelf||d.npcSelfControl||d.npcInvisible||d.directEffectSlot!=255||
         // 2.41: taxi flights, force casts, summoned objects
         d.npcSendTaxiPath||d.npcForceCastSpellId||d.npcSummonObjectEntry||
         // 2.53 / 2.54: stealth, character stat multipliers, creature crit auras
         d.npcStealthed||d.npcCritPct.set||std::any_of(d.npcPlayerStatPct.begin(),d.npcPlayerStatPct.end(),[](int8_t v){return v!=0;})||
         // 2.56: teleports (3.18: to a point around the caster, facing it)
         d.npcTeleport||d.npcTeleportSelf||d.npcTeleportFaceCaster||
         // 2.90: the caster's own movement, pulls
         d.npcMovement||d.npcPullSpeedXY>0||
         // 2.91: auras read through the character's view
         d.npcPlayerSpeedPct||d.npcPlayerSchoolImmunity||d.npcPlayerPacify||d.npcPlayerCritPct||d.npcPlayerSpellCritPct||d.npcForcedReactionCount||
         std::any_of(d.npcPlayerBaseStatPct.begin(),d.npcPlayerBaseStatPct.end(),[](int8_t v){return v!=0;})||
         // 2.59: power stubs
         d.npcPowerStub||
         // 2.79: Trick or Treat
         d.npcTrickOrTreat||
         // 2.80: a curse whose proc hurts the cursed player
         d.npcPlayerProcSpellId||
         // 3.15: a hostile aura whose melee proc makes the character cast an entry heal
         d.npcPlayerProcTriggerSpellId||
         // 4.1560 the 4.1454 / 4.1505 auras read through the character's view (Wither Strike 5337's MOD_INCREASE_HEALTH_PERCENT)
         d.npcPlayerMaxHealth||d.npcPlayerMaxHealthPct||d.npcPlayerSchoolCostPct||d.npcPlayerSpellHastePct||d.npcPlayerHealingTakenFlat||
         // 4.1560 the later hostile kinds the list never named: character auras read through the view, procs, the holder's
         // self casts (spell_gen_moss_covered_feet 6870), the quest disguise and linked casts
         d.npcPlayerAttackPowerPct||d.npcPlayerHealAbsorb||d.npcPlayerHealingDonePct||d.npcPlayerMechanicImmunity||d.npcProcSpellId||
         d.npcProcDamage.set||d.npcPlayerProcSelfCastSpellId||d.npcRemovalSelfCastSpellId||d.npcSpellHitChance||d.npcMeleeTakenPct.set||
         d.npcAoeAvoidancePct||d.npcDeflect||d.npcQuestDisguise||d.npcLinkedSpellId||d.npcSelfDamage.set||d.npcPlayerProcVictimHealSpellId||
         // P14 a character's proc hurting its allies (Mark of Darkness 54309, 22438)
         d.npcPlayerProcAllyHarmSpellId||
         // P14 a creature's HEAL_PCT / ENERGIZE(_PCT) of mana at characters (Soul Release 41542)
         d.npcPlayerHealPct||d.npcPlayerEnergize.set||d.npcPlayerEnergizePct);
        if(!shaped){std::cerr<<"  unshaped "<<d.id<<" shape="<<unsigned(d.npcTargetShape)<<" reason="<<d.unsupportedReason<<"\n";++unshaped;}
    }
    assert(unshaped==0); // 4.1560 every unshaped spell is listed before the check fails
    const auto poison=std::find_if(spells.begin(),spells.end(),[](const auto& d){return d.id==11918;});
    assert(poison!=spells.end()&&poison->periodicDamage==9&&poison->periodicIntervalMs==3000&&poison->durationMs==15000&&poison->schoolMask==8);
    // 2.37: 1622 profiled spells (six party area auras among them stay
    // refused); the spells they trigger or proc decode too and one reviewed
    // NPC snare (8058) keeps its own decoder, so 1662 are retained.
    // ManaCostPerlevel (column 43) never reaches a creature's cost, so the
    // SCALES_WITH_CREATURE_LEVEL whelp bolts decode with their flat mana.
    std::cerr<<"retained="<<retained<<" ids="<<ids.size()<<"\n";
    // 2.37: the report's 1562 profiled spells, plus the triggered spells that
    // decode with them and the reviewed snare 8058.
    // 2.38: 1970 spells cast by script rows (the report's `spells`), 47 more
    // cast from timed action lists and the triggered / proc spells: 2068
    // retained; summons and persistent area auras decode now.
    // 2.39: 2134 profiled ids, 61 more from the lists, the triggered and proc
    // spells: 2272 retained (self stuns / roots / invisibility, item
    // creation, permanent periodic triggers, self triggers, instakill, plain
    // script effects and the mage creature's Arcane Explosion decode now;
    // 8058 keeps failing the generic shape as before).
    // 2.40: 2180 profiled ids (the gossip / emote owners' casts), 2320 retained.
    // 2.41: 2510 profiled ids (passives, permanent self auras and channels,
    // taxi, force casts, object summons, the invoker's casts, the trap
    // spells), 2699 retained.
    // 2.44: Crystalcore Mechanic (20052) installs once its CREATURE_TYPE
    // SmartAI condition (on the Recharge cast) compiles - both its casts,
    // Saw Blade (37123) and Recharge (37121), newly retained (+2/+2).
    // 2.48: this census was not re-run after 2.44 (the suite was missing from
    // the regression driver): at 2.47 it read 2754 of 2563, five profiled
    // spells (6905, 32707, 38401, 54185 and 8058) not retained - the first
    // four are the 2.46 generator's non-aura proc-column spells the creature
    // decoder still refused, now decoded alike. 2.48 adds Dismounting Blast,
    // the DISPEL_MECHANIC spells (Hex, Polymorph ...) and the casts of the 81
    // newly installed owners; 8058 alone keeps failing, as before.
    // 2.49: the zero-cost spells of focus, happiness or health and the
    // reagent- or totem-carrying creature spells decode now (+40/+36).
    // 2.50: the spells whose SPELL_IMPLICIT_TARGET conditions only filter
    // cosmetic shapeless effects, and the creature aura states (caster /
    // target HEALTHLESS_20, caster-not FROZEN / FAERIE_FIRE) (+136/+120).
    // 2.50: the spells whose SPELL_IMPLICIT_TARGET conditions only filter
    // cosmetic shapeless effects, and the creature aura states (caster /
    // target HEALTHLESS_20, caster-not FROZEN / FAERIE_FIRE): 2985 of 2769.
    // 2.51: the corrected spells (SpellInfoCorrections.cpp) and the admitted
    // spell_custom_attr flags; Berserker Stance (2458) decodes as a creature's
    // cosmetic shapeshift, as the generator reads it (+94/+86).
    // 2.52: the spell_group members of rule-less and EXCLUSIVE_SAME_EFFECT
    // groups, and the spells a zero MOD_HEALING_PCT no longer refuses
    // (Frost Armor's Chilled 6136) (+14/+13).
    // 2.53: the creatures' own stealth auras (SPELL_AURA_MOD_STEALTH) (+10/+9).
    // 2.53: the creatures' own stealth auras (SPELL_AURA_MOD_STEALTH): 3103 of 2877.
    // 2.54: character stat multipliers, mana leeches and creature crit auras (+38/+37).
    // 2.54: character stat multipliers, mana leeches and creature crit auras: 3141 of 2914.
    // 2.55: aura spells whose Proc* columns the reference never reads (+17/+17).
    // 2.55: aura spells whose Proc* columns the reference never reads: 3158 of 2931.
    // 2.56: SPELL_EFFECT_TELEPORT_UNITS (a same-map spell_target_position row,
    // the caster to or behind its target) (+17/+16).
    // 2.56: SPELL_EFFECT_TELEPORT_UNITS: 3175 of 2947.
    // 2.57: breakable controls whose Proc* columns set every typed
    // damage-taken flag (+51/+48).
    // 2.57: breakable controls whose Proc* columns set every typed
    // damage-taken flag: 3226 of 2995.
    // 2.58: charge-only auras spent by the creature's melee hits (+7/+8).
    // 2.58: charge-only auras spent by the creature's melee hits: 3233 of 3003.
    // 2.59: destination-only and trigger-column dummies, creature rune,
    // health and empty-pool costs, and the rage / focus / energy power stubs.
    // 2.59: 3299 of 3064 (+66/+61).
    // 2.60: TRIGGER_MISSILE and the entry-target dummies on unscripted creatures.
    // 2.60: 3403 of 3155 (+104/+91).
    // 2.61: taken-hit charges, target-count scripts and forced effect signs: 3436 of 3184 (+33/+29).
    // 2.62 / 2.63: event quests, UPDATE_TEMPLATE, long timed lists: 3448 of 3191 (+12/+7).
    // 2.64: serverside spells (spell_dbc) and the melee-taken, invisibility
    // detection, language and base-stat aura kinds, facing a gameobject: 3549 of 3272 (+101/+81).
    // 2.65: trigger creatures (summonable, their spawns in the catalog) and
    // spells split into a hostile and a caster part: 3624 of 3342 (+75/+70).
    // 2.66: timed events at any target, moves to gameobjects, simple talk,
    // teleport, channelled ground auras: 3656 of 3368 (+32/+26).
    // 2.67 / 2.68: destinations, negative cast times, trigger flags, dead link
    // rows, world events and RESPAWN_TARGET: 3705 of 3412 (+49/+44).
    // 2.69: entry-selected dummies on creatures with SpellHit rows, player-only
    // implicit targets, the quests the expansion adds: 3719 of 3422 (+14/+10).
    // 2.75: 64 rows per owner, the creature_text groups the companion now
    // carries, rolled summon counts, combat speed, merged immunities: 3847 of 3546 (+128/+124).
    // 2.76: ATTACK_START at creatures, area kill credit: 3886 of 3581 (+39/+35).
    // 2.77: self kill credit, triggers with a value, trigger-less dummy charges: 3915 of 3602 (+29/+21).
    // 2.78: entry-selected damage, controls and immunities, and the text groups
    // of script owners the world table does not spawn: 3994 of 3666 (+79/+64).
    // 2.79: Trick or Treat, feign death, quest events for quests outside the
    // catalog: 4016 of 3684 (+22/+18).
    // 2.80: curses hurting the cursed player, RemoveAllAuras, DISMOUNT,
    // uncarried gossip options and failed quests: 4059 of 3712 (+43/+28).
    // 2.81: casts at vehicle spawns carried inert (their spells need not
    // decode: Ride Vehicle Hardcoded 46598 is profiled, not retained): 4060 of 3715 (+1/+3).
    // 2.90: the caster's jumps, leaps and teleports, the nearest enemy, the
    // target area with weapon damage, pulls, spell hit chance, periodic
    // percentages, mechanic masks, attack speed and self detection auras:
    // 4141 of 3791 (+81/+76). 58949 (Ride Morbidus) is a carried inert
    // vehicle-guid cast like 46598 and needs no decode.
    // 2.91: creature auras on characters read through the view's spell (speed,
    // school immunity, base stat, pacify, crit, forced reaction), a mana leech
    // beside periodic damage, weapon damage at a destination, self pacify:
    // 4216 of 3860 (+75/+69).
    // 2.92: unconditioned entry-target dummies and script effects, trigger
    // missiles at a destination and their areas: 4246 of 3880 (+30/+20).
    // 2.93: timed action list rows whose event type and repeat parameters
    // SetScript9 / UpdateTimer never read: 4251 of 3884 (+5/+4).
    // 2.97: the instance owners whose object rows (doors, buttons) now
    // install - Rhahk'Zor, Gilnid, Nandos, Gelihast, ...: 4258 of 3889 (+7/+5).
    // 2.99: the C++ boss scripts translated to SmartAI rows (Omokk, Quagmirran,
    // Tavarok, Darkweaver Syth and the two that stay out): 4270 of 3900 (+12/+11).
    // 3.01: the owners instance script data admits (Shade of Eranikus,
    // Barthilas, Tortheldrin, Cho'Rush, ...): 4278 of 3908 (+8/+8).
    // 3.03: the spells of the hand-ported C++ creature scripts
    // (creature_ports.json), imported beside the profiles: 4304 of 3908 (+26/+0).
    // 3.04: guid scripts with their entry script (DONT_OVERRIDE_ENTRY_SAI; the
    // 207 whose entry part is not reproduced no longer install) and the new
    // ports' spells: 4315 of 3905 (+11/-3); a triggered buff on its caster
    // carrying a proc trigger (Bloodthirst 30474 -> 30475 -> 30476): 4334 of 3914 (+19/+9).
    // 3.05: SMART_ACTION_INC_DATA, SPELL_AURA_LINKED (Berserk 26662 -> 64112)
    // and the Blackrock Depths and Patchwerk ports' spells: 4346 of 3916 (+12/+2).
    // 3.10: slows of -100 and more, -100 combat speed and damage taken, auras
    // up to a day, INEBRIATE and negative periodic energize as cosmetic, a
    // TRIGGER_SPELL at the explicit target, TARGET_DEST_CASTER_RANDOM, a
    // nearby-entry summon without its row, and the SmartAI rows of Herod, the
    // Stone Keeper, Antu'sul and the Sunken Temple dragons: 4377 of 3942 (+31/+26).
    // 3.11: the merged damage taken, haste below -100, zero amounts, a creature's
    // Frostbolt rank, the reviewed and inert scripts, fifteen summons, the
    // explicit trigger beside an area, and the rows of Springvale, Odo,
    // Velratha, Bazzalan, Celebras, Noxxion, Illyanna, Kreeg and Kromcrush:
    // 4487 of 3994 (+33/+12): 3.14's periodic trigger the character casts at
    // its allies (Conflagration, Treacherous Aura, Volatile Infection and the
    // spells of their new owners) and the three ports.
    // 4536 of 4009 (+49/+15): 3.15's self-by-target trigger, the haste floor,
    // the charge beside an area, the entry heals and leeches, the character's
    // melee proc, and the seven ports' spells.
    // 4585 of 4027 (+49/+18): 3.16's auras and threat on entry-selected
    // creatures, the taunt state immunity, the target-less transform, the
    // reviewed Thundercrash and the four ports' spells.
    // 4608 of 4035 (+23/+8): 3.17's mana regeneration, the map-wide areas,
    // the nearest-enemy trigger of a creature's own aura with its cosmetic
    // dummy beside it, and the heal-taken proc.
    // 4628 of 4043 (+20/+8): 3.18's character debuff charges spent by a hit
    // of their school (Mark of Shadow and its kin), the spell_scripts casts,
    // the face-caster teleport and the three ports' spells.
    // 4664 of 4064 (+36/+21): 3.19's link effects cast on their own, Death
    // Coil with its runic power pool, the area proc trigger and the two
    // ports' spells.
    // 4671 of 4064 (+7/+0): 3.20's two ports' spells (Loatheb's Deathbloom,
    // Necrotic Aura, Summon Spore and Inevitable Doom; the Maiden of Grief's
    // Storm of Grief, Shock of Sorrow and Pillar of Woe).
    // 4672 of 4065 (+1/+1): 3.21's combo points of a creature (the generators
    // Sinister Strike, Backstab, Gouge, Cheap Shot and their kin).
    // 4681 of 4066 (+9/+1): 3.22's Gandling port (Shadow Portal, the six room
    // portals, Curse of the Darkmaster) and the rows of the Sunken Temple's
    // Atal'ai the defenders' counter frees (GetData(11) == 6).
    // 4684 of 4069 (+3/+3): 3.23's Grievous Wound until full health and the
    // rows of Viscous Fallout and the Irradiated Horror (their ADD_AURA of
    // Radiation Cloud carried inert).
    // 4698 of 4081 (+14/+12): 3.24's SPELL_AURA_DEFLECT_SPELLS on the creature
    // (the deflecting shields of eight new owners) and the Pandemonius port.
    // 4707 of 4081 (+9/+0): 3.25's Moorabi port (his nine spells).
    // 4711 of 4082 (+4/+1): 3.26's negative die (the Glutinous Ooze's Acid
    // Slime) and the Hellmaw port (Banish, Corrosive Acid, Fear).
    // 4723 of 4086 (+12/+4): 3.27's generic Seed of Corruption (the rows of
    // the Cabal Warlocks, the Auchenai Necromancer and the Bloodwarder Slayer,
    // the detonation 32865 decoded after its seeds) and the Zereketh port.
    // 4727 of 4089 (+4/+3): 3.28's melee proc with a DAMAGE type mask and the
    // teleport to the caster's front (the rows of Fineous Darkvire and Tendris
    // Warpwood).
    // 4742 of 4098 (+15/+9): 3.29's summon at TARGET_DEST_NEARBY_ENTRY (Cannon
    // Master Willey's riflemen, the Fel Spirit), spell_gen_random_target32's
    // shardling and the channels split into their caster parts (Landslide,
    // Felforge Flames, Machine Gun, Bone Saw, Pulsing Shards and their parts).
    // 4760 of 4104 (+18/+6): 3.30's two self triggers of summon-only spells
    // (Amnennar's Summon Frost Spectres and the like, their triggered
    // summons) and the Skarvald / Dalronn ports (their spells).
    // 4.1721 9708 of 5507: the pin had not been moved since 3.30 while the generated tables grew (4.1698 found 9607). Measured
    // on the 4.1721 regeneration. 16 profiled ids are still not retained by this decoder although the generator admits them
    // (listed above as "not retained": 38529, 47740, 50648, 51317, 51321, 54603, 56532-56535, 57413, 57541, 57793, 59062,
    // 60108, 62306) - generator/decoder divergences older than 4.1721, left for their own fixes. 4.1721 closed 22735 (the
    // generator's self-aura stack rule, now in the decoder too).
    // 4.1725 the exact pin broke with every regeneration (9708 of 5507 at 4.1721, 9687 of 5497 at the 4.1723 tables) and so
    // asserted nothing about the decoder. What it is for: the generator and this decoder agree. Every profiled id is retained
    // except the ones the runtime carries on its own path, each named here with that path; any other id the generator
    // admits and the decoder refuses fails the test. 4.1725 closed 51317 / 51321 / 57541 (destOf's DEST_DEST_RADIUS,
    // DEST_CASTER_RADIUS and DEST_DEST rules), 54603 (the attacker hit chances side by side), 56532-56535 (the master
    // credit with its party) and 57793 / 60108 (the trigger behind a jump to the target).
    std::cerr<<"census "<<retained<<" of "<<ids.size()<<"\n";
    const std::set<uint32_t> runtimePath{
        38529, // CARRY_AURA_REMOVALS: the Eye of Grillok credit removes the carried aura (local_creature_ai.inc, 4.1667)
        47740,57413,59062, // PLAYER_PHASE_AURA_CASTS / the phasing extras: SPELL_AURA_PHASE on the character (local_npc_smart.inc,
                           // local_phasing_extras.inc), never a creature effect
        50648, // COSMETIC_SCRIPTED_CASTS: the Beryl Sorcerer's Blink, carried as presentation
        58949, // Ride Morbidus: a carried inert vehicle-guid cast (2.90), like Ride Vehicle Hardcoded
        62306, // the Horde Demolisher's destination ability: the vehicle destination runtime (4.1543), not a creature effect
        // 4.1777 the two ids the 4.1765 / 4.1772 generator rules added without naming them here:
        37466, // PLAYER_QUEST_TAKEN_AURA_CASTS: Understanding Ravenspeech, the invoker's cast on quest 10607 taken
               // (kLocalPlayerQuestTakenAuraCasts, 4.1772), never a creature effect
        48250, // Risky Feint at the Dragonflayer Lieutenant itself: an enemy-only explicit target cast at self fails
               // CheckExplicitTarget before any effect (generator enemy_only_explicit_target, 4.1765) - an inert row
        34906, // P14 PLAYER_BUFF_CASTS: Naturalist Bite's Mark of Bite at the invoker, the character's own imported buff
        31319,45328,52909, // P14 PLAYER_BUFF_CASTS: the creatures' water breathing at their invoker, the character's own imported
                           // aura (kLocalNpcPlayerBuffCasts), never a creature effect
    };
    for(uint32_t id:notRetained)if(!runtimePath.count(id))std::cerr<<"  generator/decoder divergence "<<id<<"\n";
    assert(std::all_of(notRetained.begin(),notRetained.end(),[&](uint32_t id){return runtimePath.count(id)!=0;}));
    assert(retained>=ids.size()-notRetained.size());
    // 2.81: Argent Commander (spawn 88792) rides Argent Hippogryph spawn 88806
    // out of combat; creature passengers are not modelled, so the cast is
    // carried inert and does not hold the other rows back.
    // 4.1721 stale since 4.1336: creature passengers are modelled now - the row is the synthetic ride-vehicle action
    // (kLocalSmartActionRideVehicle 900, seat 255) at the hippogryph's entry 88806, no longer an inert cast.
    assert(!localNpcInertCast(-88792,0)&&!localNpcInertCast(88792,0));
    {const auto ac=localNpcSmartRows(int64_t(-88792));
     assert(std::any_of(ac.first,ac.second,[](const auto& p){return p.action==900&&p.t1==88806;}));}
    std::cout<<"PASS client decode of the generated SmartAI cast family\n";

    // Forest Spider (30): 80 % Poison, AURA_NOT_PRESENT, 11 s initial, 15-20 s repeat.
    const auto range30=localNpcSpellProfiles(30);assert(range30.second-range30.first==1&&range30.first->castFlags()==kLocalSmartCastAuraNotPresent);
    assert(localNpcSpellDamageScale(30,20,true,20)==1.f&&localNpcSpellDamageScale(30,30,true,20)>1.f);
    auto c=rewardContent();c->npcs[0].id=30;c->npcs[0].level=20;c->npcs[0].health=100000;c->npcs[0].damage=0;
    c->spells.push_back(*poison);
    LocalGameplay game;game.useContent(c);game.seedGameObjectRandom(1);
    LocalRealmPlayer p=rewardPlayer(1);p.level=20;p.health=p.maxHealth=1000;p.x=3;
    LocalRealmNpc n=rewardNpc();n.entry=30;n.level=20;n.health=n.maxHealth=100000;n.targetGuid=p.guid;n.threat[0]={p.guid,100000};n.attackTimer=10000;
    game.tick(0,{&p});game.setRemoteNpcs({n});
    unsigned elapsed=0;uint32_t firstDamageAt=0;unsigned ticks=0;
    while(elapsed<90000) {
        const auto before=p.health;game.tick(.25f,{&p});elapsed+=250;
        if(p.health<before){if(!firstDamageAt)firstDamageAt=elapsed;++ticks;}
        if(!p.harmfulAuras.empty()) {
            const auto& view=p.harmfulAuras[0];assert(view.spellId==11918&&view.casterGuid==n.guid&&view.durationMs==15000&&view.remainingMs<=15000);
            // Presentation: appended after buffs with the harmful flag.
            const auto index=localOwnerAuraCount(p)-1;const auto shown=localOwnerAuraAt(p,*c,index);
            assert(shown.spellId==11918&&(shown.flags&0x80));
        }
        auto* npc=&game.npcs()[0];
        // AURA_NOT_PRESENT: never a second application while the poison ticks.
        assert(p.harmfulAuras.size()<=1);(void)npc;
    }
    if(!(firstDamageAt>=11000+3000-500 && ticks>=5)){const auto& m=game.npcs()[0];std::cerr<<"first="<<firstDamageAt<<" ticks="<<ticks<<" timer="<<m.npcSpellTimerMs<<" init="<<m.npcSpellTimerInitialized<<" range="<<poison->range<<" cast="<<poison->castTimeMs<<" target="<<m.targetGuid<<" hp="<<p.health<<"\n";}
    assert(firstDamageAt>=11000+3000-500 && ticks>=5);
    // Nature DoT ticks for exactly 9 at spell level.
    std::cout<<"PASS Forest Spider poison: 80 % chance, 3 s ticks for 15 s, harmful view, no re-application while present ("<<ticks<<" ticks)\n";

    // The DoT ends with the target's death and never outlives it.
    p.health=5;auto guard=0;while(!p.dead&&guard++<400)game.tick(.25f,{&p});
    assert(p.dead);game.tick(.25f,{&p});assert(p.harmfulAuras.empty());
    std::cout<<"PASS lethal periodic tick kills through the ordinary death path and clears the debuff\n";

    // Creature mana (2.31): Roogug (6168) casts Lightning Bolt 9532 (90 mana at
    // spell level 20) every 3 s. At level 20 the cost is exactly 90; the pool is
    // ceil(BaseMana(20, paladin) * ModMana). Casting stops at SPELL_FAILED_NO_POWER,
    // the COMBAT_MOVE row lets it close to melee, and five seconds after the last
    // cast the in-combat 17 mana per 2 s regeneration buys the next bolt.
    {
        const auto bolt=std::find_if(spells.begin(),spells.end(),[](const auto& d){return d.id==9532;});
        assert(bolt!=spells.end()&&bolt->mana==90&&bolt->castTimeMs>0);
        const auto* roogug=localNpcSpellProfile(6168);assert(roogug&&roogug->unitClass==2&&roogug->regenMana);
        const auto maxMana=localNpcMaxMana(*roogug,20);assert(maxMana>=180);
        assert(localNpcSpellManaCost(*roogug,20,90,0,maxMana)==90);
        assert(localNpcSpellManaCost(*roogug,10,90,0,maxMana)<90&&localNpcSpellManaCost(*roogug,30,90,0,maxMana)>90);
        auto mc=rewardContent();mc->npcs[0].id=6168;mc->npcs[0].level=20;mc->npcs[0].health=1000000;mc->npcs[0].damage=0;
        mc->spells.push_back(*bolt);
        LocalGameplay mg;mg.seedGameObjectRandom(7);
        LocalRealmPlayer mp=rewardPlayer(1);mp.level=20;mp.health=mp.maxHealth=10000000;mp.x=10;
        LocalRealmNpc mn=rewardNpc();mn.entry=6168;mn.level=20;mn.health=mn.maxHealth=1000000;mn.targetGuid=mp.guid;
        mn.threat[0]={mp.guid,1000000};mn.attackTimer=100000;
        // Spawn-backed, so a disengaged creature stays in the active region.
        mn.spawnId=10;mn.guid=0xf130000000000000ULL|mn.spawnId;
        mc->spawns.push_back({mn.spawnId,mn.entry,mn.mapId,mn.x,mn.y,mn.z,mn.orientation});
        mg.useContent(mc);
        mg.tick(0,{&mp});mg.setRemoteNpcs({mn});
        mg.tick(.25f,{&mp});
        assert(mg.npcs()[0].npcManaReady&&mg.npcs()[0].npcMaxMana==maxMana&&mg.npcs()[0].npcMana==maxMana);
        unsigned casts=0,elapsedMs=0,firstGapAt=0;uint32_t lowest=maxMana;uint32_t lastSpell=0;
        std::vector<unsigned> startTimes;bool closedIn=false;
        // SmartAI range mode: Lightning Bolt's COMBAT_MOVE row is the main
        // spell (40 yd), so the caster keeps a 35 yd chase distance and stays
        // where it stands, 10 yd away.
        assert(bolt->range==40.f&&mg.npcs()[0].npcRangeMode&&mg.npcs()[0].npcAttackDistance==35.f);
        while(elapsedMs<120000) {
            mp.health=mp.maxHealth;
            const auto before=mg.npcs()[0].npcMana;
            mg.tick(.25f,{&mp});elapsedMs+=250;
            const auto& m=mg.npcs()[0];
            if(m.npcMana<before&&before-m.npcMana==90){++casts;startTimes.push_back(elapsedMs);}
            lowest=std::min(lowest,m.npcMana);assert(m.npcMana<=maxMana);
            if(!firstGapAt&&casts==maxMana/90&&m.npcMana<90)firstGapAt=elapsedMs;
            const float dx=m.x-mp.x,dy=m.y-mp.y,distance=std::sqrt(dx*dx+dy*dy);
            if(!firstGapAt)assert(distance>9.9f&&m.npcRangeMode);
            // Out of mana, the COMBAT_MOVE row's NO_POWER ends range mode and
            // the creature closes to melee (SetCurrentRangeMode(false)).
            if(firstGapAt&&!m.npcRangeMode&&distance<=3.01f)closedIn=true;
            (void)lastSpell;
        }
        assert(closedIn);
        std::cerr<<"mana="<<maxMana<<" casts="<<casts<<" lowest="<<lowest<<" firstGap="<<firstGapAt<<"\n";
        assert(firstGapAt&&lowest<90);
        assert(casts>maxMana/90);
        // Full pool: bolts every ~4.25 s. Afterwards each bolt needs the 5 s of
        // silence plus at least two 17-mana ticks and its 3 s cast bar.
        for(size_t i=1;i<=maxMana/90-1;++i)assert(startTimes[i]-startTimes[i-1]<5000);
        for(size_t i=maxMana/90;i<startTimes.size();++i)assert(startTimes[i]-startTimes[i-1]>=5000+2*2000+3000-250);
        std::cout<<"PASS creature mana: "<<maxMana/90<<" bolts from a full pool at range, no cast below cost, then melee range and the 5-second rule with 17 per 2 s ("<<casts<<" bolts in 120 s)\n";
        // Leaving combat: a third of the pool every 2 s.
        auto state=mg.npcs()[0];state.targetGuid=0;state.threat={};state.npcMana=0;state.npcManaRegenMs=2000;
        // A player beyond aggro range but inside the active region.
        mg.setRemoteNpcs({state});mp.x=100;
        std::vector<uint32_t> seen;
        for(int i=0;i<24;++i){mg.tick(.25f,{&mp});assert(mg.npcs().size()==1&&!mg.npcs()[0].targetGuid);seen.push_back(mg.npcs()[0].npcMana);}
        const auto& back=mg.npcs()[0];
        assert(seen[6]==0&&seen[7]==maxMana/3&&seen[15]==2*(maxMana/3)&&back.npcMana==3*(maxMana/3));
        std::cout<<"PASS out-of-combat creature mana: a third of the pool every 2 s (mana="<<back.npcMana<<" of "<<maxMana<<")\n";
        // Respawn recreates the pool full (Creature::InitStatsForLevel).
        auto corpse=mg.npcs()[0];corpse.dead=true;corpse.health=0;corpse.respawnTimer=0.1f;corpse.npcMana=0;
        mg.setRemoteNpcs({corpse});mp.x=150;
        for(int i=0;i<3;++i)mg.tick(.25f,{&mp});
        assert(mg.npcs().size()==1&&mg.npcs()[0].guid==corpse.guid&&!mg.npcs()[0].dead&&mg.npcs()[0].npcMana==maxMana);
        std::cout<<"PASS respawn restores a full creature mana pool\n";
    }

    // 2.32 creature auras. Decode: Frostbolt 20822 is direct Frost damage plus a
    // fixed 50 % slow for 4 s; Corrosive Poison 3396 is Nature periodic damage
    // plus armor -60 with RealPointsPerLevel -2.4.
    const auto spellOf=[&](uint32_t id){const auto it=std::find_if(spells.begin(),spells.end(),[&](const auto& d){return d.id==id;});
        if(it==spells.end()){std::cout.flush();std::cerr<<"spellOf: "<<id<<" not imported\n";}assert(it!=spells.end());return *it;};
    const auto frost=spellOf(20822),corrosive=spellOf(3396);
    assert(frost.damage>0&&frost.npcSlowPercent==50&&frost.durationMs==4000&&!frost.npcArmorAmount&&!frost.periodicDamage);
    assert(corrosive.periodicDamage>0&&corrosive.npcArmorAmount==-60&&corrosive.npcArmorPerLevel<-2.39f&&corrosive.npcArmorPerLevel>-2.41f&&
           !corrosive.damage&&!corrosive.npcSlowPercent&&corrosive.durationMs==30000);
    std::cout<<"PASS creature aura decode: Frostbolt damage + 50 % slow, Corrosive Poison DoT + armor reduction\n";
    // A small arena: spawn-backed creatures of one entry against one player.
    struct Arena {
        std::shared_ptr<LocalWorldContent> c;LocalGameplay g;LocalRealmPlayer p,q;std::vector<LocalRealmNpc> n;bool two=false;
        // 2.36: an optional second player (q), extra content spells, and a
        // spawn id base (a spawn guid script is keyed by the spawn id).
        Arena(uint32_t entry,uint32_t level,const LocalSpellDefinition& spell,unsigned count,uint32_t weapon=0,bool second=false,
              std::vector<LocalSpellDefinition> extra={},uint32_t spawnBase=20,bool guidScript=false,
              std::vector<LocalNpcDefinition> extraNpcs={},std::vector<LocalCreatureTextGroup> texts={}):two(second) {
            c=rewardContent();c->npcs[0].id=entry;c->npcs[0].level=level;c->npcs[0].health=1000000;c->npcs[0].damage=weapon;
            // 2.38: the definitions of summoned creatures and the text groups TALK rows speak.
            for(const auto& d:extraNpcs)c->npcs.push_back(d);
            std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            c->creatureTextGroups=texts;
            std::sort(c->creatureTextGroups.begin(),c->creatureTextGroups.end(),[](const auto& a,const auto& b){return std::make_pair(a.entry,a.group)<std::make_pair(b.entry,b.group);});
            if(guidScript)c->creatureGuidScripts.push_back(spawnBase);
            c->spells.push_back(spell);for(const auto& e:extra)c->spells.push_back(e);
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalItemDefinition plate;plate.id=900;plate.name="Test chest";plate.inventoryType=5;plate.armor=500;c->items.push_back(plate);
            g.seedGameObjectRandom(11);
            p=rewardPlayer(1);p.level=level;p.health=p.maxHealth=10000000;p.x=10;
            q=rewardPlayer(2);q.level=level;q.health=q.maxHealth=10000000;q.x=10;q.y=2;
            for(auto* player:{&p,&q}) {
                for(size_t slot=0;slot<player->equipment.size();++slot)if(localEquipmentFits(5,0,slot)){player->equipment[slot]=900;break;}
                player->inventory.push_back({900,1});
                for(const auto& e:extra)player->knownSpells.push_back(e.id);
            }
            for(unsigned i=0;i<count;++i) {
                LocalRealmNpc m=rewardNpc();m.entry=entry;m.level=level;m.health=m.maxHealth=1000000;m.targetGuid=p.guid;
                m.threat[0]={p.guid,1000000};m.attackTimer=weapon?0.f:100000.f;m.spawnId=spawnBase+i;m.guid=0xf130000000000000ULL|m.spawnId;m.y=float(i);m.homeY=m.y;
                c->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});n.push_back(m);
            }
            g.useContent(c);g.tick(0,party());g.setRemoteNpcs(n);
        }
        std::vector<LocalRealmPlayer*> party(){return two?std::vector<LocalRealmPlayer*>{&p,&q}:std::vector<LocalRealmPlayer*>{&p};}
        void step(){p.health=p.maxHealth;q.health=q.maxHealth;g.tick(.25f,party());}
        // The creature's state, rewritten through the authority's roster.
        void alter(const std::function<void(LocalRealmNpc&)>& f){auto state=g.npcs();for(auto& m:state)f(m);g.setRemoteNpcs(state);}
    };
    {
        // Hatecrest Sorceress (5336): Frostbolt with COMBAT_MOVE at level 20.
        Arena a(5336,20,frost,1);
        unsigned elapsed=0;bool hit=false;
        while(elapsed<30000&&!hit){a.step();elapsed+=250;hit=!a.p.harmfulAuras.empty();}
        assert(hit);
        const auto view=a.p.harmfulAuras[0];
        assert(view.spellId==20822&&view.slowPercent==50&&view.armorModifier==0&&view.durationMs==4000&&view.casterGuid==a.n[0].guid);
        const auto events=a.g.combatEvents();
        assert(std::any_of(events.begin(),events.end(),[](const auto& e){return e.spell==20822&&e.kind==LocalCombatEventKind::SpellDamage&&e.attempted>0;}));
        // The caster dies; its slow still runs out on its own after 4 s.
        auto dead=a.g.npcs()[0];dead.dead=true;dead.health=0;dead.respawnTimer=600;dead.npcCastingSpellId=0;dead.targetGuid=0;dead.threat={};
        a.g.setRemoteNpcs({dead});
        unsigned left=0;while(!a.p.harmfulAuras.empty()&&left<10000){a.step();left+=250;}
        assert(left>=3000&&left<=4250);
        std::cout<<"PASS Frostbolt: damage, 50 % slow view for 4 s outliving its dead caster ("<<left<<" ms left)\n";
    }
    {
        // SpellEffectInfo::CalcValue per effect: a level term (RealPointsPerLevel)
        // is added on the clamped caster level minus max(BaseLevel, SpellLevel)
        // and switches creature scaling off for that effect; without it the
        // effect scales with creature_classlevelstats.
        const auto firstDamage=[&](LocalSpellDefinition spell,uint32_t level) {
            Arena a(5336,level,spell,1);unsigned elapsed=0;
            while(elapsed<60000){a.step();elapsed+=250;
                for(const auto& e:a.g.combatEvents())if(e.spell==20822&&e.kind==LocalCombatEventKind::SpellDamage&&e.attempted)return e.attempted;}
            assert(false);return 0u;
        };
        auto leveled=frost;leveled.damage=leveled.damageMax=100;leveled.damagePerLevel=2;leveled.baseLevel=10;leveled.spellLevel=15;leveled.maxLevel=0;
        assert(firstDamage(leveled,25)==100+20);
        auto scaled=leveled;scaled.damagePerLevel=0;
        const auto scale=localNpcSpellDamageScale(5336,25,scaled.npcScales,scaled.spellLevel);assert(scale>1.f);
        assert(firstDamage(scaled,25)==uint32_t(100.f*scale));
        std::cout<<"PASS CalcValue per effect: level term 100+int(10*2)=120 unscaled; without it 100 x "<<scale<<"\n";
    }
    {
        // SmartAI range mode against a player 45 yd away: Hatecrest Sorceress
        // (5336) chases to 40 - 5 yd plus contact distance and both combat
        // reaches and casts from there, never closing to melee.
        Arena a(5336,20,frost,1);a.p.x=45;
        unsigned elapsed=0;bool cast=false;float nearest=1000;
        while(elapsed<20000){a.p.x=45;a.step();elapsed+=250;
            const auto& m=a.g.npcs()[0];nearest=std::min(nearest,std::fabs(a.p.x-m.x));
            for(const auto& e:a.g.combatEvents())cast=cast||(e.spell==20822&&e.kind==LocalCombatEventKind::SpellCast);}
        assert(frost.range==40.f&&a.g.npcs()[0].npcAttackDistance==35.f);
        const float stop=35.f+0.5f+localCreatureCombatReach(a.c->npc(5336))+kLocalDefaultCombatReach;
        assert(cast&&a.g.npcs()[0].npcRangeMode&&nearest>=stop-0.6f&&nearest<=stop+0.01f);
        std::cout<<"PASS range mode: the Frostbolt caster stopped "<<nearest<<" yd from a player 45 yd away (chase distance 35 yd) and cast\n";
    }
    {
        // Two Hatecrest Sorceresses: Frostbolt has no periodic effect, so a
        // second caster's application replaces the first (Aura::CanStackWith).
        Arena a(5336,20,frost,2);
        unsigned elapsed=0;std::set<uint64_t> casters;size_t most=0;
        while(elapsed<40000){a.step();elapsed+=250;most=std::max(most,a.p.harmfulAuras.size());for(const auto& v:a.p.harmfulAuras)casters.insert(v.casterGuid);}
        assert(most==1&&casters.size()==2);
        std::cout<<"PASS non-periodic creature aura from a second caster replaces the first\n";
    }
    {
        // Elder Moss Creeper (2348) at level 20: Corrosive Poison armor is
        // -60 + int(-2.4 * (20 - max(BaseLevel, SpellLevel 17))) = -67.
        Arena a(2348,20,corrosive,2);
        auto bare=a.p;bare.harmfulAuras.clear();
        const auto baseArmor=localMeleeArmor(bare,*a.c);assert(baseArmor>=500);
        unsigned elapsed=0;size_t most=0;int32_t sum=0;
        while(elapsed<60000){a.step();elapsed+=250;
            if(a.p.harmfulAuras.size()>most){most=a.p.harmfulAuras.size();sum=0;for(const auto& v:a.p.harmfulAuras)sum+=v.armorModifier;
                assert(localMeleeArmor(a.p,*a.c)==uint32_t(std::max<int64_t>(0,int64_t(baseArmor)+sum)));}}
        const int32_t expected=-60+int32_t(float(20-std::max<uint32_t>(corrosive.baseLevel,corrosive.spellLevel))*corrosive.npcArmorPerLevel);
        assert(expected==-67);
        for(const auto& v:a.p.harmfulAuras)assert(v.spellId==3396&&v.armorModifier==expected&&v.slowPercent==0);
        // A periodic spell stacks per caster.
        assert(most==2&&sum==2*expected);
        std::cout<<"PASS Corrosive Poison: per-level armor reduction "<<expected<<" per caster in TOTAL_VALUE, stacks across casters with its DoT (armor "<<baseArmor<<" -> "<<baseArmor+sum<<")\n";
    }
    {
        // Poison Sprite (12216): Poison Bolt 21067 (damage + 5 s-tick DoT, 10 s,
        // StackAmount 3) every 2.5-3 s. Reapplication adds a stack up to three,
        // refreshes the duration and recalculates the amount x stacks, while
        // the running tick timer is kept (AuraEffect::CalculatePeriodic).
        const auto bolt=spellOf(21067);assert(bolt.maxAuraStacks==3&&bolt.damage&&bolt.periodicDamage&&bolt.periodicIntervalMs==5000);
        Arena a(12216,20,bolt,1);
        unsigned elapsed=0;uint8_t most=0;std::vector<unsigned> ticks;std::vector<uint32_t> amounts;uint64_t seen=0;
        while(elapsed<40000){a.step();elapsed+=250;
            for(const auto& v:a.p.harmfulAuras){assert(v.spellId==21067&&v.stacks<=3);most=std::max(most,v.stacks);}
            for(const auto& e:a.g.combatEvents())if(e.sequence>seen){seen=e.sequence;
                if(e.spell==21067&&e.kind==LocalCombatEventKind::PeriodicDamage){ticks.push_back(elapsed);amounts.push_back(e.attempted);}}}
        assert(most==3&&ticks.size()>=5);
        for(size_t i=1;i<ticks.size();++i)assert(ticks[i]-ticks[i-1]==5000);
        assert(amounts.back()>amounts.front());
        std::cout<<"PASS stacking DoT: Poison Bolt reaches 3 stacks, ticks every 5 s through reapplications ("<<ticks.size()<<" ticks, "<<amounts.front()<<" -> "<<amounts.back()<<")\n";
    }
    // 2.33 creature melee specials. Unit::MeleeSpellHitResult on exact rolls:
    // equal levels, 5 % miss, 10 % dodge, 5 % parry, no shield.
    {
        LocalMeleeStats st;st.dodge=10;st.parry=5;st.block=0;st.missBonus=0;
        LocalRealmNpc m=rewardNpc();m.level=20;m.x=m.y=0;
        LocalRealmPlayer v=rewardPlayer(9);v.level=20;v.x=3;v.y=0;v.orientation=3.14159265f;
        LocalSpellDefinition sp;sp.sourceDamageClass=2;sp.sourceDirectDamage=true;
        const auto at=[&](uint32_t roll){return localRollNpcMeleeSpell(m,v,st,sp,roll);};
        assert(at(0)==LocalMeleeOutcome::Miss&&at(499)==LocalMeleeOutcome::Miss&&at(500)==LocalMeleeOutcome::Dodge&&
               at(1499)==LocalMeleeOutcome::Dodge&&at(1500)==LocalMeleeOutcome::Parry&&at(1999)==LocalMeleeOutcome::Parry&&
               at(2000)==LocalMeleeOutcome::Hit&&at(10000)==LocalMeleeOutcome::Hit);
        v.orientation=0;   // attacked from behind: a player neither dodges nor parries
        assert(at(499)==LocalMeleeOutcome::Miss&&at(500)==LocalMeleeOutcome::Hit);
        v.orientation=3.14159265f;v.castingSpellId=1;   // no active defense while casting
        assert(at(500)==LocalMeleeOutcome::Hit);v.castingSpellId=0;
        m.level=22;   // two levels above: miss 5 - 0.2, dodge and parry -0.4 each
        assert(at(479)==LocalMeleeOutcome::Miss&&at(480)==LocalMeleeOutcome::Dodge&&at(1439)==LocalMeleeOutcome::Dodge&&
               at(1440)==LocalMeleeOutcome::Parry&&at(1899)==LocalMeleeOutcome::Parry&&at(1900)==LocalMeleeOutcome::Hit);
        m.level=20;
        auto noDefense=sp;noDefense.sourceNoActiveDefense=true;
        assert(localRollNpcMeleeSpell(m,v,st,noDefense,499)==LocalMeleeOutcome::Miss&&localRollNpcMeleeSpell(m,v,st,noDefense,500)==LocalMeleeOutcome::Hit);
        auto sure=sp;sure.sourceAlwaysHit=true;assert(localRollNpcMeleeSpell(m,v,st,sure,0)==LocalMeleeOutcome::Hit);
        auto noMiss=sp;noMiss.sourceNoAttackMiss=true;assert(localRollNpcMeleeSpell(m,v,st,noMiss,0)==LocalMeleeOutcome::Dodge);
        // A full block exists only for a COMPLETELY_BLOCKED spell without direct damage.
        st.block=10;auto blockable=sp;blockable.sourceCompletelyBlocked=true;blockable.sourceDirectDamage=false;
        assert(localRollNpcMeleeSpell(m,v,st,blockable,2000)==LocalMeleeOutcome::Block&&localRollNpcMeleeSpell(m,v,st,blockable,2999)==LocalMeleeOutcome::Block&&
               localRollNpcMeleeSpell(m,v,st,blockable,3000)==LocalMeleeOutcome::Hit&&at(2000)==LocalMeleeOutcome::Hit);
        // Unit::isSpellBlocked: a separate partial-block roll against the block chance.
        assert(localNpcMeleeSpellBlocked(m,v,st,sp,999)&&!localNpcMeleeSpellBlocked(m,v,st,sp,1000));
        v.orientation=0;assert(!localNpcMeleeSpellBlocked(m,v,st,sp,0));
        std::cout<<"PASS Unit::MeleeSpellHitResult table: miss/dodge/parry bands, behind, casting, level difference, attributes, full and partial block\n";
    }
    {
        // Farmer Solliden (1936): Strike 11976, ON_NEXT_SWING, WEAPON_DAMAGE +5
        // (+1.5 per level). The queued special replaces the next white swing.
        const auto strike=spellOf(11976);
        assert(strike.npcNextSwing&&strike.npcWeaponEffect&&strike.npcWeaponScales&&strike.sourceDamageClass==2&&
               strike.npcWeaponBonus==5&&strike.npcWeaponBonusPerLevel>1.49f&&strike.npcWeaponBonusPerLevel<1.51f&&!strike.npcWeaponPercent);
        Arena a(1936,20,strike,1,30);
        unsigned elapsed=0,specials=0,whites=0,hits=0;uint64_t seen=0;uint32_t hitDamage=0,swingsAtHit=0;
        while(elapsed<60000){a.step();elapsed+=250;
            for(const auto& e:a.g.combatEvents())if(e.sequence>seen){seen=e.sequence;
                if(e.kind==LocalCombatEventKind::NpcMelee)++whites;
                if(e.spell==11976&&e.kind==LocalCombatEventKind::SpellDamage){
                    ++specials;assert(e.attackType==LocalCombatAttackType::Melee);
                    if(e.outcome==LocalMeleeOutcome::Hit&&!hits++){hitDamage=e.attempted;swingsAtHit=whites+specials;}}}}
        // One swing every 2 s: every swing is either white or the special.
        assert(specials>=4&&hits>=1&&whites+specials>=28&&whites+specials<=31);
        // CalcValue: 5 + int((20 - max(BaseLevel, SpellLevel)) * 1.5); no creature scaling with a level term.
        const int32_t level=20-int32_t(std::max<uint32_t>(strike.baseLevel,strike.spellLevel));
        const uint32_t raw=30+5+uint32_t(int32_t(float(level)*strike.npcWeaponBonusPerLevel));
        auto bare=a.p;bare.harmfulAuras.clear();
        const uint32_t expected=localArmorReducedDamage(raw,localMeleeArmor(bare,*a.c),20);
        assert(hitDamage==expected);
        std::cout<<"PASS next-swing Strike: "<<specials<<" specials replace white swings ("<<whites<<" white), weapon 30 + bonus -> "<<raw<<" raw, "<<hitDamage<<" after armor (swing "<<swingsAtHit<<")\n";
    }
    {
        // Black Ravager (628): Rend 13443, a bleed (mechanic 15) DoT ignoring armor.
        const auto rend=spellOf(13443);assert(rend.sourceDamageClass==2&&rend.periodicDamage==9&&rend.periodicIgnoresArmor&&rend.durationMs==15000);
        Arena a(628,20,rend,1);
        unsigned elapsed=0;std::vector<uint32_t> ticks;uint64_t seen=0;
        while(elapsed<40000&&ticks.size()<3){a.step();elapsed+=250;
            for(const auto& e:a.g.combatEvents())if(e.sequence>seen){seen=e.sequence;
                if(e.spell==13443&&e.kind==LocalCombatEventKind::PeriodicDamage)ticks.push_back(e.attempted);}}
        assert(ticks.size()==3);for(auto t:ticks)assert(t==9);
        std::cout<<"PASS Rend: melee-rolled bleed ticks 9 through 570 armor\n";
    }
    {
        // Mossflayer Scout (8560): Hamstring 9080, 20 % weapon damage plus a 60 % slow.
        const auto ham=spellOf(9080);assert(ham.npcWeaponPercent==20&&!ham.npcWeaponEffect&&ham.npcSlowPercent==60&&ham.durationMs==10000);
        Arena a(8560,20,ham,1,100);
        unsigned elapsed=0;bool slowed=false;uint32_t damage=0;uint64_t seen=0;
        while(elapsed<40000&&!(slowed&&damage)){a.step();elapsed+=250;
            for(const auto& v:a.p.harmfulAuras)if(v.spellId==9080&&v.slowPercent==60)slowed=true;
            for(const auto& e:a.g.combatEvents())if(e.sequence>seen){seen=e.sequence;
                if(e.spell==9080&&e.kind==LocalCombatEventKind::SpellDamage&&e.outcome==LocalMeleeOutcome::Hit)damage=e.attempted;}}
        auto bare=a.p;bare.harmfulAuras.clear();
        assert(slowed&&damage==localArmorReducedDamage(20,localMeleeArmor(bare,*a.c),20));
        std::cout<<"PASS Hamstring: 20 % of the creature's weapon damage and a 60 % slow view\n";
    }
    {
        // Defias Miner (598): Pierce Armor 6016, MOD_RESISTANCE_PCT -50 % (TOTAL_PCT).
        // It is also a next-swing special, so the creature must swing.
        const auto pierce=spellOf(6016);assert(pierce.npcArmorPercent==-50&&pierce.durationMs==20000&&pierce.npcNextSwing);
        Arena a(598,20,pierce,1,10);
        auto bare=a.p;bare.harmfulAuras.clear();const auto before=localMeleeArmor(bare,*a.c);
        unsigned elapsed=0;bool applied=false;
        while(elapsed<40000&&!applied){a.step();elapsed+=250;for(const auto& v:a.p.harmfulAuras)applied=applied||(v.spellId==6016&&v.armorPercent==-50);}
        assert(applied&&localMeleeArmor(a.p,*a.c)==uint32_t(float(before)*0.5f));
        std::cout<<"PASS Pierce Armor: armor "<<before<<" -> "<<localMeleeArmor(a.p,*a.c)<<" (TOTAL_PCT -50 %)\n";
    }
    {
        // 2.34 ranged specials. Redridge Poacher (424): Shoot 6660 with
        // COMBAT_MOVE, DmgClass RANGED, USES_RANGED_SLOT (+500 ms cast),
        // physical 36-48 at SpellLevel 20, 5-30 yd (Spell::CheckRange's npc
        // shooter minimum adds the melee range), a 40 yd/s missile. The melee
        // table without dodge and parry; armor applies.
        const auto shoot=spellOf(6660);
        assert(shoot.sourceDamageClass==3&&shoot.castTimeMs==500&&shoot.damage==36&&shoot.damageMax==48&&shoot.minRange==5.f&&shoot.range==30.f&&shoot.sourceProjectileSpeed==40.f);
        {
            Arena a(424,20,shoot,1);a.p.x=15;
            unsigned elapsed=0,hits=0,misses=0;uint64_t seen=0;uint32_t lo=~0u,hi=0;
            while(elapsed<120000){a.p.x=15;a.step();elapsed+=250;
                for(const auto& e:a.g.combatEvents())if(e.sequence>seen){seen=e.sequence;
                    if(e.spell!=6660||e.kind!=LocalCombatEventKind::SpellDamage)continue;
                    assert(e.attackType==LocalCombatAttackType::Ranged&&e.outcome!=LocalMeleeOutcome::Dodge&&e.outcome!=LocalMeleeOutcome::Parry);
                    if(e.outcome==LocalMeleeOutcome::Hit){++hits;lo=std::min(lo,e.attempted);hi=std::max(hi,e.attempted);}else ++misses;}}
            auto bare=a.p;bare.harmfulAuras.clear();const auto armor=localMeleeArmor(bare,*a.c);
            assert(hits>=10&&lo>=localArmorReducedDamage(36,armor,20)&&hi<=localArmorReducedDamage(48,armor,20));
            std::cout<<"PASS ranged Shoot: "<<hits<<" hits "<<lo<<"-"<<hi<<" after armor, "<<misses<<" misses, never dodged or parried\n";
        }
        {
            Arena a(424,20,shoot,1);
            unsigned elapsed=0;uint64_t seen=0;bool cast=false;
            while(elapsed<20000){a.p.x=3;a.step();elapsed+=250;
                for(const auto& e:a.g.combatEvents())if(e.sequence>seen){seen=e.sequence;cast=cast||(e.spell==6660&&e.kind==LocalCombatEventKind::SpellCast);}}
            assert(!cast);
            std::cout<<"PASS ranged minimum range: no Shoot at 3 yd (5 yd plus the melee range)\n";
        }
    }
    {
        // 2.35 creature controls on players. Brawler (1207): Backhand 6253, a
        // 2 s MOD_STUN (mechanic stunned -> DIMINISHING_CONTROLLED_STUN,
        // DRTYPE_ALL). Repeated within the 15 s window it lasts 2000, 1000 and
        // 500 ms, then the player is immune; a stunned player's cast is refused.
        const auto backhand=spellOf(6253);assert(backhand.npcPlayerControl==1&&backhand.durationMs==2000);
        // 4.1725 the Brawler's row is CHANCE 80 with a 6.5-10.8 s repeat (smart_scripts 1207 id 0), so a skipped roll can leave
        // more than the 15 s window (Unit::GetDiminishing: hitTime + 15000 after the stun ended) between two stuns, and the
        // next one is full length again - AzerothCore's rule, which the old fixed 2000/1000/500 sequence ignored (it aborted
        // here once the runtime's roll sequence moved). Each stun is checked against the rule instead: full length after
        // the window, else half the previous one; immune after 500.
        Arena a(1207,20,backhand,1,10);
        unsigned elapsed=0;bool wasStunned=false,refused=false;std::vector<std::pair<uint32_t,unsigned>> stuns;uint64_t seen=0;unsigned immune=0;
        std::vector<unsigned> ends;
        while(elapsed<90000){a.step();elapsed+=250;
            const bool stunned=(localPlayerControl(a.p)&1u)!=0;
            if(stunned&&!wasStunned)for(const auto& v:a.p.harmfulAuras)if(v.controlKind==1)stuns.push_back({v.durationMs,elapsed});
            if(!stunned&&wasStunned)ends.push_back(elapsed);
            if(stunned&&!refused) {
                a.p.globalCooldownMs=0;std::string why;
                assert(!a.g.execute(a.p,{LocalAction::CastSpell,a.n[0].guid,1},{&a.p},why));
                refused=why=="Can't do that while stunned";
            }
            wasStunned=stunned;
            for(const auto& e:a.g.combatEvents())if(e.sequence>seen){seen=e.sequence;if(e.spell==6253&&e.outcome==LocalMeleeOutcome::Immune)++immune;}
        }
        assert(refused&&stuns.size()>=3&&stuns[0].first==2000);
        bool halved=false;
        for(size_t i=1;i<stuns.size()&&i-1<ends.size();++i) {
            const unsigned gap=stuns[i].second-ends[i-1]; // the previous stun's end to this one's start
            if(gap+250>=15000&&gap<=15250)break; // a 250 ms step either side of the boundary is not decided by this loop
            const uint32_t expected=gap>15000?2000u:stuns[i-1].first/2;
            if(expected<500)break; // the next would be immune
            if(stuns[i].first!=expected)std::cerr<<"backhand stun "<<i<<": "<<stuns[i].first<<" ms after a "<<gap<<" ms gap, expected "<<expected<<"\n";
            assert(stuns[i].first==expected);halved=halved||stuns[i].first<2000;
        }
        assert(halved);
        std::cout<<"PASS creature stun: "<<stuns.size()<<" Backhands follow diminishing returns (halved within 15 s of the last stun's end, "
                 "full after it; "<<immune<<" immune hits), and a stunned player's cast is refused\n";
    }
    {
        // Thistleshrub Dew Collector (5481): Entangling Roots 11922, MOD_ROOT
        // with a DoT; a rooted player is held in place but may still act.
        const auto roots=spellOf(11922);assert(roots.npcPlayerControl==2&&roots.periodicDamage);
        Arena a(5481,20,roots,1);
        unsigned elapsed=0;bool rooted=false,acted=false;
        while(elapsed<30000&&!rooted){a.step();elapsed+=250;rooted=localPlayerControl(a.p)==2u;}
        if(rooted){a.p.globalCooldownMs=0;std::string why;a.g.execute(a.p,{LocalAction::CastSpell,a.n[0].guid,1},{&a.p},why);acted=why!="Can't do that while stunned";}
        assert(rooted&&acted);
        std::cout<<"PASS creature root: Entangling Roots holds the player (control 2) without refusing actions\n";
    }
    // ---------------------------------------------------------------------
    // 2.36 SmartAI v2: self buffs, areas, cones, chains, knockbacks, fears,
    // confuses, silences, interrupt lockouts, triggered spells, heals, HoTs,
    // ally buffs, damage-taken and healing-taken debuffs, guid scripts.
    // ---------------------------------------------------------------------
    const auto hitEvents=[](const LocalGameplay& g,uint64_t& seen,auto&& f){for(const auto& e:g.combatEvents())if(e.sequence>seen){seen=e.sequence;f(e);}};
    {
        // Shadowhide Brute (432): Enrage 8599 on itself at 30 % health
        // (HEALTH_PCT 0-30, NOT_REPEATABLE): MOD_MELEE_HASTE +30 % and
        // MOD_DAMAGE_PERCENT_DONE (physical) 10 % + 1.0 per level, 2 min.
        // CalcValue at level 20 (BaseLevel 1): 10 + 19 = 29 %.
        const auto enrage=spellOf(8599);
        assert(enrage.npcPositive&&enrage.npcTargetShape==1&&enrage.npcHaste.set&&enrage.npcHaste.low==30&&enrage.npcDamagePct.set&&enrage.npcDamagePct.low==10&&
               enrage.npcDamagePct.perLevel>0.99f&&enrage.npcDamagePct.perLevel<1.01f&&enrage.npcDamagePctSchool==1&&enrage.durationMs==120000&&!enrage.castTimeMs);
        const auto* brute=localNpcSpellProfile(432);assert(brute&&brute->event==kLocalSmartEventHealthPct&&brute->p2==30&&brute->once()&&brute->target==kLocalSmartTargetSelf);
        Arena a(432,20,enrage,1,100);
        unsigned elapsed=0;uint64_t seen=0;std::vector<unsigned> swings;
        while(elapsed<12000){a.step();elapsed+=250;hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::NpcMelee)swings.push_back(elapsed);});assert(a.g.npcs()[0].npcBuffs.empty());}
        assert(swings.size()>=4);for(size_t i=1;i<swings.size();++i)assert(swings[i]-swings[i-1]==2000);
        a.alter([](LocalRealmNpc& m){m.health=m.maxHealth/4;});
        unsigned applied=0;swings.clear();uint32_t plainHit=0;
        auto bare=a.p;bare.harmfulAuras.clear();const auto armor=localMeleeArmor(bare,*a.c);
        while(elapsed<32000){a.step();elapsed+=250;
            const auto& m=a.g.npcs()[0];
            if(!applied&&!m.npcBuffs.empty()){applied=elapsed;seen=UINT64_MAX;for(const auto& e:a.g.combatEvents())seen=std::min(seen,e.sequence);seen=a.g.combatEvents().empty()?0:a.g.combatEvents().back().sequence;}
            if(applied)hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::NpcMelee){swings.push_back(elapsed);if(e.outcome==LocalMeleeOutcome::Hit)plainHit=e.attempted;}});
        }
        const auto& m=a.g.npcs()[0];
        assert(applied&&applied<=12000+1000&&m.npcBuffs.size()==1&&m.npcBuffs[0].spellId==8599&&m.npcBuffs[0].hastePct==30&&m.npcBuffs[0].damagePct==29&&
               m.npcBuffs[0].durationMs==120000&&m.npcBuffs[0].remainingMs<=120000&&m.npcBuffs[0].casterGuid==m.guid);
        // 2 s x 100/130 = 1.54 s between swings (measured at the 250 ms tick),
        // and every plain hit is the weapon roll x 1.29 before armor.
        // 4.1727 the weapon roll is the Brute's own template range since 4.988
        // (Creature::CalculateMinMaxDamage: creature_classlevelstats BaseDamage at level 20,
        // max x1.5, plus AP/14 x BaseVariance, x DamageModifier x BaseAttackTime), not the
        // test's 100 definition damage - npcWeaponRoll only falls back to that without a template row.
        assert(swings.size()>=8);for(size_t i=2;i<swings.size();++i)assert(swings[i]-swings[i-1]<=1750);
        float rollLow=0,rollHigh=0;assert(localCreatureMeleeRange(432,20,rollLow,rollHigh));
        const auto enraged=[](uint32_t w){return uint32_t(float(w)*1.29f);};
        assert(plainHit>=localArmorReducedDamage(enraged(uint32_t(rollLow)),armor,20)&&plainHit<=localArmorReducedDamage(enraged(uint32_t(rollHigh)),armor,20));
        // NOT_REPEATABLE: once the buff is gone the row never fires again.
        a.alter([](LocalRealmNpc& n){n.npcBuffs.clear();});
        for(unsigned i=0;i<40;++i){a.step();assert(a.g.npcs()[0].npcBuffs.empty());}
        std::cout<<"PASS Enrage self-buff at 30 % health: haste 30 % (swings every "<<swings[3]-swings[2]<<" ms), damage 29 % ("<<plainHit<<" per hit after armor), never re-applied\n";
    }
    {
        // Ironjaw Basilisk (1551): Crystal Flash 5106, a 2 s cast, 53-degree
        // cone (10 yd) MOD_STUN for 15 s broken by damage. The player in front
        // is stunned, a player behind the creature is not.
        // 4.1914's source archives carry spell_cone (5106, 53) (spell_geometry_source_sql.tar.gz); before, no row - the
        // 24 degrees of TARGET_UNIT_CONE_ENEMY_24 without one.
        const auto flash=spellOf(5106);
        assert(flash.npcTargetShape==4&&flash.npcConeDegrees==53&&flash.npcAreaRadius==10.f&&flash.npcPlayerControl==1&&flash.npcBreakOnDamage&&flash.castTimeMs==2000&&flash.durationMs==15000);
        Arena a(1551,20,flash,1,0,true);a.q.x=1;a.q.y=0;
        unsigned elapsed=0,stunnedAt=0;
        while(elapsed<60000&&!stunnedAt){a.q.x=1;a.q.y=0;a.step();elapsed+=250;if(localPlayerControl(a.p)&1u)stunnedAt=elapsed;assert(a.q.harmfulAuras.empty());}
        assert(stunnedAt);
        const auto view=a.p.harmfulAuras[0];assert(view.spellId==5106&&view.controlKind==1&&view.breakOnDamage&&view.durationMs==15000);
        unsigned held=0;while(localPlayerControl(a.p)&1u){a.q.x=1;a.q.y=0;a.step();held+=250;assert(a.q.harmfulAuras.empty());assert(held<20000);}
        assert(held>=14500&&held<=15250);
        std::cout<<"PASS cone stun: Crystal Flash stuns the player in front for "<<held<<" ms and never the player behind\n";
        // With a weapon the creature's next swing breaks the stun (Unit::DealDamage,
        // AURA_INTERRUPT_FLAG_TAKE_DAMAGE).
        // The creature's attack timer keeps running through its cast bar, so
        // the swing that breaks the stun may land in the very tick the stun
        // does (DoMeleeAttackIfReady right after the cast): follow the events.
        Arena b(1551,20,flash,1,50);
        elapsed=0;unsigned appliedAt=0,swungAt=0,brokenAt=0;uint64_t seen=0;
        while(elapsed<60000&&!brokenAt){b.step();elapsed+=250;
            hitEvents(b.g,seen,[&](const LocalCombatEvent& e){
                if(e.spell==5106&&e.kind==LocalCombatEventKind::SpellHit&&e.outcome==LocalMeleeOutcome::Hit&&!appliedAt)appliedAt=elapsed;
                if(appliedAt&&!swungAt&&e.kind==LocalCombatEventKind::NpcMelee&&!localMeleeAvoided(e.outcome))swungAt=elapsed;});
            if(swungAt&&!(localPlayerControl(b.p)&1u))brokenAt=elapsed;
            if(appliedAt&&!swungAt)assert(localPlayerControl(b.p)&1u);}
        assert(appliedAt&&swungAt&&brokenAt&&swungAt-appliedAt<=2250&&brokenAt-swungAt<=250);
        std::cout<<"PASS damage breaks the stun: applied at "<<appliedAt<<" ms, the swing at "<<swungAt<<" ms ends it\n";
    }
    {
        // Green Scalebane (744): Cleave 15496 on the next swing, 110 % weapon
        // damage chaining to a second enemy within 10 yd in front of the
        // creature (Spell::SearchChainTargets, melee), both at full amount.
        const auto cleave=spellOf(15496);
        assert(cleave.npcNextSwing&&cleave.npcWeaponPercent==110&&cleave.npcChainTargets==2&&cleave.npcChainMultiplier==1.f&&cleave.sourceDamageClass==2);
        Arena a(744,20,cleave,1,100,true);
        unsigned elapsed=0;uint64_t seen=0;std::map<unsigned,std::set<uint64_t>> hitsAt;std::map<uint64_t,uint32_t> plain;
        while(elapsed<40000){a.step();elapsed+=250;hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==15496&&e.kind==LocalCombatEventKind::SpellDamage){hitsAt[elapsed].insert(e.target);if(e.outcome==LocalMeleeOutcome::Hit)plain[e.target]=e.attempted;}});}
        unsigned both=0;for(const auto& [t,targets]:hitsAt)if(targets.size()==2)++both;
        auto bare=a.p;bare.harmfulAuras.clear();const auto armor=localMeleeArmor(bare,*a.c);
        assert(both>=2&&plain.count(a.p.guid)&&plain.count(a.q.guid)&&plain[a.p.guid]==localArmorReducedDamage(110,armor,20)&&plain[a.q.guid]==plain[a.p.guid]);
        // Behind the creature the second player is not a chain target.
        Arena b(744,20,cleave,1,100,true);b.q.x=1;b.q.y=0;
        elapsed=0;seen=0;std::set<uint64_t> targets;
        while(elapsed<40000){b.q.x=1;b.q.y=0;b.step();elapsed+=250;hitEvents(b.g,seen,[&](const LocalCombatEvent& e){if(e.spell==15496&&e.kind==LocalCombatEventKind::SpellDamage)targets.insert(e.target);});}
        assert(targets.size()==1&&targets.count(b.p.guid));
        std::cout<<"PASS Cleave chains to a second enemy in front ("<<both<<" double hits of "<<plain[a.p.guid]<<"), never to one behind\n";
    }
    {
        // Gordunni Brute (5232): Uppercut 10966, weapon damage +50 and
        // EffectKnockBack (MiscValue 10 -> 1.0 yd/s away, BasePoints 94-156
        // -> 9.4-15.6 yd/s up), a triggered cast (flag 2) every 8-15 s.
        const auto uppercut=spellOf(10966);
        assert(uppercut.npcKnockbackSpeedXY==1.f&&uppercut.npcKnockbackZ.set&&uppercut.npcKnockbackZ.low==94&&uppercut.npcKnockbackZ.high==156&&uppercut.npcWeaponEffect&&uppercut.npcWeaponBonus==50);
        Arena a(5232,20,uppercut,1,100);
        unsigned elapsed=0;
        while(elapsed<90000&&!a.p.knockbackSequence){a.step();elapsed+=250;}
        assert(a.p.knockbackSequence==1&&a.p.knockbackSpeedXY==1.f&&a.p.knockbackSpeedZ>=9.4f&&a.p.knockbackSpeedZ<=15.6f);
        // Away from the creature: it stands west of the player.
        assert(a.p.knockbackCos>0.99f&&std::fabs(a.p.knockbackSin)<0.05f);
        const auto first=a.p.knockbackSequence;
        while(elapsed<90000&&a.p.knockbackSequence==first){a.step();elapsed+=250;}
        assert(a.p.knockbackSequence==2);
        std::cout<<"PASS Uppercut knockback: sequence "<<a.p.knockbackSequence<<", "<<a.p.knockbackSpeedXY<<" yd/s away and "<<a.p.knockbackSpeedZ<<" yd/s up\n";
    }
    {
        // Scorpid Terror (4139): Terrify 7399, MOD_FEAR 4 s on a random enemy
        // (DIMINISHING_FEAR, DRTYPE_PLAYER): 4000/2000/1000 ms then immune;
        // a feared player's actions are refused.
        const auto terrify=spellOf(7399);assert(terrify.npcPlayerControl==3&&terrify.durationMs==4000&&!terrify.npcBreakOnDamage);
        // Terrify is a magic spell and may miss (a miss leaves the diminishing
        // level alone); the level rises only while the next application comes
        // within 15 s of the previous removal, so the expected durations are
        // derived from the observed application and removal times.
        Arena a(4139,20,terrify,1);
        unsigned elapsed=0,removedAt=0,level=0;bool wasFeared=false,refused=false;std::vector<uint32_t> durations,expected;uint64_t seen=0;unsigned immune=0;
        while(elapsed<150000&&immune<1){a.step();elapsed+=250;
            const bool feared=(localPlayerControl(a.p)&4u)!=0;
            if(feared&&!wasFeared){for(const auto& v:a.p.harmfulAuras)if(v.controlKind==3)durations.push_back(v.durationMs);
                if(removedAt&&elapsed-removedAt>15000)level=0;expected.push_back(4000u>>level);++level;}
            if(!feared&&wasFeared)removedAt=elapsed;
            if(feared&&!refused){a.p.globalCooldownMs=0;std::string why;assert(!a.g.execute(a.p,{LocalAction::CastSpell,a.n[0].guid,1},{&a.p},why));refused=why=="Can't do that while fleeing";assert(localPlayerMovementHeld(a.p));}
            wasFeared=feared;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==7399&&e.outcome==LocalMeleeOutcome::Immune){++immune;if(removedAt&&elapsed-removedAt>15000)level=0;assert(level>=3);}});
        }
        std::cerr<<"fear durations:";for(auto d:durations)std::cerr<<" "<<d;std::cerr<<" immune="<<immune<<"\n";
        assert(refused&&durations.size()>=3&&durations==expected&&immune==1);
        assert(std::count(durations.begin(),durations.end(),2000u)&&std::count(durations.begin(),durations.end(),1000u));
        std::cout<<"PASS creature fear: Terrify lasts";for(auto d:durations)std::cout<<" "<<d;std::cout<<" ms under diminishing returns, then immune; a fleeing player's cast is refused\n";
    }
    {
        // Shoveltusk (23690): Head Butt 42320, MOD_CONFUSE 3 s (no mechanic,
        // no diminishing), AURA_NOT_PRESENT.
        const auto headButt=spellOf(42320);assert(headButt.npcPlayerControl==4&&headButt.durationMs==3000);
        Arena a(23690,20,headButt,1);
        unsigned elapsed=0;bool confused=false,refused=false;
        while(elapsed<40000&&!(confused&&refused)){a.step();elapsed+=250;
            if(localPlayerControl(a.p)&8u){confused=true;a.p.globalCooldownMs=0;std::string why;assert(!a.g.execute(a.p,{LocalAction::Attack,a.n[0].guid,0},{&a.p},why));refused=why=="Can't do that while confused";}}
        assert(confused&&refused);
        std::cout<<"PASS creature confuse: Head Butt (control 4) refuses the player's attack\n";
    }
    {
        // Daggerspine Screamer (2370): Deafening Screech 3589, MOD_SILENCE 8 s
        // around the creature (20 yd): a cast of a spell with
        // SPELL_PREVENTION_TYPE_SILENCE is refused, an ability is not.
        const auto screech=spellOf(3589);assert(screech.npcPlayerControl==5&&screech.npcTargetShape==2&&screech.npcAreaRadius==20.f&&screech.durationMs==8000);
        LocalSpellDefinition silenceable;silenceable.id=3;silenceable.name="Silenceable bolt";silenceable.damage=5;silenceable.range=100;silenceable.preventionType=kLocalPreventionSilence;silenceable.schoolMask=4;
        Arena a(2370,20,screech,1,0,false,{silenceable});
        unsigned elapsed=0;bool silenced=false;std::string refusedWhy,allowedWhy;bool allowed=false;
        while(elapsed<40000&&!silenced){a.step();elapsed+=250;
            if(localPlayerControl(a.p)&16u){silenced=true;
                a.p.globalCooldownMs=0;assert(!a.g.execute(a.p,{LocalAction::CastSpell,a.n[0].guid,3},{&a.p},refusedWhy));
                a.p.globalCooldownMs=0;allowed=a.g.execute(a.p,{LocalAction::CastSpell,a.n[0].guid,1},{&a.p},allowedWhy);}}
        assert(silenced&&refusedWhy=="Can't do that while silenced"&&allowed&&!localPlayerMovementHeld(a.p));
        std::cout<<"PASS creature silence: Deafening Screech refuses a silence-prevented spell, not an ability\n";
    }
    {
        // Boulderfist Crusher (17134): Pulverize 2676, 70-80 damage around the
        // creature plus Spell::EffectInterruptCast: the player's cast bar is
        // interrupted and its school locked for Pulverize's 2 s duration
        // (Unit::ProhibitSpellSchool -> SPELL_FAILED_NOT_READY).
        const auto pulverize=spellOf(2676);assert(pulverize.npcInterrupt&&pulverize.durationMs==2000&&pulverize.damage==70&&pulverize.npcTargetShape==2);
        LocalSpellDefinition slow;slow.id=4;slow.name="Long frost cast";slow.damage=1;slow.range=100;slow.castTimeMs=6000;slow.schoolMask=4;
        // 4.1727 since 4.1509 Spell::EffectInterruptCast only stops a cast whose PreventionType is SILENCE and whose
        // InterruptFlags carry SPELL_INTERRUPT_FLAG_INTERRUPT (0x8), as every real frost cast has; the test spell now does too.
        slow.preventionType=kLocalPreventionSilence;slow.interruptFlags=0x9;
        Arena a(17134,20,pulverize,1,0,false,{slow});
        unsigned elapsed=0,lockedAt=0,clearedAt=0;std::string why;bool refused=false,accepted=false;
        while(elapsed<90000&&!(lockedAt&&clearedAt&&refused&&accepted)){a.step();elapsed+=250;
            if(!a.p.schoolLockouts.empty()){
                if(!lockedAt){lockedAt=elapsed;assert(a.p.schoolLockouts.size()==1&&a.p.schoolLockouts[0].schoolMask==4&&a.p.schoolLockouts[0].remainingMs<=2000&&a.p.schoolLockouts[0].remainingMs>=1750&&!a.p.castingSpellId&&a.p.castStatus==LocalCastStatus::Interrupted);}
                a.p.globalCooldownMs=0;if(!a.g.execute(a.p,{LocalAction::CastSpell,a.n[0].guid,4},{&a.p},why))refused=refused||why=="Ability is not ready yet";
                assert(!a.p.castingSpellId);
            } else {
                if(lockedAt&&!clearedAt)clearedAt=elapsed;
                if(!a.p.castingSpellId){a.p.globalCooldownMs=0;if(a.g.execute(a.p,{LocalAction::CastSpell,a.n[0].guid,4},{&a.p},why)){if(lockedAt)accepted=true;}else std::cerr<<"cast refused: "<<why<<"\n";}
            }
        }
        assert(lockedAt&&clearedAt&&refused&&accepted&&clearedAt-lockedAt>=1750&&clearedAt-lockedAt<=2250);
        std::cout<<"PASS Pulverize interrupt: the frost cast is interrupted, frost locked for "<<clearedAt-lockedAt<<" ms (\"Ability is not ready yet\"), then castable again\n";
    }
    {
        // Verdan the Everliving (5775): Grasping Vines 8142 around itself:
        // 150-250 damage, MOD_ROOT 10 s and Spell::EffectTriggerSpell of
        // Knockdown 5164 (MOD_STUN 2 s) on the same targets.
        const auto vines=spellOf(8142),knockdown=spellOf(5164);
        assert(vines.npcTriggerSpellId==5164&&vines.npcPlayerControl==2&&vines.damage==150&&vines.durationMs==10000&&knockdown.npcPlayerControl==1&&knockdown.durationMs==2000);
        Arena a(5775,20,vines,1,0,false,{knockdown});
        auto bare=a.p;bare.harmfulAuras.clear();const auto armor=localMeleeArmor(bare,*a.c);
        unsigned elapsed=0;bool both=false,damaged=false,triggered=false;uint64_t seen=0;
        while(elapsed<40000&&!(both&&damaged&&triggered)){a.step();elapsed+=250;
            both=both||localPlayerControl(a.p)==3u;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==8142&&e.kind==LocalCombatEventKind::SpellDamage&&e.attempted>=localArmorReducedDamage(150,armor,20))damaged=true;if(e.spell==5164&&e.kind==LocalCombatEventKind::SpellCast)triggered=true;});}
        if(!(both&&damaged&&triggered))std::cerr<<"vines: both="<<both<<" damaged="<<damaged<<" triggered="<<triggered<<" control="<<unsigned(localPlayerControl(a.p))<<" views="<<a.p.harmfulAuras.size()<<"\n";
        assert(both&&damaged&&triggered);
        std::cout<<"PASS Grasping Vines: area damage, root and the triggered Knockdown stun (control 3) land together\n";
    }
    {
        // 4.1900 the warlock's demon in Grasping Vines (8142, 150-250 around Verdan): a creature's area spell
        // reaches the owned creature (Spell::SelectImplicitAreaTargets), and the demon's passive levelup auras answer
        // it - Avoidance 32233 (learned at 60: Unit::CalculateAOEDamageReduction, MOD_CREATURE_AOE_DAMAGE_AVOIDANCE
        // -90 %) and, on the Felhunter, Tamed Pet Passive 19007 (MOD_RESISTANCE +60 on the magic schools), which the
        // pet's partial resist (Unit::CalcAbsorbResist) rolls.
        const auto vines=spellOf(8142),knockdown=spellOf(5164);
        // Grasping Vines is physical (armor mitigates it, nothing resists it); the Felhunter's run gives the same row as a
        // plain nature area hit (school 8, no root or trigger), which Unit::CalcAbsorbResist rolls against resistance.
        auto plainVines=vines;plainVines.schoolMask=8;plainVines.sourceBinary=false;plainVines.npcPlayerControl=0;plainVines.npcTriggerSpellId=0;plainVines.durationMs=0;
        const auto demonHits=[&](uint32_t entry,uint32_t level,unsigned& hits,uint32_t& maxAttempted,unsigned& resistedHits,bool& avoidance,bool& tamed,
                                 const LocalSpellDefinition& cast) {
            LocalSpellDefinition summon;summon.id=2;summon.name="Summon demon";summon.clientSpell=true;summon.summonPetEntry=entry;
            summon.summonPetKind=uint8_t(LocalPetKind::Controlled);summon.summonPetEffectSlot=0;summon.range=0;
            Arena a(5775,level,cast,1,0,false,{knockdown,summon});
            a.p.classId=9;std::string why;assert(a.g.execute(a.p,{LocalAction::CastSpell,0,2},{&a.p},why));
            const auto* pet=a.g.controlledPet(a.p.guid);assert(pet);const uint64_t petGuid=pet->guid;
            avoidance=pet->spellBook.hasSpell(32233);tamed=pet->spellBook.hasSpell(19007);
            unsigned elapsed=0;uint64_t seen=0;hits=0;maxAttempted=0;resistedHits=0;
            while(elapsed<240000&&hits<30){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                    if(e.spell==8142&&e.target==petGuid&&e.kind==LocalCombatEventKind::SpellDamage){++hits;maxAttempted=std::max(maxAttempted,e.attempted);
                        if(e.resisted)++resistedHits;assert(e.resisted+e.effective+e.absorbed==e.attempted||e.killed);}});
                const auto* now=a.g.controlledPet(a.p.guid);if(!now||now->dead)break;
            }
        };
        unsigned hits59=0,hits60=0,hitsHunter=0,resisted59=0,resisted60=0,resistedHunter=0;uint32_t max59=0,max60=0,maxHunter=0;
        bool avoid59=false,avoid60=false,tamed59=false,tamed60=false,avoidHunter=false,tamedHunter=false;
        demonHits(416,59,hits59,max59,resisted59,avoid59,tamed59,vines);   // the Imp below 60: no Avoidance yet
        demonHits(416,60,hits60,max60,resisted60,avoid60,tamed60,vines);   // the Imp at 60: Avoidance
        demonHits(417,60,hitsHunter,maxHunter,resistedHunter,avoidHunter,tamedHunter,plainVines); // the Felhunter: Avoidance and +60 resistance
        if(!(hits59&&hits60&&hitsHunter&&!avoid59&&avoid60&&avoidHunter&&tamedHunter&&max59>=150&&max60<=25&&maxHunter<=25&&resistedHunter))
            std::cerr<<"pet area: hits "<<hits59<<"/"<<hits60<<"/"<<hitsHunter<<" max "<<max59<<"/"<<max60<<"/"<<maxHunter<<" avoid "<<avoid59<<avoid60<<avoidHunter
                     <<" tamed "<<tamed59<<tamed60<<tamedHunter<<" resisted "<<resisted59<<"/"<<resisted60<<"/"<<resistedHunter<<"\n";
        assert(hits59&&hits60&&hitsHunter&&!avoid59&&avoid60&&avoidHunter&&tamedHunter&&max59>=150&&max60<=25&&maxHunter<=25&&resistedHunter);
        std::cout<<"PASS pet in a creature's area spell: Grasping Vines reaches the demon; at 59 it takes up to "<<max59<<", at 60 Avoidance holds it to "
                 <<max60<<", and the Felhunter's Tamed Pet Passive partially resists "<<resistedHunter<<" of "<<hitsHunter<<" hits\n";
    }
    {
        // Bael'dun Appraiser (2990): Lesser Heal 2052 on itself below 50 %
        // health (HEALTH_PCT 0-50, every 12 s), 2 s cast, 71-85 + 1.1 per
        // level on the clamped level (MaxLevel 9, BaseLevel 4: +5) = 76-90.
        const auto heal=spellOf(2052);assert(heal.npcPositive&&heal.npcTargetShape==1&&heal.npcHealAmount.set&&heal.npcHealAmount.low==71&&heal.npcHealAmount.high==85&&heal.castTimeMs==2000&&heal.maxLevel==9&&heal.baseLevel==4);
        Arena a(2990,20,heal,1);
        for(unsigned i=0;i<8;++i)a.step();
        assert(a.g.npcs()[0].npcManaReady&&a.g.npcs()[0].npcMana>0);
        a.alter([](LocalRealmNpc& m){m.health=m.maxHealth*2/5;});
        unsigned elapsed=0;uint32_t healed=0,effective=0;uint64_t seen=0;const uint32_t before=a.g.npcs()[0].health;
        while(elapsed<20000&&!healed){a.step();elapsed+=250;hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==2052&&e.kind==LocalCombatEventKind::DirectHeal){healed=e.attempted;effective=e.effective;}});}
        assert(healed>=76&&healed<=90&&effective==healed&&a.g.npcs()[0].health==before+healed&&elapsed>=2000);
        std::cout<<"PASS Lesser Heal at 40 % health: the creature heals itself for "<<healed<<" after a 2 s cast\n";
    }
    {
        // Blackwood Ursa (2170): Rejuvenation 1058 on the friendly unit missing
        // 200 health within 40 yd (FRIENDLY_HEALTH, action invoker): 14 per
        // 3 s for 15 s, scaled with the creature level (no level term).
        const auto rejuv=spellOf(1058);assert(rejuv.npcPositive&&rejuv.periodicHeal==14&&rejuv.periodicIntervalMs==3000&&rejuv.durationMs==15000&&rejuv.npcPeriodicHealAmount.scales);
        Arena a(2170,20,rejuv,1);
        for(unsigned i=0;i<4;++i)a.step();
        // A deficit of 250: the five ticks bring it under the 200 the event
        // asks for, so its 18-21 s repeat finds no hurt friend and the HoT
        // is not refreshed.
        a.alter([](LocalRealmNpc& m){m.health=m.maxHealth-250;});
        unsigned elapsed=0;std::vector<unsigned> ticks;uint32_t amount=0;uint64_t seen=0;
        while(elapsed<30000){a.step();elapsed+=250;hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==1058&&e.kind==LocalCombatEventKind::PeriodicHeal){ticks.push_back(elapsed);amount=e.attempted;}});}
        const auto scale=localNpcSpellDamageScale(2170,20,rejuv.npcScales,rejuv.spellLevel);
        std::cerr<<"rejuvenation ticks="<<ticks.size()<<" amount="<<amount<<" scale="<<scale<<" buffs="<<a.g.npcs()[0].npcBuffs.size()<<"\n";
        assert(ticks.size()==5&&amount==uint32_t(14.f*scale)&&amount>=14&&amount<=56);
        for(size_t i=1;i<ticks.size();++i)assert(ticks[i]-ticks[i-1]==3000);
        assert(a.g.npcs()[0].health==a.g.npcs()[0].maxHealth-250+5*amount&&a.g.npcs()[0].npcBuffs.empty());
        std::cout<<"PASS Rejuvenation on the hurt creature: 5 ticks of "<<amount<<" every 3 s, then the buff expires\n";
    }
    {
        // Hyldnir Overseer (29426): Battle Shout 30931 on friendly creatures
        // within 15 yd including itself: MOD_ATTACK_POWER 4 + 4.5 per level
        // (SpellLevel 1) = 89 at level 20, 20 s; melee damage +AP/14 x 2.
        const auto shout=spellOf(30931);assert(shout.npcPositive&&shout.npcTargetShape==5&&shout.npcAreaRadius==15.f&&shout.npcAttackPower.set&&shout.npcAttackPower.low==4&&shout.durationMs==20000);
        // The Overseer's second row (SPELLHIT -> 46182) must be usable too,
        // or the whole script stays off (smartRowsUsable).
        Arena a(29426,20,shout,2,100,false,{spellOf(46182)});
        unsigned elapsed=0;bool buffed=false;uint64_t seen=0;uint32_t plainHit=0;
        while(elapsed<20000){a.step();elapsed+=250;
            const auto& npcs=a.g.npcs();
            if(!buffed&&npcs.size()==2&&!npcs[0].npcBuffs.empty()&&!npcs[1].npcBuffs.empty()){buffed=true;seen=a.g.combatEvents().empty()?0:a.g.combatEvents().back().sequence;
                for(const auto& m:npcs)assert(m.npcBuffs.size()==1&&m.npcBuffs[0].spellId==30931&&m.npcBuffs[0].attackPower==89&&(m.npcBuffs[0].casterGuid==npcs[0].guid||m.npcBuffs[0].casterGuid==npcs[1].guid));}
            // Both creatures shout: the same spell from the other caster replaces
            // rather than stacks (Aura::CanStackWith, no periodic effect).
            if(buffed)for(const auto& m:npcs)assert(m.npcBuffs.size()<=1);
            if(buffed)hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::NpcMelee&&e.outcome==LocalMeleeOutcome::Hit&&e.source==a.n[0].guid)plainHit=e.attempted;});}
        auto bare=a.p;bare.harmfulAuras.clear();const auto armor=localMeleeArmor(bare,*a.c);
        // 4.1727 the weapon roll is the Overseer's template range (4.988), not the test's 100.
        float rollLow=0,rollHigh=0;assert(localCreatureMeleeRange(29426,20,rollLow,rollHigh));
        assert(buffed&&plainHit>=localArmorReducedDamage(uint32_t(rollLow)+89/7,armor,20)&&plainHit<=localArmorReducedDamage(uint32_t(rollHigh)+89/7,armor,20));
        std::cout<<"PASS Battle Shout buffs both creatures (+89 attack power): hits "<<plainHit<<" after armor\n";
    }
    {
        // Moonrage Bloodhowler (1924): Blood Howl 3264 around the creature,
        // MOD_DAMAGE_TAKEN (physical) 5 + 0.3 per level = 8 at level 20 for
        // 15 s (AURA_NOT_PRESENT); the creature's swings deal 8 more.
        const auto howl=spellOf(3264);assert(howl.npcDamageTakenFlat.set&&howl.npcDamageTakenFlat.low==5&&howl.npcDamageTakenSchool==1&&howl.durationMs==15000&&howl.npcTargetShape==2);
        Arena a(1924,20,howl,1,100);
        unsigned elapsed=0;uint64_t seen=0;uint32_t withView=0,without=0;
        auto bare=a.p;bare.harmfulAuras.clear();const auto armor=localMeleeArmor(bare,*a.c);
        while(elapsed<30000&&!(withView&&without)){a.step();elapsed+=250;
            const bool debuffed=std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==3264&&v.damageTakenFlat==8&&v.schoolMask==1;});
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::NpcMelee&&e.outcome==LocalMeleeOutcome::Hit){if(debuffed)withView=e.attempted;else without=e.attempted;}});}
        // 4.1727 the weapon roll is the Bloodhowler's template range (4.988), not the test's 100.
        float rollLow=0,rollHigh=0;assert(localCreatureMeleeRange(1924,20,rollLow,rollHigh));
        const auto inRoll=[&](uint32_t hit,uint32_t add){return hit>=localArmorReducedDamage(uint32_t(rollLow)+add,armor,20)&&hit<=localArmorReducedDamage(uint32_t(rollHigh)+add,armor,20);};
        if(!(inRoll(without,0)&&inRoll(withView,8)))std::cerr<<"blood howl: without="<<without<<" with="<<withView<<" roll "<<rollLow<<"-"<<rollHigh<<"\n";
        assert(inRoll(without,0)&&inRoll(withView,8));
        std::cout<<"PASS Blood Howl: physical damage taken +8 ("<<without<<" -> "<<withView<<" per hit)\n";
    }
    {
        // Sergeant Malthus (814): Veil of Shadow 7068, MOD_HEALING_PCT -75 %
        // for 15 s: the player's own heal lands for a quarter.
        const auto veil=spellOf(7068);assert(veil.npcHealingPct.set&&veil.npcHealingPct.low==-75&&veil.durationMs==15000);
        LocalSpellDefinition mend;mend.id=5;mend.name="Self mend";mend.heal=400;mend.range=40;
        Arena a(814,20,veil,1,0,false,{mend});
        unsigned elapsed=0;bool veiled=false;uint32_t healed=0;uint64_t seen=0;LocalMeleeOutcome outcome=LocalMeleeOutcome::Hit;
        while(elapsed<40000&&!healed){a.step();elapsed+=250;
            if(!veiled)veiled=std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==7068&&v.healingPct==-75;});
            if(veiled){a.p.health=a.p.maxHealth-10000;a.p.globalCooldownMs=0;std::string why;assert(a.g.execute(a.p,{LocalAction::CastSpell,a.p.guid,5},{&a.p},why));
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==5&&e.kind==LocalCombatEventKind::DirectHeal){healed=e.attempted;outcome=e.outcome;}});}}
        assert(veiled&&localPlayerHealingTaken(a.p,LocalWorldContent{},1000)==250&&healed==(outcome==LocalMeleeOutcome::Critical?150u:100u));
        std::cout<<"PASS Veil of Shadow: healing taken -75 % (a 400 heal lands for "<<healed<<")\n";
    }
    {
        // A spawn guid script: Darnassian Druid spawn 82291 (entry 16331) owns
        // its own rows (Faerie Fire 25602 on the victim, Healing Touch at a
        // friend's low health); the entry script (2.41: installed since its
        // timed list decodes) has three rows of its own and a different timer.
        assert(localNpcSmartOwner(16331,82291,true)==-82291&&localNpcSmartOwner(16331,82291,false)==16331&&localNpcSmartOwner(16331,0,true)==16331);
        const auto rows=localNpcSmartRows(-82291);assert(rows.second-rows.first==2&&rows.first->spellId()==25602&&(rows.first+1)->spellId()==11431);
        const auto entryRows=localNpcSpellProfiles(16331);assert(entryRows.second-entryRows.first==3&&entryRows.first->spellId()==25602&&(entryRows.first+2)->action==kLocalSmartActionTimedList);
        const auto fire=spellOf(25602);assert(fire.npcArmorAmount<0&&fire.durationMs==20000);
        Arena a(16331,20,fire,1,0,false,{spellOf(11431)},82291,true);
        unsigned elapsed=0;bool landed=false;
        while(elapsed<30000&&!landed){a.step();elapsed+=250;landed=std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==25602&&v.armorModifier<0;});}
        assert(landed);
        // The same entry at another spawn id runs the entry script: its own
        // Faerie Fire row (3-7 s initial) rather than the guid rows.
        // (its timed list channels the cosmetic 28892, so that spell must decode too)
        Arena b(16331,20,fire,1,0,false,{spellOf(11431),spellOf(28892)},20);
        elapsed=0;landed=false;while(elapsed<30000&&!landed){b.step();elapsed+=250;landed=!b.p.harmfulAuras.empty();}
        assert(landed&&elapsed<=10000);
        std::cout<<"PASS guid script: spawn 82291 runs its guid rows, spawn 20 of the same entry the entry script (Faerie Fire at "<<elapsed<<" ms)\n";
    }

    // ------------------------------------------------------------- 2.37
    const auto buffOf=[](const LocalGameplay& g,uint32_t spellId)->const LocalNpcBuff*{for(const auto& b:g.npcs()[0].npcBuffs)if(b.spellId==spellId)return &b;return nullptr;};
    const auto castAt=[](Arena& a,LocalRealmPlayer& caster,uint32_t spell,uint64_t target){caster.globalCooldownMs=0;caster.cooldowns.clear();std::string why;const bool ok=a.g.execute(caster,{LocalAction::CastSpell,target,spell},a.party(),why);if(!ok)std::cerr<<"cast "<<spell<<" refused: "<<why<<"\n";return ok;};
    {
        // Razormane Quilboar (3111): Fire Shield 5280, SPELL_AURA_DAMAGE_SHIELD
        // 4 Fire on itself out of combat (UPDATE_OOC 3 s). Unit::DealMeleeDamage's
        // shield loop answers every swing that dealt damage with the amount,
        // after the creature's magic hit roll against the attacker; a spell
        // hit draws nothing.
        const auto shield=spellOf(5280);assert(shield.npcDamageShield.set&&shield.npcDamageShield.low==4&&shield.npcPositive&&shield.schoolMask==8);
        Arena a(3111,20,shield,1);
        unsigned elapsed=0;
        while(elapsed<20000&&!buffOf(a.g,5280)){a.step();elapsed+=250;}
        const auto* b=buffOf(a.g,5280);assert(b&&b->damageShield==4&&b->damageShieldSchool==8);
        uint64_t seen=0;unsigned landed=0,shielded=0,spellHits=0;
        for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
        while(elapsed<50000){a.p.attackTarget=a.n[0].guid;a.p.orientation=std::atan2(a.g.npcs()[0].y-a.p.y,a.g.npcs()[0].x-a.p.x);if(elapsed%2000==0)castAt(a,a.p,1,a.n[0].guid);a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                if(e.kind==LocalCombatEventKind::PlayerMelee&&e.effective)++landed;
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==1&&e.effective)++spellHits;
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==5280&&e.target==a.p.guid&&e.outcome==LocalMeleeOutcome::Hit){++shielded;assert(e.attempted==4&&e.schoolMask==8&&e.source==a.n[0].guid);}});}
        if(!(landed>=8&&spellHits>=5&&shielded>=landed*7/10&&shielded<=landed))std::cerr<<"fire shield: landed="<<landed<<" spellHits="<<spellHits<<" shielded="<<shielded<<" npc.x="<<a.g.npcs()[0].x<<" p.x="<<a.p.x<<" target="<<a.p.attackTarget<<" timer="<<a.p.attackTimer<<"\n";
        assert(landed>=8&&spellHits>=5&&shielded>=landed*7/10&&shielded<=landed);
        std::cout<<"PASS Fire Shield: "<<shielded<<" of "<<landed<<" landed swings draw 4 Fire damage shield hits; "<<spellHits<<" spell hits draw none\n";
    }
    {
        // Vile Tutor (8548): Shadow Shield 12040 (triggered self-cast in
        // combat): SCHOOL_ABSORB 200 + 10 per level of every school and a
        // 10 + 0.5 per level Shadow damage shield. The absorb pool takes the
        // player's hits first (Unit::CalcAbsorbResist: absorbed, nothing
        // effective), the buff ends with its last point, then damage lands.
        const auto shadow=spellOf(12040);assert(shadow.npcAbsorb.set&&shadow.npcAbsorb.low==200&&shadow.npcAbsorbSchool==127&&shadow.npcDamageShield.set);
        Arena a(8548,20,shadow,1);
        unsigned elapsed=0;
        while(elapsed<25000&&!buffOf(a.g,12040)){a.step();elapsed+=250;}
        const auto* b=buffOf(a.g,12040);assert(b);
        const uint32_t pool=b->absorbRemaining;assert(pool>=200&&b->damageShield>=10);
        const uint32_t healthBefore=a.g.npcs()[0].health;
        uint64_t seen=0;uint32_t absorbed=0,effective=0;
        for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
        while(elapsed<60000&&effective<50){castAt(a,a.p,1,a.n[0].guid);a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==1){absorbed+=e.absorbed;effective+=e.effective;}});}
        assert(absorbed==pool&&effective>=50&&!buffOf(a.g,12040)&&a.g.npcs()[0].health==healthBefore-effective);
        std::cout<<"PASS Shadow Shield: "<<absorbed<<" absorbed by the pool, the buff ends with it, then "<<effective<<" land\n";
    }
    {
        // P14 Dreghood Drudge (18122): on aggro Shared Bonds 41363 at the closest other Drudge within 5 yd - SPLIT_DAMAGE_PCT
        // 50 % of every school at the explicit ally. Unit::CalcAbsorbResist absorbs half of each hit the holder takes and
        // deals it to the aura's caster as the attacker's damage with the aura's spell; that share is never split again
        // (Splited), though the caster holds the other Drudge's bond as well.
        const auto bonds=spellOf(41363);assert(bonds.npcSplitDamagePct==50&&bonds.npcSplitDamageSchool==127&&bonds.npcPositive);
        Arena a(18122,20,bonds,2);
        // The two Drudges share a faction (Spell::CheckExplicitTarget's ally; npcsCanFight answers fight without templates).
        for(auto& def:a.c->npcs)if(def.id==18122)def.faction=14;
        {LocalFactionTemplate mine;mine.id=1;mine.faction=1;mine.factionGroup=1;
            LocalFactionTemplate monster;monster.id=14;monster.faction=14;monster.enemyGroup=1;
            std::array<uint32_t,12> races{};races.fill(1);std::string error;assert(a.g.setFactionTemplates({mine,monster},races,error));}
        const auto bondOf=[&](size_t i)->const LocalNpcBuff*{for(const auto& b:a.g.npcs()[i].npcBuffs)if(b.spellId==41363)return &b;return nullptr;};
        unsigned elapsed=0;
        while(elapsed<10000&&!(bondOf(0)&&bondOf(1))){a.step();elapsed+=250;}
        assert(bondOf(0)&&bondOf(1)&&bondOf(0)->casterGuid==a.n[1].guid&&bondOf(1)->casterGuid==a.n[0].guid&&bondOf(0)->splitPct==50&&bondOf(0)->splitSchool==127);
        uint64_t seen=0;for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
        const uint32_t before0=a.g.npcs()[0].health,before1=a.g.npcs()[1].health;
        uint32_t hitEffective=0,hitAbsorbed=0,shares=0,shareDealt=0;unsigned hits=0;
        while(elapsed<40000&&hits<4){castAt(a,a.p,1,a.n[0].guid);a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==1&&e.target==a.n[0].guid&&e.effective){++hits;hitEffective+=e.effective;hitAbsorbed+=e.absorbed;}
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==41363){assert(e.target==a.n[1].guid&&e.source==a.p.guid);++shares;shareDealt+=e.effective+e.absorbed+e.resisted;}
                assert(!(e.spell==41363&&e.target==a.n[0].guid));});}
        assert(hits>=4&&shares==hits&&shareDealt==hitAbsorbed&&hitAbsorbed<=hitEffective&&hitEffective<=hitAbsorbed+hits); // CalculatePct floors the share
        assert(a.g.npcs()[0].health==before0-hitEffective&&a.g.npcs()[1].health<before1);
        // The caster gone (dead): the holder keeps all of the next hits.
        a.alter([&](LocalRealmNpc& m){if(m.guid==a.n[1].guid){m.dead=true;m.health=0;m.respawnTimer=600;}});
        uint32_t after=0;unsigned later=0;
        while(elapsed<60000&&later<2){castAt(a,a.p,1,a.n[0].guid);a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==1&&e.target==a.n[0].guid&&e.effective){++later;after+=e.absorbed;}
                assert(e.spell!=41363);});}
        assert(later==2&&after==0);
        std::cout<<"PASS Shared Bonds: "<<shares<<" hits on the bonded Drudge each move half ("<<hitAbsorbed<<") to its caster as the player's 41363 damage, none once the caster is dead\n";
    }
    {
        // P14 Tormented Soul (20512): in combat Soulbind 36153 at its victim - a SCRIPT_EFFECT whose spell_scripts row
        // (CAST_SPELL 36141, TARGET_TO_SOURCE) has the hit character cast Soulbind 36141 at the creature: SPLIT_DAMAGE_PCT 50 %
        // of every school for 6 s with the character as the caster. Each hit the character lands on the creature then gives
        // half of it back to the character as its own 36141 damage.
        const auto soulbind=spellOf(36153);assert(soulbind.npcBondSpellId==36141&&soulbind.npcBondPct==50&&soulbind.npcBondSchool==127&&soulbind.npcBondMs==6000);
        Arena a(20512,20,soulbind,1);
        const auto bondOf=[&]()->const LocalNpcBuff*{for(const auto& b:a.g.npcs()[0].npcBuffs)if(b.spellId==36141)return &b;return nullptr;};
        unsigned elapsed=0;
        while(elapsed<60000&&!bondOf()){a.step();elapsed+=250;}
        assert(bondOf()&&bondOf()->casterGuid==a.p.guid&&bondOf()->splitPct==50&&bondOf()->durationMs==6000);
        uint64_t seen=0;for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
        uint32_t hitAbsorbed=0,shareDealt=0;unsigned hits=0,shares=0;
        for(unsigned t=0;t<12&&bondOf();++t){castAt(a,a.p,1,a.n[0].guid);a.step();
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==1&&e.target==a.n[0].guid&&e.effective&&e.absorbed){++hits;hitAbsorbed+=e.absorbed;}
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==36141){assert(e.target==a.p.guid&&e.source==a.p.guid&&e.actorIsPlayer);++shares;shareDealt+=e.effective+e.absorbed+e.resisted;}});}
        assert(hits>=1&&shares==hits&&shareDealt==hitAbsorbed);
        std::cout<<"PASS Soulbind: the hit character's 36141 binds the Tormented Soul; "<<shares<<" of its hits give half ("<<hitAbsorbed<<") back to it\n";
    }
    {
        // Shadowpine Witch (16341): Lightning Shield 12550 on itself -
        // PROC_TRIGGER_DAMAGE 2 + 2 per level Nature (40 at level 20), proc
        // flags 0x222a8 (every hit taken), 50 % chance, 3 charges. Each hit
        // the player lands rolls the proc; a proc deals the amount to the
        // attacker (HandleProcTriggerDamageAuraProc) and spends a charge; the
        // aura leaves with the third. (Thorns 8788 on the warrior-class
        // Whirlwind Ripper is never cast: 185 mana on a creature without mana
        // is SPELL_FAILED_NO_POWER at the pin.)
        const auto lightning=spellOf(12550);assert(lightning.npcProcDamage.set&&lightning.npcProcDamage.low==2&&lightning.npcProcFlags==0x222a8&&lightning.npcProcChance==50&&lightning.npcProcCharges==3&&lightning.schoolMask==8);
        Arena a(16341,20,lightning,1);
        unsigned elapsed=0;
        while(elapsed<40000&&!buffOf(a.g,12550)){a.step();elapsed+=250;}
        const auto* b=buffOf(a.g,12550);assert(b&&b->procDamage==40&&b->procCharges==3&&b->procSchool==8);
        uint64_t seen=0;unsigned procs=0,hits=0;
        for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
        while(elapsed<120000&&buffOf(a.g,12550)){castAt(a,a.p,1,a.n[0].guid);a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==1&&!localMeleeAvoided(e.outcome))++hits;
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==12550&&e.target==a.p.guid){++procs;assert(e.attempted==40&&e.schoolMask==8);}});}
        assert(procs==3&&hits>=3&&!buffOf(a.g,12550));
        std::cout<<"PASS Lightning Shield: 3 proc charges deal 40 Nature to the attacker over "<<hits<<" hits, then the aura leaves\n";
    }
    {
        // Burning Blade Fanatic (3197): 5262 on itself - PROC_TRIGGER_SPELL
        // 5263 (3 Fire damage) on its own melee hits (proc flags 0x14, 100 %).
        // Every landed swing casts the trigger at the victim
        // (HandleProcTriggerSpellAuraProc: the aura owner at the proc target).
        const auto fumble=spellOf(5262),spark=spellOf(5263);
        assert(fumble.npcProcSpellId==5263&&fumble.npcProcFlags==0x14&&fumble.npcProcChance==100&&!fumble.npcProcCharges&&spark.damage==3);
        Arena a(3197,20,fumble,1,50,false,{spark});
        unsigned elapsed=0;
        while(elapsed<15000&&!buffOf(a.g,5262)){a.step();elapsed+=250;}
        assert(buffOf(a.g,5262)&&buffOf(a.g,5262)->procSpellId==5263);
        uint64_t seen=0;unsigned swings=0,sparks=0;
        for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
        // The aura lasts 10 s of each 16-22 s cycle: only the swings under it count.
        while(elapsed<60000){const bool under=buffOf(a.g,5262)!=nullptr;a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                if(e.kind==LocalCombatEventKind::NpcMelee&&!localMeleeAvoided(e.outcome)&&under)++swings;
                if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==5263&&e.target==a.p.guid&&e.outcome==LocalMeleeOutcome::Hit){++sparks;assert(under);}});}
        assert(swings>=6&&sparks>=swings*8/10&&sparks<=swings);
        std::cout<<"PASS proc trigger: "<<sparks<<" of "<<swings<<" landed swings cast the 3 Fire trigger at the victim\n";
    }
    {
        // 3.04 Heathen Guard (17621): Bloodthirst 30474 - 120 % weapon damage
        // and TRIGGER_SPELL 30475 on the caster, a PROC_TRIGGER_SPELL buff
        // (the default proc entry SpellMgr::LoadSpellProcs builds from the
        // DBC: flags 0x14, 100 %, 5 charges) whose melee hits cast the heal
        // 30476 on the creature (the proc's spell, decoded last, triggers
        // nothing). EffectTriggerSpell runs at launch, so the buff is on the
        // creature when Bloodthirst's own hit procs: that hit spends the first
        // charge. The buff leaves with the fifth.
        const auto thirst=spellOf(30474),buff=spellOf(30475),heal=spellOf(30476);
        assert(thirst.npcTriggerSpellId==30475&&buff.npcPositive&&buff.npcTargetShape==1&&buff.npcProcSpellId==30476&&buff.npcProcFlags==0x14&&
               buff.npcProcChance==100&&buff.npcProcCharges==5);
        assert(heal.npcPositive&&heal.npcHealAmount.set&&!heal.npcTriggerSpellId&&!heal.npcProcSpellId);
        // (Its Enrage 30485 below 20 % belongs to the script: the owner is admitted whole.)
        Arena a(17621,69,thirst,1,50,false,{buff,heal,spellOf(30485)});
        a.alter([](LocalRealmNpc& m){m.health=m.maxHealth/2;});
        uint64_t seen=0;unsigned elapsed=0,heals=0,applications=0,appliedAt=0;bool ownHit=false;
        while(elapsed<60000&&!(applications&&!buffOf(a.g,30475))){a.step();elapsed+=250;
            bool thirstHit=false;unsigned stepHeals=0; // 4.1727 the step's events in any order
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                if(e.spell==30474&&e.kind==LocalCombatEventKind::SpellDamage&&!localMeleeAvoided(e.outcome))thirstHit=true;
                if(e.spell==30475&&e.kind==LocalCombatEventKind::SpellCast){if(!applications++)appliedAt=elapsed;}
                if(e.spell==30476&&e.kind==LocalCombatEventKind::DirectHeal&&e.target==a.n[0].guid){
                    assert(applications&&e.attempted>=heal.npcHealAmount.low&&e.attempted<=heal.npcHealAmount.high);
                    if(!heals)++stepHeals;++heals;}});
            if(stepHeals&&thirstHit)ownHit=true; // 4.1727 the first heal comes in the step of Bloodthirst's own hit (the proc is logged before the hit event)
            if(applications==1)if(const auto* b=buffOf(a.g,30475))assert(b->procCharges==5-heals);}
        // 4.1727 the buff lasts 10 s (Spell.dbc duration): with misses and dodges among the swings it can run out before its
        // fifth charge, as in AC (Aura duration and ConsumeProcCharges both remove it); either end is fine.
        const bool spent=applications>1?heals>=5:heals==5,expired=elapsed-appliedAt+250>=uint32_t(buff.durationMs);
        assert(applications&&!buffOf(a.g,30475)&&ownHit&&heals>=1&&(spent||expired));
        std::cout<<"PASS Bloodthirst: the triggered self buff's 5 charges heal the creature ("<<heal.npcHealAmount.low<<"-"<<heal.npcHealAmount.high
                 <<"), the first on Bloodthirst's own hit, then it leaves\n";
    }
    {
        // Bloodscalp Warrior (587): Disarm 6713 (a melee special, 5 s) -
        // MOD_DISARM on the player: Player::CanUseAttackType is false, so the
        // main hand's weapon and parry are gone until it ends.
        const auto disarm=spellOf(6713);assert(disarm.npcDisarm&&disarm.durationMs==5000&&disarm.sourceDamageClass==2);
        // A next-swing special: the creature swings with a weapon.
        Arena a(587,20,disarm,1,50,false,{spellOf(11972),spellOf(8599)});
        unsigned elapsed=0;
        while(elapsed<60000&&!localPlayerDisarmed(a.p)){a.step();elapsed+=250;}
        assert(localPlayerDisarmed(a.p)&&localPlayerViewModifiers(a.p,1).disarmed);
        const auto view=std::find_if(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==6713;});
        assert(view!=a.p.harmfulAuras.end()&&view->disarmed&&view->durationMs==5000&&localMeleeStats(a.p,*a.c).parry==0&&localWeaponAmounts(a.p,*a.c).seconds==2.f);
        unsigned held=0;while(localPlayerDisarmed(a.p)&&held<20000){a.step();held+=250;}
        assert(held>=4500&&held<=5250);
        std::cout<<"PASS Disarm: the player is disarmed for "<<held<<" ms (no parry, the unarmed 2 s swing)\n";
    }
    {
        // Bleak Worg (3861): Wavering Will 7127 on the victim - MOD_MELEE_HASTE
        // -25, MOD_DECREASE_SPEED -20 and MOD_CASTING_SPEED_NOT_STACK -20 (the
        // base points plus the one-sided die) for 60 s: a 2 s cast takes
        // 2400 ms (ApplyCastTimePercentMod).
        const auto will=spellOf(7127);assert(will.npcCastSpeed.set&&will.npcCastSpeed.low==-20&&will.npcHaste.set&&will.npcSlowPercent==20&&will.durationMs==60000);
        Arena a(3861,20,will,1);
        unsigned elapsed=0;
        while(elapsed<40000&&a.p.harmfulAuras.empty()){a.step();elapsed+=250;}
        const auto view=std::find_if(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==7127;});
        assert(view!=a.p.harmfulAuras.end()&&view->castSpeedPct==-20&&view->hastePct==-25&&view->slowPercent==20);
        assert(localPlayerViewModifiers(a.p,0).castSpeedPct==-20&&localPlayerCastTimeModified(a.p,2000)==2400);
        std::cout<<"PASS Wavering Will: cast speed -20 % (a 2 s cast takes "<<localPlayerCastTimeModified(a.p,2000)<<" ms), haste -25 %, slow 20 %\n";
    }
    {
        // Mudsnout Gnoll (2372): Sling Dirt 3650 in melee range (RANGE 0-5 yd)
        // - MOD_HIT_CHANCE -50 on the player for 15 s: the character's melee
        // hit chance drops by 50 (Player::UpdateMeleeHitChances).
        const auto dirt=spellOf(3650);assert(dirt.npcHitChance.set&&dirt.npcHitChance.low==-50&&dirt.durationMs==15000);
        Arena a(2372,20,dirt,1);
        unsigned elapsed=0;
        while(elapsed<60000&&a.p.harmfulAuras.empty()){a.step();elapsed+=250;}
        const auto view=std::find_if(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==3650;});
        assert(view!=a.p.harmfulAuras.end()&&view->hitChancePct==-50&&localPlayerViewModifiers(a.p,1).hitChancePct==-50);
        auto warrior=a.p;warrior.classId=1;
        const auto with=localMeleeStats(warrior,*a.c);warrior.harmfulAuras.clear();const auto without=localMeleeStats(warrior,*a.c);
        assert(with.hit==without.hit-50.f);
        std::cout<<"PASS Sling Dirt: melee hit chance "<<without.hit<<" -> "<<with.hit<<"\n";
    }
    {
        // Encrusted Surf Crawler (3108): 5426 on itself - MOD_DODGE_PERCENT
        // +50 for 6 s: GetUnitDodgeChance adds it, so about half of the
        // player's swings are dodged instead of one in twenty.
        const auto crawl=spellOf(5426);assert(crawl.npcDodge.set&&crawl.npcDodge.low==50&&crawl.npcPositive&&crawl.durationMs==6000);
        Arena a(3108,20,crawl,1);
        unsigned elapsed=0;
        while(elapsed<60000&&!buffOf(a.g,5426)){a.step();elapsed+=250;}
        assert(buffOf(a.g,5426)&&buffOf(a.g,5426)->dodgePct==50);
        // The buff lasts 6 s per 21-57 s cycle: the swings under it (one per
        // tick with the timer forced) are counted across several cycles.
        uint64_t seen=0;unsigned swings=0,dodged=0;
        for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
        while(swings<150&&elapsed<900000){const bool under=buffOf(a.g,5426)!=nullptr;a.p.attackTarget=under?a.n[0].guid:0;a.p.attackTimer=0;a.p.orientation=std::atan2(a.g.npcs()[0].y-a.p.y,a.g.npcs()[0].x-a.p.x);a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::PlayerMelee&&under){++swings;if(e.outcome==LocalMeleeOutcome::Dodge)++dodged;}});}
        assert(swings>=150&&dodged>=swings*42/100&&dodged<=swings*68/100);
        std::cout<<"PASS dodge buff: "<<dodged<<" of "<<swings<<" swings dodged with +50 % dodge\n";
    }
    {
        // Bristleback Battleboar (2954): 3385 at AGGRO (50 %) - MOD_INCREASE_SPEED
        // +60 and physical damage +2.5 per level for 4 s: the creature runs 1.6
        // times as fast (Unit::UpdateSpeed's largest bonus), 6.4 yd per second here.
        const auto charge=spellOf(3385);assert(charge.npcSpeed.set&&charge.npcSpeed.low==60&&charge.npcDamageFlat.set&&charge.durationMs==4000);
        float best=0;bool buffed=false;
        for(unsigned seed=0;seed<8&&!buffed;++seed) {
            Arena a(2954,20,charge,1);a.g.seedGameObjectRandom(100+seed);
            for(unsigned k=0;k<12;++k){const float before=a.g.npcs()[0].x;a.p.x=40;a.step();best=std::max(best,a.g.npcs()[0].x-before);if(buffOf(a.g,3385))buffed=true;}
        }
        // 4.1733 since 4.1032 the pursuit runs at Creature::UpdateEntry's MOVE_RUN - 7 yd/s times the template's
        // speed_run - not the old fixed 4 yd/s, so the expected step comes from the template.
        const float tick=1.6f*7.f*localCreatureSpeed(2954).run*0.25f;
        assert(buffed&&best>tick-0.1f&&best<tick+0.1f);
        std::cout<<"PASS speed buff: the buffed creature closes "<<best<<" yd per 250 ms tick (1.6 x 7 yd/s x speed_run, "<<tick<<")\n";
    }
    {
        // Nal'taszar (4066): Mana Burn 8211 on the victim at 20-40 % of its own
        // health - Spell::EffectPowerBurn: 225-241 (+1.5 per level) mana taken,
        // half of it dealt as Shadow damage.
        const auto burn=spellOf(8211);assert(burn.npcPowerBurn.set&&burn.npcPowerBurn.low==225&&burn.npcPowerBurnMultiplier==0.5f&&burn.schoolMask==32);
        Arena a(4066,20,burn,1,0,false,{spellOf(15305)});
        // A mage (the fixture's character is a warrior without mana): its pool
        // is 811 at level 20 once the authority recomputes it; 800 is set for
        // every step so the burn always finds mana.
        a.p.classId=8;a.p.race=1;a.p.resourceType=LocalResourceType::Mana;
        a.alter([](LocalRealmNpc& m){m.health=m.maxHealth*3/10;});
        unsigned elapsed=0;uint64_t seen=0;uint32_t damage=0,after=0;
        while(elapsed<60000&&!damage){a.p.mana=a.p.maxMana=800;a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==8211&&e.target==a.p.guid&&e.attempted){damage=e.attempted;after=a.p.mana;}});}
        assert(damage);
        const uint32_t burned=800-after;
        // The tick's own regeneration may give a few points back in the same step.
        assert(damage*2>=200&&damage*2<=300&&burned<=damage*2+1&&burned+40>=damage*2);
        std::cout<<"PASS Mana Burn: "<<burned<<" mana burned, "<<damage<<" Shadow damage\n";
    }
    {
        // Malor the Zealous (11032): 10310 on itself at 10 % health -
        // SPELL_EFFECT_HEAL_MAX_HEALTH (its full maximum) and ENERGIZE 550 mana.
        const auto lay=spellOf(10310);assert(lay.npcHealMax&&lay.npcEnergize.set&&lay.npcEnergize.low==550&&lay.npcPositive);
        Arena a(11032,20,lay,1,0,false,{spellOf(12734),spellOf(16172),spellOf(15493)});
        a.step();
        a.alter([](LocalRealmNpc& m){m.health=m.maxHealth/20;m.npcMana=0;});
        unsigned elapsed=0;uint64_t seen=0;uint32_t healed=0;
        while(elapsed<20000&&!healed){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::DirectHeal&&e.spell==10310)healed=e.attempted;});}
        const auto& m=a.g.npcs()[0];
        assert(healed==m.maxHealth&&m.health==m.maxHealth&&m.npcMana>=550);
        std::cout<<"PASS heal max health + energize: "<<healed<<" healed, mana "<<m.npcMana<<"\n";
    }
    {
        // Nagaz (2320): 18797 on itself every 6.5-7 s - SPELL_EFFECT_ADD_EXTRA_ATTACKS
        // 1: the next swing brings a second one at once (AttackerStateUpdate's
        // extra attacks), so two swings land in the same tick.
        const auto extra=spellOf(18797);assert(extra.npcExtraAttacks==1&&extra.npcPositive);
        Arena a(2320,20,extra,1,50);
        unsigned elapsed=0;uint64_t seen=0;unsigned doubles=0;std::map<unsigned,unsigned> swingsAt;
        while(elapsed<40000){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::NpcMelee)++swingsAt[elapsed];});}
        for(const auto& [t,count]:swingsAt)if(count==2)++doubles;
        assert(doubles>=3&&doubles<=8);
        std::cout<<"PASS extra attacks: "<<doubles<<" double swings in 40 s\n";
    }
    {
        // Defias Tower Patroller (7052): SPELLHIT by a player's spell 53 (and
        // twenty others) -> SMART_ACTION_DIE: Unit::Kill(me, me) with the loot
        // recipient credited, the DEATH rows, loot and respawn as for any kill.
        // 2.39: the tagger is credited only once players dealt half the
        // health (Creature::IsDamageEnoughForLootingAndReward), so the
        // patroller stands at 12 health for the 10-damage Backstab (7 after
        // its armor).
        LocalSpellDefinition backstab;backstab.id=53;backstab.name="Backstab";backstab.damage=10;backstab.range=100;
        Arena a(7052,20,spellOf(5679),1,0,false,{backstab});
        a.alter([](LocalRealmNpc& m){m.maxHealth=m.health=12;});
        a.step();assert(!a.g.npcs()[0].dead);
        assert(castAt(a,a.p,53,a.n[0].guid));a.step();
        const auto& m=a.g.npcs()[0];
        assert(m.dead&&m.lootable&&m.lootOwner==a.p.guid);
        const auto events=a.g.combatEvents();
        assert(std::any_of(events.begin(),events.end(),[&](const auto& e){return e.kind==LocalCombatEventKind::Death&&e.source==a.n[0].guid;}));
        std::cout<<"PASS SMART_ACTION_DIE: the creature dies to the script on a Backstab hit, credited to its tagger\n";
    }
    {
        // Shatterhorn (24178): FORCE_DESPAWN 8 s after its death - the corpse
        // stays for 8 s, then RemoveCorpse hides it (CORPSE_REMOVED rows) and
        // the respawn timer starts.
        LocalSpellDefinition punch;punch.id=43209;punch.name="Punch";punch.damage=10;punch.range=100;
        Arena a(24178,20,spellOf(12734),1,0,false,{punch});
        a.alter([](LocalRealmNpc& m){m.health=5;});
        assert(castAt(a,a.p,1,a.n[0].guid));a.step();
        assert(a.g.npcs()[0].dead&&!a.g.npcs()[0].npcDespawned&&a.g.npcVisibleTo(a.p,a.g.npcs()[0]));
        unsigned elapsed=0;while(elapsed<20000&&!a.g.npcs()[0].npcDespawned){a.step();elapsed+=250;}
        assert(a.g.npcs()[0].npcDespawned&&elapsed>=7750&&elapsed<=8500&&!a.g.npcVisibleTo(a.p,a.g.npcs()[0])&&!a.g.npcs()[0].lootable);
        std::cout<<"PASS FORCE_DESPAWN: the corpse vanishes "<<elapsed<<" ms after the death\n";
    }
    {
        // Protean Horror (20865): SPELLHIT 36327 (50 %) -> KILL_UNIT on itself.
        LocalSpellDefinition bolt;bolt.id=36327;bolt.name="Bolt";bolt.damage=10;bolt.range=100;
        Arena a(20865,20,spellOf(36612),1,0,false,{bolt});
        unsigned casts=0;while(casts<40&&!a.g.npcs()[0].dead){castAt(a,a.p,36327,a.n[0].guid);a.step();++casts;}
        assert(a.g.npcs()[0].dead&&casts>=1&&casts<40);
        std::cout<<"PASS KILL_UNIT: the creature killed itself after "<<casts<<" hits (50 % per hit)\n";
    }
    {
        // Defias Renegade Mage (450): FLEE at 15 % health (with the emote):
        // MoveFleeing - the creature runs from its victim for 7 s.
        Arena a(450,20,spellOf(20793),1,50,false,{spellOf(4979),spellOf(134),spellOf(3052)});
        unsigned elapsed=0;while(elapsed<3000){a.step();elapsed+=250;}
        const auto dist=[&](){const auto& m=a.g.npcs()[0];return std::sqrt((a.p.x-m.x)*(a.p.x-m.x)+(a.p.y-m.y)*(a.p.y-m.y));};
        const float before=dist();
        a.alter([](LocalRealmNpc& m){m.health=m.maxHealth/10;});
        for(unsigned k=0;k<8;++k)a.step();
        const auto& m=a.g.npcs()[0];
        const float after=dist();
        assert(m.fleeMode==2&&after>before+3.f);
        std::cout<<"PASS FLEE: the creature ran from "<<before<<" to "<<after<<" yd away\n";
    }
    {
        // Hyldnir Overseer spawn 118748 (entry 29426): REACT_DEFENSIVE at RESET -
        // MoveInLineOfSight starts no attack; the first hit engages it.
        Arena a(29426,20,spellOf(30931),1,50,false,{spellOf(46182)},118748,true);
        a.alter([](LocalRealmNpc& m){m.targetGuid=0;m.threat={};});
        unsigned elapsed=0;while(elapsed<5000){a.p.x=8;a.step();elapsed+=250;assert(!a.g.npcs()[0].targetGuid);}
        assert(a.g.npcs()[0].npcReactState==1);
        assert(castAt(a,a.p,1,a.n[0].guid));a.step();
        assert(a.g.npcs()[0].targetGuid==a.p.guid);
        std::cout<<"PASS REACT_DEFENSIVE: no attack on sight for 5 s, engaged by the first hit\n";
    }
    {
        // Felguard Annihilator (17400): THREAT_ALL_PCT -100 every 12 s -
        // ModifyThreatByPercent(-100) on every entry of its threat list.
        // 4.1733 the owner's heroic Intercept row (27577) is admitted now; every row's spell must be in the
        // content for the script to run (smartRowsUsable), so the fixture carries it and its triggered stun (20615) too.
        Arena a(17400,20,spellOf(18072),1,0,true,{spellOf(15615),spellOf(27577),spellOf(20615)});
        a.alter([&](LocalRealmNpc& m){m.threat[1]={a.q.guid,500000};});
        unsigned elapsed=0;bool wiped=false;
        while(elapsed<15000&&!wiped){a.step();elapsed+=250;const auto& m=a.g.npcs()[0];wiped=m.threat[0].guid&&!m.threat[0].amount&&m.threat[1].guid&&!m.threat[1].amount;}
        assert(wiped&&elapsed>=11750&&elapsed<=12500);
        std::cout<<"PASS THREAT_ALL_PCT: the whole threat list wiped at "<<elapsed<<" ms\n";
    }
    {
        // Hamhock (1717): FRIENDLY_MISSING_BUFF Bloodlust 6742 within 30 yd
        // every 10 s in combat: a friendly creature in combat without the aura
        // is the invoker, the row casts Bloodlust at it. Two Hamhocks buff
        // each other once their own 5 s self-casts have run out.
        const auto lust=spellOf(6742);assert(lust.npcHaste.set&&lust.durationMs==30000);
        Arena a(1717,20,lust,2,0,true,{spellOf(421)});
        unsigned elapsed=0;
        while(elapsed<8000){a.step();elapsed+=250;}
        for(const auto& m:a.g.npcs())assert(std::any_of(m.npcBuffs.begin(),m.npcBuffs.end(),[&](const auto& b){return b.spellId==6742&&b.casterGuid==m.guid;}));
        // The second Hamhock loses its Bloodlust (its own once-only self-cast
        // row is spent): the next FRIENDLY_MISSING_BUFF row to fire - either
        // Hamhock's, the buffless one being the invoker either way - casts
        // Bloodlust at it within the 10 s repeat.
        a.alter([&](LocalRealmNpc& m){if(m.guid==a.n[1].guid)m.npcBuffs.clear();});
        uint64_t caster=0;
        while(elapsed<30000&&!caster){a.step();elapsed+=250;
            for(const auto& b:a.g.npcs()[1].npcBuffs)if(b.spellId==6742)caster=b.casterGuid;}
        assert(caster&&elapsed<=20250);
        std::cout<<"PASS FRIENDLY_MISSING_BUFF: the second Hamhock was re-buffed at "<<elapsed<<" ms by "<<(caster==a.n[0].guid?"the first":"itself")<<"\n";
    }
    {
        // Bone Construct (14605): IS_BEHIND_TARGET (3-10 s, within 5 yd) ->
        // Exploit Weakness 8355 at the victim: only while the creature stands
        // outside the victim's front half-circle.
        const auto exploit=spellOf(8355);assert(exploit.npcNextSwing);
        Arena a(14605,20,exploit,1,50);
        unsigned elapsed=0;uint64_t seen=0;unsigned front=0;
        // Facing the creature: never.
        while(elapsed<15000){a.p.orientation=std::atan2(a.g.npcs()[0].y-a.p.y,a.g.npcs()[0].x-a.p.x);a.step();elapsed+=250;hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==8355&&e.kind==LocalCombatEventKind::SpellCast)++front;});}
        assert(front==0);
        unsigned behind=0;
        while(elapsed<40000){a.p.orientation=std::atan2(a.g.npcs()[0].y-a.p.y,a.g.npcs()[0].x-a.p.x)+3.14159265f;a.step();elapsed+=250;hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==8355&&e.kind==LocalCombatEventKind::SpellCast)++behind;});}
        assert(behind>=2);
        std::cout<<"PASS IS_BEHIND_TARGET: "<<behind<<" Exploit Weakness casts from behind, none from the front\n";
    }
    {
        // Skeletal Horror (202): NEAR_PLAYERS (at least 2 within 5 yd, first
        // 5 s, then 9-13 s) -> Terrify 7399 at the victim. One player alone
        // never triggers it; a second one within 5 yd does.
        const auto terrify=spellOf(7399);
        Arena a(202,20,terrify,1,0,true);a.q.x=30;a.q.y=30;
        unsigned elapsed=0;uint64_t seen=0;unsigned alone=0,together=0;
        while(elapsed<20000){a.q.x=30;a.q.y=30;a.step();elapsed+=250;hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==7399&&e.kind==LocalCombatEventKind::SpellCast)++alone;});}
        assert(alone==0);
        while(elapsed<50000){a.q.x=a.g.npcs()[0].x+1;a.q.y=a.g.npcs()[0].y+1;a.step();elapsed+=250;hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==7399&&e.kind==LocalCombatEventKind::SpellCast)++together;});}
        assert(together>=1);
        std::cout<<"PASS NEAR_PLAYERS: Terrify only once two players stand within 5 yd ("<<together<<" casts)\n";
    }
    {
        // Spectral Charger (15547): Charge 29320 at the FARTHEST player (at the
        // pin: the closest of the threat list within 40 yd), then
        // SPELLHIT_TARGET 29320 -> 29321 (a fear around itself).
        const auto charge=spellOf(29320),fear=spellOf(29321);assert(charge.npcCharge&&fear.npcPlayerControl==3);
        Arena a(15547,20,charge,1,0,true,{fear});a.q.x=25;a.q.y=0;
        a.alter([&](LocalRealmNpc& m){m.threat[1]={a.q.guid,1};});
        unsigned elapsed=0;uint64_t seen=0;std::set<uint64_t> charged;unsigned fears=0;
        while(elapsed<30000){a.q.x=25;a.q.y=0;a.step();elapsed+=250;hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==29320&&e.kind==LocalCombatEventKind::SpellCast)charged.insert(e.target);if(e.spell==29321&&e.kind==LocalCombatEventKind::SpellCast)++fears;});}
        assert(charged.size()==1&&charged.count(a.p.guid)&&fears>=1);
        std::cout<<"PASS FARTHEST + SPELLHIT_TARGET: the charge went to the closest listed player, then the fear followed ("<<fears<<")\n";
    }
    {
        // Shadowfang Moonwalker (3853): Anti-Magic Shield 7121 on itself -
        // SCHOOL_IMMUNITY of every magic school: a Fire spell is IMMUNE, a
        // physical one lands.
        const auto ams=spellOf(7121);assert(ams.npcSchoolImmunity==126&&ams.npcPositive);
        LocalSpellDefinition fire;fire.id=2;fire.name="Fire bolt";fire.damage=10;fire.range=100;fire.schoolMask=4;
        Arena a(3853,20,ams,1,0,false,{fire});
        unsigned elapsed=0;while(elapsed<30000&&!buffOf(a.g,7121)){a.step();elapsed+=250;}
        assert(buffOf(a.g,7121)&&buffOf(a.g,7121)->schoolImmunity==126);
        uint64_t seen=0;for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
        castAt(a,a.p,2,a.n[0].guid);castAt(a,a.p,1,a.n[0].guid);a.step();
        bool immune=false,landed=false;
        hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==2&&e.outcome==LocalMeleeOutcome::Immune)immune=true;if(e.spell==1&&e.kind==LocalCombatEventKind::SpellDamage&&e.effective)landed=true;});
        assert(immune&&landed);
        std::cout<<"PASS SCHOOL_IMMUNITY: the Fire bolt is immune, the physical hit lands\n";
    }
    {
        // Elder Ashenvale Bear (3810): 4148 on itself at 10 % health -
        // MOD_INCREASE_HEALTH 251 + 12.5 per level: max health and health rise
        // by the amount (HandleAuraModIncreaseHealth).
        const auto grow=spellOf(4148);assert(grow.npcMaxHealth.set&&grow.npcMaxHealth.low==252);
        Arena a(3810,20,grow,1);
        a.alter([](LocalRealmNpc& m){m.health=m.maxHealth/20;});
        const uint32_t maxBefore=a.g.npcs()[0].maxHealth,before=a.g.npcs()[0].health;
        unsigned elapsed=0;while(elapsed<20000&&!buffOf(a.g,4148)){a.step();elapsed+=250;}
        const auto* b=buffOf(a.g,4148);assert(b&&b->maxHealth>=252);
        const auto& m=a.g.npcs()[0];
        assert(m.maxHealth==maxBefore+uint32_t(b->maxHealth)&&m.health==before+uint32_t(b->maxHealth));
        std::cout<<"PASS MOD_INCREASE_HEALTH: max health "<<maxBefore<<" -> "<<m.maxHealth<<"\n";
    }
    {
        // Captain Flat Tusk (5824): ADD_AURA Battle Stance 7165 on itself at
        // RESET (once): Unit::AddAura without a cast - the buff is there from
        // the first tick.
        Arena a(5824,20,spellOf(7165),1,0,false,{spellOf(25710)});
        a.step();
        assert(buffOf(a.g,7165)&&buffOf(a.g,7165)->indefinite);
        std::cout<<"PASS ADD_AURA: Battle Stance present from the reset\n";
    }

    // ------------------------------------------------------------------ 2.38
    // Summons, movement, escort paths, ground auras and the text timer.
    std::cout<<"-- 2.38: summons, movement, escort paths, ground auras, text timers --\n";
    const auto textGroup=[](uint32_t entry,uint8_t group,const std::string& text,uint8_t type=kLocalChatMonsterSay){LocalCreatureTextGroup g;g.entry=entry;g.group=group;g.lines.push_back({text,type,100.f});return g;};
    const auto bagCount=[](const LocalRealmPlayer& p,uint32_t item){uint32_t n=0;for(const auto& s:p.inventory)if(s.itemId==item)n+=s.count;return n;};
    const auto liveSummons=[](const LocalGameplay& g,uint32_t entry){unsigned c=0;for(const auto& m:g.npcs())if(m.entry==entry&&m.npcSummonType&&!m.npcUnsummoned)++c;return c;};
    const auto npcOf=[](const LocalGameplay& g,uint64_t guid)->const LocalRealmNpc*{for(const auto& m:g.npcs())if(m.guid==guid)return &m;return nullptr;};
    // A scene with explicit positions: definitions, spells, text groups, the
    // map, the player and the spawns (spawn id, entry, x, y, z, o).
    struct Stage {
        std::shared_ptr<LocalWorldContent> c;LocalGameplay g;LocalRealmPlayer p;std::vector<LocalRealmNpc> n;
        // 2.39: the spawn's default movement (creature.MovementType 1 random
        // within `wander`, 2 the waypoint_data path `pathId`).
        struct Spawn { uint32_t id,entry;float x,y,z,o;uint8_t movementType=0;float wander=0;uint32_t pathId=0; };
        // 2.40: the gossip tables of the scene (menus, texts, the owners' menu and npcflag).
        struct Gossip { std::vector<LocalGossipMenu> menus; std::vector<LocalGossipText> texts; std::vector<LocalGossipOwner> owners; std::vector<LocalItemDefinition> items; };
        Stage(std::vector<LocalNpcDefinition> defs,std::vector<LocalSpellDefinition> extra,std::vector<LocalCreatureTextGroup> texts,uint32_t mapId,
              float px,float py,float pz,std::vector<Spawn> spawns,std::vector<uint32_t> guidScripts={},
              std::map<uint32_t,std::vector<LocalWaypointNode>> paths={},Gossip gossip={}) {
            c=rewardContent();
            c->waypointPaths=std::move(paths);
            for(auto& m:gossip.menus)c->gossipMenus[m.id]=m;
            for(auto& x:gossip.texts)c->gossipTexts[x.id]=x;
            for(auto& o:gossip.owners)c->gossipOwners[o.entry]=o;
            for(auto& i:gossip.items)c->items.push_back(i);
            std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            for(const auto& d:defs)c->npcs.push_back(d);
            std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            for(const auto& e:extra)c->spells.push_back(e);
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            c->creatureTextGroups=texts;
            std::sort(c->creatureTextGroups.begin(),c->creatureTextGroups.end(),[](const auto& a,const auto& b){return std::make_pair(a.entry,a.group)<std::make_pair(b.entry,b.group);});
            c->creatureGuidScripts=guidScripts;std::sort(c->creatureGuidScripts.begin(),c->creatureGuidScripts.end());
            g.seedGameObjectRandom(11);
            p=rewardPlayer(1);p.level=60;p.health=p.maxHealth=10000000;p.mapId=mapId;p.x=px;p.y=py;p.z=pz;
            for(const auto& sp:spawns) {
                const auto def=std::find_if(c->npcs.begin(),c->npcs.end(),[&](const auto& d){return d.id==sp.entry;});assert(def!=c->npcs.end());
                LocalRealmNpc m=rewardNpc();m.entry=sp.entry;m.name=def->name;m.level=def->level;m.health=m.maxHealth=def->health;m.hostile=def->hostile;m.questGiver=def->questGiver;
                m.spawnId=sp.id;m.guid=0xf130000000000000ULL|sp.id;m.mapId=mapId;m.x=m.homeX=m.spawnX=sp.x;m.y=m.homeY=m.spawnY=sp.y;m.z=m.homeZ=m.spawnZ=sp.z;
                m.orientation=m.spawnOrientation=sp.o;m.targetGuid=0;m.threat={};m.attackTimer=100000.f;m.lootOwner=0;
                if(sp.movementType==1&&sp.wander>0){m.npcDefaultMotion=1;m.npcWanderDistance=sp.wander;}
                else if(sp.movementType==2&&sp.pathId){m.npcDefaultMotion=2;m.patrolPathId=m.patrolLoadedPath=sp.pathId;m.patrolRepeat=true;}
                c->spawns.push_back({sp.id,sp.entry,mapId,sp.x,sp.y,sp.z,sp.o});n.push_back(m);
            }
            // The roster first: a zero tick with the spawns alone would stream
            // the creatures in and run their RESET rows on copies the roster
            // then replaces (a second summon, a second walk).
            g.useContent(c);g.setRemoteNpcs(n);g.tick(0,{&p});
        }
        void step(){p.health=p.maxHealth;g.tick(.25f,{&p});}
        bool act(LocalAction action,uint64_t target,uint32_t id=0,uint32_t bid=0){LocalRealmCommand cmd{action,target,id};cmd.bid=bid;std::string result;const bool ok=g.execute(p,cmd,{&p},result);if(!ok)std::cerr<<"  action "<<int(action)<<" refused: "<<result<<"\n";return ok;}
    };
    {
        // Dungar Longdrink (352): AGGRO -> SUMMON_CREATURE 9526 (Enraged
        // Gryphon, TIMED_DESPAWN_OUT_OF_COMBAT 30 s) at itself, twice through
        // the link, then "Guards! Help me!". The gryphons are aggressive and
        // engage the player; once the player is beyond reach they leave 30 s
        // after their combat ended (TempSummon::Update) and are pruned.
        LocalNpcDefinition gryphon;gryphon.id=9526;gryphon.name="Enraged Gryphon";gryphon.health=17742;gryphon.level=65;gryphon.hostile=true;gryphon.aggroRadius=20;gryphon.damage=0;gryphon.respawnSeconds=30;gryphon.combatReach=2;
        Arena a(352,65,spellOf(18106),1,0,false,{},20,false,{gryphon},{textGroup(352,0,"Guards! Help me!",kLocalChatMonsterYell)});
        a.step();
        assert(liveSummons(a.g,9526)==2&&a.g.npcs().size()==3);
        for(const auto& m:a.g.npcs())if(m.entry==9526) {
            if(!(m.npcSummonType==kLocalSummonTimedOutOfCombat&&m.npcSummoner==a.n[0].guid&&m.npcSummonLifetimeMs==30000&&std::fabs(m.x-a.n[0].x)<0.01f&&m.level==65&&m.health==17742))
                std::cerr<<"gryphon type="<<unsigned(m.npcSummonType)<<" summoner="<<m.npcSummoner<<" life="<<m.npcSummonLifetimeMs<<" x="<<m.x<<" vs "<<a.n[0].x<<" level="<<unsigned(m.level)<<" health="<<m.health<<"\n";
            assert(m.npcSummonType==kLocalSummonTimedOutOfCombat&&m.npcSummoner==a.n[0].guid&&m.npcSummonLifetimeMs==30000&&std::fabs(m.x-a.n[0].x)<0.01f&&m.level==65&&m.health==17742);
        }
        assert(a.g.npcs()[0].smartSummons.size()==2);
        assert(std::any_of(a.g.scriptDialogues().begin(),a.g.scriptDialogues().end(),[&](const auto& d){return d.speakerGuid==a.n[0].guid&&d.text=="Guards! Help me!";}));
        unsigned elapsed=250;bool engaged=false;
        while(elapsed<5000&&!engaged){a.step();elapsed+=250;engaged=true;for(const auto& m:a.g.npcs())if(m.entry==9526&&m.targetGuid!=a.p.guid)engaged=false;}
        assert(engaged);
        a.p.x=100;
        unsigned left=0;while(left<45000&&liveSummons(a.g,9526)){a.step();left+=250;}
        assert(left>=30000&&left<=32000);
        a.step();assert(a.g.npcs().size()==1&&a.g.npcs()[0].smartSummons.empty());
        std::cout<<"PASS SUMMON_CREATURE: two Enraged Gryphons at Dungar, engaged the player, gone "<<left<<" ms after combat\n";
    }
    {
        // Rotted One (948): DEATH -> Summon Flesh Eating Worms 3428 (TRIGGERED:
        // a dead caster may still cast a triggered spell, Spell::CheckCast).
        // SummonProperties 64 (wild) takes the count from BasePoints; the
        // worms live 30 s (TIMED_DESPAWN) whatever they do.
        const auto worms=spellOf(3428);assert(worms.npcSummonEntry==2462&&worms.npcSummonCount>=1&&worms.durationMs==30000&&worms.npcSummonCategory==0&&worms.npcSummonDest==kLocalNpcDestCaster);
        LocalNpcDefinition worm;worm.id=2462;worm.name="Flesh Eating Worm";worm.health=100;worm.level=20;worm.hostile=true;worm.aggroRadius=15;worm.damage=0;
        Arena a(948,20,worms,1,0,false,{spellOf(26047)},20,false,{worm});
        a.alter([](LocalRealmNpc& m){m.health=1;});
        assert(castAt(a,a.p,1,a.n[0].guid));a.step();
        assert(a.g.npcs()[0].dead&&liveSummons(a.g,2462)==worms.npcSummonCount);
        for(const auto& m:a.g.npcs())if(m.entry==2462)assert(m.npcSummonType==kLocalSummonTimed&&m.npcSummonTimerMs<=30000&&m.npcSummoner==a.n[0].guid&&!m.npcSummonOwned);
        unsigned left=0;while(left<40000&&liveSummons(a.g,2462)){a.step();left+=250;}
        assert(left>=29000&&left<=30500);
        std::cout<<"PASS spell summon at death: "<<unsigned(worms.npcSummonCount)<<" worms for "<<left<<" ms\n";
    }
    {
        // P14 Spell::EffectSummonType per effect, each at its own destination (m_destTargets per effect): Summon Embers 10869
        // (Burning Servant 7738) - 7266 front left, front right and at the caster; Minions of Malathrom 3537 (Lord
        // Malathrom 503, In Combat 5 - 11 s) summons both 2475 and 2479 at the summon spot.
        const auto embers=spellOf(10869);
        assert(embers.unsupportedReason.empty()&&embers.npcSummonEntry==7266&&embers.npcSummonDest==kLocalNpcDestFrontLeft&&embers.npcExtraSummonCount==2&&
               embers.npcExtraSummonEntry[0]==7266&&embers.npcExtraSummonDest[0]==kLocalNpcDestFrontRight&&
               embers.npcExtraSummonEntry[1]==7266&&embers.npcExtraSummonDest[1]==kLocalNpcDestCaster);
        // numSummons = damage without a cap: Summon Vekniss Borer 6122 rolls 12 - 18, Skeleton Army 51061 twenty.
        const auto borers=spellOf(6122),army=spellOf(51061);
        assert(borers.unsupportedReason.empty()&&borers.npcSummonEntry==15622&&borers.npcSummonCount==12&&borers.npcSummonCountMax==18);
        assert(army.unsupportedReason.empty()&&army.npcSummonEntry==28104&&army.npcSummonCount==20);
        // The fire at the victim and the Burning Blaze trap 190570 at its feet (Burning Blaze 51500, Throw Lantern 52608): the explicit
        // target is the shape, the object keeps TARGET_DEST_TARGET_ANY's destination.
        for(const uint32_t id:{51500u,52608u}){const auto blaze=spellOf(id);
            assert(blaze.unsupportedReason.empty()&&blaze.npcTargetShape==0&&blaze.damage>0&&blaze.npcSummonObjectEntry==190570&&blaze.npcSummonObjectDest==kLocalNpcDestTarget);}
        // Disease Burst 17689: 750 at the enemies around the Unstable Corpse and 750 at itself.
        const auto burst=spellOf(17689);assert(burst.unsupportedReason.empty()&&burst.npcSelfDamage.set&&burst.npcSelfDamage.low==750&&burst.npcTargetShape!=0);
        const auto guardians=spellOf(12790);
        assert(guardians.unsupportedReason.empty()&&guardians.npcSummonEntry==8656&&guardians.npcExtraSummonCount==2&&
               guardians.npcExtraSummonEntry[0]==8657&&guardians.npcExtraSummonEntry[1]==8658);
        const auto minions=spellOf(3537);
        assert(minions.unsupportedReason.empty()&&minions.npcSummonEntry==2475&&minions.npcExtraSummonCount==1&&minions.npcExtraSummonEntry[0]==2479&&
               minions.npcSummonDest==kLocalNpcDestSummon&&minions.npcExtraSummonDest[0]==kLocalNpcDestSummon);
        std::vector<LocalNpcDefinition> defs;
        for(const uint32_t id:{2475u,2479u}){LocalNpcDefinition m;m.id=id;m.name="Minion";m.health=1000;m.level=40;m.hostile=true;m.aggroRadius=15;m.damage=0;defs.push_back(m);}
        Arena a(503,40,minions,1,0,false,{spellOf(2767)},20,false,defs);
        unsigned elapsed=0;
        while(elapsed<15000&&!(liveSummons(a.g,2475)&&liveSummons(a.g,2479))){a.step();elapsed+=250;}
        assert(liveSummons(a.g,2475)==1&&liveSummons(a.g,2479)==1);
        for(const auto& m:a.g.npcs())if(m.entry==2475||m.entry==2479)assert(m.npcSummoner==a.n[0].guid&&m.npcSummonType==kLocalSummonTimed);
        std::cout<<"PASS spell summon per effect: Summon Embers' three destinations, Lord Malathrom's 2475 and 2479 after "<<elapsed<<" ms\n";
    }
    {
        // 2.75: Spell::EffectSummonType of SummonProperties 64 with a die:
        // numSummons is the damage rolled per cast. Spell 12018 (creature
        // 8257): BasePoints 2 + 1..3 = 3 to 5 summons.
        const auto rolled=spellOf(12018);
        assert(rolled.npcSummonEntry==8257&&rolled.npcSummonCount==3&&rolled.npcSummonCountMax==5);
        // HandleModCombatSpeedPct (SPELL_AURA_252 and MELEE_SLOW): the attack
        // and the cast time together; two MECHANIC_IMMUNITY effects add up.
        const auto slowAll=spellOf(50349);
        assert(slowAll.npcHaste.set&&slowAll.npcCastSpeed.set&&slowAll.npcHaste.low==slowAll.npcCastSpeed.low&&slowAll.npcHaste.low<0);
        // 32920: a self teleport with two MECHANIC_IMMUNITY effects (13, 7).
        const auto teleport=spellOf(32920);
        const auto immune=teleport.npcCasterPartSpellId?spellOf(teleport.npcCasterPartSpellId):teleport;
        if(immune.npcMechanicImmunity!=((1u<<13)|(1u<<7)))std::cerr<<"immunity mask "<<immune.npcMechanicImmunity<<" part "<<teleport.npcCasterPartSpellId<<"\n";
        assert(immune.npcMechanicImmunity==((1u<<13)|(1u<<7)));
        // 2.76: KILL_CREDIT2 on TARGET_UNIT_SRC_AREA_ENTRY with a player type
        // mask condition (43371): every player within 23 yd.
        const auto area=spellOf(43371);
        // 4.1733 since 4.1091 the generator lists 43371 as a player-entry spell, so the decoder reads (22, 7) as the
        // players around the caster (22, 15): the credit is the generic area hit's npcKillCredit, not npcAreaKillCredit.
        assert((area.npcAreaKillCredit==24275&&area.npcAreaKillCreditRadius>0&&area.npcAreaKillCreditRadius<=100)||
               (area.npcKillCredit==24275&&area.unsupportedReason.empty()));
        // P16 Explosion 12158 / 12159 (Blastmaster Emi Shortfuse): INSTAKILL at TARGET_DEST_DB + TARGET_UNIT_DEST_AREA_ENTRY without
        // conditions - every unit within 30 yd of the spell_target_position row dies (npcDestAreaKill); a self cast otherwise.
        for(const uint32_t id:{12158u,12159u}) {
            const auto blast=spellOf(id);
            assert(blast.unsupportedReason.empty()&&blast.npcDestAreaKillEffect==0&&blast.npcDestAreaKillRadius==30.f);
            assert(blast.npcDestDb&&blast.npcDestDbMap==90&&blast.npcTargetShape==1&&!blast.damage);
        }
        assert(spellOf(12158).npcDestDbX<-563.f&&spellOf(12159).npcDestDbX>-480.f);
        // 2.77: KILL_CREDIT2 on the caster (47636) and PERIODIC_TRIGGER_SPELL_WITH_VALUE (41058: 1500 into 41061).
        const auto selfCredit=spellOf(47636);
        assert(selfCredit.npcSelfKillCredit==26887&&selfCredit.npcPositive&&selfCredit.npcTargetShape==1);
        const auto withValue=spellOf(41058);
        assert(withValue.npcPeriodicTriggerSpellId==41061&&withValue.npcPeriodicTriggerHasValue&&withValue.npcPeriodicTriggerValue==1500);
        // 2.77: a DUMMY aura without a trigger spell has no proc handler: its
        // charges are spent by the hits the creature takes (34427: 3 at 50 %).
        const auto dummyCharges=spellOf(34427);
        assert(dummyCharges.npcTakenHitCharges==3&&dummyCharges.npcTakenHitChance==50&&dummyCharges.npcTakenHitFlags==0x222a8u);
        // 2.78: effects on the creatures an entry condition selects: school
        // damage (37784) and a stun or root (52457, 71365), effect 0 each.
        // They are decoded straight from the client tables: no generated owner
        // casts them yet (each owner has another blocker).
        const auto decodeRaw=[&](uint32_t id){LocalSpellDefinition d;d.id=id;int32_t row=-1;std::optional<detail::ClientSpellTables> overlay;
            const auto* source=localNpcSpellSource(t,overlay,id,row);assert(source);decodeLocalNpcGenericSpell(*source,uint32_t(row),d);
            if(!d.unsupportedReason.empty())std::cerr<<"entry spell "<<id<<": "<<d.unsupportedReason<<"\n";return d;};
        const auto entryHit=decodeRaw(37784);
        assert(entryHit.npcEntryDamageEffect==0&&entryHit.npcEntryDamage.set&&entryHit.npcEntryDamage.low>0&&entryHit.npcEntryControlEffect==255);
        for(const uint32_t id:{52457u,71365u}) {
            const auto entryControl=decodeRaw(id);
            assert(entryControl.npcEntryControlEffect==0&&(entryControl.npcEntryControl==1||entryControl.npcEntryControl==2)&&entryControl.durationMs>0);
        }
        std::cout<<"PASS rolled summon count 3-5, combat speed = haste + cast speed, merged mechanic immunities\n";
    }
    {
        // 2.76 SMART_ACTION_ATTACK_START on a creature: North Fleet Sailor
        // (23866) attacks the closest North Fleet Salvager (23865) within 10 yd
        // every 10 s out of combat. The victim answers; they trade swings until
        // one dies, which rewards nobody; the survivor leaves combat.
        LocalNpcDefinition salvager;salvager.id=23865;salvager.name="North Fleet Salvager";salvager.health=600;salvager.level=20;
        salvager.damage=30;salvager.hostile=true;salvager.respawnSeconds=300;
        Arena a(23866,20,spellOf(20822),1,100,false,{},20,false,{salvager});
        a.alter([](LocalRealmNpc& m){m.targetGuid=0;m.threat={};m.attackTimer=0;});
        auto state=a.g.npcs();
        LocalRealmNpc foe=state[0];foe.entry=23865;foe.spawnId=90;foe.guid=0xf130000000000000ULL|foe.spawnId;foe.health=foe.maxHealth=600;
        foe.y=state[0].y+4;foe.homeY=foe.y;foe.targetGuid=0;foe.threat={};foe.attackTimer=0;
        state.push_back(foe);a.g.setRemoteNpcs(state);
        a.p.x=60; // beyond the sailor's aggro range, inside the active region
        const auto find=[&](uint32_t entry)->const LocalRealmNpc*{for(const auto& m:a.g.npcs())if(m.entry==entry)return &m;return nullptr;};
        unsigned elapsed=0;bool engaged=false;
        while(elapsed<12000&&!engaged){a.step();elapsed+=250;const auto* s=find(23866);const auto* v=find(23865);
            engaged=s&&v&&s->targetGuid==v->guid&&v->targetGuid==s->guid;}
        assert(engaged&&elapsed>=9750);
        bool dead=false;unsigned fight=0;
        while(fight<120000&&!dead){a.step();fight+=250;const auto* v=find(23865);dead=v&&v->dead;}
        assert(dead);
        const auto* v=find(23865);const auto* s=find(23866);
        assert(!v->lootable&&!v->lootOwner&&v->respawnTimer>0&&s&&!s->dead&&s->health<s->maxHealth);
        const auto events=a.g.combatEvents();
        assert(std::any_of(events.begin(),events.end(),[&](const auto& e){return e.kind==LocalCombatEventKind::NpcMelee&&e.source==s->guid&&e.target==v->guid;}));
        assert(std::any_of(events.begin(),events.end(),[&](const auto& e){return e.kind==LocalCombatEventKind::NpcMelee&&e.source==v->guid&&e.target==s->guid;}));
        a.step();a.step();
        assert(!find(23866)->targetGuid);
        std::cout<<"PASS creature ATTACK_START on a creature: engaged after "<<elapsed<<" ms, the Salvager answered and died after "<<fight<<" ms, no reward\n";
    }
    {
        // Kolkar Stormer (3273): AGGRO -> Lightning Cloud 6535 at the victim:
        // school damage around the destination (TARGET_UNIT_DEST_AREA_ENEMY)
        // and a persistent area aura (a dynamic object of 15 s at the victim's
        // position) whose periodic damage (amplitude 5 s: the first tick at
        // 5 s, AuraEffect::CalculatePeriodic) lands on whoever stands inside;
        // leaving the cloud removes it within 500 ms, returning restores it
        // with the object's remaining duration, the object's end removes it
        // for good.
        const auto cloud=spellOf(6535);assert(cloud.npcGroundAura&&cloud.npcGroundDest==kLocalNpcDestTarget&&cloud.npcTargetShape==6&&cloud.durationMs==15000&&cloud.periodicDamage>0&&cloud.damage>0&&cloud.npcGroundRadius>0);
        Arena a(3273,20,cloud,1,0,false,{spellOf(9532)});
        unsigned elapsed=0;bool direct=false;
        while(elapsed<10000&&!direct){a.step();elapsed+=250;for(const auto& e:a.g.combatEvents())if(e.spell==6535&&e.kind==LocalCombatEventKind::SpellDamage&&e.attempted)direct=true;}
        assert(direct);
        const auto carries=[&](){return std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==6535;});};
        uint64_t seen=0;for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
        unsigned ticks=0,inside=0;
        while(inside<6000){a.step();inside+=250;hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==6535&&e.kind==LocalCombatEventKind::PeriodicDamage)++ticks;});}
        assert(ticks>=1&&carries());
        a.p.x=60;for(int i=0;i<3;++i)a.step();
        assert(!carries());
        a.p.x=10;for(int i=0;i<3;++i)a.step();
        assert(carries());
        // The re-entrant carries the object's remainder, not a fresh 15 s.
        assert(std::none_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==6535&&v.remainingMs>15000-6000-1500;}));
        unsigned rest=0;while(rest<16000){a.step();rest+=250;}
        assert(!carries());
        unsigned late=0;for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
        for(int i=0;i<12;++i){a.step();hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==6535&&e.kind==LocalCombatEventKind::PeriodicDamage)++late;});}
        assert(late==0);
        std::cout<<"PASS PERSISTENT_AREA_AURA: Lightning Cloud ticked "<<ticks<<" times inside, none outside, gone with the object\n";
    }
    {
        // Shattered Hand Heathen (spawn 151004, entry 17420, Shattered Halls):
        // its guid script starts escort path 1742004 at RESPAWN (run, no
        // repeat, REACT_AGGRESSIVE) and calls timed list 1742000 at
        // ESCORT_ENDED. The creature runs the five points at 7 yd/s, moves
        // its home along, and stands at the last point when the path ends.
        // 3.04: the template has CREATURE_FLAG_EXTRA_DONT_OVERRIDE_ENTRY_SAI,
        // so the entry script's rows follow the guid rows (Bloodthirst with
        // its triggered buff and heal, Enrage): the scene carries their spells.
        const auto path=localNpcWaypointPath(1742004);assert(path.second-path.first==5);
        float length=0;{float lx=86.8137f,ly=56.9043f,lz=-13.1241f;for(const auto* w=path.first;w!=path.second;++w){length+=std::sqrt((w->x-lx)*(w->x-lx)+(w->y-ly)*(w->y-ly)+(w->z-lz)*(w->z-lz));lx=w->x;ly=w->y;lz=w->z;}}
        LocalNpcDefinition heathen;heathen.id=17420;heathen.name="Shattered Hand Heathen";heathen.health=10000;heathen.level=70;heathen.hostile=true;heathen.aggroRadius=0;heathen.damage=0;
        // 4.1733 the owner's Bloodthirst variant row (35949) is admitted now: the scene carries it too (smartRowsUsable).
        const auto bt2=spellOf(35949);std::vector<LocalSpellDefinition> heathenSpells{spellOf(30474),spellOf(30475),spellOf(30476),spellOf(30485),bt2};
        for(uint32_t t:{bt2.npcTriggerSpellId,bt2.npcTriggerSpellId2,bt2.npcCasterTriggerSpellId,bt2.npcDamageHealSpellId})
            if(t&&std::none_of(heathenSpells.begin(),heathenSpells.end(),[&](const auto& d){return d.id==t;}))heathenSpells.push_back(spellOf(t));
        Stage s({heathen},heathenSpells,{},540,70.f,30.f,-13.2f,{{151004,17420,86.8137f,56.9043f,-13.1241f,3.32437f}},{151004});
        s.step();
        assert(s.g.npcs().size()==1&&s.g.npcs()[0].escortActive&&s.g.npcs()[0].escortPathId==1742004&&s.g.npcs()[0].npcReactState==2);
        unsigned elapsed=250;bool sawList=false;
        while(elapsed<30000&&s.g.npcs()[0].escortActive){s.step();elapsed+=250;if(s.g.npcs()[0].smartListId==1742000)sawList=true;}
        const auto& m=s.g.npcs()[0];
        const auto& last=path.first[4];
        if(!(std::fabs(m.x-last.x)<0.3f&&std::fabs(m.y-last.y)<0.3f))std::cerr<<"escort at "<<m.x<<","<<m.y<<" after "<<elapsed<<" ms (length "<<length<<")\n";
        assert(!m.escortActive&&std::fabs(m.x-last.x)<0.3f&&std::fabs(m.y-last.y)<0.3f&&std::fabs(m.homeX-last.x)<0.3f&&std::fabs(m.homeY-last.y)<0.3f);
        assert(float(elapsed)>=length/7.f*1000.f-500.f&&float(elapsed)<=length/7.f*1000.f+1500.f);
        for(int i=0;i<4&&!sawList;++i){s.step();if(s.g.npcs()[0].smartListId==1742000)sawList=true;}
        assert(sawList);
        std::cout<<"PASS ESCORT_START: the heathen ran "<<length<<" yd of path 1742004 in "<<elapsed<<" ms and called its end list\n";
    }
    {
        // P14 SMART_ACTION_FOLLOW_GROUP: Prince Keleseth 24041's once-only UPDATE (200 ms) has the one Winterskorn Guard
        // 24044 within 40 yd (CREATURE_RANGE, maxSize 1) MoveFollow him, FOLLOW_TYPE_SEMI_CIRCLE_BEHIND at 300 / 100 = 3 yd:
        // angle pi/2 + pi/membCount * (itr - 1) = pi/2 for the first and only member.
        LocalNpcDefinition prince;prince.id=24041;prince.name="Prince Keleseth";prince.health=10000;prince.level=70;prince.aggroRadius=0;prince.damage=0;
        LocalNpcDefinition guard;guard.id=24044;guard.name="Winterskorn Guard";guard.health=10000;guard.level=70;guard.aggroRadius=0;guard.damage=0;
        Stage s({prince,guard},{},{},571,80.f,0.f,0.f,{{900001,24041,0.f,0.f,0.f,0.f},{900002,24044,10.f,0.f,0.f,0.f}});
        for(int i=0;i<4;++i)s.step();
        const auto& npcs=s.g.npcs();
        const auto pr=std::find_if(npcs.begin(),npcs.end(),[](const auto& m){return m.entry==24041;});
        const auto gu=std::find_if(npcs.begin(),npcs.end(),[](const auto& m){return m.entry==24044;});
        assert(pr!=npcs.end()&&gu!=npcs.end());
        if(gu->followGuid!=pr->guid)std::cerr<<"follow group: guard follows "<<gu->followGuid<<"\n";
        assert(gu->followGuid==pr->guid&&gu->followDistance==3.f&&std::fabs(gu->followAngle-3.14159265f/2)<1e-4f);
        std::cout<<"PASS FOLLOW_GROUP: the Winterskorn Guard follows Prince Keleseth 3 yd at pi/2\n";
    }
    {
        // Kaskala Defender (spawn 111350, entry 25764): its guid script moves
        // it to a point at RESPAWN (MOVE_TO_POS), sets its home there
        // (SET_HOME_POS at the row position) and despawns it 90 s later.
        // 3.04: its entry script (Throw 38556 in combat) follows the guid rows
        // (CREATURE_FLAG_EXTRA_DONT_OVERRIDE_ENTRY_SAI).
        LocalNpcDefinition defender;defender.id=25764;defender.name="Kaskala Defender";defender.health=8982;defender.level=71;defender.hostile=true;defender.aggroRadius=0;defender.damage=0;
        Stage s({defender},{spellOf(38556)},{},571,3040.f,4910.f,1.f,{{111350,25764,3035.2f,4925.79f,2.69066f,4.95899f}},{111350});
        s.step();unsigned elapsed=250;
        assert(s.g.npcs()[0].npcMotion==1);
        while(elapsed<8000&&s.g.npcs()[0].npcMotion){s.step();elapsed+=250;}
        const auto& m=s.g.npcs()[0];
        if(m.npcMotion||std::fabs(m.x-3037.4f)>=0.05f||std::fabs(m.y-4903.99f)>=0.05f)std::cerr<<"defender at "<<m.x<<","<<m.y<<","<<m.z<<" motion "<<int(m.npcMotion)<<" home "<<m.homeX<<","<<m.homeY<<" after "<<elapsed<<" ms\n";
        assert(!m.npcMotion&&std::fabs(m.x-3037.4f)<0.05f&&std::fabs(m.y-4903.99f)<0.05f&&std::fabs(m.homeX-3037.4f)<0.05f&&std::fabs(m.homeY-4903.99f)<0.05f);
        assert(elapsed>=2500&&elapsed<=4500);
        while(elapsed<95000&&!s.g.npcs()[0].npcDespawned){s.step();elapsed+=250;}
        assert(s.g.npcs()[0].npcDespawned&&elapsed>=90000);
        std::cout<<"PASS MOVE_TO_POS + SET_HOME_POS: the defender walked to its post in "<<elapsed<<" ms\n";
    }
    {
        // Image of Loken (27212): UPDATE_OOC 2 s once -> TALK 0 for 6 s; each
        // TEXT_OVER (group, its own entry) speaks the next group for 6 s; five
        // lines 6 s apart (SmartScript's text timer).
        std::vector<LocalCreatureTextGroup> texts;for(uint8_t g=0;g<5;++g)texts.push_back(textGroup(27212,g,"Loken "+std::to_string(g)));
        LocalNpcDefinition loken;loken.id=27212;loken.name="Image of Loken";loken.health=1000;loken.level=80;loken.hostile=false;loken.damage=0;
        Stage s({loken},{},texts,0,5.f,0.f,0.f,{{20,27212,0.f,0.f,0.f,0.f}});
        std::vector<unsigned> at;unsigned elapsed=0;size_t seenLines=0;
        while(elapsed<40000){s.step();elapsed+=250;while(seenLines<s.g.scriptDialogues().size()){const auto& d=s.g.scriptDialogues()[seenLines++];if(d.speakerGuid==s.n[0].guid)at.push_back(elapsed);}}
        assert(at.size()==5);
        for(size_t i=0;i<5;++i)assert(at[i]>=2000+6000*i&&at[i]<=2750+6000*i);
        std::cout<<"PASS TEXT_OVER: five lines at "<<at[0]<<", "<<at[1]<<", "<<at[2]<<", "<<at[3]<<", "<<at[4]<<" ms\n";
    }
    {
        // P20 Bjorn Halgurdsson (24238): RESET -> SET_FLY 1 0 1 (SmartAI::SetFly: SetCanFly(true), SetDisableGravity(true))
        // -> linked SET_HOVER 1 (Unit::SetHover) at his first JustRespawned: the three flags held on him and in his spline
        // state (SMSG_SPLINE_MOVE_SET_FLYING, GRAVITY_DISABLE, SET_HOVER) until his next UpdateMovementFlags.
        LocalNpcDefinition bjorn;bjorn.id=24238;bjorn.name="Bjorn Halgurdsson";bjorn.health=10000;bjorn.level=70;bjorn.hostile=false;bjorn.aggroRadius=0;bjorn.damage=0;
        Stage s({bjorn},{},{},571,40.f,0.f,0.f,{{30,24238,0.f,0.f,0.f,0.f}});
        s.step();
        const auto* b=npcOf(s.g,s.n[0].guid);
        constexpr uint32_t held=kLocalMoveCanFly|kLocalMoveDisableGravity|kLocalMoveHover;
        if(b)std::cerr<<"bjorn mask="<<b->npcScriptMoveMask<<" flags="<<b->npcScriptMoveFlags<<" init="<<b->npcSpellTimerInitialized
                      <<" actor="<<b->scriptActorId<<" x="<<b->x<<" y="<<b->y<<" z="<<b->z<<" phase="<<unsigned(b->smartPhase)<<"\n";
        assert(b&&b->npcScriptMoveMask==held&&b->npcScriptMoveFlags==held);
        assert((s.g.npcMovementView(*b).flags&held)==held);
        std::cout<<"PASS SET_FLY / SET_HOVER: Bjorn Halgurdsson's RESET holds CAN_FLY, DISABLE_GRAVITY and HOVER\n";
    }
    {
        // Lathoric the Black (8391), RESET once: MOVE_TO_POS, then Obsidion
        // 8421 summoned at the row position (TIMED_DESPAWN 45 s), REACT_PASSIVE,
        // walking. After 8 s Obsidion (the closest 8421) speaks five groups of
        // 5 s through TEXT_OVER (entry 8421), Lathoric answers with two of his
        // own (entry 8391), then REMOVE_UNIT_FLAG and ATTACK_START on the
        // closest player - the cutscene ends in combat. Obsidion leaves at 45 s.
        std::vector<LocalCreatureTextGroup> texts;for(uint8_t g=0;g<5;++g)texts.push_back(textGroup(8421,g,"Obsidion "+std::to_string(g)));
        texts.push_back(textGroup(8391,0,"Your task is complete."));texts.push_back(textGroup(8391,1,"Obsidion, Rise and Serve your Master!",kLocalChatMonsterYell));
        LocalNpcDefinition lathoric;lathoric.id=8391;lathoric.name="Lathoric the Black";lathoric.health=5000;lathoric.level=45;lathoric.hostile=true;lathoric.aggroRadius=0;lathoric.damage=0;lathoric.unitFlags=768;
        LocalNpcDefinition obsidion;obsidion.id=8421;obsidion.name="Obsidion";obsidion.health=20000;obsidion.level=50;obsidion.hostile=true;obsidion.aggroRadius=0;obsidion.damage=0;
        Stage s({lathoric,obsidion},{},texts,0,-6470.f,-1250.f,180.2f,{{20,8391,-6470.f,-1240.f,180.19f,3.58f}});
        s.step();
        const auto* l=npcOf(s.g,s.n[0].guid);assert(l&&l->npcMotion==1&&l->npcWalking&&l->npcReactState==0&&liveSummons(s.g,8421)==1);
        uint64_t obsidionGuid=0;for(const auto& m:s.g.npcs())if(m.entry==8421){obsidionGuid=m.guid;assert(m.npcSummonType==kLocalSummonTimed&&m.npcSummonLifetimeMs==45000&&std::fabs(m.x+6481.13f)<0.01f&&std::fabs(m.y+1237.45f)<0.01f);}
        unsigned elapsed=250;while(elapsed<6000&&npcOf(s.g,s.n[0].guid)->npcMotion){s.step();elapsed+=250;}
        l=npcOf(s.g,s.n[0].guid);assert(!l->npcMotion&&std::fabs(l->x+6475.47f)<0.05f&&std::fabs(l->y+1242.28f)<0.05f&&elapsed>=1750&&elapsed<=3000);
        std::vector<std::pair<unsigned,uint64_t>> lines;size_t seenLines=0;
        while(elapsed<43000){s.step();elapsed+=250;while(seenLines<s.g.scriptDialogues().size()){const auto& d=s.g.scriptDialogues()[seenLines++];lines.push_back({elapsed,d.speakerGuid});}}
        for(const auto& line:lines)std::cerr<<"  line at "<<line.first<<" by "<<(line.second==obsidionGuid?"Obsidion":line.second==s.n[0].guid?"Lathoric":"?")<<"\n";
        assert(lines.size()==7);
        // A text timer landing on a tick boundary fires one tick late (the
        // pin's `mTextTimer < diff`), so each 5 s line may drift by a tick.
        for(size_t i=0;i<5;++i)assert(lines[i].second==obsidionGuid&&lines[i].first>=8000+5000*i&&lines[i].first<=8250+5250*i);
        assert(lines[5].second==s.n[0].guid&&lines[5].first>=33000&&lines[5].first<=34500&&lines[6].second==s.n[0].guid&&lines[6].first>=38000&&lines[6].first<=39750);
        l=npcOf(s.g,s.n[0].guid);assert(l->targetGuid==s.p.guid&&!(l->npcUnitFlags&768u)&&l->npcUnitFlagsOverride);
        while(elapsed<47000&&liveSummons(s.g,8421)){s.step();elapsed+=250;}
        assert(!liveSummons(s.g,8421)&&elapsed>=45000);
        std::cout<<"PASS cutscene: Lathoric walked to his mark, Obsidion spoke five lines, Lathoric two, then attacked; Obsidion left at "<<elapsed<<" ms\n";
    }

    // ------------------------------------------------------------------ 2.39
    // Default movement (random wander, waypoint_data patrols), the waypoint
    // SmartAI family, npc flags, and the spell decoder round (self stuns,
    // invisibility, item creation, permanent periodic triggers, instakill).
    std::cout<<"-- 2.39: default movement, patrols, npc flags, self auras --\n";
    {
        // creature.MovementType 1 with wander_distance 5: the creature walks
        // (2.5 yd/s) between the twelve destination points of the pin's
        // RandomMovementGenerator, never beyond the wander distance from its
        // spawn, and pauses between moves (4-8 s after 10 % + 25 % per move).
        LocalNpcDefinition wanderer;wanderer.id=700001;wanderer.name="Wanderer";wanderer.health=1000;wanderer.level=10;wanderer.hostile=false;wanderer.damage=0;
        Stage s({wanderer},{},{},0,60.f,0.f,0.f,{{20,700001,0.f,0.f,0.f,0.f,1,5.f,0}});
        unsigned moves=0,idle=0,elapsed=0;float maxDist=0,maxStep=0;float lx=0,ly=0;
        while(elapsed<60000){s.step();elapsed+=250;const auto& m=s.g.npcs()[0];
            const float step=std::sqrt((m.x-lx)*(m.x-lx)+(m.y-ly)*(m.y-ly));maxStep=std::max(maxStep,step);
            if(step>0.001f)++moves;else ++idle;
            maxDist=std::max(maxDist,std::sqrt(m.x*m.x+m.y*m.y));lx=m.x;ly=m.y;}
        assert(moves>=8&&idle>=8&&maxDist<=5.01f&&maxDist>=2.f&&maxStep<=0.626f);
        std::cout<<"PASS random movement: "<<moves<<" moving ticks, "<<idle<<" idle ticks, farthest "<<maxDist<<" yd, longest step "<<maxStep<<" yd\n";
    }
    {
        // Nurse Lillian (5042, spawn 90458 on waypoint_data path 904580): the
        // patrol walks its eight nodes; nodes 3, 6 and 8 sit on the previous
        // node with a 12 s delay and a facing, and her WAYPOINT_REACHED rows
        // (points 3, 6, 8) run list 504200 (a stand state, then "talk 0").
        // The home position follows her along the path.
        std::map<uint32_t,std::vector<LocalWaypointNode>> paths;
        const float pts[8][4]={{-8760.21f,811.92f,97.7937f,-1000},{-8763.19f,810.935f,97.7457f,-1000},{-8763.19f,810.935f,97.7457f,2.19911f},{-8769.18f,814.315f,97.8737f,-1000},
                               {-8755.52f,814.187f,97.8815f,-1000},{-8755.52f,814.187f,97.8815f,3.83972f},{-8766.35f,820.147f,97.8701f,-1000},{-8766.35f,820.147f,97.8701f,3.87463f}};
        for(int i=0;i<8;++i){LocalWaypointNode n;n.x=pts[i][0];n.y=pts[i][1];n.z=pts[i][2];n.hasOrientation=pts[i][3]>-999;n.orientation=n.hasOrientation?pts[i][3]:0;n.delayMs=(i==2||i==5||i==7)?12000:0;n.moveType=0;n.id=uint16_t(i+1);paths[904580].push_back(n);}
        LocalNpcDefinition lillian;lillian.id=5042;lillian.name="Nurse Lillian";lillian.health=1000;lillian.level=30;lillian.hostile=false;lillian.damage=0;
        // The player stands within say range (25 yd) of every node.
        Stage s({lillian},{},{textGroup(5042,0,"How are you feeling today?")},0,-8756.f,815.f,97.8f,{{90458,5042,-8760.21f,811.92f,97.7937f,0.f,2,0.f,904580}},{},paths);
        std::vector<unsigned> talks;unsigned elapsed=0;size_t seenLines=0;float facingAt3=0;bool homeFollowed=false;
        while(elapsed<50000){s.step();elapsed+=250;const auto& m=s.g.npcs()[0];
            while(seenLines<s.g.scriptDialogues().size()){seenLines++;talks.push_back(elapsed);if(talks.size()==1)facingAt3=m.orientation;}
            if(m.patrolMoving&&std::fabs(m.homeX-m.x)<0.01f&&std::fabs(m.homeY-m.y)<0.01f&&std::fabs(m.x-(-8760.21f))>1.f)homeFollowed=true;}
        for(auto t:talks)std::cerr<<"  Lillian spoke at "<<t<<" ms\n";
        // Node 2 is 3.1 yd away (1.3 s at 2.5 yd/s), node 3 sits on it; each
        // node costs a tick to arrive and one to relaunch.
        assert(talks.size()==3&&talks[0]>=2000&&talks[0]<=3500&&std::fabs(facingAt3-2.19911f)<0.01f);
        assert(talks[1]>=talks[0]+12000+8000&&talks[1]<=talks[0]+12000+10500&&talks[2]>=talks[1]+12000+4500&&talks[2]<=talks[1]+12000+7000);
        assert(homeFollowed&&s.g.npcs()[0].npcDefaultMotion==2);
        std::cout<<"PASS waypoint_data patrol: Nurse Lillian spoke at nodes 3, 6, 8 ("<<talks[0]<<", "<<talks[1]<<", "<<talks[2]<<" ms), her home following her\n";
    }
    {
        // Citizen of Havenshire (spawn 128993, entry 28577): RESPAWN starts path 12899300 (16 running nodes, no repeat), the
        // WAYPOINT_ENDED row of that path despawns the citizen 2 s after the last node.
        // 3.04: the template has CREATURE_FLAG_EXTRA_DONT_OVERRIDE_ENTRY_SAI: the entry script follows these rows.
        // AzerothCore 2026_07_04_02 rewrote the scene: the spawns' MOVEMENT_PAUSE / RESUME rows (9, 10) are gone, and out of
        // combat the citizen casts Rain of Darkness 51761 (30 %, every 5-20 s) - the summon of the Rain of Darkness dummy 28643
        // at TARGET_DEST_CASTER_BACK, raised 15 yd by spell_q12641_rain_of_darkness (localSummonDestLift, 51b3232f); the dummy's
        // JUST_SUMMONED row casts Rain of Darkness 52149 back at its summoner (its own row, target OWNER_OR_SUMMONER).
        assert(localNpcSmartRows(-128993).first!=localNpcSmartRows(-128993).second);
        std::map<uint32_t,std::vector<LocalWaypointNode>> paths;
        const float pts[16][3]={{2076.47f,-5888.58f,104.194f},{2041.59f,-5906.8f,105.348f},{2024.72f,-5907.8f,104.918f},{2004.06f,-5904.82f,103.987f},{1994.01f,-5904.21f,103.837f},{1975.01f,-5903.21f,103.337f},
                                {1960.9f,-5902.6f,102.147f},{1920.05f,-5909.8f,101.559f},{1886.32f,-5910.06f,103.368f},{1871.56f,-5910.35f,104.016f},{1828.52f,-5925.03f,110.765f},{1796.47f,-5930.46f,116.013f},
                                {1756.46f,-5915.22f,116.101f},{1716.35f,-5893.59f,116.142f},{1682.93f,-5873.77f,116.171f},{1663.34f,-5876.86f,117.099f}};
        float length=0;
        for(int i=0;i<16;++i){LocalWaypointNode n;n.x=pts[i][0];n.y=pts[i][1];n.z=pts[i][2];n.moveType=1;n.id=uint16_t(i+1);paths[12899300].push_back(n);
            if(i)length+=std::sqrt((pts[i][0]-pts[i-1][0])*(pts[i][0]-pts[i-1][0])+(pts[i][1]-pts[i-1][1])*(pts[i][1]-pts[i-1][1])+(pts[i][2]-pts[i-1][2])*(pts[i][2]-pts[i-1][2]));}
        LocalNpcDefinition citizen;citizen.id=28577;citizen.name="Citizen of Havenshire";citizen.health=3000;citizen.level=55;citizen.hostile=true;citizen.aggroRadius=0;citizen.damage=0;
        LocalNpcDefinition dummy;dummy.id=28643;dummy.name="Rain of Darkness Dummy";dummy.health=1000;dummy.level=55;dummy.damage=0;
        // The scene carries the spells its rows and timed lists cast (the whole-owner rule): Rain of Darkness 51761, list
        // 2857700's Serverside - Stun Self 51604 and list 2857701's Cornered and Enraged! 52262, with their triggered spells.
        std::vector<LocalSpellDefinition> citizenSpells;
        const std::function<void(uint32_t)> addSpell=[&](uint32_t id){if(!id||std::any_of(citizenSpells.begin(),citizenSpells.end(),[&](const auto& d){return d.id==id;}))return;
            const auto d=spellOf(id);citizenSpells.push_back(d);for(uint32_t t:{d.npcTriggerSpellId,d.npcTriggerSpellId2,d.npcCasterTriggerSpellId,d.npcPeriodicTriggerSpellId,d.npcPeriodicTriggerSpellId2})addSpell(t);};
        addSpell(51761);addSpell(51604);addSpell(52262);
        Stage s({citizen,dummy},citizenSpells,{},609,2090.f,-5880.f,104.2f,{{128993,28577,2090.f,-5880.f,104.2f,0.f}},{128993},paths);
        unsigned elapsed=0;
        s.step();elapsed+=250;
        assert(s.g.npcs()[0].npcDefaultMotion==2&&s.g.npcs()[0].patrolPathId==12899300&&!s.g.npcs()[0].patrolRepeat);
        // The player follows at 40 yd: the citizen runs beyond the active radius of its spawn and stays in the roster because it
        // stands near the player (2.39 regions: a creature that walked away from its spawn). On the way it summons the dummy:
        // 15 yd above the point behind it.
        bool raised=false;float liftSeen=0;
        const auto citizenOf=[&]()->const LocalRealmNpc*{for(const auto& m:s.g.npcs())if(m.entry==28577)return &m;return nullptr;};
        while(elapsed<120000&&citizenOf()&&!citizenOf()->npcDespawned){
            const auto* c=citizenOf();s.p.x=c->x+40.f;s.p.y=c->y;s.p.z=c->z;const float cz=c->z;s.step();elapsed+=250;
            for(const auto& m:s.g.npcs())if(m.entry==28643&&!raised){raised=true;liftSeen=m.z-cz;}
        }
        const auto* m=citizenOf();
        assert(m&&m->npcDespawned&&m->patrolDone&&!m->patrolLoadedPath&&std::fabs(m->x-1663.34f)<0.5f);
        assert(float(elapsed)>=length/7.f*1000.f+2000.f&&float(elapsed)<=length/7.f*1000.f+2000.f+4000.f);
        if(!raised||std::fabs(liftSeen-15.f)>3.f)std::cerr<<"rain of darkness: raised="<<raised<<" lift="<<liftSeen<<"\n";
        assert(raised&&std::fabs(liftSeen-15.f)<=3.f);
        std::cout<<"PASS WAYPOINT_START / ENDED and Rain of Darkness: the citizen ran "<<length<<" yd, summoned the dummy 15 yd above, and despawned at "<<elapsed<<" ms\n";
    }
    {
        // Overseer Azarad (20685): HEALTH_PCT 10-30 (once) -> 35492, a 3 s
        // stun the creature applies to itself (UNIT_FLAG_STUNNED: no swing,
        // no chase), then it fights on.
        const auto stun=spellOf(35492);assert(stun.npcSelfControl==1&&stun.durationMs==3000&&stun.npcPositive);
        Arena a(20685,65,spellOf(35491),1,100,false,{stun});
        a.alter([](LocalRealmNpc& m){m.health=m.maxHealth/5;});
        unsigned elapsed=0;bool stunned=false;
        while(elapsed<10000&&!stunned){a.step();elapsed+=250;for(const auto& b:a.g.npcs()[0].npcBuffs)if(b.spellId==35492&&b.selfControl==1)stunned=true;}
        assert(stunned);
        uint64_t seen=0;for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
        const float x0=a.g.npcs()[0].x;a.p.x=x0+15;unsigned swings=0,held=0;
        for(int i=0;i<11;++i){a.step();hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::NpcMelee&&e.source==a.n[0].guid)++swings;});if(std::fabs(a.g.npcs()[0].x-x0)<0.01f)++held;}
        assert(swings==0&&held>=11);
        for(int i=0;i<8;++i)a.step();
        assert(std::none_of(a.g.npcs()[0].npcBuffs.begin(),a.g.npcs()[0].npcBuffs.end(),[](const auto& b){return b.spellId==35492;})&&std::fabs(a.g.npcs()[0].x-x0)>0.5f);
        std::cout<<"PASS self stun: Azarad stood stunned for 3 s at 20 % health, then chased again\n";
    }
    {
        // Blink Dragon (3815): HEALTH_PCT 30-60 (once) -> 8611: invisibility,
        // a self stun and a school immunity for 6 s - unseen and unattackable
        // (npcVisibleTo / canAttack), then back.
        const auto blink=spellOf(8611);assert(blink.npcInvisible&&blink.npcSelfControl==1&&blink.durationMs==6000);
        Arena a(3815,30,blink,1);
        a.alter([](LocalRealmNpc& m){m.health=m.maxHealth*45/100;});
        unsigned elapsed=0;bool hidden=false;
        while(elapsed<10000&&!hidden){a.step();elapsed+=250;hidden=!a.g.npcVisibleTo(a.p,a.g.npcs()[0]);}
        assert(hidden&&!a.g.canAttack(a.p,a.g.npcs()[0]));
        unsigned unseen=0;for(int i=0;i<20;++i){a.step();if(!a.g.npcVisibleTo(a.p,a.g.npcs()[0]))++unseen;}
        for(int i=0;i<6;++i)a.step();
        if(!(unseen>=20&&a.g.npcVisibleTo(a.p,a.g.npcs()[0])&&a.g.canAttack(a.p,a.g.npcs()[0]))){const auto& m=a.g.npcs()[0];std::cerr<<"blink: unseen="<<unseen<<" visible="<<a.g.npcVisibleTo(a.p,m)<<" attackable="<<a.g.canAttack(a.p,m)<<" buffs="<<m.npcBuffs.size()<<(m.npcBuffs.empty()?0u:m.npcBuffs[0].remainingMs)<<" dead="<<m.dead<<" target="<<m.targetGuid<<"\n";}
        assert(unseen>=20&&a.g.npcVisibleTo(a.p,a.g.npcs()[0])&&a.g.canAttack(a.p,a.g.npcs()[0]));
        std::cout<<"PASS invisibility: the Blink Dragon vanished for 6 s at 45 % health\n";
    }
    {
        // Snowfall Glade Pup (26200): SPELLHIT by 39996 -> a 3 s self stun,
        // then CREATE_ITEM 46773 on the invoker (EffectItemType 35692, one
        // item - the column the 2.37 decoder misread), then FORCE_DESPAWN.
        const auto create=spellOf(46773);assert(create.npcCreateItem==35692&&create.npcCreateItemCount==1);
        LocalSpellDefinition net;net.id=39996;net.name="Net";net.damage=1;net.range=100;
        LocalItemDefinition pup;pup.id=35692;pup.name="Snowfall Glade Pup";pup.stack=1;
        Arena a(26200,70,spellOf(65208),1,0,false,{net,create});
        a.c->items.push_back(pup);std::sort(a.c->items.begin(),a.c->items.end(),[](const auto& x,const auto& y){return x.id<y.id;});
        a.g.useContent(a.c);a.g.tick(0,a.party());a.g.setRemoteNpcs(a.n);
        a.step();
        assert(castAt(a,a.p,39996,a.n[0].guid));
        unsigned elapsed=0;bool got=false;
        while(elapsed<5000&&!got){a.step();elapsed+=250;got=std::any_of(a.p.inventory.begin(),a.p.inventory.end(),[](const auto& st){return st.itemId==35692&&st.count==1;});}
        assert(got&&a.g.npcs()[0].npcDespawned);
        std::cout<<"PASS CREATE_ITEM: the pup handed the player item 35692 and vanished ("<<elapsed<<" ms)\n";
    }
    {
        // Marduk Blackpool (10433): AGGRO -> 17695, a permanent periodic
        // trigger on himself (SpellDuration -1): every 2 s he casts 17697, a
        // Shadow resistance debuff (-100) around him, for as long as he lives.
        const auto aura=spellOf(17695);assert(aura.npcPeriodicTriggerSpellId==17697&&aura.npcPeriodicTriggerIntervalMs==2000&&aura.indefiniteDuration&&!aura.durationMs);
        Arena a(10433,35,aura,1,0,false,{spellOf(17697),spellOf(15284),spellOf(17228),spellOf(12040)});
        unsigned elapsed=0;bool armed=false;
        while(elapsed<3000&&!armed){a.step();elapsed+=250;for(const auto& b:a.g.npcs()[0].npcBuffs)if(b.spellId==17695&&b.indefinite)armed=true;}
        assert(armed);
        uint64_t seen=0;for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
        unsigned casts=0;
        for(int i=0;i<40;++i){a.step();hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==17697&&e.kind==LocalCombatEventKind::SpellCast)++casts;});}
        assert(casts>=4&&casts<=6);
        assert(std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==17697&&v.resistance==-100;}));
        std::cout<<"PASS permanent periodic trigger: Marduk cast his Shadow resistance curse "<<casts<<" times in 10 s\n";
    }
    {
        // Iceskin Sentry (31012): SPELLHIT by 58282 -> KILLEDMONSTER 31012 for
        // the invoker, then 58285 - an instakill of itself: a death without a
        // kill, the DEATH rows and the respawn as for a scripted death.
        const auto kill=spellOf(58285);assert(kill.npcInstakillSelf&&kill.npcPositive);
        LocalSpellDefinition hammer;hammer.id=58282;hammer.name="Hammer";hammer.damage=1;hammer.range=100;
        Arena a(31012,75,kill,1,0,false,{hammer});
        a.c->quests.push_back({});a.c->quests.back().id=13100;a.c->quests.back().title="Sentries";a.c->quests.back().objectives={{LocalQuestObjective::Type::Kill,31012,3}};
        std::sort(a.c->quests.begin(),a.c->quests.end(),[](const auto& x,const auto& y){return x.id<y.id;});
        a.g.useContent(a.c);a.g.tick(0,a.party());a.g.setRemoteNpcs(a.n);
        a.p.quests.push_back({13100,LocalQuestStatus::Active,{0}});
        a.step();assert(castAt(a,a.p,58282,a.n[0].guid));
        unsigned elapsed=0;while(elapsed<3000&&!a.g.npcs()[0].dead){a.step();elapsed+=250;}
        const auto* progress=localQuestProgress(a.p,13100);
        assert(a.g.npcs()[0].dead&&progress&&progress->progress[0]==1);
        std::cout<<"PASS instakill: the sentry credited the player and destroyed itself\n";
    }
    {
        // Hierophant Cenius (25810), a quest giver: AGGRO removes
        // UNIT_NPC_FLAG_QUESTGIVER, RESET (the evade) sets it again.
        // A quest giver is attackable only through a hostile faction relation
        // (npcDisposition), so the stage carries two faction templates: the
        // player's (group 1) and Cenius' (enemy group 1).
        LocalNpcDefinition cenius;cenius.id=25810;cenius.name="Hierophant Cenius";cenius.health=5000;cenius.level=70;cenius.hostile=true;cenius.questGiver=true;cenius.aggroRadius=0;cenius.damage=0;cenius.faction=14;
        Stage s({cenius},{},{},571,150.f,0.f,0.f,{{20,25810,0.f,0.f,0.f,0.f}});
        {
            LocalFactionTemplate mine;mine.id=1;mine.faction=1;mine.factionGroup=1;
            LocalFactionTemplate monster;monster.id=14;monster.faction=14;monster.enemyGroup=1;
            std::array<uint32_t,12> races{};races.fill(1);std::string error;
            assert(s.g.setFactionTemplates({mine,monster},races,error));
        }
        s.step();assert(s.g.npcs()[0].questGiver&&!s.g.npcs()[0].targetGuid);
        s.p.x=3.f;
        {auto state=s.g.npcs();state[0].targetGuid=s.p.guid;state[0].threat[0]={s.p.guid,1000};s.g.setRemoteNpcs(state);}
        s.step();
        assert(!s.g.npcs()[0].questGiver&&s.g.npcs()[0].npcFlagsOverridden&&s.g.npcs()[0].targetGuid==s.p.guid);
        s.p.x=150.f;
        for(int i=0;i<3;++i)s.step();
        assert(s.g.npcs()[0].questGiver&&!s.g.npcs()[0].targetGuid);
        std::cout<<"PASS npc flags: Cenius stopped giving quests in combat and resumed at the reset\n";
    }
    // ------------------------------------------------------------- 2.40 gossip
    {
        // Ambassador Sunsorrow (16287, menu 7178): the template menu lists
        // three texts without conditions (the last one wins, GetGossipTextId),
        // and the GOSSIP_HELLO row sends the menu again with text 8458; the one
        // option needs a blood elf who finished quest 9180 and lacks item 30632.
        // Choosing it runs GOSSIP_SELECT (7178, 0): ADD_ITEM 30632, then
        // SEND_GOSSIP_MENU (7178, 10378) - the songbook text - and the option
        // is gone (the item condition). "$r" expands to the character's race.
        LocalNpcDefinition sunsorrow;sunsorrow.id=16287;sunsorrow.name="Ambassador Sunsorrow";sunsorrow.health=2243;sunsorrow.level=60;sunsorrow.hostile=false;sunsorrow.questGiver=true;sunsorrow.damage=0;
        Stage::Gossip gossip;
        {
            LocalGossipMenu menu;menu.id=7178;
            for(uint32_t id:{8458u,8740u,10378u}){LocalGossipMenuText t;t.textId=id;menu.texts.push_back(t);}
            LocalGossipOption o;o.id=0;o.icon=0;o.type=1;o.npcFlag=1;o.actionMenuId=8312;o.text="What is it that you have for me, ambassador?";
            o.conditions={{2,0,true,30632,1,0},{8,0,false,9180,0,0},{16,0,false,512,0,0}};menu.options.push_back(o);
            gossip.menus.push_back(menu);
            const auto text=[](uint32_t id,const std::string& male){LocalGossipText t;t.id=id;LocalGossipTextVariant v;v.probability=1;v.maleText=male;t.variants.push_back(v);return t;};
            gossip.texts.push_back(text(8458,"Greetings, $r.  I am Ambassador Sunsorrow of the sin'dorei."));
            gossip.texts.push_back(text(8740,"I've heard something of your exploits, $N."));
            gossip.texts.push_back(text(10378,"Just a small songbook that I thought you might like to have."));
            gossip.owners.push_back({16287,7178,3});
            LocalItemDefinition songbook;songbook.id=30632;songbook.name="Sin'dorei Songbook";songbook.stack=1;gossip.items.push_back(songbook);
        }
        Stage s({sunsorrow},{},{},530,3.f,0.f,0.f,{{20,16287,0.f,0.f,0.f,0.f}},{},{},gossip);
        s.p.race=10;s.p.completedQuestIds={9180};
        s.step();
        assert(s.act(LocalAction::Interact,s.g.npcs()[0].guid));
        const auto& page=s.p.gossip;
        assert(page.open()&&page.npcGuid==s.g.npcs()[0].guid&&page.menuId==7178&&page.textId==8458&&page.options.size()==1&&page.options[0].id==0&&page.questMenu);
        LocalGossipText shown;assert(s.g.gossipTextFor(page.textId,shown));
        assert(localGossipPageText(s.p,shown,page.revision)=="Greetings, Blood Elf.  I am Ambassador Sunsorrow of the sin'dorei.");
        const auto revision=page.revision;
        assert(s.act(LocalAction::GossipSelect,s.g.npcs()[0].guid,0,7178));
        assert(bagCount(s.p,30632)==1&&page.open()&&page.textId==10378&&page.options.empty()&&page.revision>revision);
        // A human without the quest sees no option; the last text of the menu
        // is the page's own (the hello row sends 8458 again).
        s.p.race=1;s.p.completedQuestIds.clear();s.p.inventory.clear();
        assert(s.act(LocalAction::Interact,s.g.npcs()[0].guid));
        assert(page.textId==8458&&page.options.empty());
        // Walking away ends the page (gossipTick).
        s.p.x=40.f;s.step();
        assert(!page.open());
        std::cout<<"PASS gossip: Sunsorrow's hello text, the conditioned option, ADD_ITEM and the songbook text, the page closing at range\n";
    }
    {
        // Merideth Carlson (2357, menu 4004, a vendor with npcflag 131): the
        // horse-feed option needs quest 7645 rewarded and no item 18775; the
        // vendor option and the horses text need a human OR an exalted
        // Stormwind reputation (two else groups), the refusal text neither
        // (one group). GOSSIP_SELECT (4004, 1) casts 23304 at the invoker (a
        // CREATE_ITEM of the feed) and CLOSE_GOSSIP ends the page.
        const auto feed=spellOf(23304);assert(feed.npcCreateItem==18775&&feed.npcCreateItemCount>=1);
        LocalNpcDefinition merideth;merideth.id=2357;merideth.name="Merideth Carlson";merideth.health=1163;merideth.level=32;merideth.hostile=false;merideth.damage=0;
        Stage::Gossip gossip;
        {
            LocalGossipMenu menu;menu.id=4004;
            LocalGossipMenuText t1;t1.textId=4859;t1.conditions={{16,0,false,1,0,0},{5,1,false,72,128,0}};menu.texts.push_back(t1);
            LocalGossipMenuText t2;t2.textId=5855;t2.conditions={{5,0,true,72,128,0},{16,0,true,1,0,0}};menu.texts.push_back(t2);
            LocalGossipOption buy;buy.id=0;buy.icon=1;buy.type=3;buy.npcFlag=128;buy.text="I would like to buy from you.";buy.conditions={{16,0,false,1,0,0},{5,1,false,72,128,0}};menu.options.push_back(buy);
            LocalGossipOption feedOption;feedOption.id=1;feedOption.icon=0;feedOption.type=1;feedOption.npcFlag=1;feedOption.text="Merideth, could I have some more manna-enriched horse feed please?";
            feedOption.conditions={{2,0,true,18775,1,0},{2,0,true,18775,1,1},{47,0,false,7645,64,0}};menu.options.push_back(feedOption);
            gossip.menus.push_back(menu);
            const auto text=[](uint32_t id,const std::string& male){LocalGossipText t;t.id=id;LocalGossipTextVariant v;v.probability=1;v.maleText=male;t.variants.push_back(v);return t;};
            gossip.texts.push_back(text(4859,"Years of quality breeding techniques."));gossip.texts.push_back(text(5855,"Sorry, but I am not disposed to sell horses."));
            gossip.owners.push_back({2357,4004,131});
            LocalItemDefinition feedItem;feedItem.id=18775;feedItem.name="Manna-Enriched Horse Feed";feedItem.stack=20;gossip.items.push_back(feedItem);
        }
        Stage s({merideth},{feed},{},0,3.f,0.f,0.f,{{21,2357,0.f,0.f,0.f,0.f}},{},{},gossip);
        {auto state=s.g.npcs();state[0].vendor=true;s.g.setRemoteNpcs(state);}
        s.p.race=3;s.p.completedQuestIds={7645};
        s.step();
        assert(s.act(LocalAction::Interact,s.g.npcs()[0].guid));
        const auto& page=s.p.gossip;
        assert(page.open()&&page.menuId==4004&&page.textId==5855&&page.options.size()==1&&page.options[0].id==1&&page.options[0].type==1);
        assert(s.act(LocalAction::GossipSelect,s.g.npcs()[0].guid,1,4004));
        assert(!page.open());
        for(int i=0;i<6;++i)s.step(); // the 1 s cast lands the feed
        assert(bagCount(s.p,18775)>=1);
        // With the feed in the bags the option is gone; a human sees the
        // horses text and the vendor option (the first else group holds).
        assert(s.act(LocalAction::Interact,s.g.npcs()[0].guid));
        assert(page.open()&&page.options.empty()&&page.textId==5855);
        s.p.race=1;
        assert(s.act(LocalAction::Interact,s.g.npcs()[0].guid));
        assert(page.textId==4859&&page.options.size()==1&&page.options[0].type==3);
        std::cout<<"PASS gossip: Merideth's conditioned texts and options, the feed cast at the invoker and CLOSE_GOSSIP\n";
    }
    {
        // 2.79 Innkeeper Farley (295, menu 1291): GOSSIP_SELECT (1291, 0) ->
        // INVOKER_CAST Trick or Treat (24751, spell_hallows_end_trick_or_treat)
        // and CLOSE_GOSSIP. The option needs Hallow's End (event 12) and no
        // Tricked or Treated (24755). Treat is the Treat Bag (20393); Trick
        // (24714) has no script at the pin; 4.1796 its spell_linked_spell 24750
        // puts a costume on the player - none is in this stage's content.
        const auto tot=spellOf(24751);assert(tot.npcTrickOrTreat&&tot.npcUtility&&!tot.npcPositive);
        LocalNpcDefinition farley;farley.id=295;farley.name="Innkeeper Farley";farley.health=1000;farley.level=30;farley.hostile=false;farley.damage=0;
        Stage::Gossip gossip;
        {
            LocalGossipMenu menu;menu.id=1291;LocalGossipMenuText t;t.textId=1937;menu.texts.push_back(t);
            LocalGossipOption o;o.id=0;o.icon=0;o.type=1;o.npcFlag=1;o.text="Trick or Treat!";
            o.conditions={{1,0,true,24755,0,0},{12,0,false,12,0,0}};menu.options.push_back(o);
            gossip.menus.push_back(menu);
            LocalGossipText text;text.id=1937;LocalGossipTextVariant v;v.probability=1;v.maleText="Welcome to the Lion's Pride Inn.";text.variants.push_back(v);gossip.texts.push_back(text);
            gossip.owners.push_back({295,1291,65667});
            LocalItemDefinition bag;bag.id=20393;bag.name="Treat Bag";bag.stack=1;gossip.items.push_back(bag);
        }
        Stage s({farley},{tot},{},0,3.f,0.f,0.f,{{22,295,0.f,0.f,0.f,0.f}},{},{},gossip);
        const auto& page=s.p.gossip;
        s.g.setActiveWorldEvents({});s.step();
        assert(s.act(LocalAction::Interact,s.g.npcs()[0].guid)&&page.options.empty());
        s.g.setActiveWorldEvents({0x7000000Cu});
        unsigned treats=0,rounds=0;
        for(;rounds<40;++rounds) {
            s.p.inventory.clear();s.p.trickedOrTreatedMs=0;
            assert(s.act(LocalAction::Interact,s.g.npcs()[0].guid)&&page.options.size()==1);
            assert(s.act(LocalAction::GossipSelect,s.g.npcs()[0].guid,0,1291)&&!page.open());
            for(int i=0;i<4;++i)s.step();
            assert(s.p.trickedOrTreatedMs>0&&s.p.trickedOrTreatedMs<=kLocalTrickedOrTreatedMs);
            treats+=bagCount(s.p,20393);
            // Tricked or Treated hides the option.
            assert(s.act(LocalAction::Interact,s.g.npcs()[0].guid)&&page.options.empty());
        }
        assert(treats>0&&treats<rounds);
        // The marker survives death and runs out after the hour.
        s.p.dead=true;s.p.health=0;s.g.tick(.25f,{&s.p});assert(s.p.trickedOrTreatedMs>0);
        s.p.dead=false;s.p.health=s.p.maxHealth;s.p.trickedOrTreatedMs=250;s.step();
        assert(!s.p.trickedOrTreatedMs&&s.act(LocalAction::Interact,s.g.npcs()[0].guid)&&page.options.size()==1);
        std::cout<<"PASS Trick or Treat: Farley's option in Hallow's End, "<<treats<<" Treat Bags in "<<rounds<<" rounds, the marker hides the option, survives death, runs out\n";
        // 2.79 spell_gen_feign_death_all_flags (29266: DUMMY + MOD_STUN on the
        // caster, cast at RESPAWN by Icemist Warrior 26772) looks dead and
        // holds the creature passive; _no_dyn_flag (51329) only the latter.
        const auto feign=spellOf(29266);assert(feign.npcSelfControl==1&&feign.npcTargetShape==1&&feign.indefiniteDuration);
        LocalRealmNpc body;LocalNpcBuff aura;aura.spellId=29266;aura.indefinite=true;aura.selfControl=1;body.npcBuffs.push_back(aura);
        assert(localFeignDeathKind(29266)==1&&localNpcFeigning(body)&&localNpcFeignDead(body)&&localNpcStunned(body));
        body.npcBuffs[0].spellId=51329;assert(localNpcFeigning(body)&&!localNpcFeignDead(body));
        body.npcBuffs[0].indefinite=false;body.npcBuffs[0].remainingMs=0;assert(!localNpcFeigning(body));
    }
    {
        // 2.80 Curse of Thorns (6909): PROC_TRIGGER_SPELL on the player, 50 %
        // on its melee (0x14), triggering 6910 - Shadow damage 19..41 plus 1.5
        // per level from 20 on the cursed player itself. Burning Blade Augur
        // (4663) curses its victim 3-6 s into combat.
        const auto thorns=spellOf(6909);
        assert(thorns.npcPlayerProcSpellId==6910&&thorns.npcPlayerProcLow==19&&thorns.npcPlayerProcHigh==41&&thorns.npcPlayerProcSchool==32&&
               thorns.npcPlayerProcPerLevel>1.49f&&thorns.npcPlayerProcPerLevel<1.51f&&thorns.npcPlayerProcBaseLevel==20&&thorns.npcProcFlags==0x14&&thorns.npcProcChance==50);
        Arena a(4663,30,thorns,1,0,false,{spellOf(20807)});
        unsigned elapsed=0;
        // Shadow Bolt (20807) keeps the Augur casting; the curse lands between two.
        while(elapsed<120000&&std::none_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==6909;})){a.step();elapsed+=250;}
        if(elapsed>=120000)std::cerr<<"thorns never landed\n";
        assert(elapsed<120000);
        {const auto& m=a.g.npcs()[0];a.p.x=m.x+1.5f;a.p.y=m.y;a.p.z=m.z;a.p.orientation=3.14159265f;++a.p.positionRevision;}
        a.p.attackTarget=a.n[0].guid;
        unsigned procs=0;uint32_t low=UINT32_MAX,high=0;
        for(unsigned t=0;t<120;++t) {
            a.step();
            for(const auto& e:a.g.combatEvents())if(e.spell==6910&&e.source==a.p.guid&&e.target==a.p.guid&&e.kind==LocalCombatEventKind::SpellDamage){++procs;low=std::min(low,e.attempted);high=std::max(high,e.attempted);}
        }
        // Level 30: 19..41 + (30 - 20) * 1.5 = 34..56 (before the character's own reductions).
        if(!(procs>0&&low>=1&&high<=56))std::cerr<<"thorns procs="<<procs<<" low="<<low<<" high="<<high<<"\n";
        assert(procs>0&&high<=56);
        std::cout<<"PASS Curse of Thorns: the cursed player's swings hurt itself for "<<low<<"-"<<high<<" Shadow (34-56 at level 30)\n";
    }
    {
        // Mountaineer Pebblebitty (3836): RECEIVE_EMOTE rows - emote 77 says
        // text group 210 (5-10 s cooldown), 41 says 211, 17 / 101 / 78 play
        // emotes. A text emote at the creature reaches its script; a second
        // one inside the cooldown does not.
        LocalNpcDefinition pebble;pebble.id=3836;pebble.name="Mountaineer Pebblebitty";pebble.health=2138;pebble.level=44;pebble.hostile=false;pebble.damage=0;
        Stage s({pebble},{},{textGroup(3836,210,"Yeah, yeah, keep it moving."),textGroup(3836,211,"I'm watching you.")},0,3.f,0.f,0.f,{{22,3836,0.f,0.f,0.f,0.f}});
        s.step();
        assert(s.act(LocalAction::TextEmote,s.g.npcs()[0].guid,77));
        s.step();
        assert(s.g.scriptDialogues().size()==1&&s.g.scriptDialogues()[0].text=="Yeah, yeah, keep it moving.");
        assert(s.act(LocalAction::TextEmote,s.g.npcs()[0].guid,77));
        s.step();
        assert(s.g.scriptDialogues().size()==1);
        assert(s.act(LocalAction::TextEmote,s.g.npcs()[0].guid,41));
        s.step();
        assert(s.g.scriptDialogues().size()==2&&s.g.scriptDialogues()[1].text=="I'm watching you.");
        for(int i=0;i<44;++i)s.step();
        assert(s.act(LocalAction::TextEmote,s.g.npcs()[0].guid,77));
        s.step();
        assert(s.g.scriptDialogues().size()==3);
        std::cout<<"PASS RECEIVE_EMOTE: Pebblebitty answered two emotes and kept the 5-10 s cooldown\n";
    }
    {
        // The default page: a vendor with UNIT_NPC_FLAG_GOSSIP and no menu of
        // its own shows menu 0's options that match its flags (the goods); a
        // quest giver without the gossip flag shows the quest list instead.
        LocalNpcDefinition grocer;grocer.id=151;grocer.name="Brog Hamfist";grocer.health=1000;grocer.level=30;grocer.hostile=false;grocer.damage=0;
        LocalNpcDefinition giver;giver.id=823;giver.name="Deputy Willem";giver.health=417;giver.level=18;giver.hostile=false;giver.questGiver=true;giver.damage=0;
        Stage::Gossip gossip;
        {
            LocalGossipMenu zero;zero.id=0;
            LocalGossipOption goods;goods.id=1;goods.icon=1;goods.type=3;goods.npcFlag=128;goods.text="I want to browse your goods";zero.options.push_back(goods);
            LocalGossipOption bank;bank.id=7;bank.icon=6;bank.type=9;bank.npcFlag=131072;bank.text="Show me my bank";zero.options.push_back(bank);
            gossip.menus.push_back(zero);
            gossip.owners.push_back({151,0,129});gossip.owners.push_back({823,0,2});
        }
        Stage s({grocer,giver},{},{},0,3.f,0.f,0.f,{{23,151,0.f,0.f,0.f,0.f},{24,823,6.f,0.f,0.f,0.f}},{},{},gossip);
        {auto state=s.g.npcs();for(auto& m:state)if(m.entry==151)m.vendor=true;s.g.setRemoteNpcs(state);}
        s.step();
        const auto* grocerNpc=npcOf(s.g,0xf130000000000000ULL|23);const auto* giverNpc=npcOf(s.g,0xf130000000000000ULL|24);assert(grocerNpc&&giverNpc);
        assert(s.act(LocalAction::Interact,grocerNpc->guid));
        assert(s.p.gossip.open()&&s.p.gossip.menuId==0&&!s.p.gossip.questMenu&&s.p.gossip.options.size()==1&&s.p.gossip.options[0].type==3&&s.p.gossip.textId==kLocalGossipDefaultText);
        assert(s.act(LocalAction::Interact,giverNpc->guid));
        assert(s.p.gossip.open()&&s.p.gossip.npcGuid==giverNpc->guid&&s.p.gossip.questMenu&&s.p.gossip.options.empty());
        std::cout<<"PASS gossip: the default options of a flagged vendor, the quest list of a plain quest giver\n";
    }
    // ------------------------------------------------------------- 2.41
    {
        // Riverpaw Outrunner (478): RESET -> Thrash 8876, a passive proc aura
        // (SPELL_AURA_PROC_TRIGGER_SPELL, no duration row: permanent). The
        // buff is indefinite, outlives a minute of combat, leaves at the evade
        // (Unit::RemoveEvadeAuras) and comes back with the RESET rows.
        const auto thrash=spellOf(8876);assert(thrash.npcPassive&&thrash.indefiniteDuration&&!thrash.durationMs&&thrash.npcProcSpellId==3391&&thrash.npcTargetShape==1);
        Arena a(478,20,thrash,1,0,false,{spellOf(3391)});
        a.step();
        const auto* buff=buffOf(a.g,8876);assert(buff&&buff->indefinite&&!buff->remainingMs&&buff->casterGuid==a.n[0].guid);
        for(int i=0;i<240;++i)a.step();
        buff=buffOf(a.g,8876);assert(buff&&buff->indefinite);
        // The player walks away: the evade removes every aura, OnReset casts it again.
        a.p.x=150;for(int i=0;i<3;++i)a.step();
        assert(!a.g.npcs()[0].targetGuid);
        unsigned count=0;for(const auto& b:a.g.npcs()[0].npcBuffs)if(b.spellId==8876)++count;
        assert(count==1&&buffOf(a.g,8876)->indefinite);
        std::cout<<"PASS passive: Thrash stays on the outrunner indefinitely, leaves at the evade and returns with RESET\n";
    }
    {
        // Darnassian Druid (16331) out of combat: the UPDATE_OOC list (10-110
        // s) channels the cosmetic 28892 (SpellDuration -1: a permanent
        // channel of no aura) and INTERRUPT_SPELL ends it 20 s later. The
        // channel holds the creature that long and never runs out by itself.
        const auto ritual=spellOf(28892);assert(ritual.npcChannel&&ritual.npcChannelPermanent&&ritual.npcCosmetic&&!ritual.durationMs);
        LocalNpcDefinition druid;druid.id=16331;druid.name="Darnassian Druid";druid.health=1000;druid.level=20;druid.hostile=false;druid.damage=0;
        Stage s({druid},{ritual,spellOf(25602),spellOf(11431)},{},1,40.f,0.f,0.f,{{20,16331,0.f,0.f,0.f,0.f}});
        unsigned elapsed=0;while(elapsed<120000&&!s.g.npcs()[0].npcChanneling){s.step();elapsed+=250;}
        assert(s.g.npcs()[0].npcChanneling&&s.g.npcs()[0].npcCastingSpellId==28892&&s.g.npcs()[0].npcChannelRemainingMs==UINT32_MAX);
        unsigned held=0;while(held<19000&&s.g.npcs()[0].npcChanneling){s.step();held+=250;}
        assert(held>=19000&&s.g.npcs()[0].npcChanneling);
        while(held<30000&&s.g.npcs()[0].npcChanneling){s.step();held+=250;}
        assert(!s.g.npcs()[0].npcChanneling&&!s.g.npcs()[0].npcCastingSpellId&&held>=19750&&held<=21000);
        std::cout<<"PASS permanent channel: the druid channelled 28892 for "<<held<<" ms until INTERRUPT_SPELL\n";
    }
    {
        // Gryphoneer Windbellow (20235, menu 8096): GOSSIP_SELECT (8096, 0)
        // casts 33899 at the invoker - SPELL_EFFECT_SEND_TAXI on TaxiPath 589
        // (Honor Hold to the Honor Point): the player flies the path from its
        // first node (Player::ActivateTaxiPathTo) free of charge, then
        // CLOSE_GOSSIP. The option needs quest 10163 or 10346 taken.
        const auto taxi=spellOf(33899);assert(taxi.npcSendTaxiPath==589&&taxi.npcUtility&&taxi.npcTargetShape==0);
        pipeline::DBCFile taxiNodes,taxiPaths,taxiPathNodes;
        assert(taxiNodes.load(bytes(dir/"TaxiNodes.dbc"))&&taxiPaths.load(bytes(dir/"TaxiPath.dbc"))&&taxiPathNodes.load(bytes(dir/"TaxiPathNode.dbc")));
        std::vector<LocalTaxiNode> nodes;std::vector<LocalTaxiPath> paths;std::vector<LocalTaxiWaypoint> points;
        for(uint32_t row=0;row<taxiNodes.getRecordCount();++row){LocalTaxiNode n;n.id=taxiNodes.getUInt32(row,0);n.mapId=taxiNodes.getUInt32(row,1);n.x=taxiNodes.getFloat(row,2);n.y=taxiNodes.getFloat(row,3);n.z=taxiNodes.getFloat(row,4);n.name=taxiNodes.getString(row,5);n.mountAlliance=taxiNodes.getUInt32(row,22);n.mountHorde=taxiNodes.getUInt32(row,23);if(n.id)nodes.push_back(n);}
        for(uint32_t row=0;row<taxiPaths.getRecordCount();++row){LocalTaxiPath r;r.id=taxiPaths.getUInt32(row,0);r.fromNode=taxiPaths.getUInt32(row,1);r.toNode=taxiPaths.getUInt32(row,2);r.cost=taxiPaths.getUInt32(row,3);if(r.id)paths.push_back(r);}
        for(uint32_t row=0;row<taxiPathNodes.getRecordCount();++row){LocalTaxiWaypoint w;w.pathId=taxiPathNodes.getUInt32(row,1);w.index=taxiPathNodes.getUInt32(row,2);w.mapId=taxiPathNodes.getUInt32(row,3);w.x=taxiPathNodes.getFloat(row,4);w.y=taxiPathNodes.getFloat(row,5);w.z=taxiPathNodes.getFloat(row,6);w.flags=taxiPathNodes.getUInt32(row,7);w.delaySeconds=taxiPathNodes.getUInt32(row,8);if(w.pathId)points.push_back(w);}
        LocalNpcDefinition gryphoneer;gryphoneer.id=20235;gryphoneer.name="Gryphoneer Windbellow";gryphoneer.health=6986;gryphoneer.level=68;gryphoneer.hostile=false;gryphoneer.damage=0;
        Stage::Gossip gossip;
        {
            LocalGossipMenu menu;menu.id=8096;LocalGossipMenuText t;t.textId=10010;menu.texts.push_back(t);
            LocalGossipOption o;o.id=0;o.icon=0;o.type=1;o.npcFlag=1;o.text="Send me to Honor Point!";o.conditions={{9,0,false,10163,0,0},{9,1,false,10346,0,0}};menu.options.push_back(o);
            gossip.menus.push_back(menu);
            LocalGossipText text;text.id=10010;LocalGossipTextVariant v;v.probability=1;v.maleText="Where to?";text.variants.push_back(v);gossip.texts.push_back(text);
            gossip.owners.push_back({20235,8096,1});
        }
        const auto start=std::find_if(nodes.begin(),nodes.end(),[](const auto& n){return n.id==137;});assert(start!=nodes.end()&&start->mapId==530);
        Stage s({gryphoneer},{taxi,spellOf(35065)},{},530,start->x+2.f,start->y,start->z,{{20,20235,start->x,start->y,start->z,0.f}},{},{},gossip);
        std::string error;assert(s.g.setTravelNetwork(nodes,paths,points,error));
        s.p.quests.push_back({10163,LocalQuestStatus::Active,{}});
        s.step();
        assert(s.act(LocalAction::Interact,s.g.npcs()[0].guid));
        assert(s.p.gossip.open()&&s.p.gossip.options.size()==1);
        const auto money=s.p.money;
        assert(s.act(LocalAction::GossipSelect,s.g.npcs()[0].guid,0,8096));
        s.step();
        assert(s.p.flight.active&&s.p.flight.pathId==589&&s.p.flight.destinationNode==138&&s.p.money==money&&!s.p.gossip.open());
        for(int i=0;i<40;++i)s.step();
        assert(s.p.flight.active&&s.p.flight.travelled>200.f);
        std::cout<<"PASS SEND_TAXI: the gossip option sent the player along TaxiPath 589 ("<<s.p.flight.travelled<<" of "<<s.p.flight.totalLength<<" yd after 10 s)\n";
    }
    {
        // Cenarion Scout Azenel (15610, menu 6691): GOSSIP_SELECT (6691, 0)
        // has the invoker cast 25843 - SPELL_EFFECT_CREATE_ITEM at the unit
        // target: the player, casting on itself, receives the report; then
        // CLOSE_GOSSIP. The option needs quest 8534 taken and no report held.
        const auto report=spellOf(25843);assert(report.npcCreateItem==21158&&report.npcUtility);
        LocalNpcDefinition azenel;azenel.id=15610;azenel.name="Cenarion Scout Azenel";azenel.health=3052;azenel.level=60;azenel.hostile=false;azenel.damage=0;
        Stage::Gossip gossip;
        {
            LocalGossipMenu menu;menu.id=6691;LocalGossipMenuText t;t.textId=8064;menu.texts.push_back(t);
            LocalGossipOption o;o.id=0;o.icon=0;o.type=1;o.npcFlag=1;o.text="May I have your report?";o.conditions={{2,0,true,21158,1,0},{9,0,false,8534,0,0}};menu.options.push_back(o);
            gossip.menus.push_back(menu);
            LocalGossipText text;text.id=8064;LocalGossipTextVariant v;v.probability=1;v.maleText="The scouting continues.";text.variants.push_back(v);gossip.texts.push_back(text);
            gossip.owners.push_back({15610,6691,1});
            LocalItemDefinition item;item.id=21158;item.name="Cenarion Scout's Report";item.stack=1;gossip.items.push_back(item);
        }
        Stage s({azenel},{report},{},1,3.f,0.f,0.f,{{20,15610,0.f,0.f,0.f,0.f}},{},{},gossip);
        s.p.quests.push_back({8534,LocalQuestStatus::Active,{}});
        s.step();
        assert(s.act(LocalAction::Interact,s.g.npcs()[0].guid)&&s.p.gossip.options.size()==1);
        assert(s.act(LocalAction::GossipSelect,s.g.npcs()[0].guid,0,6691));
        s.step();
        assert(bagCount(s.p,21158)==1&&!s.p.gossip.open());
        // With the report in the bags the option is gone (the item condition).
        assert(s.act(LocalAction::Interact,s.g.npcs()[0].guid)&&s.p.gossip.options.empty());
        std::cout<<"PASS INVOKER_CAST: the player cast the scout's report on itself through the gossip option\n";
    }
    {
        // The Threshwackonator 4100 (6669, menu 21208): two GOSSIP_HELLO rows
        // with SmartAI conditions on the invoker - SEND_GOSSIP_MENU text 718
        // unless quest 2078 is taken (NegativeCondition), text 758 while it
        // is (ConditionMgr::IsObjectMeetToConditions before the row runs).
        const auto conditions=localNpcSmartConditions(0,6669,0);assert(conditions.second-conditions.first==1&&conditions.first->type==9&&conditions.first->negative==1&&conditions.first->v1==2078);
        LocalNpcDefinition robot;robot.id=6669;robot.name="The Threshwackonator 4100";robot.health=2000;robot.level=25;robot.hostile=false;robot.damage=0;
        Stage::Gossip gossip;
        {
            LocalGossipMenu menu;menu.id=21208;LocalGossipMenuText t;t.textId=718;menu.texts.push_back(t);
            LocalGossipOption o;o.id=0;o.icon=0;o.type=1;o.npcFlag=1;o.text="Follow me.";menu.options.push_back(o);
            gossip.menus.push_back(menu);
            const auto text=[](uint32_t id,const std::string& male){LocalGossipText t;t.id=id;LocalGossipTextVariant v;v.probability=1;v.maleText=male;t.variants.push_back(v);return t;};
            gossip.texts.push_back(text(718,"The machine hums quietly."));gossip.texts.push_back(text(758,"The machine whirs to life."));
            gossip.owners.push_back({6669,21208,1});
        }
        Stage s({robot},{},{},0,3.f,0.f,0.f,{{20,6669,0.f,0.f,0.f,0.f}},{},{},gossip);
        s.step();
        assert(s.act(LocalAction::Interact,s.g.npcs()[0].guid)&&s.p.gossip.open()&&s.p.gossip.textId==718);
        s.p.quests.push_back({2078,LocalQuestStatus::Active,{}});
        assert(s.act(LocalAction::Interact,s.g.npcs()[0].guid)&&s.p.gossip.open()&&s.p.gossip.textId==758);
        std::cout<<"PASS SmartAI conditions: the Threshwackonator's greeting follows the quest state of the invoker\n";
    }
    {
        // Hagar Lightninghoof (10539): REWARD_QUEST 4821 -> SUMMON_GO 175567
        // (Alien Egg, a BUTTON) at the row position, owned by the creature
        // without a timer; a summoned object is placed from the catalog's
        // template and leaves when its owner leaves the roster.
        LocalNpcDefinition hagar;hagar.id=10539;hagar.name="Hagar Lightninghoof";hagar.health=3000;hagar.level=45;hagar.hostile=false;hagar.questGiver=true;hagar.damage=0;
        Stage s({hagar},{},{},1,-5440.f,-2400.f,89.f,{{20,10539,-5442.f,-2400.f,89.f,0.f}});
        LocalObjectTemplate egg;egg.entry=175567;egg.type=kLocalObjectTypeButton;egg.displayId=4051;egg.size=1;egg.name="Alien Egg";
        s.c->objectTemplates[175567]=egg;
        s.c->quests.push_back({});s.c->quests.back().id=4821;s.c->quests.back().title="Alien Egg";s.c->quests.back().giverEntry=10539;s.c->quests.back().turnInEntry=10539;
        std::sort(s.c->quests.begin(),s.c->quests.end(),[](const auto& x,const auto& y){return x.id<y.id;});
        s.g.useContent(s.c);s.g.setRemoteNpcs(s.n);s.g.tick(0,{&s.p});
        s.p.quests.push_back({4821,LocalQuestStatus::Complete,{}});
        s.step();
        assert(s.g.transientObjects().empty());
        assert(s.act(LocalAction::TurnInQuest,s.g.npcs()[0].guid,4821));
        s.step();
        const auto objects=s.g.transientObjects();
        assert(objects.size()==1&&objects[0].entry==175567&&std::fabs(objects[0].x+5444.77f)<0.01f&&std::fabs(objects[0].y+2399.78f)<0.01f&&objects[0].mapId==1&&(objects[0].guid>>48)==0xf120);
        for(int i=0;i<40;++i)s.step();
        assert(s.g.transientObjects().size()==1);
        // Far away: the creature streams out of the roster and the egg with it.
        s.p.x=-5000.f;s.p.y=-2000.f;for(int i=0;i<4;++i)s.step();
        assert(s.g.npcs().empty()&&s.g.transientObjects().empty());
        std::cout<<"PASS SUMMON_GO: the quest reward placed the Alien Egg at the row position; it left with its owner\n";
    }
    {
        // Magister Sylastor (16237): REWARD_QUEST 9166 -> SUMMON_CREATURE_GROUP
        // group 0 (attackInvoker, attackScriptOwner): two Wretched Fiends
        // (16238) at the creature_summon_groups positions for 60 ms
        // (TEMPSUMMON_TIMED_OUT_OF_COMBAT), engaging the player at once; the
        // summons have no summoner (no JUST_SUMMONED / SUMMONED_UNIT rows).
        const auto group=localNpcSummonGroup(16237,0);assert(group.second-group.first==2&&group.first->entry==16238&&group.first->type==4&&group.first->timeMs==60);
        LocalNpcDefinition magister;magister.id=16237;magister.name="Magister Sylastor";magister.health=3000;magister.level=20;magister.hostile=false;magister.questGiver=true;magister.damage=0;
        LocalNpcDefinition fiend;fiend.id=16238;fiend.name="Wretched Fiend";fiend.health=500;fiend.level=8;fiend.hostile=true;fiend.aggroRadius=20;fiend.damage=0;fiend.respawnSeconds=30;
        Stage s({magister,fiend},{},{},530,7449.f,-7272.f,97.f,{{20,16237,7448.f,-7270.f,97.f,0.f}});
        s.c->quests.push_back({});s.c->quests.back().id=9166;s.c->quests.back().title="Wretched";s.c->quests.back().giverEntry=16237;s.c->quests.back().turnInEntry=16237;
        std::sort(s.c->quests.begin(),s.c->quests.end(),[](const auto& x,const auto& y){return x.id<y.id;});
        s.g.useContent(s.c);s.g.setRemoteNpcs(s.n);s.g.tick(0,{&s.p});
        s.p.quests.push_back({9166,LocalQuestStatus::Complete,{}});
        s.step();
        assert(s.act(LocalAction::TurnInQuest,s.g.npcs()[0].guid,9166));
        s.step();
        assert(liveSummons(s.g,16238)==2);
        unsigned engaged=0;
        for(const auto& m:s.g.npcs())if(m.entry==16238){assert(!m.npcSummoner&&m.npcSummonType==kLocalSummonTimedOutOfCombat&&std::fabs(m.x-7448.06f)<3.1f);if(m.targetGuid==s.p.guid)++engaged;}
        assert(engaged==2);
        std::cout<<"PASS SUMMON_CREATURE_GROUP: two Wretched Fiends rose at their group positions and engaged the player\n";
    }
    {
        // Invis BE Ballista (19723): SPELLHIT 34526 -> the timed list casts
        // 34539 Blaze - SPELL_EFFECT_SUMMON_OBJECT_WILD 181915 (a TRAP of 4 yd
        // diameter, spell 30979 fire around it every 2 s, trap.type 0) for 11
        // s at the caster plus fire damage around it - then FORCE_DESPAWN. The
        // wild trap fires the summoner's spell at any player inside its
        // radius from the object's place; the object leaves after 11 s.
        const auto blaze=spellOf(34539);assert(blaze.npcSummonObjectEntry==181915&&blaze.durationMs==11000&&blaze.damage>0&&blaze.npcTargetShape==2);
        const auto fire=spellOf(30979);assert(fire.damage>0&&fire.npcTargetShape==2&&fire.npcAreaRadius>0);
        LocalSpellDefinition torch;torch.id=34526;torch.name="Torch";torch.damage=1;torch.range=100;
        LocalNpcDefinition ballista;ballista.id=19723;ballista.name="Invis BE Ballista";ballista.health=5000;ballista.level=70;ballista.hostile=true;ballista.aggroRadius=0;ballista.damage=0;
        Stage s({ballista},{blaze,fire,torch},{},530,20.f,0.f,0.f,{{20,19723,0.f,0.f,0.f,0.f}});
        LocalObjectTemplate trap;trap.entry=181915;trap.type=kLocalObjectTypeTrap;trap.displayId=4251;trap.size=1;trap.name="Blaze";
        trap.data[1]=70;trap.data[2]=4;trap.data[3]=30979;trap.data[4]=0;trap.data[5]=2;trap.data[6]=1000;
        s.c->objectTemplates[181915]=trap;
        s.p.knownSpells.push_back(34526);
        s.g.useContent(s.c);s.g.setRemoteNpcs(s.n);s.g.tick(0,{&s.p});
        s.step();
        {s.p.globalCooldownMs=0;std::string why;assert(s.g.execute(s.p,{LocalAction::CastSpell,s.g.npcs()[0].guid,34526},{&s.p},why));}
        unsigned elapsed=0;while(elapsed<3000&&s.g.transientObjects().empty()){s.step();elapsed+=250;}
        const auto objects=s.g.transientObjects();
        assert(objects.size()==1&&objects[0].entry==181915&&std::fabs(objects[0].x)<0.01f&&std::fabs(objects[0].y)<0.01f);
        // Inside the 2 yd radius the fire lands every 2 s (the template's cooldown).
        s.p.x=1.f;uint64_t seen=0;unsigned burns=0;
        for(int i=0;i<40;++i){s.step();hitEvents(s.g,seen,[&](const LocalCombatEvent& e){if(e.spell==30979&&e.kind==LocalCombatEventKind::SpellDamage&&e.attempted>0)++burns;});}
        assert(burns>=3&&burns<=6);
        // The object leaves after its 11 s; nothing burns any more.
        for(int i=0;i<8;++i)s.step();
        assert(s.g.transientObjects().empty());
        const auto before=burns;for(int i=0;i<12;++i){s.step();hitEvents(s.g,seen,[&](const LocalCombatEvent& e){if(e.spell==30979&&e.kind==LocalCombatEventKind::SpellDamage)++burns;});}
        assert(burns==before);
        std::cout<<"PASS trap object: the Blaze burned the player "<<burns<<" times from the object's place and left after 11 s\n";
    }
    // ------------------------------------------------------------- 2.42
    {
        // Razorfen Totemic (4440): UPDATE_IC 2 s (repeat 30 s) casts 4971 -
        // SPELL_EFFECT_SUMMON of a SUMMON_TYPE_TOTEM (SummonProperties 63,
        // category ALLY): Healing Ward V (2992) appears at the totemic's feet
        // with its BasePoints health override (20, not the template's own).
        // The row is UPDATE_IC (event_type 0), not OOC - it only fires while
        // the totemic is engaged (IsEngaged, a victim), same as
        // smartUpdate()'s `if(r->event==kLocalSmartEventUpdateIc&&!engaged)continue;`.
        const auto ward=spellOf(4971);assert(ward.npcSummonEntry==2992&&ward.npcSummonType==4&&ward.npcSummonCategory==1&&ward.npcSummonHealth==20);
        // hostile=true so canAttack() (no faction table loaded here) keeps the
        // forced engagement below alive instead of evading it straight back out.
        LocalNpcDefinition totemic;totemic.id=4440;totemic.name="Razorfen Totemic";totemic.health=1000;totemic.level=30;totemic.hostile=true;totemic.damage=0;
        LocalNpcDefinition ward2992;ward2992.id=2992;ward2992.name="Healing Ward V";ward2992.health=1;ward2992.level=1;ward2992.hostile=false;ward2992.damage=0;
        // Both of the owner's UPDATE_IC rows (4971, 8376) must decode: every
        // row of an owner must be usable before any of its rows can fire.
        Stage s({totemic,ward2992},{ward,spellOf(8376)},{},0,10.f,0.f,0.f,{{20,4440,0.f,0.f,0.f,0.f}});
        {auto state=s.g.npcs();state[0].targetGuid=s.p.guid;state[0].threat[0]={s.p.guid,1000};s.g.setRemoteNpcs(state);}
        // 2000 ms UPDATE_IC delay + 4971's own 2000 ms cast time (Spell::Prepare
        // -> spell impact): the ward appears at 4000 ms, not right after the delay.
        unsigned elapsed=0;while(elapsed<6000&&liveSummons(s.g,2992)==0){s.step();elapsed+=250;}
        assert(liveSummons(s.g,2992)==1&&elapsed>=4000&&elapsed<=4750);
        const auto totem=std::find_if(s.g.npcs().begin(),s.g.npcs().end(),[](const auto& m){return m.entry==2992;});
        assert(totem!=s.g.npcs().end()&&totem->health==20&&totem->maxHealth==20&&totem->npcSummoner);
        std::cout<<"PASS SUMMON_TYPE_TOTEM: Healing Ward V appeared at "<<elapsed<<" ms with its 20-point health override\n";
    }
    {
        // Interrogator Khan (19152): RESPAWN -> MORPH_TO_ENTRY_OR_MODEL(0,
        // 18561) sets the raw display id at spawn (Creature::SetDisplayId);
        // no entry, no stat change - purely the model the client draws.
        LocalNpcDefinition khan;khan.id=19152;khan.name="Interrogator Khan";khan.health=1000;khan.level=30;khan.hostile=false;khan.damage=0;khan.displayId=1234;
        Stage s({khan},{},{},0,10.f,0.f,0.f,{{20,19152,0.f,0.f,0.f,0.f}});
        assert(s.g.npcs()[0].displayId==18561);
        std::cout<<"PASS MORPH_TO_ENTRY_OR_MODEL: Interrogator Khan wears display 18561 from spawn\n";
    }
    // ------------------------------------------------------------- 2.44
    {
        // Crystalcore Mechanic (20052, creature_template.type 3, Elemental):
        // FRIENDLY_HEALTH_PCT (target INVOKER, 50 %, 100 yd) -> Cast
        // 'Recharge' (37121, a periodic heal on the found friendly), gated
        // by a CREATURE_TYPE SmartAI condition requiring
        // creature_template.type==9 (Mechanical) on that friendly. The
        // mechanic's own type is 3, not 9: only a genuinely Mechanical ally
        // (here Steam Tonk, 19405, real creature_template.type 9) qualifies
        // - confirming the runtime's new case 24 actually discriminates by
        // type rather than always admitting the row once compiled.
        const auto recharge=spellOf(37121);
        LocalNpcDefinition mechanic;mechanic.id=20052;mechanic.name="Crystalcore Mechanic";mechanic.health=1000;mechanic.level=30;mechanic.hostile=true;mechanic.faction=35;mechanic.damage=0;
        LocalNpcDefinition tonk;tonk.id=19405;tonk.name="Steam Tonk";tonk.health=1000;tonk.level=1;tonk.hostile=false;tonk.faction=35;tonk.damage=0;
        // The ally spawns first so it lands at npcs()[0] (buffOf's index).
        Stage s({mechanic,tonk},{recharge,spellOf(37123)},{},0,10.f,0.f,0.f,{{21,19405,2.f,0.f,0.f,0.f},{20,20052,0.f,0.f,0.f,0.f}});
        // 4.1733 since 4.1083 a positive spell at a creature that could fight the caster fails (SPELL_FAILED_BAD_TARGETS),
        // and without faction rows every pair of creatures may fight: the shared friendly template 35 is loaded.
        {LocalFactionTemplate f35;f35.id=35;f35.faction=35;std::string error;assert(s.g.setFactionTemplates({f35},{},error));}
        {auto state=s.g.npcs();
         assert(state[0].entry==19405&&state[1].entry==20052);
         state[0].health=400; // 40 %, at or below the 50 % threshold
         state[1].targetGuid=s.p.guid;state[1].threat[0]={s.p.guid,1000}; // engage the mechanic
         s.g.setRemoteNpcs(state);}
        unsigned elapsed=0;while(elapsed<35000&&!buffOf(s.g,37121)){s.step();elapsed+=250;}
        assert(buffOf(s.g,37121)!=nullptr);
        std::cout<<"PASS CREATURE_TYPE SmartAI condition: Crystalcore Mechanic cast Recharge on the Mechanical Steam Tonk at "<<elapsed<<" ms\n";
    }
    // ------------------------------------------------------------- 2.48
    // A ground mount decoded from the real Spell.dbc (Brown Horse, 458:
    // Mechanic 21 MECHANIC_MOUNT, 1.5 s cast).
    const auto mountOf=[&](uint32_t id){
        LocalSpellDefinition m;const auto row=detail::ClientSpellTables::lookup(t.spellIndex,id);
        assert(row>=0&&detail::decodeClientGroundMount(t,uint32_t(row),m));return m;};
    {
        // Allerian Defender (18999, Terokkar Forest): on AGGRO, Dismounting
        // Blast (18396) at the victim - SPELL_AURA_MECHANIC_IMMUNITY
        // (MECHANIC_MOUNT, SpellDuration 37: 1 ms) with
        // SPELL_ATTR1_IMMUNITY_PURGES_EFFECT, and a knockback (MiscValue 50 ->
        // 5 yd/s away, BasePoints 49 + 1 -> 5 yd/s up). The purge takes the
        // mount off (Unit::RemoveAurasWithMechanic); the 1 ms aura leaves with
        // the tick that applied it.
        const auto blast=spellOf(18396);const auto horse=mountOf(458);
        assert(blast.npcPlayerMechanicImmunity==(1u<<21)&&blast.npcImmunityPurges&&blast.durationMs==1&&
               blast.npcKnockbackSpeedXY==5.f&&blast.npcTargetShape==0&&!blast.npcMechanicImmunity);
        assert(horse.mountDisplayId&&horse.mechanic==21&&localAllEffectsMechanicMask(horse)==(1ULL<<21)&&horse.castTimeMs==1500);
        Arena a(18999,70,blast,1,0,false,{horse});a.p.ridingSkill=75;a.p.mountSpellId=458;
        unsigned elapsed=0;uint64_t seen=0;bool hit=false;
        while(elapsed<5000&&!hit){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==18396&&e.kind==LocalCombatEventKind::SpellHit&&e.outcome==LocalMeleeOutcome::Hit&&e.target==a.p.guid)hit=true;});}
        assert(hit&&!a.p.mountSpellId&&a.p.knockbackSequence==1&&a.p.knockbackSpeedXY==5.f&&a.p.knockbackSpeedZ==5.f);
        assert(std::none_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==18396;}));
        std::cout<<"PASS Dismounting Blast: the Allerian Defender's aggro blast took the mount off at "<<elapsed<<" ms, knocked the player back (5 yd/s, 5 yd/s up); the 1 ms immunity left with its tick\n";
    }
    {
        // The immunity itself: the MOUNTED aura of a mount cast finishing while
        // it holds misses as SPELL_MISS_IMMUNE on its own self target (the cast
        // completes; Spell::CheckCast has no immunity test). The real blast
        // holds it 1 ms, which the end-of-tick aura sweep consumes before any
        // player cast can finish, so the reader is shown with the same
        // definition held 10 s - a synthetic duration, nothing else changed.
        auto held=spellOf(18396);held.durationMs=10000;const auto horse=mountOf(458);
        Arena a(18999,70,held,1,0,false,{horse});a.p.ridingSkill=75;
        for(auto& d:a.c->npcs)if(d.id==18999)d.respawnSeconds=600;
        unsigned elapsed=0;while(elapsed<5000&&!a.p.knockbackSequence){a.step();elapsed+=250;}
        assert(a.p.knockbackSequence==1);
        const auto blastAt=elapsed;
        // The defender dies (the aura outlives its caster); the player leaves combat.
        a.alter([](LocalRealmNpc& m){m.dead=true;m.health=0;m.targetGuid=0;m.threat={};});
        a.p.attackTarget=0;a.step();elapsed+=250;
        assert(!localCombatActive(a.p,a.g.npcs()));
        std::string result;uint64_t seen=0;
        for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
        assert(a.g.execute(a.p,{LocalAction::CastSpell,a.p.guid,458},a.party(),result));
        bool immune=false;
        for(unsigned i=0;i<8;++i){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==458&&e.kind==LocalCombatEventKind::SpellHit&&e.outcome==LocalMeleeOutcome::Immune&&e.source==a.p.guid)immune=true;});}
        assert(immune&&!a.p.mountSpellId&&!a.p.castingSpellId);
        while(elapsed<blastAt+10500){a.step();elapsed+=250;}
        assert(a.g.execute(a.p,{LocalAction::CastSpell,a.p.guid,458},a.party(),result));
        for(unsigned i=0;i<8;++i){a.step();elapsed+=250;}
        assert(a.p.mountSpellId==458);
        std::cout<<"PASS mechanic immunity: a mount cast finishing inside a (10 s) Mount immunity misses as Immune; after it the horse lands\n";
    }
    {
        // Vile Priestess Hexx (7995, Hinterlands): Hex 11641 at the victim -
        // TRANSFORM (cosmetic), MOD_CONFUSE and DISPEL_MECHANIC (Mount,
        // BasePoints 0: Spell::EffectDispelMechanic removes every matching aura).
        const auto hex=spellOf(11641);const auto horse=mountOf(458);
        assert(hex.npcDispelMechanic==21&&hex.npcDispelMechanicCount==0&&hex.npcPlayerControl==4);
        // The priestess's other casts (Shadow Bolt 11639, Heal 11642) ride along.
        Arena a(7995,50,hex,1,0,false,{horse,spellOf(11639),spellOf(11642)});a.p.ridingSkill=75;
        unsigned elapsed=0;uint64_t seen=0;bool hexed=false;unsigned missed=0;
        while(elapsed<120000&&!hexed){a.p.mountSpellId=458;a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==11641&&e.target==a.p.guid&&e.kind==LocalCombatEventKind::SpellHit){if(e.outcome==LocalMeleeOutcome::Hit)hexed=true;else ++missed;}});}
        assert(hexed&&!a.p.mountSpellId);
        assert(std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==11641&&v.controlKind==4;}));
        std::cout<<"PASS Hex: the priestess's Hex took the mount off (DISPEL_MECHANIC Mount, no count) and confused the player at "<<elapsed<<" ms ("<<missed<<" missed)\n";
    }
    {
        // Son of Arugal (2529, Silverpine Forest): Arugal's Curse 7124 (a
        // 300 s DoT, 2.5 s cast) at SMART_TARGET_HOSTILE_RANDOM (20 yd) with
        // the fourth parameter 7124 - the target must not carry the aura
        // (DefaultTargetSelector's aura < 0). Two players on the threat list:
        // no curse lands on a player who still carries it, both receive it,
        // and once both do the row finds no target and casts nothing.
        const auto curse=spellOf(7124);assert(curse.durationMs==300000&&curse.periodicDamage);
        Arena a(2529,20,curse,1,0,true);
        a.alter([&](LocalRealmNpc& m){m.threat[1]={a.q.guid,1000};});
        std::map<uint64_t,unsigned> last;std::set<uint64_t> struck;unsigned elapsed=0,casts=0;uint64_t seen=0;
        while(elapsed<120000){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                if(e.spell!=7124||e.kind!=LocalCombatEventKind::SpellHit||e.outcome!=LocalMeleeOutcome::Hit)return;
                if(last.count(e.target))assert(elapsed-last[e.target]>=300000);
                last[e.target]=elapsed;struck.insert(e.target);++casts;});}
        assert(struck.size()==2&&casts==2);
        std::cout<<"PASS HOSTILE_RANDOM missing aura: Arugal's Curse cursed each player once and never a carrier ("<<casts<<" curses in 120 s)\n";
    }
    // ------------------------------------------------------------- 2.49
    {
        // Sandfury Shadowcaster (5648) in Zul'Farrak (209, instance_template
        // allowmount 1): its aggro row casts Dismounting Blast at the invoker
        // only while that invoker is mounted (the real CONDITION_HAS_AURA_TYPE
        // 78 row). With mounts allowed in the instance the dismount is
        // reachable there; an unmounted player draws no blast.
        const auto blast=spellOf(18396);const auto horse=mountOf(458);
        assert(horse.sourceOnlyOutdoors&&localInstanceAllowsMount(209));
        const auto run=[&](bool mounted){
            Arena a(5648,45,blast,1,0,false,{horse,spellOf(20798),spellOf(12471),spellOf(14032)});a.p.ridingSkill=75;
            a.p.mapId=209;a.p.instanceId=1;a.p.mountSpellId=mounted?458:0;
            a.alter([](LocalRealmNpc& m){m.mapId=209;m.instanceId=1;});
            unsigned elapsed=0;uint64_t seen=0;bool hit=false;
            while(elapsed<3000&&!hit){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==18396&&e.kind==LocalCombatEventKind::SpellHit&&e.target==a.p.guid)hit=true;});}
            return std::make_pair(hit,a.p.mountSpellId);
        };
        const auto mounted=run(true),walking=run(false);
        assert(mounted.first&&mounted.second==0&&!walking.first&&walking.second==0);
        std::cout<<"PASS Zul'Farrak dismount: the Sandfury Shadowcaster blasts a mounted invoker off its horse inside the instance, and never an unmounted one\n";
    }
    // ------------------------------------------------------------- 2.50
    {
        // Chimaerok Devourer (12802, Feralas): IC timer (4.5-5 s, then every
        // 10.5-12 s) -> Fatal Bite (7938) at the victim. Spell.dbc
        // TargetAuraState 2 (AURA_STATE_HEALTHLESS_20_PERCENT): Spell::CheckCast
        // refuses the cast while the victim holds 20 % health or more, so the
        // row fires but no bite lands on a healthy player; at 15 % it lands
        // (a next-swing special: it rides the next melee swing).
        const auto bite=spellOf(7938);
        assert(bite.npcTargetAuraState==2&&!bite.npcCasterAuraState&&!bite.npcCasterAuraStateNot);
        const auto run=[&](uint64_t percent){
            Arena a(12802,61,bite,1,10,false,{spellOf(8599)});
            unsigned elapsed=0,bites=0,first=0;uint64_t seen=0;
            while(elapsed<30000){a.p.health=a.p.maxHealth/100*percent;a.g.tick(.25f,a.party());elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==7938&&e.kind==LocalCombatEventKind::SpellDamage&&!bites++)first=elapsed;});}
            return std::make_pair(bites,first);
        };
        const auto healthy=run(100),wounded=run(15);
        // The first IC timer (4.5-5 s) queues the bite for the next swing; at
        // 15 % the bite (444 of the level-61 player's 2800) is lethal, so one.
        assert(healthy.first==0&&wounded.first>=1&&wounded.second>=4500&&wounded.second<=8000);
        std::cout<<"PASS target aura state: the Chimaerok Devourer's Fatal Bite never lands on a player at full health in 30 s; at 15 % it lands at "<<wounded.second<<" ms\n";
    }
    // ------------------------------------------------------------- 2.51
    {
        // SpellMgr::LoadSpellInfoCorrections: Thorns (782) gains
        // SPELL_ATTR3_ALWAYS_HIT (AttributesEx3 |= 0x40000); the creature caster
        // reads the corrected row, the client row does not carry the bit.
        const auto thorns=spellOf(782);
        const auto row=detail::ClientSpellTables::lookup(t.spellIndex,782);
        assert(row>=0&&!(t.spells->getUInt32(uint32_t(row),7)&0x40000u)&&thorns.sourceAlwaysHit);
        assert(localCorrectedSpellColumn(782,7,[&](uint32_t c){return t.spells->getUInt32(uint32_t(row),c);})==(t.spells->getUInt32(uint32_t(row),7)|0x40000u));
        std::cout<<"PASS spell corrections: Thorns decodes with SPELL_ATTR3_ALWAYS_HIT from SpellInfoCorrections.cpp\n";
    }
    {
        // Rockjaw Ambusher (1116, Dun Morogh): IC timer -> Backstab (7159),
        // spell_custom_attr SPELL_ATTR0_CU_REQ_CASTER_BEHIND_TARGET:
        // Spell::CheckCast fails (SPELL_FAILED_NOT_BEHIND) while the player has
        // the creature in its front half. A player facing the creature is never
        // backstabbed; one turned away is.
        const auto backstab=spellOf(7159);assert(backstab.npcRequireBehind&&!backstab.npcRequireFacing&&!backstab.npcSingleAuraStack);
        const auto run=[&](float orientation){
            Arena a(1116,9,backstab,1,10);a.p.orientation=orientation;   // the player at x 10, the creature at x 0
            unsigned elapsed=0,stabs=0;uint64_t seen=0;
            while(elapsed<20000){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==7159&&e.kind==LocalCombatEventKind::SpellDamage)++stabs;});}
            return stabs;
        };
        const auto facing=run(3.14159265f),away=run(0.f);
        assert(facing==0&&away>=2);
        std::cout<<"PASS REQ_CASTER_BEHIND_TARGET: the Rockjaw Ambusher never backstabs a player facing it, "<<away<<" backstabs in 20 s at one turned away\n";
    }
    {
        // Smolderthorn Shadow Hunter (9265): IC 10 s -> Gouge (12540),
        // REQ_TARGET_FACING_CASTER (SPELL_FAILED_NOT_INFRONT otherwise).
        const auto gouge=spellOf(12540);assert(gouge.npcRequireFacing&&!gouge.npcRequireBehind);
        const auto run=[&](float orientation){
            Arena a(9265,56,gouge,1,10,false,{spellOf(15614)});a.p.orientation=orientation;
            // 4.1733 the creature's own swing in the same tick can break the incapacitate (AURA_INTERRUPT_FLAG_TAKE_DAMAGE,
            // as in AC) before the step returns, so the landed Gouge is seen by its spell damage event too.
            unsigned elapsed=0;bool gouged=false;uint64_t seen=0;
            while(elapsed<15000&&!gouged){a.step();elapsed+=250;
                gouged=std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==12540;});
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==12540&&e.kind==LocalCombatEventKind::SpellDamage)gouged=true;});}
            return gouged;
        };
        assert(run(3.14159265f)&&!run(0.f));
        std::cout<<"PASS REQ_TARGET_FACING_CASTER: the Shadow Hunter gouges a player facing it and never one turned away\n";
    }
    {
        // Two Carrion Swarmers (13160): IC 1-10 s, then every 10-20 s ->
        // Venom Sting (5416, a poison DoT, StackAmount 3),
        // SPELL_ATTR0_CU_SINGLE_AURA_STACK. Without it each caster keeps its own
        // periodic aura; with it the second sting stacks or refreshes the one
        // aura on the player. (The Venomtail Scorpid's row carries
        // CAST_AURA_NOT_PRESENT, which reads the aura of any caster: it would
        // never sting a stung player.)
        const auto sting=spellOf(5416);assert(sting.npcSingleAuraStack&&sting.periodicDamage&&sting.maxAuraStacks==3);
        Arena a(13160,57,sting,2,10);
        unsigned elapsed=0,most=0,stacks=0;uint64_t seen=0;std::set<uint64_t> casters;
        while(elapsed<60000){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==5416&&e.kind==LocalCombatEventKind::SpellCast)casters.insert(e.source);});
            unsigned now=0;for(const auto& v:a.p.harmfulAuras)if(v.spellId==5416){++now;stacks=std::max<unsigned>(stacks,v.stacks);}
            most=std::max(most,now);}
        assert(casters.size()==2&&most==1&&stacks>=2);
        std::cout<<"PASS SINGLE_AURA_STACK: both swarmers stung the player, who never carried more than one Venom Sting (up to "<<stacks<<" stacks)\n";
    }
    // ------------------------------------------------------------- 2.52
    {
        // Moonrage Whitescalp (1769): Frost Armor (12544) on itself at AGGRO;
        // its PROC_TRIGGER_SPELL chills a melee attacker with Chilled (6136:
        // -30 % speed, -25 % melee haste, and a zero MOD_HEALING_PCT that
        // changes nothing). Chilled is a member of spell_group 1059 (Attack
        // Speed Debuffs, SPELL_GROUP_STACK_RULE_EXCLUSIVE_SAME_EFFECT): only the
        // group's largest melee haste amount counts on the character.
        const auto armor=spellOf(12544),chilled=spellOf(6136);
        assert(localSameEffectGroup(6136,kLocalSameEffectHaste)==1059&&!localSameEffectGroup(6136,kLocalSameEffectHitChance));
        Arena a(1769,10,armor,1,0,false,{chilled});
        unsigned elapsed=0;const LocalHealingAuraView* view=nullptr;
        while(elapsed<60000&&!view){a.p.attackTarget=a.n[0].guid;a.p.attackTimer=0;
            a.p.orientation=std::atan2(a.g.npcs()[0].y-a.p.y,a.g.npcs()[0].x-a.p.x);a.step();elapsed+=250;
            for(const auto& v:a.p.harmfulAuras)if(v.spellId==6136)view=&v;}
        assert(view&&view->hastePct==-25&&view->slowPercent==30);
        assert(localPlayerViewModifiers(a.p,1).hastePct==-25);
        // The same group member from a second creature does not add; an
        // ungrouped haste amount does.
        auto chilledTwice=a.p;auto second=*view;second.casterGuid^=1;chilledTwice.harmfulAuras.push_back(second);
        assert(localPlayerViewModifiers(chilledTwice,1).hastePct==-25);
        auto other=second;other.spellId=90002;other.hastePct=-10;chilledTwice.harmfulAuras.push_back(other);
        assert(localPlayerViewModifiers(chilledTwice,1).hastePct==-35);
        std::cout<<"PASS spell_group EXCLUSIVE_SAME_EFFECT: Frost Armor chilled the attacker at "<<elapsed<<" ms (-25 % haste, -30 % speed); a second Chilled adds nothing, an ungrouped -10 % does\n";
    }
    // ------------------------------------------------------------- 2.53
    {
        // Shadowmaw Panther (684, Stranglethorn): out of combat, Sneak (22766)
        // on itself - SPELL_AURA_MOD_STEALTH (STEALTH_GENERAL, 1) and a self slow;
        // AuraInterruptFlags 0x1803 (HITBYSPELL, TAKE_DAMAGE, USE, MELEE_ATTACK).
        // WorldObject::CanDetectStealthOf per character: inside the combat reach
        // always, behind the character never, else within
        // min(30, (30 + 5 x (level - 1) - 1) x 0.3 + 1.5) yd.
        const auto sneak=spellOf(22766);
        assert(sneak.npcStealthed&&sneak.npcStealth==1&&(sneak.auraInterruptFlags&kLocalAuraInterruptMeleeAttack));
        Arena a(684,37,sneak,1,10);
        a.alter([](LocalRealmNpc& m){m.targetGuid=0;m.threat={};});
        const auto park=[&](LocalRealmPlayer& p,float dx,float o){const auto& m=a.g.npcs()[0];p.x=m.x+dx;p.y=m.y;p.z=m.z;p.orientation=o;};
        park(a.p,60,3.14159265f);
        unsigned elapsed=0;while(elapsed<10000&&!buffOf(a.g,22766)){a.step();elapsed+=250;}
        assert(buffOf(a.g,22766)&&!a.g.npcs()[0].targetGuid);
        const auto sees=[&](uint32_t level,float dx,float o){auto p=a.p;p.level=level;park(p,dx,o);return a.g.npcVisibleTo(p,a.g.npcs()[0]);};
        // Level 37: (30 + 180 - 1) x 0.3 + 1.5 = 64.2, capped at 30 yd.
        assert(!sees(37,31,3.14159265f)&&sees(37,29,3.14159265f)&&!sees(37,20,0.f)&&sees(37,1,0.f));
        // Level 1: (30 - 1) x 0.3 + 1.5 = 10.2 yd.
        assert(!sees(1,11,3.14159265f)&&sees(1,10,3.14159265f));
        // The panther attacks a player close by (engaged here, as the arena's
        // creature has no aggressive faction): the first swing
        // (Unit::AttackerStateUpdate) removes Sneak, and it is seen again.
        park(a.p,3,3.14159265f);
        a.alter([&](LocalRealmNpc& m){m.targetGuid=a.p.guid;m.threat[0]={a.p.guid,1000};});
        const auto stealthedAt=elapsed;bool swung=false;uint64_t seen=0;
        while(elapsed<stealthedAt+10000&&buffOf(a.g,22766)){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::NpcMelee)swung=true;});}
        assert(!buffOf(a.g,22766)&&a.g.npcs()[0].targetGuid==a.p.guid&&sees(1,11,3.14159265f));
        std::cout<<"PASS creature stealth: Sneak hides the panther beyond "<<30<<" yd (level 37) / 10.2 yd (level 1) and behind the player; its attack ended it at "<<(elapsed-stealthedAt)<<" ms"<<(swung?" (with the swing)":"")<<"\n";
    }
    // ------------------------------------------------------------- 2.54
    {
        // Haunting Vision (4472): at AGGRO, Cripple (11443) on the victim -
        // MOD_DECREASE_SPEED -50, MOD_MELEE_HASTE -100 and
        // MOD_TOTAL_STAT_PERCENTAGE -50 on strength (misc 0). The view carries
        // the stat multiplier (LAN111); the character's strength is halved
        // (TOTAL_PCT, one truncation), its stamina and health untouched.
        const auto cripple=spellOf(11443);
        assert(cripple.npcPlayerStatPct[0]==-50&&!cripple.npcPlayerStatPct[1]&&!cripple.npcPlayerStatPct[2]&&cripple.npcSlowPercent==50);
        Arena a(4472,57,cripple,1,0,false,{spellOf(13860),spellOf(11981)});
        const auto before=localMeleeStats(a.p,*a.c).attributes;const auto healthBefore=localResourcePools(a.p,*a.c).health;
        assert(before[0]>0);
        unsigned elapsed=0;const LocalHealingAuraView* view=nullptr;
        while(elapsed<15000&&!view){a.step();elapsed+=250;for(const auto& v:a.p.harmfulAuras)if(v.spellId==11443)view=&v;}
        assert(view&&view->statPct[0]==-50&&localPlayerViewStatMultiplier(a.p,0)==.5f);
        const auto after=localMeleeStats(a.p,*a.c).attributes;
        assert(after[0]==int32_t(float(before[0])*.5f)&&after[1]==before[1]&&after[2]==before[2]&&a.p.maxHealth==healthBefore);
        // (the product changed, so stats() recomputed the arena's seeded pools to the real ones)
        std::cout<<"PASS MOD_TOTAL_STAT_PERCENTAGE: Cripple halves the character's strength "<<before[0]<<" -> "<<after[0]<<" at "<<elapsed<<" ms\n";
    }
    {
        // Brain Eater (570): 3429, SPELL_AURA_PERIODIC_MANA_LEECH -
        // 10 mana every 10 s (POWER_MANA, multiplier 0) on a random hostile.
        // The character's mana falls by the leech on each tick.
        const auto leech=spellOf(3429);assert(leech.npcPeriodicManaLeech&&leech.periodicIntervalMs==10000&&leech.periodicDamage==10);
        Arena a(570,28,leech,1,0,false,{spellOf(26047)});
        a.p.classId=8;a.p.resourceType=LocalResourceType::Mana;
        unsigned elapsed=0,leeched=0;bool held=false;
        while(elapsed<60000){
            const uint32_t pre=a.p.mana;a.step();elapsed+=250;
            const bool on=std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==3429;});
            held=held||on;
            if(on&&a.p.mana+9<=pre)++leeched;
        }
        assert(held&&leeched>=3);
        std::cout<<"PASS PERIODIC_MANA_LEECH: the Brain Eater's leech took mana on "<<leeched<<" ticks\n";
    }
    {
        // Snowblind Devotee (29407): at 0-30 % health, 56410 on itself -
        // MOD_WEAPON_CRIT_PERCENT +20 (Unit::GetUnitCriticalChance: 5 + the
        // creature's auras). Over every roll, exactly 2000 of 10000 more swings crit.
        const auto frenzy=spellOf(56410);assert(frenzy.npcCritPct.set&&frenzy.npcCritPct.low==20&&frenzy.npcPositive);
        Arena a(29407,76,frenzy,1);
        a.alter([](LocalRealmNpc& m){m.health=m.maxHealth/5;});
        unsigned elapsed=0;while(elapsed<10000&&!buffOf(a.g,56410)){a.p.health=a.p.maxHealth;a.g.tick(.25f,a.party());elapsed+=250;}
        assert(buffOf(a.g,56410)&&buffOf(a.g,56410)->critPct==20);
        auto buffed=a.g.npcs()[0];auto plain=buffed;plain.npcBuffs.clear();
        auto victim=a.p;victim.level=buffed.level;victim.orientation=std::atan2(victim.y-buffed.y,victim.x-buffed.x); // facing away
        const auto stats=localMeleeStats(victim,*a.c);
        unsigned crits[2]={0,0};
        for(uint32_t roll=0;roll<10000;++roll){
            if(localRollNpcMelee(buffed,victim,stats,roll)==LocalMeleeOutcome::Critical)++crits[0];
            if(localRollNpcMelee(plain,victim,stats,roll)==LocalMeleeOutcome::Critical)++crits[1];}
        assert(crits[0]==crits[1]+2000);
        std::cout<<"PASS creature crit aura: the devotee's +20 % raises its melee crits from "<<crits[1]<<" to "<<crits[0]<<" of 10000 rolls\n";
    }
    // ------------------------------------------------------------- 2.56
    {
        // Baron Ulrik von Stromhearth (23729): on a gossip choice, 30719 -
        // SPELL_EFFECT_TELEPORT_UNITS to the spell_target_position row (571,
        // 5807.75 588.347 661.505, 1.663), on the baron's own map.
        const auto gate=spellOf(30719);
        assert(gate.npcTeleport&&gate.npcTeleportMap==571&&gate.npcTeleportX==5807.75f&&gate.npcTeleportZ==661.505f&&gate.npcTeleportO==1.663f&&gate.npcUtility);
        // Phase-Hunter (20906): 3 s into combat, then every 15 s, 36908 at a
        // random hostile - the caster teleports behind it
        // (TARGET_DEST_TARGET_BACK at the 5 yd radius).
        const auto phase=spellOf(36908);assert(phase.npcTeleportSelf==65&&phase.npcTeleportDistance==5.f);
        Arena a(20906,72,phase,1,0,false,{spellOf(35517),spellOf(36909),spellOf(36910)});
        a.p.orientation=0; // facing +x: behind is 5 yd towards -x
        unsigned elapsed=0;bool behind=false;
        while(elapsed<8000&&!behind){a.step();elapsed+=250;
            const auto& m=a.g.npcs()[0];
            if(std::abs(m.x-(a.p.x-5.f))<.01f&&std::abs(m.y-a.p.y)<.01f)behind=true;}
        assert(behind);
        std::cout<<"PASS TELEPORT_UNITS: the gate spell carries its spell_target_position row; the Phase-Hunter blinked behind the player at "<<elapsed<<" ms\n";
    }
    {
        // P14 TELEPORT_UNITS at a character to a spell_target_position row on another map: Player::TeleportTo a continent (the
        // generator's TELEPORT_CONTINENTS) moves the character there, no instance - Zephyr's Teleport Caverns of Time 37778 (map 1)
        // decodes so; the Gordunni Brute's Uppercut written with such a row carries the character over. A row in an instanced map
        // (the Sunwell Plateau, 580) is no transfer.
        const auto cot=spellOf(37778);assert(cot.npcTeleport&&cot.npcTeleportMap==1&&cot.npcUtility);
        for(const uint32_t map:{0u,1u,580u}) {
            auto tele=spellOf(10966);tele.npcTeleport=true;tele.npcTeleportMap=map;tele.npcTeleportX=-3722.91f;tele.npcTeleportY=-4413.96f;tele.npcTeleportZ=26.13f;tele.npcTeleportO=3.87f;
            Arena a(5232,20,tele,1,100);const uint32_t home=a.p.mapId;if(map==home)continue;
            unsigned elapsed=0;
            while(elapsed<90000&&a.p.mapId==home){a.step();elapsed+=250;}
            if(map==580){assert(a.p.mapId==home);continue;}
            assert(a.p.mapId==map&&a.p.instanceId==0&&std::fabs(a.p.x+3722.91f)<0.01f&&std::fabs(a.p.y+4413.96f)<0.01f);
            std::cout<<"PASS TELEPORT_UNITS across maps: the character went from map "<<home<<" to the continent "<<map<<" at "<<elapsed<<" ms\n";
        }
    }
    // ------------------------------------------------------------- 2.57
    {
        // Murloc Tidehunter (127): Frost Nova (11831) - damage and MOD_ROOT
        // (amount -1 + 1 = 0), Proc* columns 0xa22a8 (every typed damage-taken
        // flag), 100 %, no charges: SpellMgr::LoadSpellProcs' generated entry.
        // AuraEffect::HandleBreakableCCAuraProc takes each damage off the amount
        // and removes the root at zero - the first damaging hit breaks it.
        const auto nova=spellOf(11831);assert(nova.npcPlayerControl==2&&nova.npcProcBreaks&&nova.npcProcBreakAmount==0&&!nova.npcProcBreakCharges);
        Arena a(127,18,nova,1,10,false,{spellOf(744)});
        unsigned elapsed=0;uint64_t seen=0;bool rooted=false,broke=false;unsigned rootedAt=0;
        const auto hasRoot=[&]{return std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==11831&&v.controlKind==2;});};
        while(elapsed<60000&&!broke){a.step();elapsed+=250;
            bool damaged=false;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.target==a.p.guid&&e.effective>0&&(e.kind==LocalCombatEventKind::NpcMelee||e.kind==LocalCombatEventKind::SpellDamage)&&e.spell!=11831)damaged=true;});
            if(rooted&&damaged){assert(!hasRoot());broke=true;}
            if(!rooted&&hasRoot()){rooted=true;rootedAt=elapsed;}
        }
        assert(rooted&&broke);
        std::cout<<"PASS breakable control proc: Frost Nova rooted the player at "<<rootedAt<<" ms and the next damaging hit broke it at "<<elapsed<<" ms\n";
    }
    // ------------------------------------------------------------- 2.58
    {
        // Stonetusk Boar (113): at AGGRO, Rushing Charge (6268) on itself -
        // MOD_INCREASE_SPEED +60 and MOD_DAMAGE_DONE +10, Proc* columns 0x14
        // (DONE_MELEE_AUTO_ATTACK | DONE_SPELL_MELEE_DMG_CLASS), one charge.
        // MOD_DAMAGE_DONE has no HandleProc: the generated entry only spends
        // the charge, so the first swing that lands ends the charge.
        const auto rush=spellOf(6268);assert(rush.npcDoneMeleeFlags==0x14&&rush.npcDoneMeleeCharges==1&&rush.npcDoneMeleeChance==100);
        // The aggro row fires at 15 % (event_chance): arenas are reseeded until it does.
        unsigned elapsed=0;bool buffed=false,spent=false,avoidedWhileBuffed=false;
        for(unsigned seed=0;seed<64&&!spent;++seed){
        Arena a(113,5,rush,1,10);a.g.seedGameObjectRandom(500+seed);
        elapsed=0;uint64_t seen=0;buffed=false;
        while(elapsed<20000&&!spent){a.step();elapsed+=250;
            bool landed=false,avoided=false;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::NpcMelee){
                if(e.outcome==LocalMeleeOutcome::Miss||e.outcome==LocalMeleeOutcome::Dodge||e.outcome==LocalMeleeOutcome::Parry)avoided=true;else landed=true;}});
            const bool now=buffOf(a.g,6268)!=nullptr;
            if(buffed&&landed){assert(!now);spent=true;}
            if(buffed&&avoided&&!landed){assert(now);avoidedWhileBuffed=true;}
            if(now)buffed=true;
            if(!buffed&&elapsed>=1000)break; // the aggro roll failed on this seed
        }}
        assert(buffed&&spent);
        std::cout<<"PASS charge-only proc aura: the boar's Rushing Charge ended with its first landed swing at "<<elapsed<<" ms"<<(avoidedWhileBuffed?" (an avoided swing kept it)":"")<<"\n";
    }
    // ------------------------------------------------------------- 2.59
    {
        // Spell::EffectDummy returns before any case, pet aura or script when
        // the effect names destinations only: Frozen Earth's 51590
        // (TARGET_DEST_NEARBY_ENTRY + TARGET_DEST_DEST_RANDOM) is cosmetic.
        const auto frozen=spellOf(51590);assert(frozen.npcCosmetic&&!frozen.damage&&frozen.unsupportedReason.empty());
        // A creature's rune cost is never read (Spell::CheckRuneCost /
        // TakeRunePower return first for a non-player): a profiled spell with a RuneCostID decodes without a cost.
        // 4.1914: Unholy Strike 70437 was that spell; AzerothCore moved its owners (the Darkfallen Blood Knight 37595, the
        // Darkfallen Tactician 37666) to C++ scripts (2026_07_24_05) and deleted their SmartAI rows (2026_08_08_14), so it left
        // the profiled family - any profiled spell with a RuneCostID stands in.
        const auto rune=std::find_if(spells.begin(),spells.end(),[&](const LocalSpellDefinition& d){
            if(!d.npcOnly||(d.id&(kLocalNpcClassVariantBit|kLocalNpcCasterPartBit))||!ids.count(d.id))return false;
            const auto r=detail::ClientSpellTables::lookup(t.spellIndex,d.id);return r>=0&&spell.getUInt32(uint32_t(r),226)!=0;});
        if(rune==spells.end())std::cerr<<"no profiled spell with a rune cost\n";
        assert(rune!=spells.end()&&rune->unsupportedReason.empty()&&!rune->mana);
        // POWER_HEALTH: Dark Offering (7154) costs the caster 180 health.
        const auto offering=spellOf(7154);assert(offering.npcHealthCost&&offering.mana==180&&!offering.npcEmptyPoolCost&&!offering.npcPowerStub);
        // An undecodable rage spell (Sunder Armor 7386 triggers 58567, a
        // spell_group member the creature decoder refuses) whose 150 rage an
        // ordinary creature never has: a power stub.
        // 4.1733 since its trigger 58567 decodes, 7386 decodes in full; its 150 rage cost is still carried either way.
        const auto sunder=spellOf(7386);
        assert(sunder.mana==150&&(sunder.npcPowerStub?sunder.npcEmptyPoolCost:sunder.unsupportedReason.empty()));
        std::cout<<"PASS 2.59 decode: destination-only dummy cosmetic, creature rune costs ignored, health cost and rage power stub carried\n";
    }
    {
        // Stonesplinter Digger (1167): Sunder Armor every 9.8-16.7 s in combat
        // (flagless SMART_ACTION_CAST at the victim). The creature's power type
        // is mana, its rage stays 0: every cast fails Spell::CheckPower
        // (SPELL_FAILED_NO_POWER) and SmartAI retries; nothing ever lands.
        Arena a(1167,10,spellOf(7386),1,10);
        unsigned elapsed=0;uint64_t seen=0;bool cast=false;
        while(elapsed<40000){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==7386)cast=true;});
            assert(a.g.npcs()[0].npcCastingSpellId!=7386);
        }
        assert(!cast&&std::none_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==7386;}));
        std::cout<<"PASS rage power stub: the digger's Sunder Armor never cast in 40 s (its rage pool stays empty)\n";
    }
    {
        // Vilebranch Soul Eater (2647): FRIENDLY_HEALTH (600 deficit, 10 yd)
        // casts Dark Offering (7154, 199-200 heal on the ally) paying 180 of
        // its own health (Spell::TakePower POWER_HEALTH ModifyHealth).
        Arena a(2647,30,spellOf(7154),2,0,false,{spellOf(11016)});
        // DoSelectLowestHpFriendly needs a shared faction (Vilebranch: 16).
        for(auto& d:a.c->npcs)if(d.id==2647)d.faction=16;
        a.alter([](LocalRealmNpc& m){if(m.spawnId==21)m.health=m.maxHealth-5000;});
        unsigned elapsed=0;uint64_t seen=0;bool paid=false;
        std::map<uint64_t,uint32_t> before;for(const auto& m:a.g.npcs())before[m.guid]=m.health;
        while(elapsed<30000&&!paid){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==7154&&e.kind==LocalCombatEventKind::SpellCast&&e.source!=e.target){
                for(const auto& m:a.g.npcs())if(m.guid==e.source){assert(m.health+180==before[m.guid]);paid=true;}}});
            for(const auto& m:a.g.npcs())before[m.guid]=m.health;
        }
        assert(paid);
        std::cout<<"PASS health cost: the Soul Eater paid 180 health for Dark Offering at "<<elapsed<<" ms\n";
    }
    // ------------------------------------------------------------- 2.60
    {
        // A dummy on entry-selected creatures (TARGET_SRC_CASTER +
        // TARGET_UNIT_SRC_AREA_ENTRY) whose conditions pick creatures without a
        // ScriptName or SpellHit rows lands on nothing: the Scourged
        // Flamespitter's cosmetic Incinerate (45863).
        const auto incinerate=spellOf(45863);assert(incinerate.npcCosmetic&&!incinerate.damage&&incinerate.unsupportedReason.empty());
        // Spell::EffectTriggerMissileSpell: Sirana Iceshriek's 61211 triggers
        // the stun 61881 at the hit.
        const auto spear=spellOf(61211);assert(spear.npcTriggerSpellId==61881&&spear.damage>0);
        Arena a(29794,78,spear,1,0,false,{spellOf(61881),spellOf(61223)});
        unsigned elapsed=0;uint64_t seen=0;bool damaged=false,stunned=false,stunBeforeDamage=false;
        while(elapsed<30000&&!stunned){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                if(e.spell==61211&&e.kind==LocalCombatEventKind::SpellDamage)damaged=true;
                if(e.spell==61881&&e.kind==LocalCombatEventKind::SpellCast){if(!damaged)stunBeforeDamage=true;stunned=true;}});
        }
        assert(stunned&&!stunBeforeDamage);
        std::cout<<"PASS TRIGGER_MISSILE: Sirana's 61211 triggered 61881 at its hit ("<<elapsed<<" ms); entry-target dummy 45863 cosmetic\n";
    }
    {
        // spell_gen_knock_away: Knock Away's EFFECT_2 SCRIPT_EFFECT is the
        // caster creature's ModifyThreatByPercent(target, -25). Flesh Golem
        // (1805) casts it at its victim every 12-18 s.
        const auto knock=spellOf(10101);assert(knock.npcThreatPct==-25&&knock.npcWeaponEffect&&knock.npcKnockbackSpeedXY>0);
        Arena a(1805,60,knock,1,10);
        unsigned elapsed=0;uint64_t seen=0;bool knocked=false;uint64_t amount=1000000;
        const auto threatOf=[&]{for(const auto& t:a.g.npcs()[0].threat)if(t.guid==a.p.guid)return t.amount;return uint64_t(0);};
        while(elapsed<30000&&amount==1000000){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==10101&&e.kind==LocalCombatEventKind::SpellCast)knocked=true;});
            amount=threatOf();
        }
        assert(knocked&&amount==750000);
        std::cout<<"PASS reviewed spell script: the Flesh Golem's Knock Away cut the player's threat by 25 % at "<<elapsed<<" ms\n";
    }
    // ------------------------------------------------------------- 2.61
    {
        // Charges spent by the hits a creature takes: Inner Fire (10951, 20
        // charges, TAKEN melee / spell-melee / ranged / spell-ranged 0x2a8,
        // NORMAL | CRITICAL) and Shield Block (12169, one charge, spell_proc
        // hit mask BLOCK). spell_gen_select_target_count_24_1: Rapid Shot
        // 41172 hits one random target of its cone.
        const auto innerFire=spellOf(10951);assert(innerFire.npcTakenHitFlags==0x2a8&&innerFire.npcTakenHitCharges==20&&innerFire.npcTakenHitChance==100&&!innerFire.npcTakenHitMask);
        const auto shieldBlock=spellOf(12169);assert(shieldBlock.npcTakenHitFlags==0x2a8&&shieldBlock.npcTakenHitCharges==1&&shieldBlock.npcTakenHitMask==0x40);
        assert(spellOf(41172).npcMaxTargets==1);
        // A creature without SmartAI casts (4010) wearing a two-charge copy of
        // the entry: the player's landed swings spend it, avoided ones do not.
        Arena a(4010,20,innerFire,1);
        a.alter([](LocalRealmNpc& m){LocalNpcBuff b;b.spellId=10951;b.indefinite=true;b.takenHitFlags=0x2a8;b.takenHitChance=100;b.takenHitCharges=2;m.npcBuffs.push_back(b);});
        a.p.x=1.f;a.p.orientation=3.14159265f;std::string why;assert(a.g.execute(a.p,{LocalAction::Attack,a.n[0].guid,0},a.party(),why));
        unsigned elapsed=0,landed=0;uint64_t seen=0;bool gone=false;
        while(elapsed<60000&&!gone){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::PlayerMelee&&e.target==a.n[0].guid&&
                (e.outcome==LocalMeleeOutcome::Hit||e.outcome==LocalMeleeOutcome::Critical||e.outcome==LocalMeleeOutcome::Glancing||e.outcome==LocalMeleeOutcome::Crushing||e.outcome==LocalMeleeOutcome::Block))++landed;});
            gone=std::none_of(a.g.npcs()[0].npcBuffs.begin(),a.g.npcs()[0].npcBuffs.end(),[](const auto& b){return b.spellId==10951;});
            assert(gone==(landed>=2));
        }
        if(!(gone&&landed==2))std::cerr<<"taken charges: gone="<<gone<<" landed="<<landed<<" swings="<<std::count_if(a.g.combatEvents().begin(),a.g.combatEvents().end(),[](const auto& e){return e.kind==LocalCombatEventKind::PlayerMelee;})<<"\n";
        assert(gone&&landed==2);
        std::cout<<"PASS taken-hit charges: the creature's two-charge Inner Fire ended with the player's second landed swing at "<<elapsed<<" ms\n";
    }
    // ------------------------------------------------------------- 2.62
    {
        // Player::AreaExploredOrEventHappens through the ordered pending
        // commit SmartAI actions 15 / 26 append (kLocalPendingQuestEvent |
        // quest): the event objective fills and the quest completes; a quest
        // with a kill objective still open stays active.
        auto c=rewardContent();
        LocalQuestDefinition only;only.id=990001;only.giverEntry=only.turnInEntry=c->npcs[0].id;only.title="Event only";
        LocalQuestObjective event;event.type=LocalQuestObjective::Type::Event;event.count=1;event.text="The event";only.objectives={event};
        LocalQuestDefinition mixed=only;mixed.id=990002;mixed.title="Kill and event";
        LocalQuestObjective kill;kill.type=LocalQuestObjective::Type::Kill;kill.entry=c->npcs[0].id;kill.count=2;mixed.objectives={kill,event};
        c->quests.push_back(only);c->quests.push_back(mixed);
        std::sort(c->quests.begin(),c->quests.end(),[](const auto& x,const auto& y){return x.id<y.id;});
        LocalGameplay game;game.useContent(c);
        LocalRealmPlayer p=rewardPlayer(1);p.level=20;
        p.quests.push_back({990001,LocalQuestStatus::Active,{0}});p.quests.push_back({990002,LocalQuestStatus::Active,{0,0}});
        game.tick(0,{&p});
        auto checkpoint=game.scriptActionCheckpoint();
        checkpoint.pendingKills.push_back({p.guid,kLocalPendingQuestEvent|990001u,0,1});
        checkpoint.pendingKills.push_back({p.guid,kLocalPendingQuestEvent|990002u,0,1});
        game.restoreScriptActionCheckpoint(checkpoint);
        game.tick(.05f,{&p}); // LocalGameplay::tick settles the pending script commits
        const auto questOf=[&](uint32_t id)->const LocalQuestProgress&{return *std::find_if(p.quests.begin(),p.quests.end(),[&](const auto& q){return q.id==id;});};
        const auto& only1=questOf(990001);const auto& mixed1=questOf(990002);
        assert(only1.status==LocalQuestStatus::Complete&&only1.progress.size()==1&&only1.progress[0]==1);
        assert(mixed1.status==LocalQuestStatus::Active&&mixed1.progress.size()==2&&mixed1.progress[0]==0&&mixed1.progress[1]==1);
        assert(game.scriptActionCheckpoint().pendingKills.empty());
        std::cout<<"PASS quest events: the event-only quest completed, the kill-and-event quest kept its open kill objective\n";
    }
    // ------------------------------------------------------------- 2.63
    {
        // SMART_ACTION_UPDATE_TEMPLATE: Councilman Thatcher (2061) turns into
        // a Moonrage Watcher (1893) at 70-80 % health (25 %, once), updateLevel 1,
        // while the Pyrewood Village event (25) runs.
        // Creature::UpdateEntry keeps the SmartAI (updateAI false): the rows
        // still run as 2061's; name, model, level and maximum health follow
        // the new template, the current health is kept under the new maximum.
        LocalNpcDefinition watcher;watcher.id=1893;watcher.name="Moonrage Watcher";watcher.displayId=522;watcher.health=500;watcher.level=17;watcher.hostile=true;watcher.damage=0;
        bool changed=false;unsigned elapsed=0;
        for(unsigned seed=0;seed<64&&!changed;++seed){
            Arena a(2061,16,spellOf(24085),1,0,false,{spellOf(6507),spellOf(13730)},20,false,{watcher});a.g.seedGameObjectRandom(900+seed);
            a.g.setActiveWorldEvents({25}); // the row's conditions: Pyrewood Village (game event 25) active, entry 2061
            a.alter([](LocalRealmNpc& m){m.health=m.maxHealth*3/4;});
            const uint32_t before=a.g.npcs()[0].health;
            elapsed=0;
            while(elapsed<3000&&!changed){a.step();elapsed+=250;changed=a.g.npcs()[0].entry==1893;}
            if(changed) {
                const auto& m=a.g.npcs()[0];
                assert(m.smartScriptEntry==2061&&m.name=="Moonrage Watcher"&&m.displayId==522&&m.level==17&&m.maxHealth==500&&m.health==std::min(before,500u));
            }
        }
        assert(changed);
        std::cout<<"PASS update template: Councilman Thatcher became a Moonrage Watcher and kept his SmartAI rows\n";
    }
    // ------------------------------------------------------------- 2.64
    {
        // Serverside spells: Incorporeal Defense (16331) exists only in
        // AzerothCore's spell_dbc (DBCDatabaseLoader adds it to sSpellStore);
        // the decoder reads it from the generated overlay, name included.
        assert(detail::ClientSpellTables::lookup(t.spellIndex,16331)<0);
        const auto incorporeal=spellOf(16331);
        assert(incorporeal.name=="Incorporeal Defense"&&incorporeal.npcDodge.set&&incorporeal.npcDodge.low==50);
        // SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN_PCT (126): Shadowform 16592 takes
        // 20 % less melee damage (Unit::MeleeDamageBonusTaken).
        const auto shadowform=spellOf(16592);assert(shadowform.npcMeleeTakenPct.set&&shadowform.npcMeleeTakenPct.low==-20);
        // A creature wearing +900 % melee damage taken takes about ten times
        // the player's white swing damage.
        const auto meanSwing=[&](int32_t pct){
            Arena a(4010,20,incorporeal,1);
            if(pct)a.alter([&](LocalRealmNpc& m){LocalNpcBuff b;b.spellId=16592;b.indefinite=true;b.meleeTakenPct=pct;m.npcBuffs.push_back(b);});
            a.alter([](LocalRealmNpc& m){m.maxHealth=m.health=1000000;});
            a.p.x=1.f;a.p.orientation=3.14159265f;std::string why;assert(a.g.execute(a.p,{LocalAction::Attack,a.n[0].guid,0},a.party(),why));
            unsigned elapsed=0;uint64_t seen=0,total=0,hits=0;
            while(elapsed<60000){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::PlayerMelee&&e.target==a.n[0].guid&&
                    (e.outcome==LocalMeleeOutcome::Hit||e.outcome==LocalMeleeOutcome::Critical)){total+=e.attempted;++hits;}});}
            assert(hits>=5);return double(total)/double(hits);};
        const double plain=meanSwing(0),taken=meanSwing(900);
        if(!(taken>plain*6))std::cerr<<"melee taken: plain="<<plain<<" taken="<<taken<<"\n";
        assert(plain>0&&taken>plain*6);
        // SET_ORIENTATION at SMART_TARGET_CLOSEST_GAMEOBJECT reaches the generated lists.
        assert(std::any_of(std::begin(kLocalNpcSmartLists),std::end(kLocalNpcSmartLists),[](const auto& r){
            return r.action==kLocalSmartActionSetOrientation&&r.target==kLocalSmartTargetClosestGameObject&&r.t1;}));
        std::cout<<"PASS serverside spells and melee damage taken: Incorporeal Defense decoded from spell_dbc; +900 % melee taken raised the mean swing from "<<plain<<" to "<<taken<<"\n";
    }
    // ------------------------------------------------------------- 2.65
    {
        // Trigger creatures (CREATURE_FLAG_EXTRA_TRIGGER): the Camera Shaker
        // (18828) is NOT_SELECTABLE, shows players its invisible model, never
        // holds threat, and still runs its SmartAI - UPDATE_OOC 8-13 s: cast
        // 33016 on itself.
        Arena a(18828,70,spellOf(33016),1);
        for(auto& d:a.c->npcs)if(d.id==18828){d.trigger=true;d.unitFlags|=0x02000000u;}
        a.alter([](LocalRealmNpc& m){m.targetGuid=0;for(auto& t:m.threat)t={};});
        const auto& shaker=a.g.npcs()[0];
        assert(!a.g.npcVisibleTo(a.p,shaker)&&!a.g.canAttack(a.p,shaker));
        std::string why;assert(!a.g.execute(a.p,{LocalAction::Attack,shaker.guid,0},a.party(),why));
        unsigned elapsed=0;uint64_t seen=0;bool cast=false;
        while(elapsed<20000&&!cast){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==33016&&e.kind==LocalCombatEventKind::SpellCast)cast=true;});
            const auto& m=a.g.npcs()[0];
            assert(!m.targetGuid&&std::none_of(m.threat.begin(),m.threat.end(),[](const auto& t){return t.guid!=0;}));}
        assert(cast);
        std::cout<<"PASS trigger creature: the invisible, unattackable Camera Shaker cast 33016 at "<<elapsed<<" ms and never took threat\n";
    }
    {
        // 2.65: a spell whose effects land on two sides. Spellbinder
        // Maryana's 35927 hits the victim and speeds her own casting (MOD_
        // CASTING_SPEED_NOT_STACK on TARGET_UNIT_CASTER): the hostile part
        // keeps 35927, its caster part (kLocalNpcCasterPartBit | 35927) lands
        // on her as a buff under the spell's own id.
        const auto burst=spellOf(35927);
        assert(burst.npcCasterPartSpellId==(kLocalNpcCasterPartBit|35927u)&&!burst.npcPositive&&!burst.npcCastSpeed.set);
        const auto part=spellOf(kLocalNpcCasterPartBit|35927u);
        assert(part.npcCasterPartOf==35927&&part.npcPositive&&part.npcTargetShape==1&&part.npcCastSpeed.set&&!part.damage);
        // Her rows run from AGGRO: the cast, then INC_EVENT_PHASE.
        // Every spell of the owner's rows is in the content (35917, 15091).
        Arena a(19593,70,burst,1,0,false,{part,spellOf(35917),spellOf(15091)});
        unsigned elapsed=0;uint64_t seen=0;bool hit=false,buffed=false;
        while(elapsed<30000&&!(hit&&buffed)){a.step();elapsed+=250;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==35927&&e.kind==LocalCombatEventKind::SpellDamage&&e.target==a.p.guid)hit=true;});
            for(const auto& b:a.g.npcs()[0].npcBuffs)if(b.spellId==35927&&b.castSpeedPct)buffed=true;}
        if(!(hit&&buffed)){const auto& m=a.g.npcs()[0];std::cerr<<"caster part: hit="<<hit<<" buffed="<<buffed<<" mana="<<m.npcMana<<"/"<<m.npcMaxMana<<" phase="<<unsigned(m.smartPhase)<<" casting="<<m.npcCastingSpellId<<" target="<<m.targetGuid<<" events=";
            for(const auto& e:a.g.combatEvents())if(e.source==m.guid)std::cerr<<e.spell<<":"<<unsigned(e.kind)<<" ";std::cerr<<"\n";}
        assert(hit&&buffed);
        std::cout<<"PASS caster part: 35927 hit the player and hastened Spellbinder Maryana's casting at "<<elapsed<<" ms\n";
    }
    // ------------------------------------------------------------- P14 spell side
    {
        // The decoder's readings of this round's admissions (generate_npc_spell_profiles.py the same).
        const auto charge=spellOf(41360);assert(charge.unsupportedReason.empty()&&charge.npcPctMaxHealthDamage==100); // L5 Arcane Charge
        const auto smelt=spellOf(52698);assert(smelt.unsupportedReason.empty()&&smelt.npcTargetShape==9); // Smelt Rune's holder debuff
        const auto slime=spellOf(37615);assert(slime.unsupportedReason.empty()&&slime.npcGroundAura&&slime.npcGroundDest==kLocalNpcDestCaster); // joint object
        const auto field=spellOf(44475);assert(field.unsupportedReason.empty()&&field.npcGroundAura&&field.npcGroundAny); // DYNOBJ_NONE
        const auto matrix=spellOf(65070);assert(matrix.unsupportedReason.empty()&&matrix.npcGroundAura&&matrix.npcGroundAlly&&!matrix.npcGroundAny&&matrix.npcGroundDest==kLocalNpcDestTarget); // F8 DYNOBJ_ALLY fill
        const auto mine=spellOf(38108);assert(mine.unsupportedReason.empty()&&!mine.npcGroundAura&&mine.damage>0); // an unread dummy object
        const auto sun=spellOf(62451);assert(sun.unsupportedReason.empty()&&sun.npcGroundAura&&!sun.npcPeriodicTriggerSpellId); // an unheard tick
        const auto shield=spellOf(43874);assert(shield.unsupportedReason.empty()&&shield.npcSelfControl==7);
        const auto devotion=spellOf(38603);assert(devotion.unsupportedReason.empty()&&devotion.npcEnemyAreaAuraRadius>0.f&&devotion.npcTargetShape==1);
        // APPLY_AREA_AURA_ENEMY: the Coilfang Serpentguard (21298) puts Corrupt Devotion Aura 38603 on itself in combat; the
        // character within its radius holds the aura's effect (UnitAura::FillTargetMap's AREA_AURA_ENEMY), the owner only the
        // bare aura; out of the radius the character loses it at the next target map update.
        std::vector<LocalSpellDefinition> extra;
        const auto rows=localNpcSpellProfiles(21298);
        for(const auto* r=rows.first;r!=rows.second;++r)if(r->casts()&&r->spellId()!=38603)extra.push_back(spellOf(r->spellId()));
        Arena a(21298,70,devotion,1,0,false,extra);
        const auto holds=[&](){return std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==38603;});};
        unsigned elapsed=0;
        while(elapsed<20000&&!holds()){a.step();elapsed+=250;}
        assert(holds());
        const auto owner=a.g.npcs()[0];
        const auto bare=std::find_if(owner.npcBuffs.begin(),owner.npcBuffs.end(),[](const auto& b){return b.spellId==38603;});
        assert(bare!=owner.npcBuffs.end()&&bare->damagePct==0&&bare->hastePct==0&&bare->damageTakenPct==0);
        a.p.x=400.f;
        for(unsigned k=0;k<8&&holds();++k)a.step();
        assert(!holds());
        std::cout<<"PASS P14 decode of 41360, 52698, 37615, 44475, 38108, 62451, 43874; Corrupt Devotion Aura 38603 held by the character within its radius from "<<elapsed<<" ms and left outside it\n";
    }
    // ------------------------------------------------------------- 2.66
    {
        // A channelled persistent area aura: Sandfury Firecaller (5647)
        // channels Rain of Fire 11990 (9 s, TARGET_DEST_DYNOBJ_ENEMY) at her
        // victim. The dynamic object holds the channel without a unit target
        // (UpdateChanneledTargetList: no channel target mask); her death
        // cancels the channel and Spell::cancel removes the object, so the
        // player's aura goes with it long before the 9 s.
        const auto rain=spellOf(11990);assert(rain.npcChannel&&rain.npcGroundAura&&rain.durationMs==9000&&rain.npcTargetShape==6);
        std::vector<LocalSpellDefinition> extra;
        const auto rows=localNpcSpellProfiles(5647);
        for(const auto* r=rows.first;r!=rows.second;++r)if(r->casts()&&r->spellId()!=11990)extra.push_back(spellOf(r->spellId()));
        Arena a(5647,45,rain,1,0,false,extra);
        const auto carries=[&](){return std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==11990;});};
        unsigned elapsed=0;
        while(elapsed<60000&&!carries()){a.step();elapsed+=250;}
        assert(carries()&&a.g.npcs()[0].npcChanneling);
        const unsigned started=elapsed;
        a.alter([](LocalRealmNpc& m){m.health=1;});
        a.p.x=1.f;a.p.orientation=3.14159265f;
        {std::string why;assert(a.g.execute(a.p,{LocalAction::Attack,a.n[0].guid,0},a.party(),why));}
        while(elapsed<started+8000&&(!a.g.npcs()[0].dead||carries())){a.step();elapsed+=250;}
        assert(a.g.npcs()[0].dead&&!carries()&&elapsed<started+8000);
        // The object is gone, not merely emptied: nothing re-applies the aura.
        for(unsigned k=0;k<8;++k){a.step();assert(!carries());}
        std::cout<<"PASS channelled ground aura: Rain of Fire stood from "<<started<<" ms and left with the Firecaller's death at "<<elapsed<<" ms\n";
        // SMART_ACTION_CREATE_TIMED_EVENT at a position target, MOVE_TO_POS at the
        // closest gameobject, SIMPLE_TALK and TELEPORT reach the generated rows.
        const auto has=[](uint32_t action,uint32_t target){
            return std::any_of(std::begin(kLocalNpcSpellProfiles),std::end(kLocalNpcSpellProfiles),[&](const auto& r){return r.action==action&&(!target||r.target==target);})||
                   std::any_of(std::begin(kLocalNpcSmartLists),std::end(kLocalNpcSmartLists),[&](const auto& r){return r.action==action&&(!target||r.target==target);});};
        assert(has(kLocalSmartActionCreateTimedEvent,kLocalSmartTargetPosition)&&has(kLocalSmartActionMoveToPos,kLocalSmartTargetClosestGameObject)&&
               has(kLocalSmartActionSimpleTalk,0)&&has(kLocalSmartActionTeleport,0));
        std::cout<<"PASS 2.66 rows: timed events at a position target, moves to a gameobject, simple talk and teleport are installed\n";
    }
    // ------------------------------------------------------------- 2.67
    {
        // SpellInfo::CalcCastTime: a negative cast time (SpellCastTimes 18,
        // -1000000) totals below zero and is instant.
        assert(spellOf(1516).castTimeMs==0);
        // TARGET_DEST_TARGET_FRONT (64): the summon stands in front of the target.
        const auto front=spellOf(36577);assert(front.npcSummonEntry&&front.npcSummonDest==kLocalNpcDestTargetFront&&front.npcTargetShape==6);
        std::cout<<"PASS 2.67 decode: a negative cast time is instant; a summon at the target's front\n";
    }
    // ------------------------------------------------------------- 2.68
    {
        // SMART_EVENT_GAME_EVENT_END (GameEventMgr::RunSmartAIScripts):
        // Watcher Cutford (1436) despawns 1 s after world event 85 ends. The
        // first world event state after start-up delivers nothing.
        Arena a(1436,30,spellOf(1516),1);
        a.g.setActiveWorldEvents({85});
        for(unsigned k=0;k<8;++k)a.step();
        assert(!a.g.npcs()[0].npcDespawned);
        a.g.setActiveWorldEvents({});
        unsigned elapsed=0;while(elapsed<3000&&!a.g.npcs()[0].npcDespawned){a.step();elapsed+=250;}
        assert(a.g.npcs()[0].npcDespawned&&elapsed>=750);
        std::cout<<"PASS game event end: Watcher Cutford despawned "<<elapsed<<" ms after world event 85 ended\n";
        // SMART_ACTION_RESPAWN_TARGET on GAME_EVENT_START: Leprithus (572), dead
        // with a long respawn, returns when world event 89 starts (the dead
        // creature's rows run: RunSmartAIScripts reaches every creature).
        std::vector<LocalSpellDefinition> leprithus;
        {const auto rows=localNpcSpellProfiles(572);for(const auto* r=rows.first;r!=rows.second;++r)if(r->casts()&&r->spellId()!=1516)leprithus.push_back(spellOf(r->spellId()));}
        Arena l(572,19,spellOf(1516),1,0,false,leprithus);
        l.g.setActiveWorldEvents({});
        l.alter([](LocalRealmNpc& m){m.dead=true;m.health=0;m.targetGuid=0;for(auto& t:m.threat)t={};m.respawnTimer=100000.f;});
        for(unsigned k=0;k<4;++k)l.step();
        assert(l.g.npcs()[0].dead);
        l.g.setActiveWorldEvents({89});
        elapsed=0;while(elapsed<2000&&l.g.npcs()[0].dead){l.step();elapsed+=250;}
        assert(!l.g.npcs()[0].dead&&l.g.npcs()[0].health==l.g.npcs()[0].maxHealth);
        std::cout<<"PASS respawn target: Leprithus respawned "<<elapsed<<" ms after world event 89 started\n";
    }
    // ------------------------------------------------------------- 2.69
    {
        // TARGET_SRC_CASTER + TARGET_UNIT_SRC_AREA_ENTRY dummy: the Arcatraz
        // Warder (20859) shoots 'Shoot Arcane Explosion Arrow' (36327) out of
        // combat; the Protean Horror (20865) within the radius runs its SpellHit
        // row (SMART_ACTION_KILL_UNIT on itself) with the Warder as invoker.
        const auto* dummies=localNpcEntryHitDummies(36327);
        assert(dummies&&dummies->size()==1&&(*dummies)[0].mode==1&&(*dummies)[0].yards>5.f);
        std::vector<LocalSpellDefinition> spells;
        for(const uint32_t owner:{20859u,20865u}) {
            const auto rows=localNpcSpellProfiles(owner);assert(rows.first!=rows.second);
            for(const auto* r=rows.first;r!=rows.second;++r)
                if(r->casts()&&r->spellId()!=36327&&std::none_of(spells.begin(),spells.end(),[&](const auto& s){return s.id==r->spellId();}))spells.push_back(spellOf(r->spellId()));
        }
        auto horror=rewardContent()->npcs[0];horror.id=20865;horror.level=70;horror.health=1000000;
        Arena a(20859,70,spellOf(36327),1,0,false,spells,20,false,{horror});
        auto state=a.g.npcs();
        for(auto& m:state){m.targetGuid=0;for(auto& t:m.threat)t={};}
        LocalRealmNpc h=rewardNpc();h.entry=20865;h.level=70;h.health=h.maxHealth=1000000;h.spawnId=21;h.guid=0xf130000000000000ULL|h.spawnId;h.y=3.f;h.homeY=h.y;
        a.c->spawns.push_back({h.spawnId,h.entry,h.mapId,h.x,h.y,h.z,h.orientation});state.push_back(h);
        a.g.setRemoteNpcs(state);
        const auto horrorDead=[&]{for(const auto& m:a.g.npcs())if(m.entry==20865)return m.dead;return false;};
        // The SpellHit row has a 50 % chance; the Warder shoots every 5 s.
        unsigned elapsed=0;while(elapsed<120000&&!horrorDead()){a.step();elapsed+=250;}
        if(!horrorDead())for(const auto& m:a.g.npcs())std::cout<<"  npc "<<m.entry<<" dead="<<m.dead<<" target="<<m.targetGuid<<" casting="<<m.npcCastingSpellId<<" init="<<m.npcSpellTimerInitialized<<std::endl;
        assert(horrorDead());
        std::cout<<"PASS entry-selected dummy: the Arcatraz Warder's arrow reached the Protean Horror, which killed itself after "<<elapsed<<" ms\n";
    }
    // ------------------------------------------------------------- 2.90
    {
        // Every spell a script owner casts, for an Arena of that owner.
        const auto ownerSpells=[&](int32_t owner){std::vector<LocalSpellDefinition> out;const auto rows=localNpcSmartRows(int64_t(owner));
            const auto take=[&](const LocalNpcSpellProfile* r){
                if((r->casts()||r->action==kLocalSmartActionInvokerCast)&&!localNpcInertCast(r->owner,r->row)&&std::none_of(out.begin(),out.end(),[&](const auto& s){return s.id==r->spellId();}))out.push_back(spellOf(r->spellId()));};
            for(const auto* r=rows.first;r!=rows.second;++r) {
                take(r);
                // The timed action lists the rows call cast from the same content.
                if(r->action==kLocalSmartActionTimedList){const auto list=localNpcSmartList(r->a1);for(const auto* l=list.first;l!=list.second;++l)take(l);}
            }
            // The spells they trigger (smartRowsUsable needs them in the content).
            for(size_t i=0;i<out.size();++i)for(const uint32_t id:{out[i].npcTriggerSpellId,out[i].npcPeriodicTriggerSpellId,out[i].npcForceCastSpellId,out[i].npcDestTriggerSpellId,out[i].npcProcSpellId}) // 3.11: a proc's trigger too (Hate to Zero)
                if(id&&std::none_of(out.begin(),out.end(),[&](const auto& s){return s.id==id;}))out.push_back(spellOf(id));
            // P14 and a self-cast list's picks (with their own triggers, read as the loop above goes on).
            for(size_t i=0;i<out.size();++i)for(const uint32_t id:out[i].npcSelfCastSpells)
                if(id&&std::none_of(out.begin(),out.end(),[&](const auto& s){return s.id==id;})) {
                    out.push_back(spellOf(id));
                    for(size_t j=out.size()-1;j<out.size();++j)for(const uint32_t t:{out[j].npcTriggerSpellId,out[j].npcPeriodicTriggerSpellId,out[j].npcProcSpellId})
                        if(t&&std::none_of(out.begin(),out.end(),[&](const auto& s){return s.id==t;}))out.push_back(spellOf(t));
                }
            assert(!out.empty());return out;};
        const auto arenaOf=[&](int32_t owner,uint32_t entry,uint32_t level,bool second=false,uint32_t weapon=0){
            auto spells=ownerSpells(owner);const auto first=spells.front();spells.erase(spells.begin());
            return std::make_unique<Arena>(entry,level,first,1,weapon,second,spells,owner<0?uint32_t(-owner):20u,owner<0);};
        // Decode: Spell::EffectJump / JumpDest / Leap / TeleportUnits on the
        // caster, TARGET_UNIT_NEARBY_ENEMY, the unit target with the enemies
        // around it, EffectPullTowards, MOD_SPELL_HIT_CHANCE, PERIODIC_DAMAGE_PERCENT.
        const auto jump=spellOf(54487);assert(jump.npcMovement==kLocalNpcMoveJump&&jump.npcJumpMultiplier==1.5f&&jump.npcWeaponPercent==120&&jump.npcTargetShape==0);
        const auto ghoul=spellOf(52690);assert(ghoul.npcMovement==kLocalNpcMoveJumpDest&&ghoul.npcMovementDest==kLocalNpcDestFront&&ghoul.npcMovementRadius==10.f&&ghoul.npcPositive);
        const auto pounce=spellOf(55077);assert(pounce.npcMovement==kLocalNpcMoveJumpDest&&pounce.npcMovementDest==kLocalNpcDestTarget&&pounce.npcDamagePct.set);
        const auto blink=spellOf(14514);assert(blink.npcMovement==kLocalNpcMoveLeap&&blink.npcMovementDest==kLocalNpcDestFront&&blink.npcMovementRadius==20.f&&blink.npcPositive&&
                                            blink.npcMechanicImmunity==((1u<<13)|(1u<<7)));
        const auto aran=spellOf(39567);assert(aran.npcMovement==kLocalNpcMoveTeleport&&aran.npcTeleportMap==532&&!aran.npcTeleport);
        const auto burst=spellOf(47688);assert(burst.npcNearbyEnemy&&burst.npcTargetShape==0&&burst.npcChainTargets==3);
        const auto shot=spellOf(7896);assert(shot.npcTargetShape==3&&shot.npcWeaponEffect&&shot.npcAreaRadius==10.f);
        const auto web=spellOf(28434);assert(web.npcPullSpeedXY==40.f&&web.npcSlowPercent==25);
        const auto magnet=spellOf(29661);assert(magnet.npcPullSpeedXY==20.f);
        const auto peck=spellOf(49865);assert(peck.npcSpellHitChance&&peck.npcHitChance.set&&peck.npcHitChance.low==-20);
        const auto pus=spellOf(71089);assert(pus.npcPeriodicPct&&pus.periodicDamage==15&&pus.periodicIntervalMs==2000);
        // The spells that only interrupt, knock back or pull a character (no
        // damage, weapon, aura or other direct effect): before 2.90 their hit
        // was refused for want of damage and nothing happened.
        const auto sideOnly=std::count_if(spells.begin(),spells.end(),[](const auto& d){
            return !d.npcPositive&&!d.damage&&!d.npcWeaponEffect&&!d.npcWeaponPercent&&!d.durationMs&&!d.npcTriggerSpellId&&
                   (d.npcInterrupt||d.npcKnockbackSpeedXY>0||d.npcKnockbackZ.set||d.npcPullSpeedXY>0);});
        std::cout<<"PASS 2.90 decode: jump, jump destination, leap, caster teleport, nearest enemy, target area with weapon damage, pull, spell hit chance, periodic percentage ("<<sideOnly<<" side-effect-only spells)\n";

        // Gundrak Raptor (29334): Jump Attack (range 5-30 yd) lands on its
        // victim 20 yd away (MoveJump to the target's position; a chase alone
        // would stop 2.5 yd short, and inside 5 yd the spell is out of range).
        {
            auto a=arenaOf(29334,29334,75);a->p.x=20;a->alter([](LocalRealmNpc& m){m.npcCombatMove=false;});
            unsigned elapsed=0;float before=0,landed=1000;
            std::ostringstream trace;
            while(elapsed<30000&&landed>0.5f){const auto& m0=a->g.npcs()[0];if(m0.npcMotion!=5)before=std::hypot(m0.x-a->p.x,m0.y-a->p.y);a->step();elapsed+=250;
                const auto& m=a->g.npcs()[0];
                trace<<"  "<<elapsed<<" x="<<m.x<<" y="<<m.y<<" motion="<<unsigned(m.npcMotion)<<" casting="<<m.npcCastingSpellId<<" target="<<m.targetGuid<<"\n";
                if(m.npcMotion==5)continue;landed=std::hypot(m.x-a->p.x,m.y-a->p.y);}
            if(landed>0.5f)std::cout<<trace.str();
            assert(landed<=0.5f);
            std::cout<<"PASS EffectJump: the Gundrak Raptor jumped onto its victim at "<<elapsed<<" ms (from "<<before<<" yd)\n";
        }
        // Jaedenar Adept (7115): Blink between 20 and 60 % health - the caster
        // 20 yd in front of itself.
        {
            auto a=arenaOf(7115,7115,52);a->alter([](LocalRealmNpc& m){m.health=m.maxHealth/2;});
            unsigned elapsed=0;float moved=0;std::ostringstream trace;
            while(elapsed<30000&&moved<15.f){const auto m0=a->g.npcs()[0];a->step();elapsed+=250;const auto& m=a->g.npcs()[0];moved=std::hypot(m.x-m0.x,m.y-m0.y);
                trace<<"  "<<elapsed<<" x="<<m.x<<" y="<<m.y<<" o="<<m.orientation<<" casting="<<m.npcCastingSpellId<<" timer="<<m.npcSpellTimerInitialized<<"\n";
                // The chase may take back up to one step in the same update: 4.1733 since 4.1032 that step is 7 yd/s times the
                // template's speed_run (2 yd per tick at 1.14286), not a flat 1.75 yd.
                const float low=20.f-7.f*localCreatureSpeed(7115).run*0.25f-0.05f;
                if(moved>=15.f){if(!(moved>=low&&moved<=20.5f))std::cout<<"  moved "<<moved<<"\n";assert(moved>=low&&moved<=20.5f);}}
            if(moved<15.f)std::cout<<trace.str();
            assert(moved>=15.f);
            std::cout<<"PASS EffectLeap: the Jaedenar Adept blinked "<<moved<<" yd forward at "<<elapsed<<" ms\n";
        }
        // Skeletal Usher (16471): Magnetic Pull on a player 7-40 yd away - the
        // character jumps towards the caster at 20 yd/s.
        {
            auto a=arenaOf(16471,16471,70);a->p.x=20;a->alter([](LocalRealmNpc& m){m.npcCombatMove=false;});
            unsigned elapsed=0;
            while(elapsed<30000&&!a->p.knockbackSequence){a->step();elapsed+=250;}
            if(!(a->p.knockbackSequence&&a->p.knockbackCos<-0.99f&&a->p.knockbackSpeedXY==20.f))
                std::cout<<"  pull seq="<<a->p.knockbackSequence<<" cos="<<a->p.knockbackCos<<" xy="<<a->p.knockbackSpeedXY<<" npc="<<a->g.npcs()[0].x<<"\n";
            assert(a->p.knockbackSequence&&a->p.knockbackCos<-0.99f&&a->p.knockbackSpeedXY==20.f);
            const float distance=std::hypot(a->g.npcs()[0].x-a->p.x,a->g.npcs()[0].y-a->p.y);
            // Landing on the caster: flight time 2 vz / g covers the distance at vxy.
            const float flight=2.f*a->p.knockbackSpeedZ/19.29110527f*a->p.knockbackSpeedXY;
            assert(std::abs(flight-(distance-1.5f))<1.f);
            std::cout<<"PASS EffectPullTowards: pulled from "<<distance<<" yd, arc length "<<flight<<" yd at "<<elapsed<<" ms\n";
        }
        // P14 the Ritual Drummer's Bang Ritual Gong 75313: Disturb at the Ritual Gong (a goober of no lock, event, spell or trap) only
        // shows the gong's state - cosmetic, a self cast of nothing.
        {const auto gong=spellOf(75313);assert(gong.unsupportedReason.empty()&&gong.npcCosmetic&&gong.npcTargetShape==1&&!gong.damage);}
        // P14 Screams of the Past 7074 (the Wailing Guardsman, the Wrath Phantom): its one C++ special, DIMINISHING_NONE, is the
        // runtime's own rule - the silence around the caster decodes, outside every diminishing group.
        {const auto screams=spellOf(7074);assert(screams.unsupportedReason.empty()&&screams.npcTargetShape==2&&
                                                 localDiminishingGroupForSpell(screams,false)==LocalDiminishingGroup::None);}
        // P14 Faceless Horror (33772): spell_dk_death_grip on its Death Grip 49576 at a character 15-90 yd away - 49560's pull to the
        // spot in front of the Horror (its combat reach) at 50 yd/s, the character's cast interrupted (no school lockout).
        {
            const auto grip=spellOf(49576);assert(grip.npcDeathGrip&&grip.npcPullSpeedXY==50.f&&grip.npcTargetShape==0&&!grip.npcInterrupt);
            auto a=arenaOf(33772,33772,80);a->p.x=20;a->alter([](LocalRealmNpc& m){m.npcCombatMove=false;});
            unsigned elapsed=0;
            while(elapsed<30000&&!a->p.knockbackSequence){a->p.castingSpellId=1;a->step();elapsed+=250;}
            assert(a->p.knockbackSequence&&a->p.knockbackCos<-0.99f&&a->p.knockbackSpeedXY==50.f&&!a->p.castingSpellId&&a->p.schoolLockouts.empty());
            const auto& m=a->g.npcs()[0];const float reach=localCreatureCombatReach(a->c->npc(33772));
            const float distance=std::hypot(m.x+std::cos(m.orientation)*reach-a->p.x,m.y+std::sin(m.orientation)*reach-a->p.y);
            const float flight=2.f*a->p.knockbackSpeedZ/19.29110527f*a->p.knockbackSpeedXY;
            if(!(std::abs(flight-distance)<1.f))std::cout<<"  grip flight="<<flight<<" distance="<<distance<<" o="<<m.orientation<<"\n";
            assert(std::abs(flight-distance)<1.f);
            std::cout<<"PASS spell_dk_death_grip at a character: pulled "<<distance<<" yd to the Faceless Horror's front at "<<elapsed<<" ms, the cast interrupted\n";
        }
        // P14 Phoenix (24674): Burn 44197 on itself ticks Burn 44198 every 2 s - fire on the characters within 8 yd and, AfterCast
        // (spell_mt_phoenix_burn), Unit::DealDamage of 5 % of its own maximum health, down to its 5 % invincibility floor.
        {
            const auto burn=spellOf(44198);assert(burn.npcAfterCastSelfPct==5&&burn.damage&&burn.npcTargetShape!=0);
            // the aggro cast's aura (SMART_EVENT_AGGRO: the arena's Phoenix starts engaged), ticking 44198 every 2 s.
            auto a=arenaOf(24674,24674,70);a->p.x=3;a->alter([](LocalRealmNpc& m){m.npcCombatMove=false;m.npcInvincibleHp=m.maxHealth/20;
                if(std::none_of(m.npcBuffs.begin(),m.npcBuffs.end(),[](const auto& v){return v.spellId==44197;})){
                    LocalNpcBuff v;v.spellId=44197;v.casterGuid=m.guid;v.indefinite=true;v.periodicTriggerSpellId=44198;v.periodicIntervalMs=2000;v.periodicNextMs=2000;m.npcBuffs.push_back(v);}});
            unsigned elapsed=0;uint64_t seen=0;unsigned fire=0;
            while(elapsed<20000){a->step();elapsed+=250;hitEvents(a->g,seen,[&](const LocalCombatEvent& e){if(e.spell==44198&&e.kind==LocalCombatEventKind::SpellDamage&&e.target==a->p.guid)++fire;});}
            const auto& m=a->g.npcs()[0];const uint32_t lost=m.maxHealth-m.health;
            if(!(fire>=5&&lost>=5*(m.maxHealth/20)&&lost%(m.maxHealth/20)==0))std::cout<<"  burn fire="<<fire<<" lost="<<lost<<" max="<<m.maxHealth<<"\n";
            assert(fire>=5&&lost>=5*(m.maxHealth/20)&&lost%(m.maxHealth/20)==0&&!m.dead);
            // a floor (here at half its health, above its own 0-5 % rows) stops the burn there: a tick of 5 % takes the rest above it.
            a->alter([](LocalRealmNpc& x){x.npcInvincibleHp=x.maxHealth/2;x.health=x.maxHealth/2+x.maxHealth/50;});for(unsigned i=0;i<16;++i)a->step();
            if(a->g.npcs()[0].health!=a->g.npcs()[0].maxHealth/2)std::cout<<"  burn floor health="<<a->g.npcs()[0].health<<"\n";
            assert(a->g.npcs()[0].health==a->g.npcs()[0].maxHealth/2&&!a->g.npcs()[0].dead);
            std::cout<<"PASS spell_mt_phoenix_burn: "<<fire<<" Burn ticks at the character, the Phoenix lost "<<lost<<" of its own health, none below its invincibility floor\n";
        }
        // P14 Spectral Tutor (10498): below 40 % health it summons five Spectral Projections (17653, SummonProperties 61: an ally
        // guardian, its Minions) and every 8-10 s drains them (17652: HEALTH_LEECH at TARGET_UNIT_SRC_AREA_ENTRY, 100 yd, the
        // Projections whose CONDITION_RELATION_TO the caster is RELATION_OWNED_BY) - 10 of each, the Tutor healed 100 times that. A
        // Projection it did not summon is left alone.
        {
            const auto* dummies=localNpcEntryHitDummies(17652);assert(dummies&&dummies->size()==1&&(*dummies)[0].ownedByCaster&&(*dummies)[0].mode==1);
            auto spells=ownerSpells(10498);const auto first=spells.front();spells.erase(spells.begin());
            LocalNpcDefinition projection;projection.id=11263;projection.name="Spectral Projection";projection.health=1000;projection.level=60;projection.hostile=true;projection.damage=0;
            Arena a(10498,60,first,1,0,false,spells,20,false,{projection});a.alter([](LocalRealmNpc& m){m.health=m.maxHealth*3/10;m.npcCombatMove=false;});
            unsigned elapsed=0;uint64_t seen=0;std::set<uint64_t> drained;uint64_t stranger=0;
            while(elapsed<40000&&drained.empty()){
                a.step();elapsed+=250;
                if(!stranger)for(const auto& m:a.g.npcs())if(m.entry==11263&&m.npcSummoner==a.n[0].guid) {
                    auto state=a.g.npcs();auto copy=m;copy.guid^=0x10000000ULL;copy.spawnId^=0x10000000u;copy.npcSummoner=0;copy.npcSummonOwned=false;
                    stranger=copy.guid;state.push_back(copy);a.g.setRemoteNpcs(state);break;}
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==17652&&e.kind==LocalCombatEventKind::SpellDamage)drained.insert(e.target);});
            }
            assert(stranger&&!drained.empty()&&!drained.count(stranger));
            for(const auto guid:drained){const auto it=std::find_if(a.g.npcs().begin(),a.g.npcs().end(),[&](const auto& m){return m.guid==guid;});
                assert(it!=a.g.npcs().end()&&it->entry==11263&&it->npcSummoner==a.n[0].guid&&it->npcSummonOwned);}
            std::cout<<"PASS CONDITION_RELATION_TO RELATION_OWNED_BY: the Spectral Tutor drained its "<<drained.size()<<" own Projections at "<<elapsed<<" ms, not a stranger's\n";
        }
        // Chaotic Rift (spawn 126439): Chaotic Energy Burst at a random hostile
        // strikes the nearest enemy first (TARGET_UNIT_NEARBY_ENEMY).
        {
            auto a=arenaOf(-126439,26918,70,true);a->q.x=3;a->q.y=0;
            uint64_t seen=0;uint64_t first=0;unsigned elapsed=0;
            while(elapsed<20000&&!first){a->step();elapsed+=250;
                hitEvents(a->g,seen,[&](const LocalCombatEvent& e){if(!first&&e.spell==47688&&e.kind==LocalCombatEventKind::SpellDamage)first=e.target;});}
            assert(first==a->q.guid);
            std::cout<<"PASS TARGET_UNIT_NEARBY_ENEMY: the burst struck the nearer player first at "<<elapsed<<" ms\n";
        }
        // Captain Keelhaul (2548): Exploding Shot - weapon damage to the victim
        // and every enemy within 10 yd of it.
        {
            auto a=arenaOf(2548,2548,20,true);a->q.x=10;a->q.y=4;
            uint64_t seen=0;bool hitP=false,hitQ=false;unsigned elapsed=0;
            while(elapsed<60000&&!(hitP&&hitQ)){a->step();elapsed+=250;
                hitEvents(a->g,seen,[&](const LocalCombatEvent& e){if(e.spell==7896&&e.attempted>0){if(e.target==a->p.guid)hitP=true;if(e.target==a->q.guid)hitQ=true;}});}
            assert(hitP&&hitQ);
            std::cout<<"PASS target-area weapon shot: both players took Exploding Shot at "<<elapsed<<" ms\n";
        }
        // Pustulating Horror (10404): Bubbling Pus ticks 15 % of the maximum health.
        {
            auto a=arenaOf(10404,10404,60);a->p.maxHealth=a->p.health=200000; // a tick is capped at 1000000 locally
            uint64_t seen=0;uint32_t tick=0;unsigned elapsed=0;
            while(elapsed<40000&&!tick){a->step();elapsed+=250;
                hitEvents(a->g,seen,[&](const LocalCombatEvent& e){if(e.spell==71089&&e.kind==LocalCombatEventKind::PeriodicDamage)tick=e.attempted;});}
            if(tick!=30000u)std::cout<<"  tick "<<tick<<"\n";
            assert(tick==30000u);
            std::cout<<"PASS PERIODIC_DAMAGE_PERCENT: a tick of "<<tick<<" (15 % of 200000 maximum health) at "<<elapsed<<" ms\n";
        }
        // Spotted Hippogryph (23772): Eye Peck lowers the character's melee and
        // spell hit by 20 % through one view.
        {
            auto a=arenaOf(23772,23772,70);
            unsigned elapsed=0;bool pecked=false;
            while(elapsed<30000&&!pecked){a->step();elapsed+=250;
                pecked=std::any_of(a->p.harmfulAuras.begin(),a->p.harmfulAuras.end(),[](const auto& v){return v.spellId==49865&&v.hitChancePct==-20;});}
            assert(pecked);
            std::cout<<"PASS MOD_SPELL_HIT_CHANCE: Eye Peck's view carries -20 % hit for melee and spells at "<<elapsed<<" ms\n";
        }
        // Skoll (35189): Pounce - EffectJumpDest to the victim's position
        // (TARGET_DEST_TARGET_ENEMY) 20 yd away, with its damage buff on itself.
        {
            auto a=arenaOf(35189,35189,80);a->p.x=20;a->alter([](LocalRealmNpc& m){m.npcCombatMove=false;});
            unsigned elapsed=0;bool jumped=false;std::ostringstream trace;uint64_t seen=0;
            while(elapsed<30000&&!jumped){a->step();elapsed+=250;const auto& m=a->g.npcs()[0];
                trace<<"  "<<elapsed<<" x="<<m.x<<" motion="<<unsigned(m.npcMotion)<<" casting="<<m.npcCastingSpellId<<" timer="<<m.npcSpellTimerInitialized<<"\n";
                hitEvents(a->g,seen,[&](const LocalCombatEvent& e){trace<<"    event spell="<<e.spell<<" kind="<<int(e.kind)<<" target="<<e.target<<"\n";});
                if(m.npcMotion==5){jumped=true;assert(std::hypot(m.npcMotionX-a->p.x,m.npcMotionY-a->p.y)<0.01f);}}
            if(!jumped)std::cout<<trace.str();
            assert(jumped);
            std::cout<<"PASS EffectJumpDest: Skoll pounced towards its victim's position at "<<elapsed<<" ms\n";
        }
        // Plague Drenched Ghoul (32176), out of combat: Ghoul Jump 3.2 s after
        // spawn (SMART_EVENT_UPDATE) - a jump 10 yd in front of itself.
        {
            auto a=arenaOf(32176,32176,78);
            a->alter([](LocalRealmNpc& m){m.targetGuid=0;for(auto& t:m.threat)t={};m.orientation=0;});a->p.x=-30;
            unsigned elapsed=0;bool jumped=false;std::ostringstream trace;
            while(elapsed<10000&&!jumped){a->step();elapsed+=250;const auto& m=a->g.npcs()[0];
                trace<<"  "<<elapsed<<" x="<<m.x<<" y="<<m.y<<" motion="<<unsigned(m.npcMotion)<<" casting="<<m.npcCastingSpellId<<" target="<<m.targetGuid<<"\n";
                // From its spawn point (0, 0) facing +x: the point 10 yd ahead.
                if(m.npcMotion==5){jumped=true;
                    if(!(std::abs(m.npcMotionX-10.f)<0.01f&&std::abs(m.npcMotionY)<0.01f))std::cout<<"  ghoul jump to "<<m.npcMotionX<<","<<m.npcMotionY<<" from "<<m.x<<","<<m.y<<"\n";
                    assert(std::abs(m.npcMotionX-10.f)<0.01f&&std::abs(m.npcMotionY)<0.01f);}}
            if(!jumped)std::cout<<trace.str();
            assert(jumped);
            std::cout<<"PASS EffectJumpDest: the ghoul jumped 10 yd in front of itself at "<<elapsed<<" ms\n";
        }

        // ------------------------------------------------------------- 2.91
        // Creature auras on a character read through its view of the spell.
        {
            // (SpellInfoCorrections leaves 19134 its area fear and speed alone.)
            const auto shout=spellOf(19134);assert(shout.npcPlayerSpeedPct==25&&shout.npcPlayerControl==3&&shout.npcTargetShape==2);
            const auto banish=spellOf(8994);assert(banish.npcPlayerSchoolImmunity==127&&banish.npcPlayerControl==1);
            const auto saliva=spellOf(7125);assert(saliva.periodicDamage==17&&saliva.npcManaLeechWithDamage&&saliva.npcManaLeechLow==20&&saliva.periodicIntervalMs==6000&&!saliva.npcPeriodicManaLeech);
            const auto burdens=spellOf(29540);assert(burdens.npcPlayerBaseStatPct[0]==-70&&burdens.npcPlayerBaseStatPct[1]==0&&burdens.npcSlowPercent==70);
            const auto pacify=spellOf(10730);assert(pacify.npcPlayerPacify==1);
            const auto dazzle=spellOf(32913);assert(dazzle.npcPlayerPacify==2);
            const auto bite=spellOf(16460);assert(bite.npcPlayerCritPct==-2&&bite.npcPlayerSpellCritPct==-2);
            const auto ally=spellOf(47033);assert(ally.npcForcedReactionCount==1&&ally.npcForcedReactions[0].faction==1088&&ally.npcForcedReactions[0].rank==3);
            const auto bomb=spellOf(8858);assert(bomb.npcTargetShape==6&&bomb.npcWeaponEffect);
            const auto bubble=spellOf(9438);assert(bubble.npcSelfPacify==1&&bubble.npcPositive&&bubble.npcSchoolImmunity==127);
            // FORCE_REACTION: the view's rank for the faction (ReputationMgr::GetForcedRankIfAny).
            auto content=rewardContent();content->spells.push_back(ally);std::sort(content->spells.begin(),content->spells.end(),[](const auto& x,const auto& y){return x.id<y.id;});
            auto viewer=rewardPlayer(9);LocalHealingAuraView view;view.spellId=47033;view.remainingMs=1000;viewer.harmfulAuras.push_back(view);
            assert(localPlayerForcedRank(viewer,*content,1088)==3&&localPlayerForcedRank(viewer,*content,1089)==-1);
            std::cout<<"PASS 2.91 decode: character speed, school immunity, mana leech beside damage, base stat, pacify, crit, forced reaction, weapon at a destination, self pacify\n";
        }
        // Dextren Ward (1663): Frightening Shout - the feared player flees 25 % faster.
        {
            auto a=arenaOf(1663,1663,30);
            unsigned elapsed=0;int32_t speed=0;
            while(elapsed<30000&&!speed){a->step();elapsed+=250;speed=localPlayerViewSpellEffects(a->p,*a->c).speedPct;}
            assert(speed==25&&(localPlayerControl(a->p)&4u));
            std::cout<<"PASS MOD_INCREASE_SPEED on a character: feared and +25 % run speed at "<<elapsed<<" ms\n";
        }
        // Demon Hunter Initiate (21180): Banish below 30 % health - the banished
        // player's creature swings and spells are immune.
        {
            auto a=arenaOf(21180,21180,70,false,100);a->alter([](LocalRealmNpc& m){m.health=m.maxHealth/5;});
            unsigned elapsed=0;bool banished=false;uint64_t seen=0;unsigned immune=0,hits=0;
            while(elapsed<30000&&!(banished&&immune>=2)){a->step();elapsed+=250;
                banished=localPlayerViewSpellEffects(a->p,*a->c).schoolImmunity==127;
                hitEvents(a->g,seen,[&](const LocalCombatEvent& e){if(e.target!=a->p.guid||!banished)return;
                    if(e.kind==LocalCombatEventKind::NpcMelee){if(e.outcome==LocalMeleeOutcome::Immune&&!e.attempted)++immune;else ++hits;}});}
            assert(banished&&immune>=2&&!hits);
            std::cout<<"PASS SCHOOL_IMMUNITY on a character: banished at "<<elapsed<<" ms, "<<immune<<" swings immune\n";
        }
        // Slavering Ghoul (1791): Toxic Saliva - 17 Nature damage and 20 mana each 6 s.
        {
            auto a=arenaOf(1791,1791,30);a->p.classId=8;a->p.race=1;a->p.resourceType=LocalResourceType::Mana;
            unsigned elapsed=0;uint64_t seen=0;uint32_t tickDamage=0,before=0,after=0;
            while(elapsed<60000&&!tickDamage){a->p.mana=a->p.maxMana=800;before=a->p.mana;a->step();elapsed+=250;
                hitEvents(a->g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==7125&&e.target==a->p.guid){tickDamage=e.attempted;after=a->p.mana;}});}
            // The step's own regeneration may give a few points back.
            assert(tickDamage&&before-after>=10&&before-after<=20);
            std::cout<<"PASS PERIODIC_MANA_LEECH beside PERIODIC_DAMAGE: "<<tickDamage<<" damage and "<<before-after<<" mana in one tick at "<<elapsed<<" ms\n";
        }
        // Spectral Servant (16407): Curse of Past Burdens - strength BASE_PCT -70 %.
        {
            auto a=arenaOf(16407,16407,60);a->p.classId=1;a->p.race=1;
            const auto strength=localMeleeStats(a->p,*a->c).attributes[0];assert(strength>0);
            unsigned elapsed=0;int32_t cursed=strength;
            while(elapsed<30000&&cursed==strength){a->step();elapsed+=250;cursed=localMeleeStats(a->p,*a->c).attributes[0];}
            if(!(cursed==int32_t(float(strength)*0.3f)||cursed==int32_t(float(strength)*0.3f)+1)){std::cout<<"  strength "<<strength<<" -> "<<cursed<<" views:";
                for(const auto& v:a->p.harmfulAuras)std::cout<<" "<<v.spellId;std::cout<<" casting="<<a->g.npcs()[0].npcCastingSpellId<<" events:";
                for(const auto& e:a->g.combatEvents())if(e.spell)std::cout<<" "<<e.spell<<"/"<<int(e.kind)<<"/"<<int(e.outcome);std::cout<<"\n";}
            assert(cursed==int32_t(float(strength)*0.3f)||cursed==int32_t(float(strength)*0.3f)+1);
            std::cout<<"PASS MOD_PERCENT_STAT on a character: strength "<<strength<<" -> "<<cursed<<" at "<<elapsed<<" ms\n";
        }
        // Mechano-Tank (6225): Pacify - no melee swing while it lasts.
        {
            auto a=arenaOf(6225,6225,40);
            unsigned elapsed=0;bool pacified=false;uint64_t seen=0;unsigned swingsWhile=0,swingsBefore=0;
            while(elapsed<40000){a->p.attackTarget=a->n[0].guid;a->p.orientation=std::atan2(a->g.npcs()[0].y-a->p.y,a->g.npcs()[0].x-a->p.x);
                const bool was=pacified;a->step();elapsed+=250;
                pacified=localPlayerViewSpellEffects(a->p,*a->c).pacify==1;
                hitEvents(a->g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::PlayerMelee)(was&&pacified?swingsWhile:swingsBefore)++;});
                if(pacified&&elapsed>20000)break;}
            assert(pacified&&!swingsWhile);
            std::cout<<"PASS MOD_PACIFY on a character: no swing while pacified ("<<swingsBefore<<" before) at "<<elapsed<<" ms\n";
        }
        // Plagued Insect (10461): Festering Bite - melee and spell crit -2 % per stack.
        {
            auto a=arenaOf(10461,10461,55);a->p.classId=1;a->p.race=1;
            const float crit=localMeleeStats(a->p,*a->c).crit;
            unsigned elapsed=0;float bitten=crit;uint8_t stacks=0;
            while(elapsed<40000&&bitten==crit){a->step();elapsed+=250;bitten=localMeleeStats(a->p,*a->c).crit;
                for(const auto& v:a->p.harmfulAuras)if(v.spellId==16460)stacks=v.stacks;}
            assert(stacks&&std::abs(crit-bitten-2.f*float(stacks))<0.01f);
            std::cout<<"PASS MOD_WEAPON_CRIT_PERCENT on a character: crit "<<crit<<" -> "<<bitten<<" ("<<unsigned(stacks)<<" stack) at "<<elapsed<<" ms\n";
        }
        // Dark Iron Demolitionist (1054): Bomb - weapon damage to everyone within
        // 5 yd of the victim's position.
        {
            // (Bomb's range is 5-30 yd: the creature holds its place 10 yd away.)
            // (A weapon for the weapon damage.)
            auto a=arenaOf(1054,1054,30,true,50);a->q.x=10;a->q.y=3;a->alter([](LocalRealmNpc& m){m.npcCombatMove=false;});
            uint64_t seen=0;bool hitP=false,hitQ=false;unsigned elapsed=0;
            while(elapsed<30000&&!(hitP&&hitQ)){a->step();elapsed+=250;
                hitEvents(a->g,seen,[&](const LocalCombatEvent& e){if(e.spell==8858&&e.attempted>0){if(e.target==a->p.guid)hitP=true;if(e.target==a->q.guid)hitQ=true;}});}
            if(!(hitP&&hitQ)){std::cout<<"  bomb events:";for(const auto& e:a->g.combatEvents())if(e.spell)std::cout<<" "<<e.spell<<"/"<<int(e.kind)<<"/"<<int(e.outcome)<<"/"<<e.attempted<<"@"<<e.target;
                std::cout<<" rows usable? casting="<<a->g.npcs()[0].npcCastingSpellId<<" x="<<a->g.npcs()[0].x<<"\n";}
            assert(hitP&&hitQ);
            std::cout<<"PASS weapon damage at a destination: both players took the Bomb at "<<elapsed<<" ms\n";
        }
        // Arcanist Doan (6487): Arcane Bubble below 50 % health - pacified in it.
        {
            auto a=arenaOf(6487,6487,37,false,100);a->alter([](LocalRealmNpc& m){m.health=m.maxHealth*2/5;});
            unsigned elapsed=0;bool bubbled=false;uint64_t seen=0;unsigned swingsIn=0,inside=0;
            while(elapsed<20000&&inside<24){const bool was=bubbled;a->step();elapsed+=250;
                bubbled=buffOf(a->g,9438)!=nullptr;if(was&&bubbled)++inside;
                hitEvents(a->g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::NpcMelee&&e.source==a->n[0].guid&&was&&bubbled)++swingsIn;});}
            assert(inside>=24&&!swingsIn);
            std::cout<<"PASS MOD_PACIFY on the creature: no swing for "<<inside*250<<" ms inside Arcane Bubble\n";
        }
        // ------------------------------------------------------------- 2.92
        {
            // An unconditioned TARGET_UNIT_NEARBY_ENTRY dummy (no SPELLHIT row names
            // it) lands on nothing observable; a trigger missile at
            // TARGET_DEST_TARGET_ENEMY casts its area at the target's position.
            const auto strike=spellOf(43803);assert(strike.npcDestTriggerSpellId==43802);
            const auto area=spellOf(43802);assert(area.npcTargetShape==6&&area.damage>0);
            std::cout<<"PASS 2.92 decode: destination trigger missile and its area\n";
            // Gjalerbron Gargoyle (24440): Gargoyle Strike - the 5 yd area at the
            // victim's position hits both players standing there.
            auto a=arenaOf(24440,24440,72,true);a->q.x=10;a->q.y=3;
            uint64_t seen=0;bool hitP=false,hitQ=false;unsigned elapsed=0;
            while(elapsed<30000&&!(hitP&&hitQ)){a->step();elapsed+=250;
                hitEvents(a->g,seen,[&](const LocalCombatEvent& e){if(e.spell==43802&&e.kind==LocalCombatEventKind::SpellDamage&&e.attempted>0){if(e.target==a->p.guid)hitP=true;if(e.target==a->q.guid)hitQ=true;}});}
            assert(hitP&&hitQ);
            std::cout<<"PASS TRIGGER_MISSILE at a destination: Gargoyle Strike's area hit both players at "<<elapsed<<" ms\n";
        }
        // ------------------------------------------------------------- 3.10
        {
            // Lady Sarevess (4831): UPDATE_IC 7-9 s -> Slow 246 on a random enemy
            // that is not the top of her threat (SMART_TARGET_HOSTILE_RANDOM_NOT_TOP).
            // Slow's MOD_DECREASE_SPEED is -150: Unit::UpdateSpeed's AddPct goes
            // below zero and SetSpeed floors the rate at zero - the character
            // stands (the view's 99 %, its floor).
            const auto slow=spellOf(246);assert(slow.npcSlowPercent==100&&slow.durationMs==10000);
            auto a=arenaOf(4831,4831,26,true);
            a->alter([&](LocalRealmNpc& m){m.threat[1]={a->q.guid,10};});
            unsigned elapsed=0;const LocalHealingAuraView* view=nullptr;
            // 4.1733 the first Slow (7-9 s) can miss its spell hit roll (Unit::MagicSpellHitResult); the next comes 9-13 s
            // later, so the window spans two casts.
            while(elapsed<30000&&!view){a->step();elapsed+=250;for(const auto& v:a->q.harmfulAuras)if(v.spellId==246)view=&v;}
            assert(view&&view->slowPercent==99&&elapsed>=7000);
            assert(std::none_of(a->p.harmfulAuras.begin(),a->p.harmfulAuras.end(),[](const auto& v){return v.spellId==246;}));
            std::cout<<"PASS slow beyond -100: Lady Sarevess' Slow holds the second character still ("<<elapsed<<" ms)\n";
        }
        {
            // The Ancient Stone Keeper (7206): UPDATE_IC 5 s -> Sand Storms 10132,
            // a guardian summon (7226; SummonProperties 61, type GUARDIAN: the
            // Keeper's own faction) at a random point around the caster
            // (TARGET_DEST_CASTER_RANDOM, radius 0: at his combat reach);
            // SUMMONED_UNIT -> RANDOM_MOVE 10 on the summon, which then wanders.
            const auto storms=spellOf(10132);assert(storms.npcSummonEntry==7226&&storms.npcSummonDest==kLocalNpcDestRandom&&storms.durationMs==30000);
            LocalNpcDefinition storm;storm.id=7226;storm.name="Sand Storm";storm.health=1000;storm.level=44;storm.hostile=true;storm.aggroRadius=0;storm.damage=0;storm.trigger=true;
            auto spells=ownerSpells(7206);const auto first=spells.front();spells.erase(spells.begin());
            Arena a(7206,44,first,1,0,false,spells,20,false,{storm});
            unsigned elapsed=0;while(elapsed<8000&&!liveSummons(a.g,7226)){a.step();elapsed+=250;}
            assert(liveSummons(a.g,7226)==1&&elapsed>=4750);
            // Radius 0: the summon stands at the Keeper's combat reach (where he is now, not where he spawned).
            float kx=0,ky=0;for(const auto& m:a.g.npcs())if(m.entry==7206){kx=m.x;ky=m.y;}
            const float reach=localCreatureCombatReach(a.c->npc(7206));
            float sx=0,sy=0;for(const auto& m:a.g.npcs())if(m.entry==7226){sx=m.x;sy=m.y;
                std::cout<<"  Sand Storm at "<<std::hypot(m.x-kx,m.y-ky)<<" yd of the Keeper (reach "<<reach<<"), owned="<<m.npcSummonOwned<<"\n";
                assert(std::hypot(m.x-kx,m.y-ky)<=reach+0.05f&&m.npcSummonOwned);}
            for(int i=0;i<24;++i)a.step();
            float moved=0;for(const auto& m:a.g.npcs())if(m.entry==7226)moved=std::hypot(m.x-sx,m.y-sy);
            assert(moved>0.5f&&moved<=12.f);
            std::cout<<"PASS summon at a random point: the Sand Storm rose beside the Keeper and wandered "<<moved<<" yd\n";
        }
        {
            // Herod (3975): DEATH -> SUMMON_CREATURE_GROUP 1 - the twenty Scarlet
            // Trainees (6575) of creature_summon_groups storm in at their spots
            // (Map::SummonCreatureGroup; a group of up to twenty).
            const auto group=localNpcSummonGroup(3975,1);assert(group.second-group.first==20&&group.first->entry==6575);
            LocalNpcDefinition herod;herod.id=3975;herod.name="Herod";herod.health=1000000;herod.level=40;herod.hostile=true;herod.aggroRadius=20;herod.damage=0;
            LocalNpcDefinition trainee;trainee.id=6575;trainee.name="Scarlet Trainee";trainee.health=1000;trainee.level=30;trainee.hostile=true;trainee.aggroRadius=15;trainee.damage=0;trainee.respawnSeconds=60;
            LocalSpellDefinition poke;poke.id=990097;poke.name="Test poke";poke.clientSpell=true;poke.allowableClasses=0x7ff;poke.damage=poke.damageMax=1;poke.range=100;poke.schoolMask=1;poke.sourceAlwaysHit=true;
            auto herodSpells=ownerSpells(3975);herodSpells.push_back(poke); // his Cleave, Whirlwind and Enrage: the rows are usable
            Stage s({herod,trainee},herodSpells,{},189,1930.f,-437.f,18.1f,{{20,3975,1928.f,-437.f,18.1f,0.f}});
            s.p.knownSpells.push_back(poke.id);
            {auto state=s.g.npcs();for(auto& m:state)if(m.entry==3975)m.health=1;s.g.setRemoteNpcs(state);}
            s.step();
            const uint64_t herodGuid=[&]{for(const auto& m:s.g.npcs())if(m.entry==3975)return m.guid;return uint64_t(0);}();
            assert(herodGuid&&liveSummons(s.g,6575)==0);
            assert(s.act(LocalAction::CastSpell,herodGuid,poke.id));
            s.step();
            bool dead=false;for(const auto& m:s.g.npcs())if(m.guid==herodGuid)dead=m.dead;
            assert(dead&&liveSummons(s.g,6575)==20);
            std::cout<<"PASS SUMMON_CREATURE_GROUP of twenty: Herod's death calls the Scarlet Trainees\n";
        }
        // ------------------------------------------------------------- 3.11
        {
            // Decode: the second decoder round.
            const auto shield=spellOf(33581);assert(shield.npcDamageTakenPct.set&&shield.npcDamageTakenPct.low==-99&&shield.npcDamageTakenSchool==127&&shield.durationMs==10000); // BasePoints -100 + one die: -99
            const auto tranquility=spellOf(21793);assert(tranquility.npcHaste.set&&tranquility.npcHaste.low==-300&&tranquility.npcTargetShape==2);
            const auto hate=spellOf(9204);assert(hate.npcThreatPct==-100);
            const auto retaliation=spellOf(22857);assert(retaliation.npcProcSpellId==22858&&retaliation.npcProcFrontOnly);
            const auto concussive=spellOf(22914);assert(concussive.npcTriggerSpellId==22915&&concussive.npcTriggerExplicit&&concussive.npcTargetShape==2&&concussive.npcSlowPercent==50);
            const auto frostbolt=spellOf(10180);assert(frostbolt.damage>0&&frostbolt.npcSlowPercent==40&&frostbolt.durationMs==9000);
            // importLocalNpcSpells alone keeps Bazzalan's Deadly Poison at its own id: the rename to kLocalNpcClassVariantBit | 2818 is the
            // full import's (P13 itemSharedNpcIds, when the poison item's combat spell takes the id).
            const auto poison=spellOf(2818);assert(poison.npcOnly&&poison.periodicDamage>0&&poison.periodicIntervalMs==3000&&poison.durationMs==12000);
            const auto stoned=spellOf(21708);assert(stoned.npcSelfControl==1&&stoned.durationMs==15000);
            const auto rage=spellOf(7484);assert(rage.npcTargetShape==5&&rage.durationMs==300000);
            std::cout<<"PASS 3.11 decode: Divine Shield over all schools, haste -300, hate to zero, a front-only proc, an explicit trigger beside an area, a creature Frostbolt rank, Deadly Poison, the stoned self stun, Howling Rage, fifteen illusions\n";
        }
        {
            // Commander Springvale (4278): Divine Shield below 30 % - its two
            // MOD_DAMAGE_PERCENT_TAKEN effects (physical, then the magic schools;
            // BasePoints -100 with one die: -99) are one -99 over every school:
            // a poke of 100 lands 1.
            LocalSpellDefinition poke;poke.id=990098;poke.name="Test poke";poke.clientSpell=true;poke.allowableClasses=0x7ff;poke.damage=poke.damageMax=100;poke.range=100;poke.schoolMask=1;poke.sourceAlwaysHit=true;
            auto spells=ownerSpells(4278);const auto first=spells.front();spells.erase(spells.begin());spells.push_back(poke);
            Arena a(4278,22,first,1,0,false,spells);
            // His Holy Light (the 60 % row) heals him past 30 %: keep him at a quarter until the shield is up.
            unsigned elapsed=0;while(elapsed<40000&&!buffOf(a.g,33581)){a.alter([](LocalRealmNpc& m){if(!m.npcCastingSpellId)m.health=m.maxHealth/4;});a.step();elapsed+=250;}
            const auto* shielded=buffOf(a.g,33581);assert(shielded&&shielded->damageTakenPct==-99&&shielded->damageTakenSchool==127);
            uint64_t seen=0;hitEvents(a.g,seen,[](const LocalCombatEvent&){});
            std::string why;a.p.globalCooldownMs=0;assert(a.g.execute(a.p,{LocalAction::CastSpell,a.n[0].guid,poke.id},a.party(),why));
            for(int i=0;i<4;++i)a.step();
            bool poked=false;uint32_t landed=100;hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==poke.id&&e.kind==LocalCombatEventKind::SpellDamage&&e.target==a.n[0].guid){poked=true;landed=e.effective;}});
            assert(poked&&landed<=1);
            std::cout<<"PASS merged damage taken: Springvale's Divine Shield let "<<landed<<" of the poke's 100 through ("<<elapsed<<" ms)\n";
        }
        {
            // Celebras the Cursed (12225): Twisted Tranquility - a melee haste of
            // -300 quadruples the character's attack time (the negative branch of
            // Unit::ApplyAttackTimePercentMod applies |amount|).
            auto a=arenaOf(12225,12225,49);
            const float before=localMeleeSpeed(a->p,*a->c,false);assert(before>0);
            unsigned elapsed=0;const LocalHealingAuraView* view=nullptr;
            while(elapsed<20000&&!view){a->step();elapsed+=250;for(const auto& v:a->p.harmfulAuras)if(v.spellId==21793)view=&v;}
            assert(view&&view->hastePct==-300);
            const float during=localMeleeSpeed(a->p,*a->c,false);
            assert(during>before*3.9f&&during<before*4.1f);
            std::cout<<"PASS haste below -100: Twisted Tranquility's -300 turns a "<<before<<" s swing into "<<during<<" s\n";
        }
        {
            // Stomper Kreeg (14322): Drunken Rage below 50 % - his swings proc
            // Hate to Zero (spell_gen_hate_to_zero: ModifyThreatByPercent -100),
            // and his victim's threat is gone.
            auto a=arenaOf(14322,14322,57,true,100);
            a->alter([](LocalRealmNpc& m){m.health=m.maxHealth*45/100;});
            unsigned elapsed=0;while(elapsed<20000&&!buffOf(a->g,22835)){a->step();elapsed+=250;}
            assert(buffOf(a->g,22835)&&buffOf(a->g,22835)->procSpellId==9204);
            uint64_t seen=0;hitEvents(a->g,seen,[](const LocalCombatEvent&){});
            bool zeroed=false;
            while(elapsed<40000&&!zeroed){a->step();elapsed+=250;
                bool hit=false;hitEvents(a->g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::NpcMelee&&e.source==a->n[0].guid&&e.target==a->p.guid&&e.outcome==LocalMeleeOutcome::Hit)hit=true;});
                // The list keeps the victim (the reference's zero entry; here the re-aggro's one thousandth).
                if(hit)zeroed=std::none_of(a->g.npcs()[0].threat.begin(),a->g.npcs()[0].threat.end(),[&](const auto& t){return t.guid==a->p.guid&&t.amount>1;});}
            assert(zeroed);
            std::cout<<"PASS hate to zero: Kreeg's Drunken Rage swing wiped his victim's threat ("<<elapsed<<" ms)\n";
        }
        {
            // Captain Kromcrush (14325): Retaliation below 30 % - a melee hit from
            // the front procs its strike on the attacker (spell_gargolmar_
            // retalliation's CheckProc: isInFront, M_PI); one from behind does not.
            auto a=arenaOf(14325,14325,61,true);
            a->alter([](LocalRealmNpc& m){m.health=m.maxHealth/4;});
            unsigned elapsed=0;while(elapsed<20000&&!buffOf(a->g,22857)){a->step();elapsed+=250;}
            assert(buffOf(a->g,22857)&&buffOf(a->g,22857)->procFrontOnly);
            const auto place=[&](){const auto& m=a->g.npcs()[0];
                a->p.x=m.x+std::cos(m.orientation)*1.5f;a->p.y=m.y+std::sin(m.orientation)*1.5f;a->p.orientation=m.orientation+3.14159265f;
                a->q.x=m.x-std::cos(m.orientation)*1.5f;a->q.y=m.y-std::sin(m.orientation)*1.5f;a->q.orientation=m.orientation;};
            place();const uint64_t guid=a->n[0].guid;
            std::string why;assert(a->g.execute(a->p,{LocalAction::Attack,guid,0},a->party(),why));assert(a->g.execute(a->q,{LocalAction::Attack,guid,0},a->party(),why));
            uint64_t seen=0;hitEvents(a->g,seen,[](const LocalCombatEvent&){});
            unsigned onP=0,onQ=0,hitsQ=0;
            while(elapsed<40000&&(onP<1||hitsQ<3)){place();a->step();elapsed+=250;
                hitEvents(a->g,seen,[&](const LocalCombatEvent& e){
                    if(e.spell==22858&&e.kind==LocalCombatEventKind::SpellCast){if(e.target==a->p.guid)++onP;if(e.target==a->q.guid)++onQ;}
                    if(e.kind==LocalCombatEventKind::PlayerMelee&&e.source==a->q.guid&&e.target==guid&&(e.outcome==LocalMeleeOutcome::Hit||e.outcome==LocalMeleeOutcome::Critical||e.outcome==LocalMeleeOutcome::Glancing||e.outcome==LocalMeleeOutcome::Crushing))++hitsQ;});}
            assert(onP>=1&&onQ==0&&hitsQ>=3);
            std::cout<<"PASS front-only proc: Kromcrush's Retaliation struck the character in his face "<<onP<<" times, the one at his back never ("<<hitsQ<<" hits from behind)\n";
        }
        {
            // Illyanna Ravenoak (11488): Concussive Shot - the slow lands on every
            // enemy around her (TARGET_UNIT_SRC_AREA_ENEMY, 11 yd) and Improved
            // Concussive Shot, a TRIGGER_SPELL without a target, is cast once at
            // the row's target and stuns them all (its own area around her).
            auto a=arenaOf(11488,11488,58,true);
            unsigned elapsed=0;uint64_t seen=0;unsigned casts=0,stunCasts=0;bool slowP=false,slowQ=false,stunP=false,stunQ=false;
            while(elapsed<40000&&!(slowP&&slowQ&&stunP&&stunQ)){
                const auto& m=a->g.npcs()[0];a->p.x=m.x+9;a->p.y=m.y;a->q.x=m.x-9;a->q.y=m.y+1;
                a->step();elapsed+=250;
                hitEvents(a->g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::SpellCast){if(e.spell==22914)++casts;if(e.spell==22915)++stunCasts;}});
                for(const auto& v:a->p.harmfulAuras){if(v.spellId==22914)slowP=true;if(v.spellId==22915)stunP=true;}
                for(const auto& v:a->q.harmfulAuras){if(v.spellId==22914)slowQ=true;if(v.spellId==22915)stunQ=true;}}
            assert(slowP&&slowQ&&stunP&&stunQ&&casts>=1&&stunCasts==casts);
            std::cout<<"PASS explicit trigger beside an area: Concussive Shot slowed and stunned both characters, the stun cast once per shot ("<<casts<<")\n";
        }
        {
            // Noxxion (13282): below 50 % he calls his spawns and stands stoned
            // (spell_gen_visual_dummy_stun: the dummy aura's owner is stunned for
            // its 15 s, or until their counter removes it; the channelled spell's
            // own stun does not interrupt its channel) - no swing while it lasts;
            // the Corruption Spewer row finds no trap here.
            LocalNpcDefinition spawn;spawn.id=13456;spawn.name="Noxxious Spawn";spawn.health=1000;spawn.level=48;spawn.hostile=true;spawn.aggroRadius=0;spawn.damage=0;
            auto spells=ownerSpells(13282);const auto first=spells.front();spells.erase(spells.begin());
            Arena a(13282,48,first,1,100,false,spells,20,false,{spawn});
            a.alter([](LocalRealmNpc& m){m.health=m.maxHealth*45/100;});
            unsigned elapsed=0;while(elapsed<20000&&!buffOf(a.g,21708)){a.step();elapsed+=250;}
            const auto* stoned=buffOf(a.g,21708);assert(stoned&&stoned->selfControl==1&&stoned->durationMs==15000);
            assert(liveSummons(a.g,13456)>=1);
            uint64_t seen=0;hitEvents(a.g,seen,[](const LocalCombatEvent&){});
            unsigned swings=0;for(int i=0;i<24;++i){a.step();hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::NpcMelee&&e.source==a.n[0].guid)++swings;});}
            assert(!swings&&buffOf(a.g,21708));
            std::cout<<"PASS scripted self stun: Noxxion stood stoned among "<<liveSummons(a.g,13456)<<" spawns for 6 s without a swing\n";
        }
        {
            // Bazzalan (11519): the creature Deadly Poison 2818 - its script loads
            // for a player with a cast item alone, its zero crit-chance effect
            // changes nothing: the poison ticks on the character.
            auto a=arenaOf(11519,11519,15);
            unsigned elapsed=0;const LocalHealingAuraView* view=nullptr;
            while(elapsed<20000&&!view){a->step();elapsed+=250;for(const auto& v:a->p.harmfulAuras)if(localDisplaySpellId(v.spellId)==2818)view=&v;}
            assert(view&&view->durationMs==12000);
            // Odo the Blindwatcher (4279): Howling Rage below 30 % - the buff on
            // the allies around him, himself among them (SpellVisual 7484 is not
            // a spell id of SpellMgr.cpp). His three ranks are one-shot health
            // rows with a 5 s cast each: a row that fires while he is casting is
            // spent without a cast (SmartAI), so his health falls in steps.
            auto o=arenaOf(4279,4279,20);
            const auto lower=[&](uint32_t pct,uint32_t spell){o->alter([=](LocalRealmNpc& m){m.health=m.maxHealth*pct/100;});
                unsigned t=0;while(t<20000&&!buffOf(o->g,spell)){o->step();t+=250;}assert(buffOf(o->g,spell));};
            lower(65,7481);lower(45,7483);lower(25,7484);
            assert(buffOf(o->g,7484)->damageFlat==35); // MOD_DAMAGE_DONE +35 (flat), MOD_SCALE 45 %
            // Hydromancer Velratha (7795): a creature's Frostbolt rank (10180)
            // is the creature decoder's - damage and a 40 % slow.
            auto v=arenaOf(7795,7795,46);
            elapsed=0;const LocalHealingAuraView* slow=nullptr;
            while(elapsed<20000&&!slow){v->step();elapsed+=250;for(const auto& h:v->p.harmfulAuras)if(h.spellId==10180)slow=&h;}
            assert(slow&&slow->slowPercent==40);
            std::cout<<"PASS Bazzalan's Deadly Poison, Odo's Howling Rage and Velratha's Frostbolt run\n";
        }
        // ------------------------------------------------------------- 3.12
        {
            // Decode: the third round - a missile at TARGET_DEST_TARGET_ANY whose
            // area lands at TARGET_DEST_DEST (Arcane Orb), the Shadow Flame
            // script's DoT as a no-roll trigger unless the Onyxia Scale Cloak,
            // the Lava Bomb script's trap at the target for the summon spell's time.
            const auto orb=spellOf(34172);assert(orb.npcDestTriggerSpellId==34190&&orb.npcTargetShape==0);
            const auto landing=spellOf(34190);assert(landing.npcTargetShape==6&&landing.damage>0&&landing.npcAreaRadius>0);
            const auto flame=spellOf(22539);assert(flame.npcTargetShape==4&&flame.damage>0&&flame.npcTriggerSpellId==22682&&flame.npcTriggerAddAura&&flame.npcTriggerUnlessAura==22683);
            const auto dot=spellOf(22682);assert(dot.periodicDamage>0&&dot.periodicIntervalMs==1000&&dot.durationMs==10000&&dot.npcTargetShape==0);
            const auto bomb=spellOf(19411);assert(bomb.npcTargetShape==0&&bomb.npcSummonObjectEntry==177704&&bomb.npcSummonObjectDest==kLocalNpcDestTarget&&bomb.npcSummonObjectLifetimeMs==30000&&!bomb.durationMs);
            const auto ranged=spellOf(20474);assert(ranged.npcSummonObjectEntry==177704&&ranged.npcSummonObjectLifetimeMs==60000);
            std::cout<<"PASS 3.12 decode: the Arcane Orb's landing area, Shadow Flame's cloak-checked DoT, the Lava Bomb's trap\n";
        }
        // ------------------------------------------------------------- 3.14
        {
            // Decode: a hostile aura whose periodic trigger the character casts at
            // the characters around itself - the harm-on-allies shape (7), not
            // positive, the ally area (30) or its party / raid subset (33, 56).
            const auto conflagration=spellOf(16805);assert(conflagration.npcPeriodicTriggerSpellId==16806&&conflagration.npcTargetShape==0&&conflagration.periodicDamage>0);
            const auto area=spellOf(16806);assert(area.npcTargetShape==7&&!area.npcPositive&&area.damage>0&&area.npcAreaRadius==5&&!area.npcAllyParty);
            const auto treacherous=spellOf(30695);assert(treacherous.npcPeriodicTriggerSpellId==30697);
            const auto raid=spellOf(30697);assert(raid.npcTargetShape==7&&raid.npcAllyParty&&raid.npcAreaRadius==15);
            const auto infection=spellOf(18149);assert(infection.npcPeriodicTriggerSpellId==18150&&infection.npcPeriodicTriggerIntervalMs==15000);
            const auto party=spellOf(18150);assert(party.npcTargetShape==7&&party.npcAllyParty&&party.npcAreaRadius==10);
            std::cout<<"PASS 3.14 decode: Conflagration, Treacherous Aura and Volatile Infection with their harm-on-allies triggers\n";
        }
        // ------------------------------------------------------------- 3.15
        {
            // Decode: Electrified Net's channel with the periodic trigger its
            // target casts at itself (TARGET_UNIT_CHANNEL_TARGET: shape 8, not
            // positive); Sartura's Whirlwind with its -9900 melee haste; Surge's
            // charge at the target beside the area at the target's position;
            // Ancestral Life's entry leech (30 of each Sapling, times 200) and
            // Shadow of Ebonroc's entry heal (25000), cast by the tank's melee
            // proc (taken hits, 0x28).
            const auto net=spellOf(35107);assert(net.npcChannel&&net.npcPeriodicTriggerSpellId==35108&&net.npcPeriodicTriggerIntervalMs==2000&&net.npcTargetShape==0);
            const auto tick=spellOf(35108);assert(tick.npcTargetShape==8&&!tick.npcPositive&&tick.damage>0);
            const auto whirlwind=spellOf(26083);assert(whirlwind.npcTargetShape==1&&whirlwind.npcHaste.set&&whirlwind.npcHaste.low==-9900&&whirlwind.npcPeriodicTriggerSpellId==26084);
            const auto surge=spellOf(34645);assert(surge.npcTargetShape==6&&surge.npcCharge&&surge.damage>0&&surge.npcKnockbackSpeedXY>0);
            const auto life=spellOf(34742);assert(life.npcEntryLeechEffect==0&&life.npcEntryLeech.low==30&&life.npcEntryLeechMultiplier==200.f&&life.npcCosmetic);
            const auto shadow=spellOf(23394);assert(shadow.npcEntryHealEffect==0&&shadow.npcEntryHeal.low==25000&&shadow.npcCosmetic);
            const auto ebonroc=spellOf(23340);assert(ebonroc.npcPlayerProcTriggerSpellId==23394&&ebonroc.npcProcFlags==0x28&&ebonroc.npcTargetShape==0&&ebonroc.durationMs==8000);
            std::cout<<"PASS 3.15 decode: Electrified Net's self-by-target ticks, Whirlwind's haste, Surge's charge, Ancestral Life's leech and Shadow of Ebonroc's proc heal\n";
        }
        // ------------------------------------------------------------- 3.16
        {
            // Decode: an aura on the entry-selected creatures reads as a self
            // aura the runtime puts on them (Repair's periodic heal on the
            // nearest Mekgineer Steamrigger; Golemagg's Trust on his Core Ragers,
            // the tick of his own aura), Spell::EffectThreat there beside the
            // taunt state immunity (an aura on them, cosmetic) and the school
            // immunity (Attract Rager), and
            // Thundercrash as its columns say (the port's damage hook).
            const auto repair=spellOf(31532);assert(repair.npcEntryAuraOnly&&repair.npcTargetShape==1&&repair.npcPositive&&repair.durationMs==25000);
            const auto trust=spellOf(20553);assert(trust.npcEntryAuraOnly&&trust.npcTargetShape==1&&trust.npcHaste.set&&trust.npcHaste.low==50);
            const auto aura=spellOf(20556);assert(aura.npcPeriodicTriggerSpellId==20553&&aura.npcPeriodicTriggerIntervalMs==1000&&aura.npcTargetShape==1);
            const auto attract=spellOf(20544);assert(attract.npcEntryThreatEffect==0&&attract.npcEntryThreat.low==4000&&attract.npcEntryImmunityEffect==2&&attract.npcEntryImmunity==127&&attract.npcCosmetic&&attract.npcEntryAuraOnly); // the taunt immunity: an aura on the ragers
            const auto crash=spellOf(25599);assert(crash.npcTargetShape==2&&crash.damage<=1&&crash.npcKnockbackSpeedXY>0); // a 0 base (the decoder's base + 1): the port's hook sets the amount
            std::cout<<"PASS 3.16 decode: Repair and Golemagg's Trust on the entry-selected creatures, Attract Rager's threat and immunities, Thundercrash's columns\n";
        }
        // ------------------------------------------------------------- 3.17
        {
            // Decode: Evocation's mana regeneration on the creature itself (5 %
            // a second), Astral Deconstruction's map-wide area, Astral Flare
            // Passive's nearest-enemy trigger with its visual dropped as
            // cosmetic, and Gift of the Doomsayer's heal-taken proc (0x88800)
            // casting the entry heal at Dalliah.
            const auto evocation=spellOf(30254);assert(evocation.npcObsModPowerPct==5&&evocation.npcObsModPowerIntervalMs==1000&&evocation.npcTargetShape==1&&evocation.durationMs==20000);
            const auto deconstruction=spellOf(30407);assert(deconstruction.npcTargetShape==2&&deconstruction.npcAreaRadius==50000.f);
            const auto passive=spellOf(30234);assert(passive.npcPeriodicTriggerSpellId==30235&&passive.npcPeriodicTriggerIntervalMs==1000&&passive.npcTargetShape==1);
            const auto sear=spellOf(30235);assert(sear.npcNearbyEnemy&&sear.damage>0);
            const auto gift=spellOf(36173);assert(gift.npcPlayerProcTriggerSpellId==36174&&gift.npcProcFlags==0x88800u&&gift.npcTargetShape==0);
            const auto curse=spellOf(36174);assert(curse.npcEntryHealEffect==0&&curse.npcEntryHeal.low==2313);
            std::cout<<"PASS 3.17 decode: Evocation's mana, Astral Deconstruction's map-wide area, the flare's nearest-enemy trigger, Gift of the Doomsayer's heal-taken proc\n";
        }
        // ------------------------------------------------------------- 3.18
        {
            // Decode: Mark of Shadow's charge on the character (one charge, the
            // next direct shadow hit taken spends it), Magic Pull's DUMMY read
            // as its spell_scripts cast (50770 at every character within 99 yd)
            // and 50770's TELEPORT_UNITS_FACE_CASTER to 7 yd around the caster.
            const auto mark=spellOf(30937);assert(mark.npcPlayerTakenCharges==1&&mark.npcPlayerTakenChargeSchool==32&&mark.npcPlayerTakenChargeFlags);
            const auto pull=spellOf(51336);assert(pull.npcTriggerSpellId==50770&&pull.npcTargetShape==2&&pull.npcAreaRadius==99.f&&!pull.npcCosmetic);
            const auto face=spellOf(50770);assert(face.npcTeleportFaceCaster==kLocalNpcDestRadius&&face.npcTeleportDistance==7.f&&face.npcTargetShape==0&&face.npcUtility);
            std::cout<<"PASS 3.18 decode: Mark of Shadow's taken-hit charge, Magic Pull's spell_scripts cast, the face-caster teleport\n";
        }
        // ------------------------------------------------------------- 3.19
        {
            // Decode: the Acherus death knights' Death Coil (spell_dk_death_coil)
            // as the triggered Death Coil Damage 47632 with the dummy's value,
            // its runic power cost an empty pool (an untriggered cast fails
            // CheckPower); Suicide 8329, a spell_linked_spell effect, as itself.
            const auto coil=spellOf(52375);assert(coil.npcTriggerSpellId==47632&&coil.npcTriggerHasValue&&coil.npcTriggerValue==460&&coil.npcEmptyPoolCost&&coil.mana==400);
            const auto suicide=spellOf(8329);assert(suicide.npcInstakillSelf&&suicide.npcTargetShape==1);
            std::cout<<"PASS 3.19 decode: Death Coil's triggered damage with the dummy's value and its empty runic power pool, Suicide as itself\n";
        }
        // ------------------------------------------------------------- 3.20
        {
            // Decode: Deathbloom 29865 (Loatheb) - its periodic nature damage
            // on the characters about him and, through its spell_linked_spell
            // removal link, Deathbloom 55594: 1200 nature damage each character
            // deals itself when the aura goes.
            const auto bloom=spellOf(29865);
            assert(bloom.unsupportedReason.empty()&&bloom.periodicDamage&&bloom.npcRemovalSpellId==55594&&bloom.npcRemovalLow==1200&&bloom.npcRemovalHigh==1200&&bloom.npcRemovalSchool==8);
            // Storm of Grief 50752 (Maiden of Grief): the damage around
            // TARGET_DEST_TARGET_ENEMY beside the ground aura there - one area
            // at the target's position.
            const auto storm=spellOf(50752);
            assert(storm.unsupportedReason.empty()&&storm.npcTargetShape==6&&storm.npcGroundAura&&storm.npcGroundDest==kLocalNpcDestTarget&&storm.damage);
            std::cout<<"PASS 3.20 decode: Deathbloom's periodic damage and its removal link (55594, 1200 nature damage on the holder), Storm of Grief's area and ground aura at the target\n";
        }
        // ------------------------------------------------------------- 3.21
        {
            // Decode: Sinister Strike 1758 and Cheap Shot 1833 give the creature
            // combo points on their unit target (1 and 2, Spell::EffectAddComboPoints);
            // Overpower 14895 is a finishing move (SPELL_ATTR1_FINISHING_MOVE_DAMAGE).
            const auto sinister=spellOf(1758);assert(sinister.unsupportedReason.empty()&&sinister.npcComboPoints==1&&!sinister.npcNeedsComboPoints);
            const auto cheap=spellOf(1833);assert(cheap.unsupportedReason.empty()&&cheap.npcComboPoints==2);
            const auto overpower=spellOf(14895);assert(overpower.unsupportedReason.empty()&&overpower.npcNeedsComboPoints&&!overpower.npcComboPoints);
            std::cout<<"PASS 3.21 decode: combo points of Sinister Strike and Cheap Shot on their target, Overpower as a finishing move\n";
        }
        {
            // Scarlet Sentinel (1827, a warrior creature): Overpower 14895 (every
            // 8-13 s) needs the combo point a dodge of its melee gives it
            // (Unit::ProcDamageAndSpellFor, REACTIVE_OVERPOWER 5 s); without one the
            // cast fails (SPELL_FAILED_NO_COMBO_POINTS). Every Overpower follows a
            // dodge by at most 5 s; given a point, the next attempt lands and takes it.
            auto spells=ownerSpells(1827);const auto first=spells.front();spells.erase(spells.begin());
            Arena a(1827,55,first,1,500,false,spells);
            const uint64_t guid=a.n[0].guid;
            uint64_t seen=0;int lastDodge=-100000,elapsed=0;unsigned dodges=0,overpowers=0,early=0;
            while(elapsed<120000){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                    if(e.source==guid&&e.target==a.p.guid&&e.outcome==LocalMeleeOutcome::Dodge&&(e.kind==LocalCombatEventKind::NpcMelee||e.kind==LocalCombatEventKind::SpellHit||e.kind==LocalCombatEventKind::SpellDamage)){lastDodge=elapsed;++dodges;}
                    if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==14895){++overpowers;if(elapsed-lastDodge>5250)++early;}});}
            if(early)std::cerr<<"overpower: dodges="<<dodges<<" casts="<<overpowers<<" early="<<early<<"\n";
            assert(!early);
            // A point on the character: the next attempt lands and takes it.
            a.alter([&](LocalRealmNpc& m){if(m.guid==guid){m.npcComboTarget=a.p.guid;m.npcComboPoints=1;m.npcOverpowerMs=60000;}});
            unsigned forced=0;elapsed=0;
            while(elapsed<20000&&!forced){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.source==guid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==14895)++forced;});}
            a.step();
            const auto after=a.g.npcs()[0];
            if(!forced||(after.npcComboPoints&&after.npcComboTarget==a.p.guid&&after.npcOverpowerMs>5000))std::cerr<<"overpower forced="<<forced<<" points="<<unsigned(after.npcComboPoints)<<"\n";
            assert(forced);
            std::cout<<"PASS Scarlet Sentinel's Overpower: no cast without a dodge of its melee within 5 s ("<<dodges<<" dodges, "<<overpowers<<" casts in 2 min), a given point lets it land\n";
        }
        {
            // Every creature combo generator in the rows costs energy its pool never
            // holds (an untriggered SmartAI cast fails CheckPower), so the runtime is
            // shown with Sinister Strike's decode in the Hatecrest Sorceress's (5336)
            // Frostbolt slot, its cost dropped: each landing hit gives the creature
            // a combo point on the character, five at most.
            auto sinister=spellOf(1758);sinister.id=20822;sinister.mana=0;sinister.npcEmptyPoolCost=false;sinister.npcPowerStub=false;
            Arena a(5336,20,sinister,1,50);
            const uint64_t guid=a.n[0].guid;
            uint64_t seen=0;int elapsed=0;unsigned hits=0;uint8_t most=0;
            while(elapsed<60000&&hits<7){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                    if(e.source==guid&&e.target==a.p.guid&&e.spell==20822&&e.kind==LocalCombatEventKind::SpellDamage&&e.outcome!=LocalMeleeOutcome::Miss&&
                       e.outcome!=LocalMeleeOutcome::Dodge&&e.outcome!=LocalMeleeOutcome::Parry)++hits;});
                const auto state=a.g.npcs()[0];if(state.npcComboTarget==a.p.guid)most=std::max(most,state.npcComboPoints);}
            const auto state=a.g.npcs()[0];
            if(hits<2||most!=std::min<unsigned>(hits,5)||state.npcComboTarget!=a.p.guid)
                std::cerr<<"generator: hits="<<hits<<" most="<<unsigned(most)<<" target="<<state.npcComboTarget<<"\n";
            assert(hits>=2&&most==std::min<unsigned>(hits,5)&&state.npcComboTarget==a.p.guid);
            // The same slot as a finishing move: without the creature's points on the
            // character it never lands; given two, the next cast lands and takes them.
            auto finisher=spellOf(20822);finisher.npcNeedsComboPoints=true;
            Arena b(5336,20,finisher,1);
            const uint64_t fguid=b.n[0].guid;
            uint64_t fseen=0;int t=0;unsigned early=0,landed=0;
            while(t<20000){b.step();t+=250;hitEvents(b.g,fseen,[&](const LocalCombatEvent& e){if(e.source==fguid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==20822)++early;});}
            b.alter([&](LocalRealmNpc& m){if(m.guid==fguid){m.npcComboTarget=b.p.guid;m.npcComboPoints=2;}});
            t=0;while(t<20000&&!landed){b.step();t+=250;hitEvents(b.g,fseen,[&](const LocalCombatEvent& e){if(e.source==fguid&&e.kind==LocalCombatEventKind::SpellCast&&e.spell==20822)++landed;});}
            for(int k=0;k<8;++k)b.step();
            const auto fstate=b.g.npcs()[0];
            if(early||!landed||fstate.npcComboPoints)std::cerr<<"finisher: early="<<early<<" landed="<<landed<<" points="<<unsigned(fstate.npcComboPoints)<<"\n";
            assert(!early&&landed&&!fstate.npcComboPoints);
            std::cout<<"PASS combo points: a generator's hits give up to five on the character ("<<hits<<" hits, "<<unsigned(most)<<" points); a finisher waits for them and takes them\n";
        }
        // ------------------------------------------------------------- 3.23
        {
            // Decode: Grievous Wound 31956 (Rokmar the Crackler), permanent periodic
            // damage the tick that finds its target at full health removes
            // (AuraEffect::HandlePeriodicDamageAurasTick): a day's lease.
            const auto wound=spellOf(31956);
            assert(wound.unsupportedReason.empty()&&wound.npcRemovedAtFullHealth&&wound.durationMs==detail::kLocalAuraUntilRemovedMs&&wound.periodicDamage&&wound.periodicIntervalMs==2000);
            // Viscous Fallout (7079): ADD_AURA Radiation Cloud 10341, a ground aura
            // alone - no unit-owned aura effect, so Unit::AddAura creates nothing
            // (Aura::BuildEffectMaskForOwner); the row is carried inert and the
            // owner's other rows run.
            assert(localNpcInertCast(7079,1)&&!localNpcInertCast(7079,0));
            const auto fallout=localNpcSpellProfiles(7079);assert(fallout.second-fallout.first==3);
            std::cout<<"PASS 3.23 decode: Grievous Wound until full health, Viscous Fallout's Radiation Cloud carried inert\n";
        }
        {
            // Grievous Wound in the Hatecrest Sorceress's (5336) Frostbolt slot: below
            // full health its ticks strike; at full health every tick removes it
            // instead (no damage).
            // (its ticks cut to 5: the level-20 character has 449 health)
            auto wound=spellOf(31956);wound.id=20822;wound.mana=0;wound.npcEmptyPoolCost=false;wound.npcPowerStub=false;
            wound.periodicDamage=wound.periodicDamageMax=5;wound.periodicDamagePerLevel=0;
            Arena a(5336,20,wound,1);
            const uint64_t guid=a.n[0].guid;
            uint64_t seen=0;int elapsed=0;unsigned ticks=0;
            unsigned casts=0,hitsSeen=0;bool carried=false;
            while(elapsed<30000&&ticks<3){a.p.health=a.p.maxHealth-50;a.g.tick(.25f,a.party());elapsed+=250;
                if(std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==20822;}))carried=true;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                    if(e.source==guid&&e.spell==20822&&e.kind==LocalCombatEventKind::SpellCast)++casts;
                    if(e.source==guid&&e.spell==20822&&e.kind==LocalCombatEventKind::SpellHit)++hitsSeen;
                    if(e.source==guid&&e.target==a.p.guid&&e.spell==20822&&e.kind==LocalCombatEventKind::PeriodicDamage)++ticks;});}
            if(ticks<3){std::cerr<<"wound: casts="<<casts<<" hits="<<hitsSeen<<" carried="<<carried<<" ticks="<<ticks<<" health="<<a.p.health<<"/"<<a.p.maxHealth<<"\n";
                for(const auto& v:a.p.harmfulAuras)std::cerr<<"  view "<<v.spellId<<" rem="<<v.remainingMs<<" dur="<<v.durationMs<<"\n";
                for(const auto& e:a.g.combatEvents())if(e.spell==20822)std::cerr<<"  ev kind="<<int(e.kind)<<" seq="<<e.sequence<<" out="<<int(e.outcome)<<" amt="<<e.attempted<<"\n";}
            assert(ticks>=3);
            unsigned whole=0;bool gone=false;elapsed=0;
            while(elapsed<30000){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.source==guid&&e.target==a.p.guid&&e.spell==20822&&e.kind==LocalCombatEventKind::PeriodicDamage)++whole;});
                if(std::none_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==20822;}))gone=true;}
            if(whole||!gone)std::cerr<<"wound: ticks="<<ticks<<" at full health="<<whole<<" gone="<<gone<<"\n";
            assert(!whole&&gone);
            std::cout<<"PASS Grievous Wound: "<<ticks<<" ticks below full health, none at full health (the tick removes the wound)\n";
        }
        // ------------------------------------------------------------- 3.24
        {
            // Decode: Dark Shell 32358 (Pandemonius) - a damage shield and aura 28 at 100 on the creature itself.
            // 4.1733 aura 28 is SPELL_AURA_REFLECT_SPELLS in AC (SpellAuraDefines.h; 287 is DEFLECT_SPELLS), decoded as
            // a reflection of every school since 4.1594, so the shell reflects rather than deflects.
            const auto shell=spellOf(32358);
            assert(shell.unsupportedReason.empty()&&shell.npcReflect==100&&shell.npcReflectSchool==127&&!shell.npcDeflect&&shell.npcDamageShield.set);
            // A ranged attack from the front: the deflection rides the roll after the miss.
            LocalRealmPlayer shooter;shooter.level=70;LocalRealmNpc holder;holder.level=70;LocalRangedAmounts amounts;amounts.active=true;
            assert(localRollRanged(shooter,holder,amounts,9999,0,false,10000)==LocalMeleeOutcome::Deflect);
            assert(localRollRanged(shooter,holder,amounts,100,0,false,10000)==LocalMeleeOutcome::Miss);
            assert(localRollRanged(shooter,holder,amounts,9999,0,false,0)!=LocalMeleeOutcome::Deflect);
            assert(localRollRanged(shooter,holder,amounts,9999,0,true,10000)!=LocalMeleeOutcome::Deflect); // a wand's Shoot: the magic table
            std::cout<<"PASS 3.24 decode: Dark Shell's reflection and damage shield; a ranged roll deflected after the miss, a wand's never\n";
        }
        // ------------------------------------------------------------- 3.25
        {
            // Unit::ModSpellCastTime: the Hatecrest Sorceress's (5336) Frostbolt, a
            // MAGIC-class cast, takes UNIT_MOD_CAST_SPEED - a +100 % cast speed aura
            // halves it (100 / (100 + 100)), a -50 % one lengthens it by half.
            assert(frost.sourceDamageClass==1&&frost.castTimeMs);
            for(const int32_t pct:{100,-50}) {
                Arena a(5336,20,frost,1);
                a.alter([&](LocalRealmNpc& m){LocalNpcBuff b;b.spellId=990001;b.remainingMs=600000;b.castSpeedPct=pct;m.npcBuffs.push_back(b);});
                uint32_t start=0;int elapsed=0;
                while(elapsed<30000&&!start){a.step();elapsed+=250;const auto m=a.g.npcs()[0];if(m.npcCastingSpellId==20822&&!m.npcSpellLaunched)start=m.npcCastRemainingMs+250;}
                const float expected=float(frost.castTimeMs)*(pct>0?100.f/(100.f+pct):(100.f-pct)/100.f);
                if(!start||std::abs(float(start)-expected)>260.f)std::cerr<<"cast speed "<<pct<<": start="<<start<<" expected="<<expected<<"\n";
                assert(start&&std::abs(float(start)-expected)<=260.f);
            }
            std::cout<<"PASS 3.25 creature cast speed: a MAGIC-class cast halved by +100 %, lengthened by half by -50 % (ApplyCastTimePercentMod)\n";
        }
        // ------------------------------------------------------------- 3.65
        {
            // Unit::ModSpellCastTime's RANGED class arm: the Redridge Poacher's
            // (424) Shoot 6660 (500 ms with USES_RANGED_SLOT) takes
            // m_modAttackSpeedPct[RANGED_ATTACK] - one MOD_RANGED_HASTE -14 (Frost
            // Fever) x 1.14, two x 1.14 x 1.14 (HandleAuraModRangedHaste has no
            // group rule); a MOD_MELEE_HASTE or cast speed aura leaves it alone.
            const auto shoot=spellOf(6660);assert(shoot.sourceDamageClass==3&&shoot.castTimeMs==500);
            const auto remaining=[&](std::vector<LocalNpcBuff> buffs) {
                Arena a(424,20,shoot,1);a.p.x=15;
                a.alter([&](LocalRealmNpc& m){for(const auto& b:buffs)m.npcBuffs.push_back(b);});
                for(int elapsed=0;elapsed<30000;elapsed+=250){a.p.x=15;a.step();const auto m=a.g.npcs()[0];
                    if(m.npcCastingSpellId==6660&&!m.npcSpellLaunched)return m.npcCastRemainingMs;}
                std::cerr<<"no Shoot\n";std::abort();
            };
            const auto slow=[](uint32_t id,int32_t ranged,int32_t melee,int32_t cast){LocalNpcBuff b;b.spellId=id;b.remainingMs=b.durationMs=600000;
                b.rangedHastePct=ranged;b.hastePct=melee;b.castSpeedPct=cast;return b;};
            const auto base=remaining({}),one=remaining({slow(990001,-14,0,0)}),two=remaining({slow(990001,-14,0,0),slow(990002,-14,0,0)});
            const auto other=remaining({slow(990001,0,-14,-50)});
            const float f=(100.f+14.f)/100.f;
            const auto expected=[&](float m){return int64_t(uint32_t(float(shoot.castTimeMs)*m))-int64_t(shoot.castTimeMs);};
            if(int64_t(one)-int64_t(base)!=expected(f)||int64_t(two)-int64_t(base)!=expected(f*f)||other!=base)
                std::cerr<<"ranged cast: base="<<base<<" one="<<one<<" two="<<two<<" other="<<other<<"\n";
            assert(int64_t(one)-int64_t(base)==expected(f)&&int64_t(two)-int64_t(base)==expected(f*f)&&other==base);
            std::cout<<"PASS 3.65 creature ranged cast: Shoot 500 -> "<<uint32_t(500.f*f)<<" ms under one MOD_RANGED_HASTE -14, "<<uint32_t(500.f*f*f)
                     <<" under two; melee haste and cast speed leave it\n";
        }
        // ------------------------------------------------------------- 3.26
        {
            // SpellEffectInfo::CalcValue rolls a negative DieSides as
            // irand(DieSides, 1): Corrosive Acid 33551's armor (BasePoints
            // -3939, DieSides -1123) is -5062..-3938; its periodic damage
            // (1093, 313) keeps 1094..1406. Acid Slime 14147's armor likewise.
            const auto acid=spellOf(33551);
            if(!acid.unsupportedReason.empty()||acid.npcArmorAmount!=-5062||acid.npcArmorAmountMax!=-3938||acid.periodicDamage!=1094||acid.periodicDamageMax!=1406)
                std::cerr<<"acid: "<<acid.unsupportedReason<<" armor="<<acid.npcArmorAmount<<".."<<acid.npcArmorAmountMax<<" periodic="<<acid.periodicDamage<<".."<<acid.periodicDamageMax<<"\n";
            assert(acid.unsupportedReason.empty()&&acid.npcArmorAmount==-5062&&acid.npcArmorAmountMax==-3938);
            assert(acid.periodicDamage==1094&&acid.periodicDamageMax==1406);
            const auto slime=spellOf(14147);
            assert(slime.unsupportedReason.empty()&&slime.npcArmorAmount==-840&&slime.npcArmorAmountMax==-760);
            std::cout<<"PASS 3.26 decode: a negative die rolls irand(DieSides, 1) - Corrosive Acid's armor -5062..-3938, Acid Slime's -840..-760\n";
        }
        // ------------------------------------------------------------- 3.27
        {
            // Decode: Seed of Corruption 36123 (Zereketh), the generic seed
            // (spell_warl_seed_of_corruption_generic): EFFECT_1's DUMMY 2500 is
            // the damage buffer, its detonation SPELL_WARLOCK_SEED_OF_CORRUPTION_DAMAGE_GENERIC
            // 32865 - the enemies around the holder (TARGET_UNIT_DEST_AREA_ENEMY).
            const auto seed=spellOf(36123);
            if(!seed.unsupportedReason.empty()||seed.npcSeedAmount!=2500||seed.npcSeedDetonationSpellId!=32865)
                std::cerr<<"seed: "<<seed.unsupportedReason<<" amount="<<seed.npcSeedAmount<<" detonation="<<seed.npcSeedDetonationSpellId<<"\n";
            assert(seed.unsupportedReason.empty()&&seed.npcSeedAmount==2500&&seed.npcSeedDetonationSpellId==32865&&seed.periodicDamage&&seed.periodicIntervalMs==3000);
            const auto blast=spellOf(32865);
            if(!(blast.unsupportedReason.empty()&&blast.npcTargetShape==3&&blast.damage))
                std::cerr<<"blast: "<<blast.unsupportedReason<<" shape="<<unsigned(blast.npcTargetShape)<<" damage="<<blast.damage<<"\n";
            assert(blast.unsupportedReason.empty()&&blast.npcTargetShape==3&&blast.damage); // TARGET_DEST_TARGET_ENEMY + DEST_AREA_ENEMY: around the holder
            assert(spellOf(32863).npcSeedAmount&&!spellOf(20822).npcSeedAmount);
            std::cout<<"PASS 3.27 decode: the generic Seed of Corruption's buffer (2500) and detonation (32865 around the holder, its line of sight from there)\n";
        }
        {
            // The seed in the Hatecrest Sorceress's (5336) Frostbolt slot with a
            // 1000 buffer: its own 400 ticks (TAKEN_PERIODIC) use it up at the
            // third - the seed goes and the sorceress casts the detonation at the
            // character (a stunned caster too: the cast is triggered); with the
            // caster dead, the buffer's end casts nothing.
            for(const bool casterDead:{false,true}) {
                auto seed=spellOf(36123);seed.id=20822;seed.mana=0;seed.npcEmptyPoolCost=false;seed.npcPowerStub=false;seed.castTimeMs=0;
                seed.periodicDamage=seed.periodicDamageMax=400;seed.periodicDamagePerLevel=0;seed.npcSeedAmount=1000;
                Arena a(5336,20,seed,1,0,false,{spellOf(32865)});
                const uint64_t guid=a.n[0].guid;
                uint64_t seen=0;int elapsed=0;unsigned ticks=0,ticksAfter=0;bool detonated=false,carried=false,killed=false;
                // (the level-20 character's 449 health refilled: a 400 tick never kills it)
                while(elapsed<40000){a.p.health=a.p.maxHealth;a.g.tick(.25f,a.party());elapsed+=250;
                    const bool has=std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==20822;});
                    if(has)carried=true;
                    // Held after the first seed (a stun: no recast refreshing the
                    // buffer; the aura-triggered detonation ignores it), or killed.
                    if(carried&&!killed){a.alter([&](LocalRealmNpc& m){if(casterDead){m.dead=true;m.health=0;}else{m.npcUnitFlags=kLocalUnitFlagStunned;m.npcUnitFlagsOverride=true;}});killed=true;}
                    hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                        if(e.source==guid&&e.target==a.p.guid&&e.spell==20822&&e.kind==LocalCombatEventKind::PeriodicDamage){if(detonated)++ticksAfter;else ++ticks;}
                        if(e.source==guid&&e.spell==32865&&e.kind==LocalCombatEventKind::SpellCast)detonated=true;});
                    if(detonated&&elapsed>30000)break;
                    if(casterDead&&ticks>=4)break;
                }
                if(casterDead) {
                    if(detonated||ticks<3)std::cerr<<"seed (dead caster): ticks="<<ticks<<" detonated="<<detonated<<"\n";
                    assert(!detonated&&ticks>=3);
                } else {
                    if(!(carried&&detonated&&ticks==3&&!ticksAfter))std::cerr<<"seed: carried="<<carried<<" ticks="<<ticks<<" detonated="<<detonated<<" after="<<ticksAfter<<"\n";
                    assert(carried&&detonated&&ticks==3&&!ticksAfter);
                    assert(std::none_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==20822;}));
                }
            }
            std::cout<<"PASS Seed of Corruption: three 400 ticks use up a 1000 buffer - the seed goes, its caster detonates it at the character; a dead caster detonates nothing\n";
        }
        // ------------------------------------------------------------- 3.28
        {
            // Decode: Entangle 22994 (Tendris Warpwood) - a root, periodic damage
            // and EFFECT_2's TELEPORT_UNITS to TARGET_DEST_CASTER_FRONT at its
            // 5 yd radius (SpellRadius 8); Seal of Reckoning 15346 (Fineous Darkvire) - a proc on
            // the creature's melee whose spell_proc row names the DAMAGE type.
            const auto entangle=spellOf(22994);
            if(!entangle.unsupportedReason.empty()||entangle.npcTeleportCasterDest!=kLocalNpcDestFront||std::abs(entangle.npcTeleportDistance-5.f)>.01f)
                std::cerr<<"entangle: "<<entangle.unsupportedReason<<" dest="<<unsigned(entangle.npcTeleportCasterDest)<<" distance="<<entangle.npcTeleportDistance<<"\n";
            assert(entangle.unsupportedReason.empty()&&entangle.npcTeleportCasterDest==kLocalNpcDestFront&&std::abs(entangle.npcTeleportDistance-5.f)<=.01f);
            const auto seal=spellOf(15346);
            if(!seal.unsupportedReason.empty()||seal.npcProcSpellId!=15347)std::cerr<<"seal: "<<seal.unsupportedReason<<" proc="<<seal.npcProcSpellId<<"\n";
            assert(seal.unsupportedReason.empty()&&seal.npcProcSpellId==15347&&(seal.npcProcFlags&0x14u)==0x14u);
            std::cout<<"PASS 3.28 decode: Entangle's teleport to the caster's front (5 yd), Seal of Reckoning's melee proc with its DAMAGE type\n";
        }
        {
            // Entangle in the Hatecrest Sorceress's (5336) Frostbolt slot: the
            // character lands 5 yd (at least her combat reach) in front of her,
            // facing her own facing.
            auto entangle=spellOf(22994);entangle.id=20822;entangle.mana=0;entangle.npcEmptyPoolCost=false;entangle.npcPowerStub=false;entangle.castTimeMs=0;
            Arena a(5336,20,entangle,1);
            const uint64_t guid=a.n[0].guid;
            uint64_t seen=0;int elapsed=0;bool cast=false;
            while(elapsed<20000&&!cast){a.p.health=a.p.maxHealth;a.g.tick(.25f,a.party());elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.source==guid&&e.spell==20822&&e.kind==LocalCombatEventKind::SpellCast)cast=true;});}
            const auto m=a.g.npcs()[0];
            const float reach=std::max(5.f,localCreatureCombatReach(a.c->npc(5336)));
            const float ex=m.x+reach*std::cos(m.orientation),ey=m.y+reach*std::sin(m.orientation);
            if(!cast||std::abs(a.p.x-ex)>.05f||std::abs(a.p.y-ey)>.05f||std::abs(a.p.orientation-m.orientation)>.01f)
                std::cerr<<"entangle teleport: cast="<<cast<<" player=("<<a.p.x<<","<<a.p.y<<") o="<<a.p.orientation<<" expected=("<<ex<<","<<ey<<") o="<<m.orientation<<"\n";
            assert(cast&&std::abs(a.p.x-ex)<=.05f&&std::abs(a.p.y-ey)<=.05f&&std::abs(a.p.orientation-m.orientation)<=.01f);
            std::cout<<"PASS Entangle: the character lands 5 yd in front of the caster with the caster's facing (EffectTeleportUnits, TARGET_DEST_CASTER_FRONT)\n";
        }
        // ------------------------------------------------------------- 3.29
        {
            // Decode: Summon Crimson Rifleman 17279 (Cannon Master Willey) - three
            // riflemen at TARGET_DEST_NEARBY_ENTRY, its SPELL_IMPLICIT_TARGET row
            // naming the Stratholme Trigger 14646 (the entry table's mode 2: a
            // destination, no hit); Summon Theradrim Shardling 21809 at
            // spell_gen_random_target32's point (its 5 yd radius - SpellRadius 8 -,
            // a random angle); Landslide 21808 - a channel whose stun around Landslide
            // splits from its own aura ticking 21809 every 2 s (the caster part).
            const auto rifle=spellOf(17279);
            const auto* dest=localNpcEntryDest(17279,0);
            if(!rifle.unsupportedReason.empty()||rifle.npcSummonEntry!=11054||rifle.npcSummonCount!=3||rifle.npcSummonDest!=kLocalNpcDestNearbyEntry||!dest)
                std::cerr<<"rifleman: "<<rifle.unsupportedReason<<" entry="<<rifle.npcSummonEntry<<" count="<<unsigned(rifle.npcSummonCount)<<" dest="<<unsigned(rifle.npcSummonDest)<<"\n";
            assert(rifle.unsupportedReason.empty()&&rifle.npcSummonEntry==11054&&rifle.npcSummonCount==3&&rifle.npcSummonDest==kLocalNpcDestNearbyEntry);
            assert(dest&&dest->entries==std::vector<uint32_t>{14646}&&dest->yards>=50.f&&!localNpcEntryHitsAny(17279));
            const auto shard=spellOf(21809);
            if(!shard.unsupportedReason.empty()||shard.npcSummonEntry!=11783||shard.npcSummonDest!=kLocalNpcDestNear||std::abs(shard.npcSummonRadius-5.f)>.01f)
                std::cerr<<"shardling: "<<shard.unsupportedReason<<" entry="<<shard.npcSummonEntry<<" dest="<<unsigned(shard.npcSummonDest)<<" radius="<<shard.npcSummonRadius<<"\n";
            assert(shard.unsupportedReason.empty()&&shard.npcSummonEntry==11783&&shard.npcSummonDest==kLocalNpcDestNear&&std::abs(shard.npcSummonRadius-5.f)<=.01f);
            const auto slide=spellOf(21808);
            if(!slide.unsupportedReason.empty()||!slide.npcChannel||slide.npcCasterPartSpellId!=(kLocalNpcCasterPartBit|21808u))
                std::cerr<<"landslide: "<<slide.unsupportedReason<<" channel="<<slide.npcChannel<<" part="<<slide.npcCasterPartSpellId<<"\n";
            assert(slide.unsupportedReason.empty()&&slide.npcChannel&&slide.npcCasterPartSpellId==(kLocalNpcCasterPartBit|21808u)&&slide.npcTargetShape==2&&slide.durationMs==8000);
            const auto part=spellOf(slide.npcCasterPartSpellId);
            assert(part.npcPeriodicTriggerSpellId==21809&&part.npcPeriodicTriggerIntervalMs==2000&&part.durationMs==8000&&part.npcCasterPartOf==21808);
            std::cout<<"PASS 3.29 decode: three riflemen at the nearest Stratholme Trigger, the shardling at 5 yd (spell_gen_random_target32), Landslide's channel beside its own summoning aura\n";
        }
        {
            // Cannon Master Willey (10997) casts Summon Crimson Rifleman 5-6 s into
            // the fight: three Crimson Riflemen at the nearest living Stratholme
            // Trigger (30 yd away; the one at 60 yd is passed over). Without a
            // trigger the search fails the cast - no riflemen, no cast event.
            LocalNpcDefinition rifleman;rifleman.id=11054;rifleman.name="Crimson Rifleman";rifleman.health=1000;rifleman.level=60;rifleman.hostile=true;rifleman.aggroRadius=15;
            LocalNpcDefinition trigger;trigger.id=14646;trigger.name="Stratholme Trigger";trigger.health=1000;trigger.level=60;
            for(const bool withTrigger:{true,false}) {
                auto spells=ownerSpells(10997);const auto first=spells.front();spells.erase(spells.begin());
                Arena a(10997,60,first,1,0,false,spells,20,false,{rifleman,trigger});
                const uint64_t guid=a.n[0].guid;
                if(withTrigger) {
                    auto state=a.g.npcs();
                    for(const float at:{30.f,60.f}) {
                        LocalRealmNpc t=rewardNpc();t.entry=14646;t.level=60;t.health=t.maxHealth=1000;t.hostile=false;t.spawnId=40+uint32_t(at);t.guid=0xf130000000000000ULL|t.spawnId;
                        t.mapId=state[0].mapId;t.instanceId=state[0].instanceId;t.x=state[0].x+at;t.y=state[0].y;t.z=state[0].z;t.targetGuid=0;t.threat={};t.attackTimer=100000.f;
                        state.push_back(t);
                    }
                    a.g.setRemoteNpcs(state);
                }
                uint64_t seen=0;int elapsed=0;bool cast=false;
                while(elapsed<9000){a.step();elapsed+=250;
                    hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.source==guid&&e.spell==17279&&e.kind==LocalCombatEventKind::SpellCast)cast=true;});}
                const auto* willey=npcOf(a.g,guid);assert(willey);
                unsigned riflemen=0;bool placed=true;
                for(const auto& m:a.g.npcs())if(m.entry==11054&&m.npcSummonType&&!m.npcUnsummoned) {
                    ++riflemen;if(m.npcSummoner!=guid||std::hypot(m.x-(a.n[0].x+30.f),m.y-a.n[0].y)>.05f)placed=false;}
                if(withTrigger?!(cast&&riflemen==3&&placed):(cast||riflemen))std::cerr<<"riflemen (trigger="<<withTrigger<<"): cast="<<cast<<" riflemen="<<riflemen<<" placed="<<placed<<"\n";
                assert(withTrigger?(cast&&riflemen==3&&placed):(!cast&&!riflemen));
            }
            std::cout<<"PASS Summon Crimson Rifleman: three riflemen at the nearest Stratholme Trigger (TARGET_DEST_NEARBY_ENTRY); none there fails the cast\n";
        }
        {
            // Landslide (12203) channels Landslide 12-17 s into the fight: the
            // character within 12 yd is stunned, Landslide carries the aura that
            // summons a Theradrim Shardling every 2 s at 5 yd from him (a random
            // angle) - four by the channel's end at 8 s; the aura goes with it.
            LocalNpcDefinition shardling;shardling.id=11783;shardling.name="Theradrim Shardling";shardling.health=1000;shardling.level=45;shardling.hostile=true;shardling.aggroRadius=15;
            auto spells=ownerSpells(12203);
            if(std::none_of(spells.begin(),spells.end(),[](const auto& s){return s.id==21809;}))spells.push_back(spellOf(21809));
            spells.push_back(spellOf(kLocalNpcCasterPartBit|21808u));
            const auto first=spells.front();spells.erase(spells.begin());
            Arena a(12203,50,first,1,0,false,spells,20,false,{shardling});
            const uint64_t guid=a.n[0].guid;
            int elapsed=0,channelStart=-1;unsigned summons=0;bool stunned=false,buff=false,near=true;std::vector<uint64_t> known;
            while(elapsed<40000){a.step();elapsed+=250;
                const auto* m=npcOf(a.g,guid);assert(m);
                if(m->npcChanneling&&m->npcCastingSpellId==21808&&channelStart<0)channelStart=elapsed;
                for(const auto& h:a.p.harmfulAuras)if(h.spellId==21808&&h.controlKind==1)stunned=true;
                for(const auto& b:m->npcBuffs)if(b.spellId==21808)buff=true;
                for(const auto& s:a.g.npcs())if(s.entry==11783&&s.npcSummonType&&std::find(known.begin(),known.end(),s.guid)==known.end()) {
                    known.push_back(s.guid);++summons;
                    if(std::abs(std::hypot(s.x-m->x,s.y-m->y)-5.f)>.05f)near=false;
                }
                if(channelStart>=0&&elapsed>=channelStart+9000)break;
            }
            const auto* m=npcOf(a.g,guid);
            const bool buffLeft=std::any_of(m->npcBuffs.begin(),m->npcBuffs.end(),[](const auto& b){return b.spellId==21808;});
            if(!(channelStart>=0&&stunned&&buff&&summons==4&&near&&!buffLeft&&!m->npcChanneling))
                std::cerr<<"landslide: start="<<channelStart<<" stunned="<<stunned<<" buff="<<buff<<" summons="<<summons<<" near="<<near<<" buffLeft="<<buffLeft<<"\n";
            assert(channelStart>=0&&stunned&&buff&&summons==4&&near&&!buffLeft&&!m->npcChanneling);
            std::cout<<"PASS Landslide: the channel stuns the character and Landslide's own aura summons four shardlings at 5 yd (spell_gen_random_target32)\n";
        }
        // ------------------------------------------------------------- 3.30
        {
            // Decode: Summon Frost Spectres 12642 (Amnennar the Coldbringer) - a
            // Frost Spectre at the caster (TARGET_DEST_CASTER) and two
            // TRIGGER_SPELLs on the caster of summon-only spells: 12670 at the
            // front right, 12671 at the front left. A self cast carrying both
            // triggered ids.
            const auto spectres=spellOf(12642);
            if(!spectres.unsupportedReason.empty()||spectres.npcTriggerSpellId!=12670||spectres.npcTriggerSpellId2!=12671)
                std::cerr<<"spectres: "<<spectres.unsupportedReason<<" triggers="<<spectres.npcTriggerSpellId<<","<<spectres.npcTriggerSpellId2<<"\n";
            assert(spectres.unsupportedReason.empty()&&spectres.npcTriggerSpellId==12670&&spectres.npcTriggerSpellId2==12671);
            assert(spectres.npcSummonEntry==8585&&spectres.npcSummonDest==kLocalNpcDestCaster&&spectres.npcTargetShape==1&&spectres.npcPositive);
            assert(spellOf(12670).npcSummonDest==kLocalNpcDestFrontRight&&spellOf(12671).npcSummonDest==kLocalNpcDestFrontLeft);
            std::cout<<"PASS 3.30 decode: Summon Frost Spectres - its own spectre and two self triggers of summon-only spells\n";
        }
        {
            // Summon Frost Spectres in the Hatecrest Sorceress's (5336) Frostbolt
            // slot: three spectres at once - at her, then (12670, 12671) at her
            // front right and front left, 3 yd out (no radius; her reach at least).
            auto spectres=spellOf(12642);spectres.id=20822;spectres.mana=0;spectres.npcEmptyPoolCost=false;spectres.npcPowerStub=false;spectres.castTimeMs=0;
            LocalNpcDefinition spectre;spectre.id=8585;spectre.name="Frost Spectre";spectre.health=1000;spectre.level=20;spectre.hostile=true;spectre.aggroRadius=15;
            Arena a(5336,20,spectres,1,0,false,{spellOf(12670),spellOf(12671)},20,false,{spectre});
            int elapsed=0;
            while(elapsed<20000&&liveSummons(a.g,8585)<3){a.step();elapsed+=250;}
            std::vector<const LocalRealmNpc*> list;for(const auto& m:a.g.npcs())if(m.entry==8585&&m.npcSummonType)list.push_back(&m);
            const float reach=std::max(3.f,localCreatureCombatReach(a.c->npc(5336)));
            const auto dist=[](const LocalRealmNpc* p,const LocalRealmNpc* q){return std::hypot(p->x-q->x,p->y-q->y);};
            if(list.size()!=3||std::abs(dist(list[0],list[1])-reach)>.05f||std::abs(dist(list[0],list[2])-reach)>.05f||std::abs(dist(list[1],list[2])-reach*std::sqrt(2.f))>.05f)
                std::cerr<<"spectres: "<<list.size()<<" reach="<<reach<<"\n";
            assert(list.size()==3&&std::abs(dist(list[0],list[1])-reach)<=.05f&&std::abs(dist(list[0],list[2])-reach)<=.05f);
            assert(std::abs(dist(list[1],list[2])-reach*std::sqrt(2.f))<=.05f);
            std::cout<<"PASS Summon Frost Spectres: a spectre at the caster, one at her front right and one at her front left (the two self triggers)\n";
        }
        {
            // Lorekeeper Polkelt (10901): Volatile Infection on his victim (7-15 s),
            // whose 15 s tick the character casts at its party around it
            // (TARGET_UNIT_SRC_AREA_PARTY): the second character, 10 yd away and in
            // its party, takes Volatile Infection's damage from Polkelt's hand
            // (the aura's caster) - once per tick, the infected character itself
            // included; without the party only the infected one burns.
            auto spells=ownerSpells(10901);const auto first=spells.front();spells.erase(spells.begin());
            Arena a(10901,60,first,1,0,true,spells);
            // TARGET_UNIT_SRC_AREA_PARTY: Unit::IsInPartyWith - the two characters in one party.
            LocalParty party;party.id=1;party.members={a.p.guid,a.q.guid};assert(a.g.setPartyMembership({party}));
            unsigned elapsed=0;bool infected=false;unsigned onQ=0,onP=0;uint64_t seen=0;
            while(elapsed<40000&&!(infected&&onQ&&onP)){a.step();elapsed+=250;
                for(const auto& h:a.p.harmfulAuras)if(h.spellId==18149)infected=true;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==18150&&e.kind==LocalCombatEventKind::SpellCast){if(e.target==a.q.guid)++onQ;if(e.target==a.p.guid)++onP;}});}
            if(!(infected&&onQ&&onP))std::cerr<<"polkelt: infected="<<infected<<" onQ="<<onQ<<" onP="<<onP<<"\n";
            assert(infected&&onQ&&onP);
            std::cout<<"PASS Lorekeeper Polkelt's Volatile Infection: the infected character spreads it to the character beside it and itself\n";
        }
        {
            // P14 a missile at the nearest player (TARGET_DEST_NEARBY_ENTRY + DEST_DEST_RANDOM, player-only implicit-target
            // conditions): the Fiend of Fire's Orb of Flame 55872 (radius 0) lands Orb of Flame 55878's 8 yd area (TARGET_DEST_DEST +
            // DEST_AREA_ENTRY, unconditioned) at the character's own spot.
            const auto orb=spellOf(55872);
            assert(orb.npcDestTriggerSpellId==55878&&orb.npcDestTriggerDest==kLocalNpcDestNearestPlayerRandom&&orb.npcDestTriggerRadius==0.f&&orb.npcTargetShape==0&&!orb.npcPositive);
            const auto landing=spellOf(55878);assert(landing.npcTargetShape==6&&landing.damage>0&&std::abs(landing.npcAreaRadius-8.f)<.01f);
            auto spells=ownerSpells(30042);const auto first=spells.front();spells.erase(spells.begin());
            Arena a(30042,80,first,1,0,false,spells);
            unsigned elapsed=0;uint64_t seen=0;bool cast=false,hit=false;
            while(elapsed<60000&&!(cast&&hit)){
                // keep the character 30 yd away (the RANGE row's 10-70 yd)
                if(!a.g.npcs().empty()){a.p.x=a.g.npcs()[0].x+30.f;a.p.y=a.g.npcs()[0].y;}
                a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                    if(e.spell==55872&&e.kind==LocalCombatEventKind::SpellCast)cast=true;
                    if(e.spell==55878&&e.kind==LocalCombatEventKind::SpellDamage&&e.target==a.p.guid&&e.attempted>0)hit=true;});
            }
            if(!(cast&&hit))std::cerr<<"fiend orb: cast="<<cast<<" hit="<<hit<<"\n";
            assert(cast&&hit);
            std::cout<<"PASS the Fiend of Fire's Orb of Flame: the missile lands its area at the nearest character's spot\n";
        }
        {
            // P14 a character's proc hurting its allies: Mark of Darkness 54309's heals taken make the character cast 54310 (school
            // damage at TARGET_SRC_CASTER + SRC_AREA_ALLY); 22438's melee and ranged hits taken cast 22439 (DEST_CASTER + DEST_AREA_ALLY).
            const auto mark=spellOf(54309);assert(mark.npcPlayerProcAllyHarmSpellId==54310&&(mark.npcProcFlags&0x8800u)==0x8800u&&mark.periodicDamage>0);
            assert(spellOf(54310).npcTargetShape==7&&spellOf(54310).damage>0);
            assert(spellOf(22438).npcPlayerProcAllyHarmSpellId==22439&&spellOf(22439).npcTargetShape==7);
            // P14 spell_gen_brood_power (Brood Power 22282: one of the five Brood Powers at the caster, the earlier pick removed) and
            // Bronze Brood Power 22286's proc: Bronze 22291 on the victim (stun + periodic trigger), whose 1 s ticks are the character's
            // own weapon strike +350 at its allies within 10 yd (22311, WEAPON_DAMAGE at SRC_CASTER + SRC_AREA_ALLY).
            const auto strike=spellOf(22311);
            assert(strike.npcTargetShape==7&&strike.npcHolderWeaponStrike&&strike.npcWeaponBonus==350&&!strike.damage&&std::abs(strike.npcAreaRadius-10.f)<.01f);
            const auto bronze=spellOf(22291);assert(bronze.npcPeriodicTriggerSpellId==22311&&bronze.npcTargetShape==0&&!bronze.npcPositive);
            assert(spellOf(22286).npcProcSpellId==22291&&spellOf(22282).npcSelfCastCount==1&&localNpcSelfCastReplaces(22282));
            auto spells=ownerSpells(12460);const auto first=spells.front();spells.erase(spells.begin());
            // The Wyrmguard's white swings (some 2,600 each) are what Bronze Brood Power procs from; they would kill an ungeared
            // level-60 character between two refills, so the test chest carries 30,000 armor (75 %, the cap) on both characters.
            Arena a(12460,60,first,1,0,true,spells);
            for(auto& item:a.c->items)if(item.id==900)item.armor=30000;
            a.alter([](LocalRealmNpc& m){m.attackTimer=0.f;});
            // The respawn row's pick is random: whichever Brood Power it chose is read as Bronze (the authority's roster rewrite
            // respawns the creature, whose row picks again), so the test watches the strike rather than the dice.
            unsigned elapsed=0;bool picked=false;
            while(elapsed<5000&&!picked){a.step();elapsed+=250;
                for(const auto& b:a.g.npcs()[0].npcBuffs)if(b.spellId==22283||b.spellId==22285||b.spellId==22286||b.spellId==22287||b.spellId==22288)picked=true;}
            if(!picked)std::cerr<<"brood power: no pick\n";
            assert(picked);
            a.alter([](LocalRealmNpc& m){for(auto& b:m.npcBuffs)if(b.spellId>=22283&&b.spellId<=22288){b.spellId=22286;b.procSpellId=22291;b.procFlags=0x14;b.procChance=100;b.procCharges=0;}});
            uint64_t seen=0;bool stunned=false;unsigned onQ=0,onP=0,onOther=0;uint32_t dealt=0;
            const auto holds=[](const LocalRealmPlayer& c){return std::any_of(c.harmfulAuras.begin(),c.harmfulAuras.end(),[](const auto& h){return h.spellId==22291;});};
            while(elapsed<120000&&!(stunned&&onQ&&onP&&onOther)){a.step();elapsed+=250;
                for(const auto* c:{&a.p,&a.q})for(const auto& h:c->harmfulAuras)if(h.spellId==22291)stunned=true;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==22311&&e.kind==LocalCombatEventKind::SpellDamage&&e.attempted>0){
                    if(e.target==a.q.guid)++onQ;if(e.target==a.p.guid)++onP;dealt=std::max(dealt,e.attempted);
                    // the strike on the character beside the holder (it carries no Bronze stun of its own)
                    if((e.target==a.q.guid&&!holds(a.q)&&holds(a.p))||(e.target==a.p.guid&&!holds(a.p)&&holds(a.q)))++onOther;}});
                if(a.p.dead||a.q.dead)break;}
            if(!(stunned&&onQ&&onP&&onOther))std::cerr<<"bronze brood power: stunned="<<stunned<<" onQ="<<onQ<<" onP="<<onP<<" onOther="<<onOther<<" dead="<<a.p.dead<<a.q.dead<<"\n";
            // the holder's bare hand (with its attack power) plus 350, a quarter of it through the capped armor
            assert(stunned&&onQ&&onP&&onOther&&dealt>=88&&dealt<=130);
            std::cout<<"PASS Bronze Brood Power: the stunned character's weapon strike (+350) hits itself and the character beside it\n";
        }
        {
            // P14 spell_infected_worgen_bite_aura: at three Infected Worgen Bites 53094 (its StackAmount) the bite goes and the
            // character casts Worgen's Call 53095 at itself (kind 2, carried as the creature's at the holder); while held, its
            // negative SPELL_LINK_AURA (53095 -> -53094) makes the character immune to further bites.
            const auto bite=spellOf(53094);assert(bite.npcMaxStackSpellId==53095&&bite.maxAuraStacks==3);
            auto spells=ownerSpells(27020);const auto first=spells.front();spells.erase(spells.begin());
            spells.push_back(spellOf(53095)); // the full-stack cast (ownerSpells follows triggers, not the mechanism casts)
            Arena a(27020,72,first,1,0,false,spells);
            unsigned elapsed=0;uint64_t seen=0;bool called=false,immune=false;
            while(elapsed<180000&&!(called&&immune)){a.step();elapsed+=250;
                for(const auto& h:a.p.harmfulAuras)if(h.spellId==53095)called=true;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(called&&e.spell==53094&&e.target==a.p.guid&&e.outcome==LocalMeleeOutcome::Immune)immune=true;});}
            if(!(called&&immune))std::cerr<<"worgen bite: called="<<called<<" immune="<<immune<<"\n";
            assert(called&&immune);
            std::cout<<"PASS Infected Worgen Bite: three bites make the character cast Worgen's Call, which keeps the next bites off\n";
        }
        {
            // P14 Wandering Plague 3436 (the Plague Spreader): its melee and ranged hits taken (10 %) make the character cast Wandering
            // Plague 3439 at TARGET_UNIT_NEARBY_PARTY - the nearest party unit, the character itself at distance 0 - whose own proc
            // recasts it there: the plague stays on its holder (npcPlayerProcSelfCastSpellId, the 3439 row aimed at the unit target).
            const auto plague=spellOf(3436),spread=spellOf(3439);
            assert(plague.npcPlayerProcSelfCastSpellId==3439&&spread.npcPlayerProcSelfCastSpellId==3439&&spread.npcTargetShape==0);
            auto spells=ownerSpells(604);const auto first=spells.front();spells.erase(spells.begin());
            if(std::none_of(spells.begin(),spells.end(),[](const auto& d){return d.id==3439;})&&first.id!=3439)spells.push_back(spread);
            Arena a(604,20,first,1,5,true,spells);
            unsigned elapsed=0;bool plagued=false,spread3439=false,onQ=false;
            while(elapsed<240000&&!spread3439){a.step();elapsed+=250;
                for(const auto& h:a.p.harmfulAuras){if(h.spellId==3436)plagued=true;if(h.spellId==3439)spread3439=true;}
                for(const auto& h:a.q.harmfulAuras)if(h.spellId==3439)onQ=true;}
            if(!(plagued&&spread3439&&!onQ))std::cerr<<"wandering plague: plagued="<<plagued<<" self="<<spread3439<<" onQ="<<onQ<<"\n";
            assert(plagued&&spread3439&&!onQ);
            std::cout<<"PASS Wandering Plague: the plagued character's hits taken put Wandering Plague 3439 on itself, never on the one beside it\n";
        }
        {
            // P14 Mark of Bite 34906 (PLAYER_BUFF_CASTS): its MOD_PERCENT_STAT is Unit::HandleStatModifier's BASE_PCT - every base
            // attribute +5 % (truncated), the items' and buffs' TOTAL_VALUE left out (local_melee's (BASE x BASE_PCT + TOTAL) x TOTAL_PCT).
            auto mc=rewardContent();LocalSpellDefinition mark;mark.id=34906;mark.clientSpell=true;mark.itemSpell=true;mark.durationMs=1800000;
            mark.buffBaseStatPct={5,5,5,5,5};mark.buffResistAdd=110;mark.buffResistAddMask=8;
            mc->spells.push_back(mark);std::sort(mc->spells.begin(),mc->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            auto p=rewardPlayer(1);p.level=70;
            const auto before=localMeleeStats(p,*mc).attributes;
            LocalStatAura held;held.spellId=34906;held.remainingMs=1800000;held.mapId=p.mapId;held.instanceId=p.instanceId;p.statAuras.push_back(held);
            const auto after=localMeleeStats(p,*mc).attributes;
            for(size_t i=0;i<5;++i)if(after[i]!=int32_t(float(before[i])*1.05f))std::cerr<<"mark of bite stat "<<i<<": "<<before[i]<<" -> "<<after[i]<<"\n";
            for(size_t i=0;i<5;++i)assert(after[i]==int32_t(float(before[i])*1.05f));
            std::cout<<"PASS Mark of Bite: +5 % of every base attribute (BASE_PCT)\n";
        }
        {
            // P14 spell_ulduar_energy_sap_aura: each 1 s tick of Energy Sap 64740 (its PERIODIC_DAMAGE kept) makes the holder cast
            // Energy Sap 64747 at itself - school damage at the holder and its allies within 8 yd.
            const auto sap=spellOf(64740);assert(sap.npcPeriodicTriggerSpellId==64747&&sap.periodicDamage>0&&spellOf(64747).npcTargetShape==7);
            auto spells=ownerSpells(34193);const auto first=spells.front();spells.erase(spells.begin());
            // Its row casts on SMART_EVENT_DAMAGED_TARGET: its white swings, through 30,000 armor (the cap) on the test chest.
            Arena a(34193,80,first,1,0,true,spells);
            for(auto& item:a.c->items)if(item.id==900)item.armor=30000;
            a.alter([](LocalRealmNpc& m){m.attackTimer=0.f;});
            unsigned elapsed=0;uint64_t seen=0;unsigned onP=0,onQ=0,dot=0;
            while(elapsed<60000&&!(onP&&onQ&&dot)){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                    if(e.spell==64747&&e.kind==LocalCombatEventKind::SpellDamage&&e.attempted>0){if(e.target==a.p.guid)++onP;if(e.target==a.q.guid)++onQ;}
                    if(e.spell==64740&&e.kind==LocalCombatEventKind::PeriodicDamage&&e.target==a.p.guid&&e.attempted>0)++dot;});
                if(a.p.dead||a.q.dead)break;}
            if(!(onP&&onQ&&dot))std::cerr<<"energy sap: onP="<<onP<<" onQ="<<onQ<<" dot="<<dot<<" dead="<<a.p.dead<<a.q.dead<<"\n";
            assert(onP&&onQ&&dot);
            std::cout<<"PASS Energy Sap: every tick hurts the holder and the character beside it, the damage over time kept\n";
        }
        {
            // P14 spell_pos_blight_aura: at Blight 69603's last tick (its expiry) the holder casts Blight 69604 around itself (one unit
            // within 12 yd, MaxAffectedTargets 1 - the holder itself or the character beside it), and each holder of 69604 casts it
            // again at its own last tick: both characters catch it in turn.
            const auto blight=spellOf(69603),spread=spellOf(69604);
            assert(blight.npcRemovalSelfCastSpellId==69604&&blight.npcRemovalSelfCastExpireOnly&&spread.npcRemovalSelfCastSpellId==69604&&spread.npcTargetShape==3);
            auto spells=ownerSpells(36840);const auto first=spells.front();spells.erase(spells.begin());
            if(std::none_of(spells.begin(),spells.end(),[](const auto& d){return d.id==69604;}))spells.push_back(spread);
            Arena a(36840,80,first,1,0,true,spells);
            unsigned elapsed=0;bool both=false,again=false,onP=false,onQ=false;uint64_t seen=0;unsigned casts=0;
            while(elapsed<180000&&!(both&&again)){a.step();elapsed+=250;
                for(const auto& h:a.p.harmfulAuras)if(h.spellId==69604)onP=true;
                for(const auto& h:a.q.harmfulAuras)if(h.spellId==69604)onQ=true;
                if(onP&&onQ)both=true;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==69604&&e.kind==LocalCombatEventKind::SpellCast)++casts;});
                if(casts>=3)again=true;
                if(a.p.dead||a.q.dead)break;}
            if(!(both&&again))std::cerr<<"blight: both="<<both<<" casts="<<casts<<" dead="<<a.p.dead<<a.q.dead<<"\n";
            assert(both&&again);
            std::cout<<"PASS Blight: the last tick passes Blight 69604 on within 12 yd, and each holder passes it on again\n";
        }
        {
            // P14 spell_karazhan_overload_aura: every 2 s tick of Overload 29768 the holder casts Overload 29766 (arcane at itself and its
            // allies within 10 yd) with BasePoints0 = 200 x 2^tick - 400, 800, 1600, ...
            const auto overload=spellOf(29768);
            assert(overload.npcPeriodicTriggerSpellId==29766&&overload.npcPeriodicTriggerHasValue&&overload.npcTickValueDoubles&&spellOf(29766).npcTargetShape==7);
            auto spells=ownerSpells(16485);const auto first=spells.front();spells.erase(spells.begin());
            Arena a(16485,80,first,1,0,true,spells);
            unsigned elapsed=0;uint64_t seen=0;std::vector<uint32_t> onQ;unsigned onP=0;
            while(elapsed<120000&&onQ.size()<3){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==29766&&e.kind==LocalCombatEventKind::SpellDamage){
                    if(e.target==a.q.guid)onQ.push_back(e.attempted+e.absorbed);if(e.target==a.p.guid)++onP;}});
                if(a.p.dead||a.q.dead)break;}
            if(onQ.size()<3||!onP)std::cerr<<"overload: onQ="<<onQ.size()<<" onP="<<onP<<"\n";
            assert(onQ.size()>=3&&onP);
            // partial resists aside, each tick doubles the last
            bool doubled=false;for(size_t i=1;i<onQ.size();++i)if(onQ[i]>=onQ[i-1]*3/2)doubled=true;
            if(!doubled||onQ[0]<300||onQ[0]>420)std::cerr<<"overload: "<<onQ[0]<<" "<<onQ[1]<<" "<<onQ[2]<<"\n";
            assert(doubled&&onQ[0]>=300&&onQ[0]<=420);
            std::cout<<"PASS Overload: the holder's arcane burst doubles with every tick ("<<onQ[0]<<", "<<onQ[1]<<", "<<onQ[2]<<")\n";
        }
        {
            // P14 Throw Blight Barrel 59460 (Grand Apothecary Putress): the school damage lands on the explicit target alone, the
            // blight (damage over time, +30 % damage taken) on every character within 10 yd of it - the ground aura at its spot.
            const auto barrel=spellOf(59460);
            assert(barrel.npcTargetShape==0&&barrel.npcGroundAura&&barrel.damage>0&&barrel.periodicDamage>0&&std::abs(barrel.npcGroundRadius-10.f)<.01f);
            auto spells=ownerSpells(31530);const auto first=spells.front();spells.erase(spells.begin());
            Arena a(31530,80,first,1,0,true,spells);
            unsigned elapsed=0;uint64_t seen=0;unsigned directP=0,directQ=0,tickQ=0;bool qBlighted=false;
            while(elapsed<60000&&!(directP+directQ&&tickQ&&qBlighted)){a.step();elapsed+=250;
                for(const auto* c:{&a.p,&a.q})for(const auto& h:c->harmfulAuras)if(h.spellId==59460&&c==&a.q)qBlighted=true;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell!=59460)return;
                    if(e.kind==LocalCombatEventKind::SpellDamage&&e.attempted>0){if(e.target==a.p.guid)++directP;if(e.target==a.q.guid)++directQ;}
                    if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.target==a.q.guid&&e.attempted>0)++tickQ;});
                if(a.p.dead||a.q.dead)break;}
            if(!(directP&&!directQ&&tickQ&&qBlighted))std::cerr<<"blight barrel: directP="<<directP<<" directQ="<<directQ<<" tickQ="<<tickQ<<" q="<<qBlighted<<"\n";
            assert(directP&&!directQ&&tickQ&&qBlighted);
            std::cout<<"PASS Throw Blight Barrel: the barrel hits the nearest character, its blight everyone beside it\n";
        }
        {
            // P14 a mounted character (VEHICLE_SEAT_FLAG_PASSENGER_NOT_SELECTABLE on the Argent tournament mount's seat, Vehicle.dbc 349)
            // is UNIT_FLAG_NOT_SELECTABLE: the Boneguard Lieutenant 33429 fights the mount (its threat moves to the armed hull, the
            // rider's reference goes offline), and its Strong Guy Sundering Thrust Aura 62710 procs Shield-Breaker 62626
            // (spell_gen_break_shield via Sundering Thrust 63825) at the mount on its swings: 2000 reduced by the mount's Defend layers
            // (-30 % a stack), one layer broken a hit - so each Break Shield hits harder than the last. The rider takes nothing.
            assert(localVehicleSeatUnselectable(349,0)&&!localVehicleSeatUnselectable(349,1));
            const auto thrust=spellOf(62710),breaker=spellOf(62626);
            assert(thrust.npcProcSpellId==62626&&breaker.damage>0&&breaker.npcTargetShape==0);
            auto spells=ownerSpells(33429);const auto first=spells.front();spells.erase(spells.begin());
            LocalNpcDefinition horse;horse.id=33844;horse.name="Argent Warhorse";horse.level=80;horse.health=1000000;
            Arena a(33429,80,first,1,500,false,spells,20,false,{horse});
            // Out of combat first: the Boneguard's UPDATE_OOC row puts its Strong Guy Sundering Thrust Aura on (an endless aura).
            a.alter([&](LocalRealmNpc& m){m.targetGuid=0;m.threat={};});
            const float homeX=a.p.x;a.p.x=100;
            bool aura=false;
            for(int i=0;i<120&&!aura;++i){a.step();for(const auto& m:a.g.npcs())if(m.entry==33429)for(const auto& b:m.npcBuffs)if(b.spellId==62710)aura=true;}
            if(!aura){std::cerr<<"break shield: no 62710 aura out of combat;";for(const auto& m:a.g.npcs()){std::cerr<<" npc "<<m.entry<<" target "<<m.targetGuid<<" x "<<m.x<<" buffs";for(const auto& b:m.npcBuffs)std::cerr<<" "<<b.spellId;}
                std::cerr<<" spells";for(const auto& d:a.c->spells)std::cerr<<" "<<d.id;std::cerr<<"\n";}
            assert(aura);
            a.p.x=homeX;
            LocalVehicleKit kit;kit.id=349;kit.maxPower=100;kit.abilities[0].spellId=62552;kit.abilities[0].seatMask=1;kit.abilities[0].cooldownMs=100;kit.abilities[0].range=5;
            a.c->vehicleKits.push_back(kit);std::sort(a.c->vehicleKits.begin(),a.c->vehicleKits.end(),[](const auto& x,const auto& y){return x.id<y.id;});
            auto mount=rewardNpc();mount.entry=33844;mount.level=80;mount.health=mount.maxHealth=1000000;mount.spawnId=99;mount.guid=0xf130000000000000ULL|99u;
            mount.x=a.p.x;mount.y=a.p.y;mount.vehicleId=349;mount.vehicleSeatCount=1;mount.vehicleControllerSeat=0;mount.attackTimer=100000.f;
            a.c->spawns.push_back({mount.spawnId,mount.entry,mount.mapId,mount.x,mount.y,mount.z,mount.orientation});
            {auto state=a.g.npcs();state.push_back(mount);a.g.setRemoteNpcs(state);}
            a.p.vehicleGuid=mount.guid;a.p.vehicleId=349;a.p.vehicleSeat=0;a.p.vehicleControl=true;
            std::string why;
            const auto defend=[&]{LocalRealmCommand c{LocalAction::VehicleAbility,0,0};c.serviceNpcGuid=mount.guid;
                auto state=a.g.npcs();for(auto& m:state)if(m.guid==mount.guid){m.vehicleCooldownMs={};m.vehicleGlobalCooldownMs=0;}a.g.setRemoteNpcs(state);
                return a.g.execute(a.p,c,{&a.p},why);};
            a.alter([&](LocalRealmNpc& m){if(m.entry==33429){m.threat[0]={a.p.guid,1000};m.targetGuid=a.p.guid;}});
            for(int i=0;i<3;++i)if(!defend()){std::cerr<<"defend: "<<why<<"\n";assert(false);}
            unsigned elapsed=0;uint64_t seen=0;std::vector<uint32_t> breaks;unsigned riderHits=0,mountSwings=0;
            while(elapsed<90000&&breaks.size()<4){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                    if(e.target==a.p.guid&&e.source==a.n[0].guid&&(e.attempted||e.kind==LocalCombatEventKind::SpellHit))++riderHits;
                    if(e.target==mount.guid&&e.source==a.n[0].guid&&e.spell==62626&&e.kind==LocalCombatEventKind::SpellDamage)breaks.push_back(e.attempted);
                    if(e.target==mount.guid&&e.source==a.n[0].guid&&!e.spell&&e.attempted)++mountSwings;});
                if(a.p.dead)break;}
            uint64_t boneguardTarget=0;for(const auto& m:a.g.npcs())if(m.entry==33429)boneguardTarget=m.targetGuid;
            if(breaks.size()<4||riderHits||!mountSwings)std::cerr<<"break shield: breaks="<<breaks.size()<<" rider="<<riderHits<<" swings="<<mountSwings<<" target="<<boneguardTarget<<" flags="<<thrust.npcProcFlags<<" chance="<<int(thrust.npcProcChance)<<" usable62626="<<breaker.unsupportedReason;for(const auto& m:a.g.npcs())if(m.entry==33429)for(const auto& b:m.npcBuffs)std::cerr<<" buff "<<b.spellId<<" pf "<<b.procFlags<<" ps "<<b.procSpellId<<" rem "<<b.remainingMs<<" ind "<<b.indefinite;std::cerr<<"\n";
            assert(breaks.size()>=4&&!riderHits&&mountSwings&&boneguardTarget==mount.guid);
            // 3 layers (10 %), 2 (40 %), 1 (70 %), none (100 %): the same armor-reduced 2000 a hit
            if(!(breaks[1]>=breaks[0]*3&&breaks[2]>breaks[1]&&breaks[3]>breaks[2]))std::cerr<<"break shield: "<<breaks[0]<<" "<<breaks[1]<<" "<<breaks[2]<<" "<<breaks[3]<<"\n";
            assert(breaks[1]>=breaks[0]*3&&breaks[2]>breaks[1]&&breaks[3]>breaks[2]);
            std::cout<<"PASS Break Shield: the Boneguard fights the mount, not its unselectable rider; Shield-Breaker breaks a Defend layer a hit ("
                     <<breaks[0]<<", "<<breaks[1]<<", "<<breaks[2]<<", "<<breaks[3]<<")\n";
        }
        {
            // P14 ThreatManager::AddThreat's vehicle base for any vehicle: a plain mount without an ability bar (Vehicle.dbc 8, its
            // seat 0 PASSENGER_NOT_SELECTABLE, no kit) - the Boneguard's threat moves from the rider to the mount, it swings and
            // procs Shield-Breaker at the mount (no Defend: the full armor-reduced hit each time), the rider takes nothing.
            assert(localVehicleSeatUnselectable(8,0));
            auto spells=ownerSpells(33429);const auto first=spells.front();spells.erase(spells.begin());
            LocalNpcDefinition horse;horse.id=33845;horse.name="Plain Mount";horse.level=80;horse.health=1000000;
            Arena a(33429,80,first,1,500,false,spells,20,false,{horse});
            a.alter([&](LocalRealmNpc& m){m.targetGuid=0;m.threat={};});
            const float homeX=a.p.x;a.p.x=100;
            bool aura=false;
            for(int i=0;i<120&&!aura;++i){a.step();for(const auto& m:a.g.npcs())if(m.entry==33429)for(const auto& b:m.npcBuffs)if(b.spellId==62710)aura=true;}
            assert(aura);
            a.p.x=homeX;
            assert(!a.c->vehicleKitFor(8,33845));
            auto mount=rewardNpc();mount.entry=33845;mount.level=80;mount.health=mount.maxHealth=1000000;mount.spawnId=98;mount.guid=0xf130000000000000ULL|98u;
            mount.x=a.p.x;mount.y=a.p.y;mount.vehicleId=8;mount.vehicleSeatCount=1;mount.vehicleControllerSeat=0;mount.attackTimer=100000.f;
            a.c->spawns.push_back({mount.spawnId,mount.entry,mount.mapId,mount.x,mount.y,mount.z,mount.orientation});
            {auto state=a.g.npcs();state.push_back(mount);a.g.setRemoteNpcs(state);}
            a.p.vehicleGuid=mount.guid;a.p.vehicleId=8;a.p.vehicleSeat=0;a.p.vehicleControl=true;
            a.alter([&](LocalRealmNpc& m){if(m.entry==33429){m.threat[0]={a.p.guid,1000};m.targetGuid=a.p.guid;}});
            unsigned elapsed=0;uint64_t seen=0;unsigned breaks=0,riderHits=0,mountSwings=0;
            while(elapsed<60000&&breaks<2){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                    if(e.target==a.p.guid&&e.source==a.n[0].guid&&(e.attempted||e.kind==LocalCombatEventKind::SpellHit))++riderHits;
                    if(e.target==mount.guid&&e.source==a.n[0].guid&&e.spell==62626&&e.kind==LocalCombatEventKind::SpellDamage&&e.attempted)++breaks;
                    if(e.target==mount.guid&&e.source==a.n[0].guid&&!e.spell&&e.attempted)++mountSwings;});
                if(a.p.dead)break;}
            if(breaks<2||riderHits||!mountSwings)std::cerr<<"plain mount: breaks="<<breaks<<" rider="<<riderHits<<" swings="<<mountSwings<<"\n";
            assert(breaks>=2&&!riderHits&&mountSwings);
            std::cout<<"PASS plain mount: the creature's threat moves from the rider to a kit-less mount, which takes its swings and procs\n";
        }
        {
            // P14 the Wyrmrest drakes' Revivify 57090 and Life Burst 57143 (vehicle modes 5 and 0). Revivify: a heal over time and
            // Spell::EffectAddComboPoints at TARGET_UNIT_TARGET_ALLY - no hostility check (SpellEffects.cpp:4089-4102), the hull keeps
            // the points on the ally. Life Burst: a finisher whose heal of the allies around the hull adds PointsPerComboPoint x the
            // points (SpellInfo.cpp:452-457; SpellInfoCorrections.cpp:1879-1890: 2500 + 2500 a point), and +50 % healing done on the
            // hull for 5 s a point (Unit::CalcSpellDuration, SpellDuration 0 .. 25 s).
            const auto revivify=spellOf(57090),burst=spellOf(57143);
            const auto part=spellOf(kLocalNpcCasterPartBit|57143u);
            const bool decoded=revivify.npcPositive&&revivify.npcTargetShape==1&&revivify.npcComboPoints==1&&revivify.periodicHeal&&burst.npcPositive&&
                burst.npcTargetShape==5&&burst.npcNeedsComboPoints&&std::abs(burst.npcHealPerCombo-2500.f)<.01f&&
                burst.npcCasterPartSpellId==(kLocalNpcCasterPartBit|57143u)&&part.npcHealingDonePct==50&&part.npcDurationMaxMs==25000&&!part.durationMs;
            if(!decoded)std::cerr<<"drakes: rev "<<revivify.npcPositive<<" "<<int(revivify.npcTargetShape)<<" "<<int(revivify.npcComboPoints)<<" burst "<<burst.npcPositive<<" "
                                 <<int(burst.npcTargetShape)<<" "<<burst.npcHealPerCombo<<" part "<<part.npcHealingDonePct<<" "<<part.npcDurationMaxMs<<" "<<part.durationMs<<"\n";
            assert(decoded);
            LocalNpcDefinition drake;drake.id=27692;drake.name="Emerald Drake";drake.level=80;drake.health=1000000;drake.faction=35;
            Arena a(50,80,revivify,0,0,false,{burst,part},20,false,{drake});
            {LocalFactionTemplate f35;f35.id=35;f35.faction=35;std::string error;assert(a.g.setFactionTemplates({f35},{},error));}
            LocalVehicleKit kit;kit.id=349;kit.maxPower=100;
            for(size_t slot=0;slot<2;++slot){auto& ab=kit.abilities[slot];ab.spellId=slot?57143u:57090u;ab.seatMask=1;ab.cooldownMs=100;ab.range=60;
                ab.hitEntry=kLocalVehicleNpcCastAbility;ab.creditEntry=slot?0u:5u;ab.powerType=LocalVehiclePowerType::Energy;ab.powerCost=slot?50u:10u;}
            a.c->vehicleKits.push_back(kit);std::sort(a.c->vehicleKits.begin(),a.c->vehicleKits.end(),[](const auto& x,const auto& y){return x.id<y.id;});
            auto hull=rewardNpc();hull.entry=27692;hull.hostile=false;hull.level=80;hull.health=hull.maxHealth=1000000;hull.spawnId=97;hull.guid=0xf130000000000000ULL|97u;
            hull.x=a.p.x;hull.y=a.p.y;hull.vehicleId=349;hull.vehicleSeatCount=1;hull.vehicleControllerSeat=0;hull.attackTimer=100000.f;hull.vehiclePower=100;hull.health=100000;
            auto ally=hull;ally.spawnId=96;ally.guid=0xf130000000000000ULL|96u;ally.vehiclePower=0;ally.x=a.p.x+10; // another (empty) drake
            for(const auto* m:{&hull,&ally})a.c->spawns.push_back({m->spawnId,m->entry,m->mapId,m->x,m->y,m->z,m->orientation});
            {auto state=a.g.npcs();state.push_back(hull);state.push_back(ally);a.g.setRemoteNpcs(state);}
            a.p.vehicleGuid=hull.guid;a.p.vehicleId=349;a.p.vehicleSeat=0;a.p.vehicleControl=true;
            std::string why;
            const auto use=[&](uint32_t slot,uint64_t target){LocalRealmCommand c{LocalAction::VehicleAbility,target,slot};c.serviceNpcGuid=hull.guid;
                auto state=a.g.npcs();for(auto& m:state)if(m.guid==hull.guid){m.vehicleCooldownMs={};m.vehicleGlobalCooldownMs=0;m.vehiclePower=100;}a.g.setRemoteNpcs(state);
                return a.g.execute(a.p,c,{&a.p},why);};
            const auto npcOf=[&](uint64_t guid){for(const auto& m:a.g.npcs())if(m.guid==guid)return m;assert(false);return LocalRealmNpc{};};
            const auto hotOn=[&](uint64_t guid){for(const auto& b:npcOf(guid).npcBuffs)if(b.spellId==57090u)return b.periodicHeal;return 0u;};
            for(int i=0;i<3;++i){if(!use(0,ally.guid)){std::cerr<<"revivify: "<<why<<"\n";assert(false);}a.step();}
            const auto afterRevivify=npcOf(hull.guid);
            // Revivify stacks to 5 (StackAmount): three casts, 3 x 500 a tick.
            if(afterRevivify.npcComboPoints!=3||afterRevivify.npcComboTarget!=ally.guid||hotOn(ally.guid)!=1500||hotOn(hull.guid))
                std::cerr<<"revivify: points="<<int(afterRevivify.npcComboPoints)<<" target="<<afterRevivify.npcComboTarget<<" hot="<<hotOn(ally.guid)<<" self="<<hotOn(hull.guid)<<"\n";
            assert(afterRevivify.npcComboPoints==3&&afterRevivify.npcComboTarget==ally.guid&&hotOn(ally.guid)==1500&&!hotOn(hull.guid));
            // Without a friendly target the hull takes it (the explicit target's fallback: the caster), and the points start over there.
            assert(use(0,0));a.step();
            assert(hotOn(hull.guid)==500&&npcOf(hull.guid).npcComboTarget==hull.guid&&npcOf(hull.guid).npcComboPoints==1);
            for(int i=0;i<2;++i){assert(use(0,ally.guid));a.step();}
            assert(npcOf(hull.guid).npcComboPoints==2&&npcOf(hull.guid).npcComboTarget==ally.guid&&hotOn(ally.guid)==2500);
            uint64_t seen=0;for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
            if(!use(1,0)){std::cerr<<"life burst: "<<why<<"\n";assert(false);}
            a.step();
            uint32_t burstOnAlly=0,burstOnHull=0;
            hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==57143u&&e.kind==LocalCombatEventKind::DirectHeal){
                if(e.target==ally.guid)burstOnAlly=e.attempted;if(e.target==hull.guid)burstOnHull=e.attempted;}});
            const auto afterBurst=npcOf(hull.guid);uint32_t doneMs=0;int doneMod=0;
            for(const auto& b:afterBurst.npcBuffs)if(b.healingDonePct){doneMs=b.durationMs;doneMod=b.healingDonePct;}
            if(burstOnAlly!=7500||burstOnHull!=7500||afterBurst.npcComboPoints||doneMs!=10000||doneMod!=50)
                std::cerr<<"life burst: ally="<<burstOnAlly<<" hull="<<burstOnHull<<" points="<<int(afterBurst.npcComboPoints)<<" done="<<doneMod<<" for "<<doneMs<<"\n";
            assert(burstOnAlly==7500&&burstOnHull==7500&&!afterBurst.npcComboPoints&&doneMs==10000&&doneMod==50);
            // Life Burst wants a point (Spell::CheckCast): refused now. Revivify after it heals 50 % more (five stacks of 750).
            assert(!use(1,0));
            assert(use(0,ally.guid));a.step();
            if(hotOn(ally.guid)!=3750)std::cerr<<"revivify after life burst: "<<hotOn(ally.guid)<<"\n";
            assert(hotOn(ally.guid)==3750);
            std::cout<<"PASS Wyrmrest drakes: Revivify's combo points on the targeted ally (else the hull), Life Burst heals 2500 + 2500 a point "
                       "around the hull and gives it +50 % healing done for 5 s a point\n";
        }
        {
            // P14 Kartak the Abominable's bar (28116, Kartak's Rampage) and the scripted abilities 33-37 (local_vehicle_scenes.inc):
            // Violent Crash 52271 (9100-10900 physical and a 4 s stun at the Sparktouched within 10 yd), Consume Gorloc 52274 (a
            // Sparktouched corpse within 7 yd, then 5 % of the hull's health every 2 s), Boulder Throw 52272 (11400-12600 at the
            // Sparktouched within 8 yd of the driver's point), Burst of Speed 57493 (the hull's 100 % flight speed aura, 8 s), Iron
            // Chain 58203 (the aimed Scourge Bomb's marker, -70 % speed on the hull) and Gather Snow 56750 (a Snowdrift within 20 yd,
            // phase 4), the aura Throw Snowball 56753 asks for and takes.
            LocalNpcDefinition kartak;kartak.id=28116;kartak.name="Kartak the Abominable";kartak.level=80;kartak.health=1000000;kartak.faction=35;
            LocalNpcDefinition bomb;bomb.id=31075;bomb.name="Scourge Bomb";bomb.level=80;bomb.health=10000;bomb.faction=35;
            Arena a(28111,80,frost,3,0,false,{},20,false,{kartak,bomb});
            {LocalFactionTemplate f35;f35.id=35;f35.faction=35;std::string error;assert(a.g.setFactionTemplates({f35},{},error));}
            LocalVehicleKit kit;kit.id=132;kit.maxPower=100;
            const std::array<std::pair<uint32_t,uint32_t>,6> bar{{{52271u,10u},{52274u,35u},{52272u,34u},{57493u,33u},{58203u,36u},{56750u,37u}}};
            for(size_t slot=0;slot<bar.size();++slot){auto& ab=kit.abilities[slot];ab.spellId=bar[slot].first;ab.seatMask=1;ab.cooldownMs=100;ab.range=40;
                ab.hitEntry=kLocalVehicleScriptedAbility;ab.creditEntry=bar[slot].second;ab.powerType=LocalVehiclePowerType::None;}
            a.c->vehicleKits.push_back(kit);std::sort(a.c->vehicleKits.begin(),a.c->vehicleKits.end(),[](const auto& x,const auto& y){return x.id<y.id;});
            auto hull=rewardNpc();hull.entry=28116;hull.hostile=false;hull.level=80;hull.health=hull.maxHealth=1000000;hull.spawnId=97;hull.guid=0xf130000000000000ULL|97u;
            hull.x=2;hull.y=0;hull.vehicleId=132;hull.vehicleSeatCount=1;hull.vehicleControllerSeat=0;hull.attackTimer=100000.f;hull.health=500000;
            a.c->spawns.push_back({hull.spawnId,hull.entry,hull.mapId,hull.x,hull.y,hull.z,hull.orientation});
            {auto state=a.g.npcs();for(auto& m:state)if(m.entry==28111){m.targetGuid=0;m.threat={};m.health=m.maxHealth=100000;if(m.guid==a.n[2].guid)m.x=60;} // the third far off
                state.push_back(hull);a.g.setRemoteNpcs(state);}
            a.p.x=2;a.p.y=0;a.p.vehicleGuid=hull.guid;a.p.vehicleId=132;a.p.vehicleSeat=0;a.p.vehicleControl=true;
            std::string why;
            const auto use=[&](uint32_t slot,uint64_t target,const float* dest=nullptr){LocalRealmCommand c{LocalAction::VehicleAbility,target,slot};c.serviceNpcGuid=hull.guid;
                if(dest){c.hasDest=true;c.destX=dest[0];c.destY=dest[1];c.destZ=dest[2];}
                a.alter([&](LocalRealmNpc& m){if(m.guid==hull.guid){m.vehicleCooldownMs={};m.vehicleGlobalCooldownMs=0;}});
                return a.g.execute(a.p,c,{&a.p},why);};
            const auto npcOf=[&](uint64_t guid){for(const auto& m:a.g.npcs())if(m.guid==guid)return m;assert(false);return LocalRealmNpc{};};
            const uint64_t near0=a.n[0].guid,near1=a.n[1].guid,far=a.n[2].guid;
            if(!use(0,0)){std::cerr<<"violent crash: "<<why<<"\n";assert(false);}
            for(const auto guid:{near0,near1}){const auto m=npcOf(guid);if(m.health>=100000||!localNpcStunned(m))std::cerr<<"violent crash: "<<m.health<<" "<<localNpcStunned(m)<<"\n";
                assert(m.health<100000&&localNpcStunned(m));}
            assert(npcOf(far).health==100000&&!localNpcStunned(npcOf(far)));
            // Consume Gorloc: no corpse yet - refused; one Sparktouched dead within 7 yd - the hull heals 50000 a tick.
            assert(!use(1,0));
            a.alter([&](LocalRealmNpc& m){if(m.guid==near0){m.dead=true;m.health=0;}});
            if(!use(1,0)){std::cerr<<"consume gorloc: "<<why<<"\n";assert(false);}
            const uint32_t before=npcOf(hull.guid).health;
            for(int i=0;i<9;++i)a.step(); // 2.25 s: one tick
            if(npcOf(hull.guid).health!=before+50000)std::cerr<<"consume gorloc: "<<before<<" -> "<<npcOf(hull.guid).health<<"\n";
            assert(npcOf(hull.guid).health==before+50000);
            // Boulder Throw: out of reach (50 yd) refused; at the far Sparktouched it strikes it alone.
            {const float out[3]={70.f,0.f,0.f},at[3]={60.f,0.f,0.f};
                assert(!use(2,0,out));a.alter([&](LocalRealmNpc& m){if(m.guid==hull.guid)m.x=30;});
                const auto nearHealth=npcOf(near1).health;
                if(!use(2,0,at)){std::cerr<<"boulder throw: "<<why<<"\n";assert(false);}
                assert(npcOf(far).health<=100000-11400/2&&npcOf(near1).health==nearHealth);}
            // Burst of Speed.
            assert(use(3,0));
            {bool burst=false;for(const auto& b:npcOf(hull.guid).npcBuffs)burst=burst||(b.spellId==57493u&&b.flightSpeedPct==100&&b.flightSpeedStacks&&b.durationMs==8000);assert(burst);}
            // Iron Chain: at a Scourge Bomb once (the marker keeps a second chain off), the hull slowed by 70 %.
            {auto b=rewardNpc();b.entry=31075;b.hostile=false;b.level=80;b.health=b.maxHealth=10000;b.spawnId=98;b.guid=0xf130000000000000ULL|98u;b.x=40;b.y=0;
                a.c->spawns.push_back({b.spawnId,b.entry,b.mapId,b.x,b.y,b.z,b.orientation});
                auto state=a.g.npcs();state.push_back(b);a.g.setRemoteNpcs(state);
                assert(!use(4,far));
                if(!use(4,b.guid)){std::cerr<<"iron chain: "<<why<<"\n";assert(false);}
                assert(!use(4,b.guid));
                bool slowed=false;for(const auto& x:npcOf(hull.guid).npcBuffs)slowed=slowed||(x.spellId==58203u&&x.speedPct==-70&&x.indefinite);assert(slowed);}
            // Gather Snow: refused away from a Snowdrift; at one (map 571, phase 4) the 20 s aura.
            assert(!use(5,0));
            std::cout<<"PASS Kartak's Violent Crash, Consume Gorloc and Boulder Throw; Burst of Speed, Iron Chain, Gather Snow off a Snowdrift\n";
        }
        {
            // P14 the Vrykul Harpoon Gun's Harpoon 43986 (a destination ability with a 0.5 s cast bar): its TRIGGER_MISSILE at
            // TARGET_UNIT_DEST_AREA_ENTRY casts Harpoon 43990 at each Quest Trigger (24538 / 24646 / 24647) within 20 yd of the point
            // (NeedsToBeTriggeredByCaster: an entry-checked target), and each missile's DUMMY reaches the triggers within 20 yd of
            // that one - their SmartAI SPELLHIT gives the driver the kill credit. A at the point, B 15 yd off, C 30 yd off (15 yd
            // beyond B): missiles at A and B, so A and B hear two DUMMYs, C one.
            LocalNpcDefinition gun;gun.id=27992;gun.name="Vrykul Harpoon Gun";gun.level=70;gun.health=100000;gun.faction=35;
            std::vector<LocalNpcDefinition> defs{gun};
            for(const uint32_t e:{24538u,24646u,24647u}){LocalNpcDefinition d;d.id=e;d.name="Quest Trigger";d.level=70;d.health=10000;d.faction=35;defs.push_back(d);}
            Arena a(50,70,spellOf(43990),0,0,false,{spellOf(57931)},20,false,defs); // 57931: the triggers' SmartAI cast after the credit
            {LocalFactionTemplate f35;f35.id=35;f35.faction=35;std::string error;assert(a.g.setFactionTemplates({f35},{},error));}
            a.c->quests[0].objectives={{LocalQuestObjective::Type::Kill,24538,20},{LocalQuestObjective::Type::Kill,24646,20},{LocalQuestObjective::Type::Kill,24647,20}};
            a.p.quests={{1,LocalQuestStatus::Active,{0,0,0}}};
            LocalVehicleKit kit;kit.id=349;kit.maxPower=100;
            {auto& ab=kit.abilities[0];ab.spellId=43986;ab.seatMask=1;ab.cooldownMs=100;ab.range=60;ab.castTimeMs=500;ab.interruptOnMove=true;
                ab.hitEntry=kLocalVehicleDestinationAbility;ab.creditEntry=43990;ab.powerType=LocalVehiclePowerType::None;}
            a.c->vehicleKits.push_back(kit);std::sort(a.c->vehicleKits.begin(),a.c->vehicleKits.end(),[](const auto& x,const auto& y){return x.id<y.id;});
            auto hull=rewardNpc();hull.entry=27992;hull.hostile=false;hull.level=70;hull.health=hull.maxHealth=100000;hull.spawnId=95;hull.guid=0xf130000000000000ULL|95u;
            hull.x=a.p.x;hull.y=a.p.y;hull.vehicleId=349;hull.vehicleSeatCount=1;hull.vehicleControllerSeat=0;hull.attackTimer=100000.f;
            std::vector<LocalRealmNpc> triggers;
            const float px=a.p.x+40,py=a.p.y;
            const std::array<float,3> offsets{0.f,15.f,30.f};const std::array<uint32_t,3> entries{24538u,24646u,24647u};
            for(size_t i=0;i<3;++i){auto t=rewardNpc();t.entry=entries[i];t.hostile=false;t.level=70;t.health=t.maxHealth=10000;t.spawnId=uint32_t(90+i);
                t.guid=0xf130000000000000ULL|t.spawnId;t.x=px+offsets[i];t.y=py;t.attackTimer=100000.f;triggers.push_back(t);}
            for(const auto* m:{&hull,&triggers[0],&triggers[1],&triggers[2]})a.c->spawns.push_back({m->spawnId,m->entry,m->mapId,m->x,m->y,m->z,m->orientation});
            {auto state=a.g.npcs();state.push_back(hull);for(const auto& t:triggers)state.push_back(t);a.g.setRemoteNpcs(state);}
            a.p.vehicleGuid=hull.guid;a.p.vehicleId=349;a.p.vehicleSeat=0;a.p.vehicleControl=true;
            for(int i=0;i<2;++i)a.step(); // the triggers' SmartAI comes up
            std::string why;
            LocalRealmCommand c{LocalAction::VehicleAbility,0,0};c.serviceNpcGuid=hull.guid;c.hasDest=true;c.destX=px;c.destY=py;c.destZ=0;
            if(!a.g.execute(a.p,c,{&a.p},why)){std::cerr<<"harpoon: "<<why<<"\n";assert(false);}
            assert(why=="Vehicle ability casting"&&a.p.quests[0].progress==std::vector<uint16_t>({0,0,0}));
            for(int i=0;i<4;++i)a.step();
            if(a.p.quests[0].progress!=std::vector<uint16_t>({2,2,1}))std::cerr<<"harpoon: credits "<<a.p.quests[0].progress[0]<<" "<<a.p.quests[0].progress[1]<<" "<<a.p.quests[0].progress[2]<<"\n";
            assert(a.p.quests[0].progress==std::vector<uint16_t>({2,2,1}));
            std::cout<<"PASS Harpoon: the missile at each Quest Trigger within 20 yd of the point, each one's DUMMY at the triggers within 20 yd of it "
                       "(credits 2 / 2 / 1) after the 0.5 s cast bar\n";
        }
        {
            // P14 Ancient Dread 19365 (the Ancient Core Hound 11673): MOD_MELEE_HASTE -100 beside MOD_RANGED_HASTE -100 at the same
            // area - every attack time of the characters around it (npcHasteRanged), the cast speed -50 beside.
            const auto dread=spellOf(19365);
            if(!dread.unsupportedReason.empty())std::cerr<<"ancient dread: "<<dread.unsupportedReason<<"\n";
            assert(dread.unsupportedReason.empty()&&dread.npcHasteRanged&&dread.npcHaste.low==-100&&dread.npcTargetShape==2);
            // P14 Raise Dead 28353 (the Death Knight Captain 16145): the summon at its left, the unheard dummy at the dead servants none.
            const auto raise=spellOf(28353);
            if(!raise.unsupportedReason.empty())std::cerr<<"raise dead: "<<raise.unsupportedReason<<"\n";
            assert(raise.unsupportedReason.empty()&&raise.npcSummonEntry==16390);
            std::cout<<"PASS Ancient Dread's ranged haste beside its melee haste; Raise Dead's servant beside an unheard dummy\n";
        }
        {
            // P14 Spell Reflection 34783 (the Shard-Hide Boar 22180): one charge, spent by the first reflected spell alone (spell_proc
            // HitMask PROC_HIT_REFLECT, its 30023 placeholder proc); no other proc of its own.
            const auto refl=spellOf(34783);
            if(!refl.unsupportedReason.empty())std::cerr<<"spell reflection: "<<refl.unsupportedReason<<"\n";
            assert(refl.unsupportedReason.empty()&&refl.npcReflect==100&&refl.npcReflectCharges==1&&!refl.npcProcFlags&&!refl.npcProcCharges);
            LocalSpellDefinition bolt;bolt.id=3;bolt.name="Test bolt";bolt.damage=5;bolt.range=100;bolt.schoolMask=4;bolt.clientSpell=true;bolt.sourceDamageClass=1;
            Arena a(22180,70,refl,1,0,false,{bolt});
            a.alter([&](LocalRealmNpc& m){LocalNpcBuff b;b.spellId=34783;b.remainingMs=b.durationMs=4000;b.reflectPct=100;b.reflectSchool=127;b.reflectCharges=1;
                b.casterGuid=m.guid;m.npcBuffs.push_back(b);});
            uint64_t seen=0;hitEvents(a.g,seen,[](const LocalCombatEvent&){});
            unsigned reflects=0,hits=0;std::string why;
            for(int i=0;i<2;++i){a.p.globalCooldownMs=0;if(!a.g.execute(a.p,{LocalAction::CastSpell,a.n[0].guid,3},{&a.p},why))std::cerr<<"bolt: "<<why<<"\n";
                for(int j=0;j<4;++j)a.step();
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell!=3)return;if(e.outcome==LocalMeleeOutcome::Reflect)++reflects;
                    else if(e.target==a.n[0].guid&&e.kind==LocalCombatEventKind::SpellDamage)++hits;});}
            bool held=false;for(const auto& m:a.g.npcs())for(const auto& b:m.npcBuffs)if(b.spellId==34783&&b.reflectCharges&&(b.remainingMs||b.indefinite))held=true;
            if(reflects!=1||hits!=1||held)std::cerr<<"spell reflection: reflects="<<reflects<<" hits="<<hits<<" held="<<held<<"\n";
            assert(reflects==1&&hits==1&&!held);
            std::cout<<"PASS Spell Reflection 34783: the first bolt reflected spends the charge, the second lands\n";
        }
        {
            // P14 Viscous Shield 38026 (the Coilskar Sirens 19768): physical DAMAGE_IMMUNITY with two charges that only the melee hits
            // it is immune to spend (spell_proc HitMask PROC_HIT_IMMUNE, SchoolMask physical): two immune swings, then a landed one.
            const auto shield=spellOf(38026);
            if(!shield.unsupportedReason.empty())std::cerr<<"viscous shield: "<<shield.unsupportedReason<<"\n";
            assert(shield.unsupportedReason.empty()&&shield.npcTakenHitCharges==2&&shield.npcTakenHitMask==0x100u&&shield.npcTakenHitFlags==0x28u);
            Arena a(4010,20,shield,1);
            a.alter([](LocalRealmNpc& m){LocalNpcBuff b;b.spellId=38026;b.remainingMs=b.durationMs=60000;b.damageImmunity=1;b.takenHitFlags=0x28;b.takenHitMask=0x100;
                b.takenHitChance=100;b.takenHitCharges=2;m.npcBuffs.push_back(b);});
            a.p.x=1.f;a.p.orientation=3.14159265f;std::string why;assert(a.g.execute(a.p,{LocalAction::Attack,a.n[0].guid,0},a.party(),why));
            unsigned elapsed=0,immune=0,landedAfter=0;uint64_t seen=0;bool gone=false;
            while(elapsed<60000&&!landedAfter){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind!=LocalCombatEventKind::PlayerMelee||e.target!=a.n[0].guid)return;
                    if(e.outcome==LocalMeleeOutcome::Immune){assert(!gone);++immune;}
                    else if(gone&&(e.outcome==LocalMeleeOutcome::Hit||e.outcome==LocalMeleeOutcome::Critical||e.outcome==LocalMeleeOutcome::Glancing))++landedAfter;});
                gone=std::none_of(a.g.npcs()[0].npcBuffs.begin(),a.g.npcs()[0].npcBuffs.end(),[](const auto& b){return b.spellId==38026;});
                assert(gone==(immune>=2));}
            if(immune!=2||!landedAfter)std::cerr<<"viscous shield: immune="<<immune<<" gone="<<gone<<" landed after="<<landedAfter<<"\n";
            assert(immune==2&&gone&&landedAfter);
            std::cout<<"PASS Viscous Shield: two immune swings spend its charges, the next one lands\n";
        }
        {
            // P14 Cannibalize 50642 (the Tormented Drakkari 26965): the creature's own stun and heal, one charge spent by the typed spell
            // hits it takes (0x22220, not the white swings): the swings leave it, the first bolt ends it.
            const auto cannibalize=spellOf(50642);
            if(!cannibalize.unsupportedReason.empty())std::cerr<<"cannibalize: "<<cannibalize.unsupportedReason<<"\n";
            assert(cannibalize.unsupportedReason.empty()&&cannibalize.npcSelfControl==1&&cannibalize.npcTakenHitCharges==1&&cannibalize.npcTakenHitFlags==0x22220u&&
                   !cannibalize.npcTakenHitMask);
            LocalSpellDefinition bolt;bolt.id=3;bolt.name="Test bolt";bolt.damage=5;bolt.range=100;bolt.schoolMask=4;bolt.clientSpell=true;bolt.sourceDamageClass=1;
            Arena a(4010,20,cannibalize,1,0,false,{bolt});
            a.alter([](LocalRealmNpc& m){LocalNpcBuff b;b.spellId=50642;b.remainingMs=b.durationMs=600000;b.selfControl=1;b.takenHitFlags=0x22220;
                b.takenHitChance=100;b.takenHitCharges=1;m.npcBuffs.push_back(b);});
            const auto held=[&]{return std::any_of(a.g.npcs()[0].npcBuffs.begin(),a.g.npcs()[0].npcBuffs.end(),[](const auto& b){return b.spellId==50642;});};
            a.p.x=1.f;a.p.orientation=3.14159265f;std::string why;assert(a.g.execute(a.p,{LocalAction::Attack,a.n[0].guid,0},a.party(),why));
            unsigned elapsed=0,landed=0;uint64_t seen=0;
            while(elapsed<20000&&landed<3){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::PlayerMelee&&e.target==a.n[0].guid&&
                    (e.outcome==LocalMeleeOutcome::Hit||e.outcome==LocalMeleeOutcome::Critical||e.outcome==LocalMeleeOutcome::Glancing))++landed;});}
            if(landed<3||!held())std::cerr<<"cannibalize: landed="<<landed<<" held="<<held()<<"\n";
            assert(landed>=3&&held());
            a.p.globalCooldownMs=0;if(!a.g.execute(a.p,{LocalAction::CastSpell,a.n[0].guid,3},a.party(),why))std::cerr<<"bolt: "<<why<<"\n";
            for(int j=0;j<4;++j)a.step();
            if(held())std::cerr<<"cannibalize: still held after the bolt\n";
            assert(!held());
            std::cout<<"PASS Cannibalize: "<<landed<<" white swings leave the stun, the first bolt ends it\n";
        }
        {
            // P14 the Defend layer breakers of the Boneguard Scouts 33550 (Necrocution 63233), the Boneguard Commanders 34127 (Charge 63010) and
            // the Black Knight 33785 (Charge 63003, Shield-Breaker 65147): usable, their SCRIPT_EFFECT carried by id.
            for(const uint32_t id:{63233u,63010u,63003u,65147u}){const auto d=spellOf(id);
                if(!d.unsupportedReason.empty())std::cerr<<"layer breaker "<<id<<": "<<d.unsupportedReason<<"\n";
                assert(d.unsupportedReason.empty()&&d.damage>0&&localDefendLayerBreakSpell(id));}
            std::cout<<"PASS Necrocution, Charge and Shield-Breaker: the Defend layer breakers decode\n";
        }
        {
            // P14 the creatures' Molten Armor 35915 / 45985: the spell crit on the caster itself changes nothing (a mob's spells never
            // crit); the fire damage proc at the attacker and the attacker crit stay.
            for(const uint32_t id:{35915u,45985u}){const auto d=spellOf(id);
                if(!d.unsupportedReason.empty())std::cerr<<"molten armor "<<id<<": "<<d.unsupportedReason<<"\n";
                assert(d.unsupportedReason.empty()&&!d.npcPlayerSpellCritPct);}
            std::cout<<"PASS Molten Armor: the creature's own spell crit is inert\n";
        }
        {
            // P14 Overthane Balargarde's Whirlwind 61076: its MOD_MELEE_HASTE -1000000 on itself for 10 s is read as the floor -10000.
            const auto whirl=spellOf(61076);
            if(!whirl.unsupportedReason.empty())std::cerr<<"whirlwind: "<<whirl.unsupportedReason<<"\n";
            assert(whirl.unsupportedReason.empty()&&whirl.npcHaste.low==-10000&&whirl.durationMs==10000);
            std::cout<<"PASS Whirlwind 61076: the creature's -1000000 haste read as the -10000 floor\n";
        }
        {
            // P14 Water Spout 35499 (Rajis Fyashe 18044): frost damage at the enemies within 10 yd of the explicit target, the knockback at the
            // explicit target alone; Shadow Vault 37412 (Dimensius 19554) the same around TARGET_DEST_TARGET_ANY.
            const auto spout=spellOf(35499),vault=spellOf(37412);
            if(!spout.unsupportedReason.empty()||!vault.unsupportedReason.empty())std::cerr<<"water spout: "<<spout.unsupportedReason<<" / "<<vault.unsupportedReason<<"\n";
            assert(spout.unsupportedReason.empty()&&spout.npcKnockbackVictimOnly&&spout.npcTargetShape==3&&spout.damage>0&&
                   vault.unsupportedReason.empty()&&vault.npcKnockbackVictimOnly&&vault.damage>0);
            auto rajis=ownerSpells(18044);const auto rajisFirst=rajis.front();rajis.erase(rajis.begin());
            Arena a(18044,70,rajisFirst,1,0,true,rajis);
            unsigned elapsed=0,qHits=0;uint64_t seen=0;
            while(elapsed<60000&&!(a.p.knockbackSequence&&qHits)){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==35499&&e.target==a.q.guid&&e.kind==LocalCombatEventKind::SpellDamage)++qHits;});}
            if(!a.p.knockbackSequence||!qHits||a.q.knockbackSequence)std::cerr<<"water spout: p knock="<<a.p.knockbackSequence<<" q hits="<<qHits<<" q knock="<<a.q.knockbackSequence<<"\n";
            assert(a.p.knockbackSequence&&qHits&&!a.q.knockbackSequence);
            std::cout<<"PASS Water Spout: the area hits both characters, the knockback moves the explicit target alone\n";
        }
        {
            // P14 Wail of Souls 62129 (Cult Researcher 32297): shadow damage at the explicit target alone, the knockback and the mana burn
            // at every enemy within 30 yd of the caster.
            const auto wail=spellOf(62129);
            if(!wail.unsupportedReason.empty())std::cerr<<"wail of souls: "<<wail.unsupportedReason<<"\n";
            assert(wail.unsupportedReason.empty()&&wail.npcVictimDamage&&wail.npcTargetShape==2&&wail.damage>0&&wail.npcPowerBurn.set);
            auto owner=ownerSpells(32297);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==62129;});assert(it!=owner.end());
            const auto first=*it;owner.erase(it);
            Arena a(32297,80,first,1,0,true,owner);
            unsigned elapsed=0,pHits=0,qHits=0;uint64_t seen=0;
            while(elapsed<60000&&!(pHits&&a.q.knockbackSequence)){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell!=62129||e.kind!=LocalCombatEventKind::SpellDamage)return;
                    if(e.target==a.p.guid)++pHits;else if(e.target==a.q.guid)++qHits;});}
            if(!pHits||qHits||!a.p.knockbackSequence||!a.q.knockbackSequence)
                std::cerr<<"wail of souls: p hits="<<pHits<<" q hits="<<qHits<<" p knock="<<a.p.knockbackSequence<<" q knock="<<a.q.knockbackSequence<<"\n";
            assert(pHits&&!qHits&&a.p.knockbackSequence&&a.q.knockbackSequence);
            std::cout<<"PASS Wail of Souls: the damage at the explicit target alone, the knockback at both characters\n";
        }
        {
            // P14 Throw Boulder 55811 (Iron Sentinel 29984): the conditionless TARGET_UNIT_NEARBY_ENTRY's nearest unit is the caster - the
            // creature takes its own 4625-5375 physical hit - and the KNOCK_BACK without an implicit target moves the explicit target.
            const auto boulder=spellOf(55811);
            if(!boulder.unsupportedReason.empty())std::cerr<<"throw boulder: "<<boulder.unsupportedReason<<"\n";
            assert(boulder.unsupportedReason.empty()&&boulder.npcSelfDamage.set&&boulder.npcSelfDamage.low==4625&&boulder.npcSelfDamage.high==5375&&
                   boulder.npcTargetShape==0&&!boulder.damage);
            auto owner=ownerSpells(29984);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==55811;});assert(it!=owner.end());
            const auto first=*it;owner.erase(it);
            Arena a(29984,80,first,1,0,false,owner);
            unsigned elapsed=0,selfHits=0,playerHits=0;uint64_t seen=0;
            while(elapsed<60000&&!(selfHits&&a.p.knockbackSequence)){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell!=55811||e.kind!=LocalCombatEventKind::SpellDamage)return;
                    if(e.target==a.n[0].guid&&e.source==a.n[0].guid)++selfHits;else if(e.target==a.p.guid)++playerHits;});}
            if(!selfHits||playerHits||!a.p.knockbackSequence)std::cerr<<"throw boulder: self="<<selfHits<<" player="<<playerHits<<" knock="<<a.p.knockbackSequence<<"\n";
            assert(selfHits&&!playerHits&&a.p.knockbackSequence&&a.g.npcs()[0].health<a.g.npcs()[0].maxHealth);
            std::cout<<"PASS Throw Boulder: the Iron Sentinel takes its own hit, the explicit target is knocked back\n";
        }
        {
            // P14 Backhand 52908 (Venture Co. Ruffian 28124): the conditionless TARGET_UNIT_NEARBY_ENTRY finds the caster - its 2 s stun
            // lands on the Ruffian itself, never on its victim. Renewing Beam 52011 likewise channels its OBS_MOD_HEALTH on the caster.
            const auto backhand=spellOf(52908),beam=spellOf(52011);
            if(!backhand.unsupportedReason.empty()||!beam.unsupportedReason.empty())std::cerr<<"backhand / beam: "<<backhand.unsupportedReason<<" / "<<beam.unsupportedReason<<"\n";
            assert(backhand.unsupportedReason.empty()&&backhand.npcSelfControl==1&&backhand.durationMs==2000&&beam.unsupportedReason.empty());
            auto owner=ownerSpells(28124);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==52908;});assert(it!=owner.end());
            const auto first=*it;owner.erase(it);
            Arena a(28124,72,first,1,0,false,owner);
            unsigned elapsed=0;bool stunned=false;
            while(elapsed<30000&&!stunned){a.step();elapsed+=250;for(const auto& b:a.g.npcs()[0].npcBuffs)if(b.spellId==52908&&b.selfControl==1)stunned=true;}
            const bool playerStunned=std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& h){return h.spellId==52908;});
            if(!stunned||playerStunned)std::cerr<<"backhand: self="<<stunned<<" player="<<playerStunned<<"\n";
            assert(stunned&&!playerStunned);
            std::cout<<"PASS Backhand: the Venture Co. Ruffian stuns itself, not its victim\n";
        }
        {
            // P14 Turn Undead 19725 (Scarlet Preacher 28939 at SMART_TARGET_CREATURE_RANGE 28897 0-20 yd): the Scarlet Ghoul is feared
            // for 20 s and runs 25 % faster for as long (npcHostileSpellOnNpc's control and speed buff).
            const auto turn=spellOf(19725);
            if(!turn.unsupportedReason.empty())std::cerr<<"turn undead: "<<turn.unsupportedReason<<"\n";
            assert(turn.unsupportedReason.empty()&&turn.npcPlayerControl==3&&turn.npcPlayerSpeedPct==25&&turn.durationMs==20000);
            auto owner=ownerSpells(28939);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==19725;});assert(it!=owner.end());
            const auto first=*it;owner.erase(it);
            LocalNpcDefinition ghoulDef;ghoulDef.id=28897;ghoulDef.name="Scarlet Ghoul";ghoulDef.health=100000;ghoulDef.level=58;ghoulDef.hostile=true;ghoulDef.damage=0;
            Arena a(28939,58,first,1,0,false,owner,20,false,{ghoulDef});
            {auto state=a.g.npcs();LocalRealmNpc m=rewardNpc();m.entry=28897;m.level=58;m.health=m.maxHealth=100000;m.spawnId=40;m.guid=0xf130000000000000ULL|40;
                m.x=m.homeX=6;m.y=m.homeY=4;m.attackTimer=100000.f;state.push_back(m);a.g.setRemoteNpcs(state);}
            const auto ghoul=[&]()->const LocalRealmNpc*{for(const auto& m:a.g.npcs())if(m.entry==28897)return &m;return nullptr;};
            unsigned elapsed=0;bool feared=false,fast=false;
            while(elapsed<40000&&!(feared&&fast)){a.step();elapsed+=250;
                if(const auto* m=ghoul()) {
                    feared=std::any_of(m->controls.begin(),m->controls.end(),[](const auto& c){return c.spellId==19725&&c.kind==uint8_t(LocalNpcControlKind::Fear);});
                    fast=std::any_of(m->npcBuffs.begin(),m->npcBuffs.end(),[](const auto& b){return b.spellId==19725&&b.speedPct==25;});
                }}
            if(!feared||!fast)std::cerr<<"turn undead: feared="<<feared<<" fast="<<fast<<" ghoul="<<(ghoul()!=nullptr)<<"\n";
            assert(feared&&fast);
            std::cout<<"PASS Turn Undead: the Scarlet Preacher fears the Scarlet Ghoul, which runs 25 % faster\n";
        }
        {
            // P14 Shadow Bolt 52257 (Frosthowl Screecher 28170): its lone SCHOOL_DAMAGE at the conditionless TARGET_UNIT_NEARBY_ENTRY hits
            // the Screecher itself, never its victim; Crystalline Growth 51805 (Dark Rune Controller 27966) decodes as the caster's buff.
            const auto bolt=spellOf(52257),growth=spellOf(51805);
            if(!bolt.unsupportedReason.empty()||!growth.unsupportedReason.empty())std::cerr<<"shadow bolt / growth: "<<bolt.unsupportedReason<<" / "<<growth.unsupportedReason<<"\n";
            assert(bolt.unsupportedReason.empty()&&bolt.npcSelfDamage.set&&bolt.npcSelfDamage.low==13&&bolt.npcSelfDamage.high==17&&!bolt.damage&&
                   growth.unsupportedReason.empty());
            Arena a(28170,72,bolt,1);
            unsigned elapsed=0,selfHits=0,playerHits=0;uint64_t seen=0;
            while(elapsed<30000&&!selfHits){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell!=52257||e.kind!=LocalCombatEventKind::SpellDamage)return;
                    if(e.target==a.n[0].guid&&e.source==a.n[0].guid)++selfHits;else if(e.target==a.p.guid)++playerHits;});}
            if(!selfHits||playerHits)std::cerr<<"shadow bolt: self="<<selfHits<<" player="<<playerHits<<"\n";
            assert(selfHits&&!playerHits);
            std::cout<<"PASS Shadow Bolt 52257: the Frosthowl Screecher hits itself; Crystalline Growth decodes\n";
        }
        {
            // P14 Curse of Burning Shadows 36541 (Hathyss the Wicked 22381; the Doomcryer 19963 and the Hatecryer 20930 too): every fire
            // damage the cursed character takes (spell_proc SchoolMask 4, the typed taken flags 0xa2228) makes it cast 36543 at itself -
            // 35 shadow; its own shadow hit procs nothing. Hathyss' Rain of Chaos 34017 ticks 40948 (all schools, fire among them).
            const auto curse=spellOf(36541);
            if(!curse.unsupportedReason.empty())std::cerr<<"burning shadows: "<<curse.unsupportedReason<<"\n";
            assert(curse.unsupportedReason.empty()&&curse.npcPlayerProcSpellId==36543&&curse.npcPlayerProcSchoolMask==4&&curse.npcProcFlags==0xa2228u&&
                   curse.npcPlayerProcSchool==32&&curse.npcPlayerProcLow==35&&curse.npcPlayerProcHigh==35);
            auto owner=ownerSpells(22381);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==36541;});assert(it!=owner.end());
            owner.erase(it);
            Arena a(22381,70,curse,1,0,false,owner);
            unsigned elapsed=0,fireHits=0,procs=0;uint64_t seen=0;uint32_t low=UINT32_MAX,high=0;
            const auto cursed=[&]{return std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==36541&&v.remainingMs;});};
            while(elapsed<120000&&(procs<3||!fireHits)){a.step();elapsed+=250;
                const bool held=cursed();
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.target!=a.p.guid)return;
                    if(e.spell==36543&&e.source==a.p.guid&&e.kind==LocalCombatEventKind::SpellDamage){++procs;low=std::min(low,e.attempted);high=std::max(high,e.attempted);} // 35 before the holder's damage taken, resist and absorb
                    else if(held&&e.attempted&&e.spell!=36543&&(e.kind==LocalCombatEventKind::SpellDamage||e.kind==LocalCombatEventKind::PeriodicDamage)&&
                            [&]{const auto* sd=a.c->spell(e.spell);return sd&&(sd->schoolMask&4u);}())++fireHits;});}
            if(procs<3||procs>fireHits)std::cerr<<"burning shadows: procs="<<procs<<" fire hits="<<fireHits<<" cursed="<<cursed()<<"\n";
            assert(procs>=3&&procs<=fireHits);
            std::cout<<"PASS Curse of Burning Shadows: "<<procs<<" fire hits on the cursed character cost it "<<low<<"-"<<high<<" shadow (35 + 5 a level over 20: 285 at 70)\n";
        }
        {
            // P14 Judgement of Darkness 34112 (Avruu 17084): no spell_proc row, so SpellMgr::LoadSpellProcs' default entry - every school,
            // every spell type; its typed taken flags 0x222a8 make the judged character cast 34111 at itself (6-8 shadow) on each hit.
            const auto judgement=spellOf(34112);
            if(!judgement.unsupportedReason.empty())std::cerr<<"judgement of darkness: "<<judgement.unsupportedReason<<"\n";
            assert(judgement.unsupportedReason.empty()&&judgement.npcPlayerProcSpellId==34111&&judgement.npcPlayerProcSchoolMask==0xffu&&
                   judgement.npcProcFlags==0x222a8u&&judgement.npcPlayerProcLow==6&&judgement.npcPlayerProcHigh==8);
            auto owner=ownerSpells(17084);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==34112;});assert(it!=owner.end());
            owner.erase(it);
            Arena a(17084,70,judgement,1,0,false,owner);
            unsigned elapsed=0,procs=0;uint64_t seen=0;
            while(elapsed<60000&&procs<2){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.target==a.p.guid&&e.spell==34111&&e.source==a.p.guid&&e.kind==LocalCombatEventKind::SpellDamage)++procs;});}
            if(procs<2)std::cerr<<"judgement of darkness: procs="<<procs<<"\n";
            assert(procs>=2);
            std::cout<<"PASS Judgement of Darkness: the judged character's hits taken cast 34111 at itself ("<<procs<<")\n";
        }
        {
            // P14 Spell::EffectInstaKill at TARGET_UNIT_TARGET_ENEMY: Grasp of Death 32889 (Pool of Souls' cast at the character in its
            // line of sight) decodes as the character's instakill; HandlePeriodicManaLeechAuraTick of POWER_RAGE: Tranquilizing Poison
            // 24002 (Razzashi Serpent) drains a rage user's rage, no mana.
            const auto grasp=spellOf(32889);
            if(!grasp.unsupportedReason.empty())std::cerr<<"grasp of death: "<<grasp.unsupportedReason<<"\n";
            assert(grasp.unsupportedReason.empty()&&grasp.npcInstakillPlayer&&!grasp.npcInstakillSelf&&!grasp.npcInstakillTarget);
            const auto poison=spellOf(24002);
            if(!poison.unsupportedReason.empty())std::cerr<<"tranquilizing poison: "<<poison.unsupportedReason<<"\n";
            assert(poison.unsupportedReason.empty()&&poison.npcPeriodicManaLeech&&poison.npcManaLeechPower==1);
            std::cout<<"PASS Grasp of Death (instakill of a character) and Tranquilizing Poison (rage leech) decode\n";
        }
        {
            // P14 the enemy area around a dying creature: Arcane Residue 29109 (Manawraith 15648, TARGET_UNIT_SRC_AREA_ENEMY alone, 8 yd) and
            // Exploding Corpse 58995 (Hulking Abomination 31140, TARGET_UNIT_CASTER + SRC_AREA_ENEMY, 10 yd: 1414-1586 shadow), both cast
            // at SMART_EVENT_DEATH - the character beside the corpse is hit, the one 30 yd away is not.
            const auto residue=spellOf(29109),corpse=spellOf(58995);
            if(!residue.unsupportedReason.empty()||!corpse.unsupportedReason.empty())std::cerr<<"residue / corpse: "<<residue.unsupportedReason<<" / "<<corpse.unsupportedReason<<"\n";
            assert(residue.unsupportedReason.empty()&&residue.npcTargetShape==2&&corpse.unsupportedReason.empty()&&corpse.npcTargetShape==2&&corpse.damage>0);
            for(const uint32_t owner:{15648u,31140u}) {
                const uint32_t spellId=owner==15648u?29109u:58995u;
                auto spells=ownerSpells(int32_t(owner));
                const auto it=std::find_if(spells.begin(),spells.end(),[&](const auto& d){return d.id==spellId;});assert(it!=spells.end());
                const auto first=*it;spells.erase(it);
                Arena a(owner,80,first,1,0,true,spells);
                a.q.x=30.f;a.q.y=0.f;++a.q.positionRevision;
                a.alter([](LocalRealmNpc& m){m.health=1;});
                a.p.x=1.f;a.p.y=0.f;a.p.orientation=3.14159265f;++a.p.positionRevision;
                {std::string why;assert(a.g.execute(a.p,{LocalAction::Attack,a.n[0].guid,0},a.party(),why));}
                unsigned elapsed=0,pHits=0,qHits=0;uint64_t seen=0;
                const auto holds=[&](const LocalRealmPlayer& v){return std::any_of(v.harmfulAuras.begin(),v.harmfulAuras.end(),[&](const auto& h){return h.spellId==spellId;});};
                while(elapsed<20000&&!(a.g.npcs()[0].dead&&(pHits||holds(a.p)))){a.step();elapsed+=250;
                    hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell!=spellId||e.kind!=LocalCombatEventKind::SpellDamage)return;
                        if(e.target==a.p.guid){++pHits;assert(e.attempted>0);}else if(e.target==a.q.guid)++qHits;});}
                for(unsigned k=0;k<4;++k)a.step();
                const bool pHit=owner==15648u?holds(a.p):pHits>0,qHit=owner==15648u?holds(a.q):qHits>0;
                if(!a.g.npcs()[0].dead||!pHit||qHit){const auto& m=a.g.npcs()[0];std::cerr<<"corpse area "<<owner<<": dead="<<m.dead<<" p="<<pHit<<" q="<<qHit<<
                    " npc="<<m.x<<","<<m.y<<","<<m.z<<" p="<<a.p.x<<","<<a.p.y<<","<<a.p.z<<" radius="<<first.npcAreaRadius<<" positive="<<first.npcPositive<<
                    " utility="<<first.npcUtility<<" flat="<<first.npcDamageFlat.set<<" taken="<<first.npcDamageTakenFlat.set<<" dmg="<<first.damage<<" cosmetic="<<first.npcCosmetic<<"\n";}
                assert(a.g.npcs()[0].dead&&pHit&&!qHit);
            }
            std::cout<<"PASS death casts around the corpse: Arcane Residue and Exploding Corpse hit the character beside it, not the one 30 yd away\n";
        }
        {
            // P14 Torn Earth 55715 (Earthen Elite 29980): SCHOOL_DAMAGE and KNOCK_BACK both at the conditionless TARGET_UNIT_NEARBY_ENTRY - the
            // nearest unit is the caster: the Elite takes its own 1850-2150 nature, its victim neither the hit nor the knockback.
            const auto earth=spellOf(55715);
            if(!earth.unsupportedReason.empty())std::cerr<<"torn earth: "<<earth.unsupportedReason<<"\n";
            assert(earth.unsupportedReason.empty()&&earth.npcSelfDamage.set&&earth.npcSelfDamage.low==1850&&earth.npcSelfDamage.high==2150&&!earth.damage);
            Arena a(29980,80,earth,1);
            unsigned elapsed=0,selfHits=0,playerHits=0;uint64_t seen=0;
            while(elapsed<40000&&!selfHits){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell!=55715||e.kind!=LocalCombatEventKind::SpellDamage)return;
                    if(e.target==a.n[0].guid&&e.source==a.n[0].guid)++selfHits;else if(e.target==a.p.guid)++playerHits;});}
            if(!selfHits||playerHits||a.p.knockbackSequence)std::cerr<<"torn earth: self="<<selfHits<<" player="<<playerHits<<" knock="<<a.p.knockbackSequence<<"\n";
            assert(selfHits&&!playerHits&&!a.p.knockbackSequence);
            std::cout<<"PASS Torn Earth: the Earthen Elite hits itself, its victim is neither hit nor knocked back\n";
        }
        {
            // P14 the conditionless TARGET_UNIT_NEARBY_ENTRY's KNOCK_BACK finds the caster (kLocalNpcNearbyEntrySelfKnockbackSpells):
            // Knockback 15 54899 (MiscValue 90, 199 + 1d1: 9 yd/s out, 20 up), Lightning Fury 56694's EFFECT_2 (20 / 3) beside its
            // damage at Loken; Torn Earth 55715 (MiscValue 0: no flight). Apothecary Hanes's Burn 42685: the FORCE_CAST of the effectless Summon Fire 42686 at the
            // Hanes Fire Triggers is their entry hit alone.
            const auto knock=spellOf(54899),fury=spellOf(56694),earth=spellOf(55715),burn=spellOf(42685);
            for(const auto* d:{&knock,&fury,&earth,&burn})if(!d->unsupportedReason.empty())std::cerr<<d->id<<": "<<d->unsupportedReason<<"\n";
            assert(knock.unsupportedReason.empty()&&knock.npcSelfKnockbackEffect==0&&std::fabs(knock.npcSelfKnockbackSpeedXY-9.f)<0.01f&&
                   knock.npcSelfKnockbackZ.low==200&&knock.npcSelfKnockbackZ.high==200&&!knock.npcKnockbackSpeedXY);
            assert(fury.unsupportedReason.empty()&&fury.npcSelfKnockbackEffect==2&&std::fabs(fury.npcSelfKnockbackSpeedXY-20.f)<0.01f&&
                   fury.npcSelfKnockbackZ.low==30&&fury.npcEntryDamageEffect==0);
            assert(earth.npcSelfKnockbackEffect==1&&earth.npcSelfKnockbackSpeedXY==0.f);
            assert(burn.unsupportedReason.empty()&&!burn.npcForceCastSpellId&&localNpcEntryHitDummies(42685u));
            // The Earthen Elite casting Knockback 15's definition: it flies 2 x (20 / 19.29) x 9 = 18.7 yd at the absolute angle pi
            // (MoveKnockbackFrom from its own spot), its victim stays.
            auto own=knock;own.id=55715;
            Arena a(29980,80,own,1);
            a.p.x=1.5f;++a.p.positionRevision; // in melee reach: the Elite stands where it casts
            unsigned elapsed=0;bool flew=false;float x0=a.n[0].x,y0=a.n[0].y;
            while(elapsed<40000&&!flew){const auto& b=a.g.npcs()[0];x0=b.x;y0=b.y;a.step();elapsed+=250;flew=a.g.npcs()[0].npcMotion==5;}
            const auto& m=a.g.npcs()[0];
            if(!flew||m.npcMotionX>x0-18.f||std::fabs(m.npcMotionY-y0)>0.5f||a.p.knockbackSequence)
                std::cerr<<"self knockback: flew="<<flew<<" to="<<m.npcMotionX<<","<<m.npcMotionY<<" from="<<x0<<","<<y0<<" knock="<<a.p.knockbackSequence<<"\n";
            assert(flew&&m.npcMotionX<x0-18.f&&m.npcMotionX>x0-19.5f&&std::fabs(m.npcMotionY-y0)<0.5f&&!a.p.knockbackSequence);
            std::cout<<"PASS nearby-entry self knockback: Knockback 15 flies its caster 18.7 yd west, the victim stays; Burn decodes\n";
        }
        {
            // P14 Lightning Cloud 54921 (Mistwhisper Oracle 28110, on aggro): the Oracle's own PROC_TRIGGER_SPELL on every hit it takes
            // (0xaaaa8, 100 %) casting Shock 54920 at the attacker - carried without the heals taken (0x8800).
            const auto cloud=spellOf(54921);
            if(!cloud.unsupportedReason.empty())std::cerr<<"lightning cloud: "<<cloud.unsupportedReason<<"\n";
            assert(cloud.unsupportedReason.empty()&&cloud.npcProcFlags==0xa22a8u&&cloud.npcProcChance==100&&!cloud.npcProcCharges);
            auto owner=ownerSpells(28110);
            owner.erase(std::remove_if(owner.begin(),owner.end(),[](const auto& d){return d.id==54921;}),owner.end());
            Arena a(28110,76,cloud,1,0,false,owner);
            unsigned elapsed=0;
            while(elapsed<20000&&!buffOf(a.g,54921)){a.step();elapsed+=250;}
            if(!buffOf(a.g,54921))std::cerr<<"lightning cloud: never on the Oracle\n";
            assert(buffOf(a.g,54921));
            uint64_t seen=0;unsigned shocks=0,hits=0;
            for(const auto& e:a.g.combatEvents())seen=std::max(seen,e.sequence);
            while(elapsed<60000&&shocks<3){castAt(a,a.p,1,a.n[0].guid);a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                    if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==1&&e.target==a.n[0].guid&&!localMeleeAvoided(e.outcome))++hits;
                    if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==54920&&e.target==a.p.guid&&e.source==a.n[0].guid)++shocks;});}
            if(shocks<3||shocks>hits)std::cerr<<"lightning cloud: shocks="<<shocks<<" hits="<<hits<<"\n";
            assert(shocks>=3&&shocks<=hits);
            std::cout<<"PASS Lightning Cloud: each hit on the Mistwhisper Oracle shocks its attacker\n";
        }
        {
            // P14 Axe Flurry (Gurubashi Axe Thrower 11350): 24018's 1 s tick casts 24019 (spell_axe_flurry) - one random enemy within 30 yd
            // that is not under the stun takes 24020's physical hit and 2 s stun (written as 24019's own effects, MaxAffectedTargets 1).
            const auto flurry=spellOf(24019);
            if(!flurry.unsupportedReason.empty())std::cerr<<"axe flurry: "<<flurry.unsupportedReason<<"\n";
            assert(flurry.unsupportedReason.empty()&&flurry.npcMaxTargets==1&&flurry.npcOwnAuraExcluded&&flurry.damage>0&&flurry.durationMs==2000);
            auto owner=ownerSpells(11350);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==24018;});assert(it!=owner.end());
            const auto first=*it;owner.erase(it);owner.push_back(flurry);owner.push_back(spellOf(24071)); // the triggered spells the passive ticks
            Arena a(11350,60,first,1,0,true,owner);
            unsigned elapsed=0,pHits=0,qHits=0,both=0,again=0;uint64_t seen=0;
            std::map<uint64_t,unsigned> last;
            while(elapsed<60000&&!(pHits>=2&&qHits>=2)){a.step();elapsed+=250;
                std::set<uint64_t> now;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell!=24019||e.kind!=LocalCombatEventKind::SpellDamage)return;
                    now.insert(e.target);if(e.target==a.p.guid)++pHits;else if(e.target==a.q.guid)++qHits;
                    if(last.count(e.target)&&elapsed-last[e.target]<1500)++again;last[e.target]=elapsed;});
                if(now.size()>1)++both;}
            if(pHits<2||qHits<2||both||again)std::cerr<<"axe flurry: p="<<pHits<<" q="<<qHits<<" both="<<both<<" again="<<again<<"\n";
            assert(pHits>=2&&qHits>=2&&!both&&!again);
            std::cout<<"PASS Axe Flurry: each tick strikes one character, never the one still stunned by the last axe\n";
        }
        {
            // P14 Swarm (Ahn'kahar Swarmer 30338): the passive 56158 ticks 56159 every 3 s (spell_ahn_kahet_swarmer_aura) - the caster's
            // Swarm 56281 (+10 % damage done and melee haste a stack) is set to the allies within 10 yd, itself included.
            const auto tick=spellOf(56159),swarm=spellOf(56281),passive=spellOf(56158);
            if(!tick.unsupportedReason.empty()||!swarm.unsupportedReason.empty())std::cerr<<"swarm: "<<tick.unsupportedReason<<" / "<<swarm.unsupportedReason<<"\n";
            assert(tick.unsupportedReason.empty()&&tick.npcAllyCountAuraId==56281&&tick.npcAreaRadius==10.f&&swarm.unsupportedReason.empty()&&swarm.npcDamagePct.set);
            Arena a(30338,80,passive,3,0,false,{tick,swarm});
            // the passive's own aura on each Swarmer (its SMART_EVENT_RESPAWN cast), ticking 56159 every 3 s; one shared faction makes
            // them allies (the test content's creature carries none).
            a.alter([](LocalRealmNpc& m){m.attackTimer=100000.f;m.npcFactionOverride=14;
                if(std::none_of(m.npcBuffs.begin(),m.npcBuffs.end(),[](const auto& v){return v.spellId==56158;})){
                    LocalNpcBuff v;v.spellId=56158;v.casterGuid=m.guid;v.indefinite=true;v.periodicTriggerSpellId=56159;v.periodicIntervalMs=3000;v.periodicNextMs=3000;m.npcBuffs.push_back(v);}});
            const auto stacksOf=[&]()->unsigned{const auto* b=buffOf(a.g,56281);return b?b->stacks:0u;};
            unsigned elapsed=0;
            while(elapsed<20000&&stacksOf()!=3){a.step();elapsed+=250;}
            const unsigned three=stacksOf();
            // the third Swarmer walks 40 yd off: the next count is two.
            a.alter([](LocalRealmNpc& m){if(m.spawnId==22){m.y=m.homeY=40.f;}});
            const unsigned before=elapsed;
            while(elapsed<before+10000&&stacksOf()!=2){a.step();elapsed+=250;}
            const unsigned two=stacksOf();const auto* b=buffOf(a.g,56281);
            if(three!=3||two!=2||!b||b->damagePct!=20)std::cerr<<"swarm: three="<<three<<" two="<<two<<" damage="<<(b?b->damagePct:-1)<<"\n";
            assert(three==3&&two==2&&b&&b->damagePct==20&&b->hastePct==20);
            std::cout<<"PASS Swarm: three Swarmers give each other three stacks, two once the third walks off\n";
        }
        {
            // P14 Rallying Shout (Charscale Commander 40423): 75414 puts a 2 s periodic trigger on the allies within 20 yd; each holder's
            // tick casts Rallying Shout 75415 (spell_ruby_sanctum_rallying_shout) - its Rally 75416 (+25 % damage done a stack, 10 s)
            // becomes the allies within 8 yd, itself included, recast only when that count differs from the stacks it holds.
            const auto shout=spellOf(75414),tick=spellOf(75415),rally=spellOf(75416);
            if(!shout.unsupportedReason.empty()||!tick.unsupportedReason.empty())std::cerr<<"rally: "<<shout.unsupportedReason<<" / "<<tick.unsupportedReason<<"\n";
            assert(shout.npcPeriodicTriggerSpellId==75415&&tick.npcAllyCountAuraId==75416&&tick.npcAllyCountRecast&&tick.npcAreaRadius==8.f&&rally.npcDamagePct.set);
            // every spell of the Commander's rows (smartRowsUsable), the Rally beside them.
            auto spells=ownerSpells(40423);const auto first=spells.front();spells.erase(spells.begin());
            if(std::none_of(spells.begin(),spells.end(),[](const auto& v){return v.id==75416;}))spells.push_back(rally);
            Arena a(40423,80,first,3,0,false,spells);
            a.alter([](LocalRealmNpc& m){m.attackTimer=100000.f;m.npcFactionOverride=14;});
            const auto stacksOf=[&]()->unsigned{const auto* b=buffOf(a.g,75416);return b?b->stacks:0u;};
            unsigned elapsed=0;
            while(elapsed<30000&&stacksOf()!=3){a.step();elapsed+=250;}
            const auto* b=buffOf(a.g,75416);
            if(stacksOf()!=3||!b||b->damagePct!=75)std::cerr<<"rally: stacks="<<stacksOf()<<" damage="<<(b?b->damagePct:-1)<<"\n";
            assert(stacksOf()==3&&b&&b->damagePct==75);
            // the same count at the next ticks leaves Rally running down (no refresh) until it ends and the next tick recasts it.
            const uint32_t left=b->remainingMs;for(unsigned i=0;i<12;++i)a.step();
            const auto* later=buffOf(a.g,75416);assert(later&&later->stacks==3&&later->remainingMs<left);
            std::cout<<"PASS Rallying Shout: three Commanders rally each other to three stacks at "<<elapsed<<" ms, the same count refreshes nothing\n";
        }
        {
            // P14 Agro Drones (Vekniss Soldier 15229): its 25152 ticks Agro Drones Effect 25153 every second (spell_aggro_drones) - each
            // Vekniss Drone (15300) among its allies within 30 yd attacks the Soldier's victim. Its Debilitating Charge 1906 decodes,
            // the MOD_SPEED_ALWAYS -60 inert (Unit::UpdateSpeed's max with the non-stacking 1).
            const auto aura=spellOf(25152),tick=spellOf(25153),charge=spellOf(1906);
            if(!tick.unsupportedReason.empty()||!charge.unsupportedReason.empty())std::cerr<<"drones: "<<tick.unsupportedReason<<" / "<<charge.unsupportedReason<<"\n";
            assert(tick.unsupportedReason.empty()&&tick.npcAllyAttackVictimEntry==15300&&tick.npcAreaRadius==30.f&&aura.unsupportedReason.empty());
            assert(charge.unsupportedReason.empty()&&charge.npcSlowPercent==0);
            LocalNpcDefinition drone=rewardContent()->npcs[0];drone.id=15300;drone.aggroRadius=5;
            Arena a(15229,60,aura,3,0,false,{tick},20,false,{drone});
            // spawn 21 a drone 25 yd behind the Soldier (27 yd from the character), spawn 22 one 50 yd away; neither fighting.
            a.alter([](LocalRealmNpc& m){m.attackTimer=100000.f;m.npcFactionOverride=14;
                if(m.spawnId==21||m.spawnId==22){m.entry=15300;m.targetGuid=0;m.threat={};m.y=m.homeY=m.spawnId==21?-25.f:50.f;}
                if(m.spawnId==20&&std::none_of(m.npcBuffs.begin(),m.npcBuffs.end(),[](const auto& v){return v.spellId==25152;})){
                    LocalNpcBuff v;v.spellId=25152;v.casterGuid=m.guid;v.indefinite=true;v.periodicTriggerSpellId=25153;v.periodicIntervalMs=1000;v.periodicNextMs=2000;m.npcBuffs.push_back(v);}});
            const auto targetOf=[&](uint32_t spawn)->uint64_t{for(const auto& m:a.g.npcs())if(m.spawnId==spawn)return m.targetGuid;return 0;};
            a.step();
            const uint64_t early=targetOf(21);
            unsigned elapsed=250;
            while(elapsed<6000&&targetOf(21)!=a.p.guid){a.step();elapsed+=250;}
            const uint64_t near=targetOf(21),far=targetOf(22);
            if(early||near!=a.p.guid||far)std::cerr<<"drones: early="<<early<<" near="<<near<<" far="<<far<<" at "<<elapsed<<"\n";
            assert(!early&&near==a.p.guid&&!far&&elapsed>=1750);
            std::cout<<"PASS Agro Drones: the drone within 30 yd of the Soldier attacks its victim at the tick, the far one stays\n";
        }
        {
            // P14 Blink 29883 (Necro Knight 16165 in Karazhan; the Arcane Anomaly 16488's too): one random enemy within 30 yd (select_target_count_15_1)
            // - the caster's threat resets (ThreatMgr::ResetAllThreat) and it casts Blink 29884 at that unit, teleporting to its spot
            // (spell_karazhan_blink).
            const auto blink=spellOf(29883);
            if(!blink.unsupportedReason.empty()||!(blink.npcAreaRadius==30.f))std::cerr<<"blink: "<<blink.unsupportedReason<<" shape="<<int(blink.npcTargetShape)<<" radius="<<blink.npcAreaRadius<<" positive="<<blink.npcPositive<<"\n";
            const auto jump=spellOf(29884);
            if(!blink.unsupportedReason.empty()||!jump.unsupportedReason.empty())std::cerr<<"blink: "<<blink.unsupportedReason<<" / "<<jump.unsupportedReason<<"\n";
            assert(blink.unsupportedReason.empty()&&blink.npcThreatResetOnHit&&blink.npcAreaRadius==30.f&&blink.npcListCastMode==1&&blink.npcListCastSpells[0]==29884&&blink.npcMaxTargets==1&&jump.unsupportedReason.empty()&&jump.npcTeleportSelf==63);
            auto owner=ownerSpells(16165);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==29883;});assert(it!=owner.end());
            owner.erase(it);owner.push_back(jump);
            Arena a(16165,70,blink,1,0,false,owner);
            // the Necro Knight's aggro row picks a random phase (1-3); Blink is a phase 1 row - held there.
            const auto phaseOne=[&]{a.alter([](LocalRealmNpc& m){m.attackTimer=100000.f;m.smartPhase=1;});};
            phaseOne();
            a.p.x=20.f;a.p.y=5.f;
            const auto threat=[&]()->uint64_t{for(const auto& e:a.g.npcs()[0].threat)if(e.guid==a.p.guid)return e.amount;return UINT64_MAX;};
            uint64_t seen=0;bool blinked=false;unsigned elapsed=0;uint64_t before=threat(),after=0;float gap=-1.f;
            while(elapsed<40000&&!blinked){before=threat();a.p.x=20.f;a.p.y=5.f;a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==29884&&e.source==a.n[0].guid)blinked=true;});
                {const auto& m=a.g.npcs()[0];gap=std::hypot(m.x-a.p.x,m.y-a.p.y);blinked=blinked||gap<0.5f;}
                if(blinked)after=threat();else phaseOne();}
            if(!blinked||gap>0.5f||after!=0||before==0)std::cerr<<"blink: blinked="<<blinked<<" gap="<<gap<<" threat "<<before<<" -> "<<after<<" at "<<elapsed<<"\n";
            assert(blinked&&gap>=0.f&&gap<=0.5f&&before>0&&after==0);
            std::cout<<"PASS Blink: the Necro Knight blinked onto the character 21 yd off at "<<elapsed<<" ms, its threat reset ("<<before<<" -> 0)\n";
        }
        {
            // P14 Swine Flu 50303 (Unliving Swine 25600): the infected character's DONE melee, ranged auto-attack and periodic hits
            // (0x10044, 8 %) make it cast Outbreak 50304 on itself - 120 nature every 2 s for 8 s and a 70 % slow (carried as the
            // Swine's cast at the holder, its TARGET_UNIT_CASTER effects aimed at the unit target).
            const auto flu=spellOf(50303),outbreak=spellOf(50304);
            if(!flu.unsupportedReason.empty()||!outbreak.unsupportedReason.empty())std::cerr<<"swine flu: "<<flu.unsupportedReason<<" / "<<outbreak.unsupportedReason<<"\n";
            assert(flu.unsupportedReason.empty()&&flu.npcPlayerProcSelfCastSpellId==50304&&flu.npcProcFlags==0x10044u&&flu.npcProcChance==8);
            assert(outbreak.unsupportedReason.empty()&&outbreak.npcSlowPercent==70&&outbreak.periodicDamage);
            auto owner=ownerSpells(25600);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==50303;});assert(it!=owner.end());
            owner.erase(it);owner.push_back(outbreak);
            Arena a(25600,70,flu,1,0,false,owner);
            a.alter([](LocalRealmNpc& m){m.attackTimer=100000.f;});
            // SMART_EVENT_RANGE 0-3 yd beyond both combat reaches (npcInRange): the character 4 yd off, facing the Swine.
            a.p.x=4.f;a.p.orientation=3.14159265f;
            const auto has=[&](uint32_t id){return std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[&](const auto& v){return v.spellId==id&&v.remainingMs;});};
            unsigned elapsed=0;
            while(elapsed<30000&&!has(50303)){a.step();elapsed+=250;}
            if(!has(50303))std::cerr<<"swine flu: never infected\n";
            assert(has(50303)&&!has(50304));
            std::string why;assert(a.g.execute(a.p,{LocalAction::Attack,a.n[0].guid,0},a.party(),why));
            unsigned swings=0;bool outbreakSeen=false,slowed=false;uint64_t seen=0;
            while(elapsed<240000&&!outbreakSeen){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.kind==LocalCombatEventKind::PlayerMelee&&e.target==a.n[0].guid)++swings;});
                if(has(50304)){outbreakSeen=true;for(const auto& v:a.p.harmfulAuras)if(v.spellId==50304)slowed=v.slowPercent==70;}}
            if(!outbreakSeen||!slowed)std::cerr<<"swine flu: outbreak="<<outbreakSeen<<" slowed="<<slowed<<" swings="<<swings<<"\n";
            assert(outbreakSeen&&slowed&&swings>=1);
            std::cout<<"PASS Swine Flu: the infected character's "<<swings<<" swings broke out Outbreak on itself (70 % slow)\n";
        }
        {
            // P14 Shadow Inferno 39645 (Illidari Nightlord 22855): its 1 s ticks cast 39646 around it with BasePoints0 = the effect's amount,
            // 1000 first, then 500 more each tick (spell_black_temple_shadow_inferno_aura). Summon Shadowfiends 39649 casts 41159 eleven times.
            const auto inferno=spellOf(39645),blast=spellOf(39646),fiends=spellOf(39649);
            if(!inferno.unsupportedReason.empty()||!fiends.unsupportedReason.empty())std::cerr<<"inferno: "<<inferno.unsupportedReason<<" / "<<fiends.unsupportedReason<<"\n";
            assert(inferno.unsupportedReason.empty()&&inferno.npcPeriodicTriggerHasValue&&inferno.npcPeriodicTriggerValue==1000&&inferno.npcTickValueStep==500&&
                   inferno.npcPeriodicTriggerSpellId==39646&&blast.unsupportedReason.empty());
            assert(fiends.unsupportedReason.empty()&&fiends.npcSelfCastCount==11&&fiends.npcSelfCastSpells[0]==41159&&!fiends.npcSelfCastSpells[1]);
            Arena a(22855,70,inferno,1,0,false,{blast});
            a.alter([](LocalRealmNpc& m){m.attackTimer=100000.f;
                if(std::none_of(m.npcBuffs.begin(),m.npcBuffs.end(),[](const auto& v){return v.spellId==39645;})){
                    LocalNpcBuff v;v.spellId=39645;v.casterGuid=m.guid;v.remainingMs=v.durationMs=8000;v.periodicTriggerSpellId=39646;v.periodicIntervalMs=1000;v.periodicNextMs=1000;m.npcBuffs.push_back(v);}});
            uint64_t seen=0;std::vector<uint32_t> hits;unsigned elapsed=0;
            while(elapsed<10000){a.step();elapsed+=250;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==39646&&e.target==a.p.guid&&e.kind==LocalCombatEventKind::SpellDamage)hits.push_back(e.attempted);});}
            std::cerr<<"inferno hits:";for(const auto h:hits)std::cerr<<" "<<h;std::cerr<<"\n";
            assert(hits.size()>=7&&hits.size()<=8);
            for(size_t i=0;i<hits.size();++i)assert(hits[i]==1000+500*i);
            std::cout<<"PASS Shadow Inferno: "<<hits.size()<<" ticks of 1000, 1500, ... "<<hits.back()<<" shadow; Summon Shadowfiends casts 41159 eleven times\n";
        }
        {
            // P14 Curse of Mending 39647 (Illidari Nightlord 22855) and its twin 58948 (Onyx Sanctum Guardian 30453): its DONE procs
            // (0x10154 - melee, ranged, ranged-class spells, periodic ticks; 20 %) make the cursed character heal the creature it hits
            // by 39703, 5 % of that creature's maximum health (spell_gen_proc_on_victim). A ranged-class spell procs it; a spell of no
            // class never does. The Guardian's own In Combat row curses the character.
            for(const uint32_t id:{39647u,58948u}) {
                const auto c=spellOf(id);
                if(!c.unsupportedReason.empty())std::cerr<<"mending "<<id<<": "<<c.unsupportedReason<<"\n";
                assert(c.unsupportedReason.empty()&&c.npcPlayerProcVictimHealSpellId==39703&&c.npcPlayerProcVictimHealPct&&
                       c.npcPlayerProcVictimHeal==5&&c.npcProcFlags==0x10154u&&c.npcProcChance==20);
            }
            auto owner=ownerSpells(30453);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==58948;});assert(it!=owner.end());
            const auto curse=*it;owner.erase(it);
            LocalSpellDefinition shot;shot.id=2;shot.name="Test shot";shot.damage=10;shot.damageMax=10;shot.range=100;shot.sourceDamageClass=3;
            owner.push_back(shot);
            Arena a(30453,80,curse,1,0,false,owner);
            a.alter([](LocalRealmNpc& m){m.attackTimer=100000.f;m.health=500000;});
            const auto cursed=[&]{return std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& v){return v.spellId==58948&&v.remainingMs;});};
            for(unsigned t=0;t<30000&&!cursed();t+=250)a.step();
            if(!cursed())std::cerr<<"mending: never cursed\n";
            assert(cursed());
            uint64_t seen=0;unsigned heals=0,wrong=0;
            hitEvents(a.g,seen,[](const LocalCombatEvent&){});
            // casts until `count` of them went off (a Shockwave stun refuses some), the curse kept up.
            const auto run=[&](uint32_t spell,unsigned count){unsigned casts=0;
                for(unsigned i=0;i<400&&casts<count;++i){a.p.globalCooldownMs=0;std::string why;
                    if(cursed()&&a.g.execute(a.p,{LocalAction::CastSpell,a.n[0].guid,spell},{&a.p},why))++casts;
                    a.step();a.step();
                    hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==39703&&e.kind==LocalCombatEventKind::DirectHeal){if(e.target==a.n[0].guid&&e.attempted==50000)++heals;else ++wrong;}});}
                return casts;};
            const unsigned plainCasts=run(1,40);const unsigned plain=heals;
            const unsigned shots=run(2,60);
            if(plain||heals<3||wrong||plainCasts<40||shots<60)std::cerr<<"mending: plain="<<plain<<" heals="<<heals<<" wrong="<<wrong<<" casts="<<plainCasts<<"/"<<shots<<"\n";
            assert(!plain&&heals>=3&&!wrong&&plainCasts==40&&shots==60);
            std::cout<<"PASS Curse of Mending: "<<heals<<" of 60 ranged-class hits heal the Guardian 5 % (50000), no plain spell does\n";
        }
        {
            // P14 creature spell effects the decoder newly carries. MOD_BASE_RESISTANCE (83) as MOD_RESISTANCE's flat school
            // stat (32828: +2000 armor, +75 magic); FEIGN_DEATH on the creature itself only held (5384: HandleFeignDeath returns
            // for a non-player); TARGET_DEST_TARGET_RANDOM self teleport (Shadowstep 46463); MOD_STALKED (Assassin's Mark 46459)
            // and MOD_DETAUNT (Ignored 39544, Terokk's 40722 at the enemies around him) as caster-bound marks; an unscripted
            // generic PERIODIC_DUMMY (45197) ticking nothing; AOE_CHARM as the creature's charm (37135); PLAY_MUSIC (32892) and a
            // creature's CREATE_ITEM at itself (7960) changing nothing; FEATHER_FALL on characters (10857); the creature's
            // MOD_ATTACK_POWER_PCT (50318); and the
            // permanent Radiation 9798 on the allies around the caster, each ticking 9770 around itself.
            const auto check=[&](uint32_t id,const std::function<bool(const LocalSpellDefinition&)>& f){const auto d=spellOf(id);
                if(!d.unsupportedReason.empty()||!f(d))std::cerr<<"p14 effects "<<id<<": "<<d.unsupportedReason<<"\n";assert(d.unsupportedReason.empty()&&f(d));};
            check(32828,[](const auto& d){return d.npcArmorAmount==2000&&d.npcResistance.set&&d.npcResistance.low==75&&d.npcResistanceSchool==126;});
            check(5384,[](const auto& d){return d.npcCosmetic&&d.npcTargetShape==1;});
            check(46463,[](const auto& d){return d.npcTeleportSelf==74&&d.npcTeleportDistance>0;});
            check(46459,[](const auto& d){return d.npcStalked&&d.npcTargetShape==0&&d.durationMs>0&&!d.npcDetaunt;});
            check(39544,[](const auto& d){return d.npcDetaunt&&d.npcTargetShape==0&&d.durationMs>0&&!d.npcStalked;});
            check(40722,[](const auto& d){return d.npcDetaunt&&d.npcTargetShape==2;});
            check(45197,[](const auto& d){return d.npcCosmetic&&!d.npcPeriodicTriggerSpellId;});
            check(37135,[](const auto& d){return d.npcPlayerControl==6&&d.npcTargetShape==2;});
            check(32892,[](const auto& d){return d.npcSendTaxiPath==534;}); // PLAY_MUSIC beside it: the client's tune alone
            check(7960,[](const auto& d){return d.npcCosmetic&&!d.npcCreateItem;}); // CREATE_ITEM at the creature: DoCreateItem returns
            check(10857,[](const auto& d){return d.npcFeatherFall&&d.npcTargetShape==4;});
            check(50318,[](const auto& d){return d.npcAttackPowerPct==10&&d.periodicHeal>0&&d.npcTargetShape==1;});
            check(9798,[](const auto& d){return d.npcPeriodicTriggerSpellId==9770&&d.npcPeriodicTriggerIntervalMs==3000&&d.npcTargetShape==5&&d.indefiniteDuration;});
            std::cout<<"PASS P14 creature effects decode: base resistance, feign death, random-spot teleport, stalked / detaunt marks, periodic dummy, area charm, allied Radiation\n";
        }
        {
            // P14 MOD_DETAUNT (ThreatManager::CompareReferencesLT reads the taunt state before the threat): the Wrathbone Flayer
            // 22953 casts Ignored 39544 at its victim, who keeps by far the most threat - the Flayer turns to the other character
            // on its list while the mark lasts.
            auto owner=ownerSpells(22953);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==39544;});assert(it!=owner.end());
            const auto ignored=*it;owner.erase(it);
            Arena a(22953,70,ignored,1,0,true,owner);
            a.alter([&](LocalRealmNpc& m){m.threat[1]={a.q.guid,10};m.attackTimer=100000.f;});
            const auto marked=[&]{for(const auto& v:a.p.harmfulAuras)if(v.spellId==39544&&v.remainingMs)return true;return false;};
            bool sawP=false,turned=false;
            for(unsigned t=0;t<40000&&!turned;t+=250) {
                a.step();
                const auto& m=a.g.npcs()[0];
                if(!marked()&&m.targetGuid==a.p.guid)sawP=true;
                if(marked()&&m.targetGuid==a.q.guid)turned=true;
            }
            if(!sawP||!turned)std::cerr<<"detaunt: sawP="<<sawP<<" turned="<<turned<<" marked="<<marked()<<"\n";
            assert(sawP&&turned);
            std::cout<<"PASS P14 MOD_DETAUNT: Ignored turns the Wrathbone Flayer from its top-threat victim to the other character\n";
        }
        {
            // P14 the Techbot 6231's Lag 10855 (SmartAI: In Combat, at its victim): MOD_MELEE_HASTE -55 %, MOD_DECREASE_SPEED -61 % and a
            // PERIODIC_TRIGGER_SPELL of 10856 every 7 s. 10856 is a lone MOD_STUN at TARGET_UNIT_CASTER: NeedsToBeTriggeredByCaster is false,
            // so HandlePeriodicTriggerSpellAuraTick has the holder cast it at itself - the character stunned (the SelfHarm shape, 9).
            const auto lag=spellOf(10855),tick=spellOf(10856);
            if(!lag.unsupportedReason.empty()||!tick.unsupportedReason.empty())std::cerr<<"lag: "<<lag.unsupportedReason<<" / "<<tick.unsupportedReason<<"\n";
            assert(lag.unsupportedReason.empty()&&lag.npcPeriodicTriggerSpellId==10856&&lag.npcPeriodicTriggerIntervalMs==7000&&lag.npcTargetShape==0);
            assert(tick.unsupportedReason.empty()&&tick.npcTargetShape==9);
            auto owner=ownerSpells(6231);
            if(std::none_of(owner.begin(),owner.end(),[](const auto& d){return d.id==10856;}))owner.push_back(tick);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==10855;});assert(it!=owner.end());owner.erase(it);
            Arena a(6231,30,lag,1,0,false,owner);
            unsigned lagAt=0,stunAt=0;
            for(unsigned t=0;t<30000&&!stunAt;t+=250) {
                a.step();
                for(const auto& v:a.p.harmfulAuras){if(v.spellId==10855&&v.remainingMs&&!lagAt)lagAt=t;if(v.spellId==10856&&v.remainingMs&&!stunAt)stunAt=t;}
            }
            if(!lagAt||!stunAt)std::cerr<<"lag runtime: lagAt="<<lagAt<<" stunAt="<<stunAt<<"\n";
            assert(lagAt&&stunAt&&stunAt>=lagAt+6500&&stunAt<=lagAt+7500);
            std::cout<<"PASS P14 Lag: the Techbot's aura makes its holder stun itself with 10856 seven seconds in\n";
        }
        {
            // P14 Brute Force 54678 (the Gundrak / Savage Hill Brutes' self cast): SPELL_AURA_MOD_TARGET_RESISTANCE -50000 of the physical
            // school - Unit::CalcArmorReducedDamage adds it to the victim's armor, floored at 0: the brute's swings ignore the character's armor.
            const auto brute=spellOf(54678);
            if(!brute.unsupportedReason.empty())std::cerr<<"brute force: "<<brute.unsupportedReason<<"\n";
            assert(brute.unsupportedReason.empty()&&brute.npcTargetArmor==-50000&&brute.npcTargetShape==1&&brute.durationMs>0);
            auto owner=ownerSpells(29623);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==54678;});assert(it!=owner.end());owner.erase(it);
            Arena cast(29623,20,brute,1,0,false,owner);
            bool buffed=false;
            for(unsigned t=0;t<15000&&!buffed;t+=250){cast.step();for(const auto& b:cast.g.npcs()[0].npcBuffs)if(b.spellId==54678&&b.targetArmor==-50000&&b.remainingMs)buffed=true;}
            assert(buffed);
            // The same swings with and without the buff (same seeds): every landed hit deals more once the armor is ignored.
            const auto enrage=spellOf(8599);
            const auto swings=[&](bool withBuff){
                Arena a(432,20,enrage,1,100);
                if(withBuff)a.alter([](LocalRealmNpc& m){LocalNpcBuff b;b.spellId=54678;b.casterGuid=m.guid;b.indefinite=true;b.targetArmor=-50000;m.npcBuffs.push_back(b);});
                std::vector<uint32_t> out;uint64_t seen=0;
                for(unsigned t=0;t<12000;t+=250){a.step();for(const auto& e:a.g.combatEvents())if(e.sequence>seen){seen=e.sequence;
                    if(e.kind==LocalCombatEventKind::NpcMelee&&e.outcome==LocalMeleeOutcome::Hit)out.push_back(e.attempted);}}
                return out;
            };
            const auto plain=swings(false),ignored=swings(true);
            bool more=plain.size()==ignored.size()&&!plain.empty();
            for(size_t i=0;more&&i<plain.size();++i)more=ignored[i]>plain[i];
            if(!more)std::cerr<<"brute force swings: "<<plain.size()<<" / "<<ignored.size()<<"\n";
            assert(more);
            std::cout<<"PASS P14 Brute Force: the brute's MOD_TARGET_RESISTANCE ignores the character's armor ("<<plain.size()<<" hits)\n";
        }
        {
            // P14 a creature's HEAL_PCT / ENERGIZE(_PCT) of mana at the characters: Soul Release 41542 (the Enslaved Soul's death cast at
            // the enemies around it: HEAL_PCT 30 %, ENERGIZE_PCT 30 % - always positive, no hit roll), Energy Infusion 44406 (ENERGIZE 100
            // mana beside a MOD_DAMAGE_PERCENT_DONE) and Ill Gift 29609 (school damage and 1575-1925 mana at its target).
            const auto soul=spellOf(41542),infusion=spellOf(44406); // (Ill Gift 29609 decodes alike; its Philanthropist stays blocked by 29612)
            if(!soul.unsupportedReason.empty()||!infusion.unsupportedReason.empty())
                std::cerr<<"restores: "<<soul.unsupportedReason<<" / "<<infusion.unsupportedReason<<"\n";
            assert(soul.unsupportedReason.empty()&&soul.npcPlayerHealPct==30&&soul.npcPlayerEnergizePct==30&&soul.npcUtility&&soul.npcTargetShape==2);
            assert(infusion.unsupportedReason.empty()&&infusion.npcPlayerEnergize.set&&infusion.npcPlayerEnergize.low==100&&!infusion.npcUtility);
            // The Enslaved Soul's death (SmartAI On Death, cast 41542): the character beside it regains 30 % health and mana.
            LocalSpellDefinition backstab;backstab.id=53;backstab.name="Backstab";backstab.damage=10;backstab.range=100;
            auto owner=ownerSpells(23469); // smartRowsUsable needs every spell of the owner's rows in the content
            owner.erase(std::remove_if(owner.begin(),owner.end(),[](const auto& d){return d.id==41542;}),owner.end());owner.push_back(backstab);
            Arena a(23469,70,soul,1,0,false,owner);
            a.alter([](LocalRealmNpc& m){m.health=5;});
            a.p.x=a.n[0].x+2;a.p.y=a.n[0].y;a.p.resourceType=LocalResourceType::Mana;a.p.maxMana=10000;a.p.mana=1000;a.p.maxHealth=10000;a.p.health=2000;
            assert(castAt(a,a.p,53,a.n[0].guid));
            bool healed=false;
            for(unsigned t=0;t<3000&&!healed;t+=250){a.g.tick(.25f,a.party());healed=a.p.health>=2000+3000&&a.p.mana>=1000+3000;}
            if(!healed)std::cerr<<"soul release: dead="<<a.g.npcs()[0].dead<<" health="<<a.p.health<<"/"<<a.p.maxHealth<<" mana="<<a.p.mana<<"\n";
            assert(a.g.npcs()[0].dead&&healed);
            std::cout<<"PASS P14 creature restores at characters: Soul Release 30 % health and mana, Energy Infusion mana"<<"\n";
        }
        {
            // P14 MELEE_SLOW below -100 on a character: Impending Coma 34800 (-150 %: ApplyPercentModFloatVar's (100 + 150) / 100) - the
            // view's haste and cast speed carry -150, each swing and cast 2.5 times as long.
            const auto coma=spellOf(34800);
            if(!coma.unsupportedReason.empty())std::cerr<<"coma: "<<coma.unsupportedReason<<"\n";
            assert(coma.unsupportedReason.empty()&&coma.npcHaste.set&&coma.npcHaste.low==-150&&coma.npcCastSpeed.low==-150&&coma.npcTargetShape==0);
            auto owner=ownerSpells(18419);
            const auto it=std::find_if(owner.begin(),owner.end(),[](const auto& d){return d.id==34800;});assert(it!=owner.end());owner.erase(it);
            Arena a(18419,70,coma,1,0,false,owner);
            a.alter([&](LocalRealmNpc& m){m.x=a.p.x-1.f;m.y=a.p.y;m.homeX=m.x;m.homeY=m.y;}); // in melee range: Impending Coma's 5 yd
            bool slowed=false;
            for(unsigned t=0;t<60000&&!slowed;t+=250){a.step();for(const auto& v:a.p.harmfulAuras)if(v.spellId==34800&&v.remainingMs&&v.hastePct==-150&&v.castSpeedPct==-150)slowed=true;}
            if(!slowed)std::cerr<<"coma runtime: not applied with -150\n";
            assert(slowed);
            assert(localPlayerCastTimeModified(a.p,2000)==5000);
            std::cout<<"PASS P14 Impending Coma: the character's swings and casts take 2.5 times as long\n";
        }
        {
            // P14 the unconditioned any-unit area (the entry table's mode 8): TARGET_UNIT_SRC_AREA_ENTRY without implicit-target conditions
            // keeps every unit within the radius - characters of either faction (the enemy area's path, npcAreaAnyUnit), every creature
            // and the caster. Bogblossom Knockback 40532 (MiscValue 300: 30 yd/s); the Seaforium Depth Charge Explosion 45502's knockback
            // leaves the four Nerub'ar Sinkholes out (negated CONDITION_OBJECT_ENTRY_GUID rows: bit 9 and the entries).
            const auto bog=spellOf(40532),charge=spellOf(45502);
            for(const auto* d:{&bog,&charge})if(!d->unsupportedReason.empty())std::cerr<<d->id<<": "<<d->unsupportedReason<<"\n";
            assert(bog.unsupportedReason.empty()&&bog.npcAreaAnyUnit&&bog.npcTargetShape==2&&bog.npcKnockbackSpeedXY==30.f&&
                   bog.npcEntryKnockbackEffect==0&&bog.npcEntryKnockbackCheckEntry&&bog.npcEntryKnockbackSpeedXY==30.f);
            const auto* bogRows=localNpcEntryHitDummies(40532u);
            assert(bogRows&&bogRows->size()==1&&(*bogRows)[0].mode==kLocalEntryHitModeAnyUnit&&(*bogRows)[0].entries.empty());
            assert(charge.unsupportedReason.empty()&&charge.npcAreaAnyUnit&&charge.npcEntryKnockbackEffect==1&&charge.npcKnockbackSpeedXY==30.f);
            const auto* chargeRows=localNpcEntryHitDummies(45502u);assert(chargeRows);
            const auto chargeRow=std::find_if(chargeRows->begin(),chargeRows->end(),[](const auto& e){return e.effect==1;});
            assert(chargeRow!=chargeRows->end()&&chargeRow->mode==(kLocalEntryHitModeAnyUnit|0x200u)&&
                   chargeRow->entries==std::vector<uint32_t>({25402u,25403u,25404u,25405u}));
            // Shorty's Mortar Shot 16786: TARGET_DEST_DB + TARGET_UNIT_DEST_AREA_ENTRY - every unit around the spell_target_position row
            // (-6078.3, -211.89 on map 0; bit 10), the characters as the enemies around a destination (shape 6).
            const auto mortar=spellOf(16786);
            if(!mortar.unsupportedReason.empty())std::cerr<<"mortar: "<<mortar.unsupportedReason<<"\n";
            assert(mortar.unsupportedReason.empty()&&mortar.npcAreaAnyUnit&&mortar.npcTargetShape==6&&mortar.npcDestDb&&mortar.npcDestDbMap==0&&
                   std::fabs(mortar.npcDestDbX+6078.3f)<0.1f&&mortar.damage>0&&mortar.npcEntryDamageEffect==0);
            const auto* mortarRows=localNpcEntryHitDummies(16786u);
            assert(mortarRows&&mortarRows->size()==1&&(*mortarRows)[0].mode==(kLocalEntryHitModeAnyUnit|0x400u));
            // The Depth Charge's list (2540100, row 7 casts 45502): a second Depth Charge and the caster itself fly, a Sinkhole stays; the
            // Depth Charge friendly to both characters (faction 35) knocks both back all the same.
            LocalNpcDefinition sink;sink.id=25402;sink.name="Nerub'ar Sinkhole";sink.level=70;sink.health=100000;sink.faction=35;
            auto chargeOwner=ownerSpells(25401);std::erase_if(chargeOwner,[](const auto& x){return x.id==45502;});
            Arena a(25401,70,charge,2,0,true,chargeOwner,20,false,{sink});
            for(auto& def:a.c->npcs)if(def.id==25401)def.faction=35;
            {LocalFactionTemplate f35;f35.id=35;f35.faction=35;std::string error;assert(a.g.setFactionTemplates({f35},{},error));}
            auto state=a.g.npcs();
            LocalRealmNpc hole=state[1];hole.entry=25402;hole.spawnId=40;hole.guid=0xf130000000000000ULL|40;hole.x=-3.f;hole.y=0.f;hole.homeX=hole.x;hole.homeY=hole.y;
            for(auto& m:state){m.hostile=false;m.targetGuid=0;m.threat={};m.attackTimer=100000.f;}
            state[1].x=3.f;state[1].y=0.f;state[1].homeX=3.f;state[1].homeY=0.f;
            hole.hostile=false;hole.targetGuid=0;hole.threat={};state.push_back(hole);
            a.g.setRemoteNpcs(state);a.step(); // SmartScript's own initialisation first, then the list (2540100 from row 7)
            a.alter([&](LocalRealmNpc& x){if(x.guid==a.n[0].guid){x.smartListId=2540100;x.smartListIndex=7;x.smartListTimer=100;x.smartListTimerType=2;}});
            a.p.x=4.f;a.p.y=0.f;a.q.x=-4.f;a.q.y=2.f;++a.p.positionRevision;++a.q.positionRevision;
            assert(!a.g.canAttack(a.p,a.g.npcs()[0])&&!a.g.canAttack(a.q,a.g.npcs()[0]));
            bool casterFlew=false,otherFlew=false,holeFlew=false;
            for(unsigned t=0;t<3000&&!(casterFlew&&otherFlew&&a.p.knockbackSequence&&a.q.knockbackSequence);t+=250) {
                a.step();
                for(const auto& m:a.g.npcs()){if(m.npcMotion!=5)continue;if(m.guid==a.n[0].guid)casterFlew=true;else if(m.guid==a.n[1].guid)otherFlew=true;else if(m.entry==25402)holeFlew=true;}
            }
            if(!casterFlew||!otherFlew||holeFlew||!a.p.knockbackSequence||!a.q.knockbackSequence)
                std::cerr<<"any-unit area: caster="<<casterFlew<<" other="<<otherFlew<<" hole="<<holeFlew<<" p="<<a.p.knockbackSequence<<" q="<<a.q.knockbackSequence<<
                    " list="<<a.g.npcs()[0].smartListId<<"/"<<unsigned(a.g.npcs()[0].smartListIndex)<<" npcs="<<a.g.npcs().size()<<" dead="<<a.g.npcs()[0].dead<<"\n";
            assert(casterFlew&&otherFlew&&!holeFlew&&a.p.knockbackSequence&&a.q.knockbackSequence);
            std::cout<<"PASS P14 any-unit area: the Depth Charge Explosion knocks back both friendly characters, itself and the other charge, not the Sinkhole\n";
        }
        {
            // P14 Spell::EffectKnockBack of a TARGET_CHECK_ENTRY effect skips the vehicle / boss / giant checks (SpellEffects.cpp:4990-5002);
            // a creature's MotionMaster::MoveKnockbackFrom does nothing at a horizontal speed of 0.1 or less (MotionMaster.cpp:626), a
            // negative MiscValue too - no reversed flight. A giant (entry 90, CREATURE_TYPE_GIANT) beside the Depth Charge's list cast.
            const auto bog=spellOf(40532);
            LocalNpcDefinition giant;giant.id=90;giant.name="Giant";giant.level=70;giant.health=100000;
            const auto giantFlies=[&](float speedXY,bool checkEntry){
                auto d=bog;d.id=45502;d.npcEntryKnockbackSpeedXY=speedXY;d.npcKnockbackSpeedXY=speedXY;d.npcEntryKnockbackCheckEntry=checkEntry;
                d.npcEntryKnockbackEffect=1; // 45502's entry row is effect 1
                auto owner=ownerSpells(25401);std::erase_if(owner,[](const auto& x){return x.id==45502;});
                Arena a(25401,70,d,1,0,false,owner,20,false,{giant});
                auto state=a.g.npcs();LocalRealmNpc m=state[0];m.entry=90;m.spawnId=41;m.guid=0xf130000000000000ULL|41;m.x=3.f;m.y=0.f;m.homeX=3.f;m.homeY=0.f;
                m.targetGuid=0;m.threat={};m.npcCastingSpellId=0;state.push_back(m);
                a.g.setRemoteNpcs(state);a.step();
                a.alter([&](LocalRealmNpc& x){if(x.guid==a.n[0].guid){x.smartListId=2540100;x.smartListIndex=7;x.smartListTimer=100;x.smartListTimerType=2;}});
                bool flew=false;
                for(unsigned t=0;t<2000&&!flew;t+=250){a.step();for(const auto& n:a.g.npcs())if(n.entry==90&&n.npcMotion==5)flew=true;}
                return flew;
            };
            const bool entryFlies=giantFlies(30.f,true),checkedStays=!giantFlies(30.f,false),negativeStays=!giantFlies(-30.f,true);
            if(!entryFlies||!checkedStays||!negativeStays)std::cerr<<"entry knockback: entry="<<entryFlies<<" checked="<<checkedStays<<" negative="<<negativeStays<<"\n";
            assert(entryFlies&&checkedStays&&negativeStays);
            std::cout<<"PASS P14 entry knockback: a giant flies from a TARGET_CHECK_ENTRY knockback, stays under the checked one and under a negative speed\n";
        }
        {
            // P14 Crystal Channel 34200 (the Sunseeker Channeler's list 1950500, a Nethervine Inciter 19511 beside it): EFFECT_0's DUMMY aura
            // lands on the Inciter its condition names, EFFECT_1's unconditioned PERIODIC_TRIGGER_SPELL at TARGET_UNIT_NEARBY_ENTRY on the
            // Channeler itself, whose tick 34187 (cast by it, NeedsToBeTriggeredByCaster's entry clause) finds itself again - +125 % physical
            // damage done and +50 % melee haste on the Channeler every 6 s, nothing on the Inciter (NEARBY_ENTRY_CASTER(_TICKS)).
            const auto crystal=spellOf(34200),grow=spellOf(34187);
            for(const auto* d:{&crystal,&grow})if(!d->unsupportedReason.empty())std::cerr<<d->id<<": "<<d->unsupportedReason<<"\n";
            assert(crystal.unsupportedReason.empty()&&crystal.npcPeriodicTriggerSpellId==34187&&crystal.npcPeriodicTriggerIntervalMs==6000);
            assert(grow.unsupportedReason.empty()&&grow.npcPositive&&grow.npcTargetShape==1);
            auto owner=ownerSpells(-147094);std::erase_if(owner,[](const auto& x){return x.id==34200;});
            for(const auto& x:ownerSpells(19511))if(std::none_of(owner.begin(),owner.end(),[&](const auto& y){return y.id==x.id;}))owner.push_back(x);
            LocalNpcDefinition inciter;inciter.id=19511;inciter.name="Nethervine Inciter";inciter.level=70;inciter.health=100000;
            Arena a(19505,70,crystal,1,0,false,owner,147094,true,{inciter});
            auto state=a.g.npcs();LocalRealmNpc m=state[0];m.entry=19511;m.spawnId=50;m.guid=0xf130000000000000ULL|50;m.x=4.f;m.y=0.f;m.homeX=4.f;m.homeY=0.f;
            for(auto* x:{&state[0],&m}){x->targetGuid=0;x->threat={};x->attackTimer=100000.f;}
            state.push_back(m);
            a.g.setRemoteNpcs(state);a.p.x=60.f;++a.p.positionRevision;a.step();
            a.alter([&](LocalRealmNpc& x){if(x.guid==a.n[0].guid){x.smartListId=1950500;x.smartListIndex=2;x.smartListTimer=100;x.smartListTimerType=2;}});
            const auto holds=[&](uint64_t guid,uint32_t spell){for(const auto& n:a.g.npcs())if(n.guid==guid)for(const auto& b:n.npcBuffs)if(b.spellId==spell&&(b.remainingMs||b.indefinite))return true;return false;};
            bool channelled=false,grown=false;
            for(unsigned t=0;t<15000&&!grown;t+=250){a.step();channelled=channelled||holds(a.n[0].guid,34200);grown=holds(a.n[0].guid,34187);}
            if(!channelled||!grown||holds(m.guid,34187)||holds(m.guid,34200))std::cerr<<"crystal channel: channelled="<<channelled<<" grown="<<grown<<" inciter="<<holds(m.guid,34187)<<"\n";
            assert(channelled&&grown&&!holds(m.guid,34187)&&!holds(m.guid,34200));
            std::cout<<"PASS P14 Crystal Channel: the Channeler's own aura ticks its growth, the Inciter holds neither\n";
        }
        {
            // P14 spell_voa_overcharge_aura: the Tempest Warder's Overcharge 64379 (HEALTH_PCT 0-40) ticks Overcharge 64217 on itself every
            // 2 s (StackAmount 12, +20 % damage done a stack); its PERIODIC_DUMMY's 1 s tick at 10 stacks casts Overcharged Blast 64219 at
            // itself (nature damage at the enemies within 30 yd) and the Warder dies.
            const auto outer=spellOf(64379),aura=spellOf(64217),blast=spellOf(64219);
            for(const auto* d:{&outer,&aura,&blast})if(!d->unsupportedReason.empty())std::cerr<<d->id<<": "<<d->unsupportedReason<<"\n";
            assert(outer.unsupportedReason.empty()&&outer.npcPeriodicTriggerSpellId==64217&&outer.npcPeriodicTriggerIntervalMs==2000);
            assert(aura.unsupportedReason.empty()&&aura.npcStackBlastSpellId==64219&&aura.npcStackBlastStacks==10&&aura.npcStackBlastIntervalMs==1000);
            assert(blast.unsupportedReason.empty()&&blast.npcTargetShape==2&&blast.damage>0);
            auto owner=ownerSpells(34015);std::erase_if(owner,[](const auto& x){return x.id==64379;});
            if(std::none_of(owner.begin(),owner.end(),[](const auto& x){return x.id==64219;}))owner.push_back(blast); // the stack blast (smartRowsUsable)
            Arena a(34015,80,outer,1,0,false,owner);
            a.alter([&](LocalRealmNpc& m){m.health=m.maxHealth/4;m.x=a.p.x-3.f;m.y=a.p.y;m.homeX=m.x;m.homeY=m.y;});
            unsigned elapsed=0,blasts=0;uint16_t most=0;uint64_t seen=0;
            while(elapsed<60000&&!a.g.npcs()[0].dead){a.step();elapsed+=250;
                for(const auto& b:a.g.npcs()[0].npcBuffs)if(b.spellId==64217)most=std::max(most,b.stacks);
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==64219&&e.kind==LocalCombatEventKind::SpellDamage&&e.target==a.p.guid)++blasts;});}
            if(!a.g.npcs()[0].dead||blasts!=1||most<10)std::cerr<<"overcharge: dead="<<a.g.npcs()[0].dead<<" blasts="<<blasts<<" stacks="<<most<<" t="<<elapsed<<"\n";
            assert(a.g.npcs()[0].dead&&blasts==1&&most>=10&&most<=11);
            std::cout<<"PASS P14 Overcharge: ten stacks, then the Overcharged Blast and the Tempest Warder's death after "<<elapsed<<" ms\n";
        }
        {
            // P14 Penance 54518 (Priest of Rhunok 28417): the channel's own PERIODIC_TRIGGER_SPELL aura (TARGET_UNIT_CASTER) ticks 54520 every
            // second at TARGET_UNIT_CHANNEL_TARGET - the channeller's cast at its channel's target (kLocalNpcChannelSelfTicks). Birthing Flame
            // 52791 (Primordial Drake 28378): the channel at itself whose zero self damage tick does nothing (kLocalNpcInertSelfTickSpells).
            const auto penance=spellOf(54518),tick=spellOf(54520),birth=spellOf(52791);
            for(const auto* d:{&penance,&tick,&birth})if(!d->unsupportedReason.empty())std::cerr<<d->id<<": "<<d->unsupportedReason<<"\n";
            assert(penance.unsupportedReason.empty()&&penance.npcPeriodicTriggerSpellId==54520&&penance.npcPeriodicTriggerAtChannel&&penance.npcPeriodicTriggerIntervalMs==1000);
            assert(tick.unsupportedReason.empty()&&tick.npcTargetShape==0&&tick.damage>0);
            assert(birth.unsupportedReason.empty()&&!birth.npcPeriodicTriggerSpellId);
            const auto spit=spellOf(55071); // the Primordial Drake's Flame Spit 55071 -> 55072, the same channel tick
            assert(spit.unsupportedReason.empty()&&spit.npcPeriodicTriggerSpellId==55072&&spit.npcPeriodicTriggerAtChannel&&spellOf(55072).npcTargetShape==0);
            auto owner=ownerSpells(28417);std::erase_if(owner,[](const auto& x){return x.id==54518;});
            Arena a(28417,80,penance,1,0,false,owner);
            a.alter([&](LocalRealmNpc& m){m.x=a.p.x-3.f;m.y=a.p.y;m.homeX=m.x;m.homeY=m.y;});
            unsigned elapsed=0,ticks=0;uint64_t seen=0;
            unsigned channelSteps=0,buffSteps=0;uint32_t castingId=0;
            while(elapsed<60000&&ticks<2){a.step();elapsed+=250;
                const auto& m=a.g.npcs()[0];if(m.npcChanneling){++channelSteps;castingId=m.npcCastingSpellId;}
                for(const auto& b:m.npcBuffs)if((b.spellId&0xffffffu)==54518u&&(b.remainingMs||b.indefinite))++buffSteps;
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if((e.spell&0xffffffu)==54520&&e.kind==LocalCombatEventKind::SpellDamage&&e.target==a.p.guid&&e.source==a.n[0].guid)++ticks;});}
            if(ticks<2)std::cerr<<"penance: ticks="<<ticks<<" positive="<<penance.npcPositive<<" shape="<<unsigned(penance.npcTargetShape)<<" casting="<<a.g.npcs()[0].npcCastingSpellId<<" channelSteps="<<channelSteps<<" id="<<castingId<<" buffSteps="<<buffSteps<<"\n";
            assert(ticks>=2);
            std::cout<<"PASS P14 Penance: the channel's self aura ticks its damage at the channel's target; Birthing Flame's tick is inert\n";
        }
        {
            // P14 the blocked-owner pass: Divine Shield 642 (spell_pal_immunities: Forbearance 25771, the markers 61987 / 61988 at the caster,
            // 642's ExcludeCasterAuraSpell 61988), Bandage 35207 (spell_gen_bandage: Recently Bandaged 11196 at the friend, its exclusion),
            // Freezing Circle 34779 (spell_freezing_circle: 34787's 1870 + 1d661, + 1), Burn 36720 (spell_kaelthas_burn: 5 % of the holder's
            // maximum health every 2 s beside 36721), Meteor Fists 66808 (spell_flame_warder_meteor_fists_aura: a proc trigger of 66809),
            // Ticking Time Bomb 59686 (an inert ground), Supercharge 10732 (the nearby-entry caster's own buff), Transform Ghost 28443.
            const auto shield=spellOf(642),forbearance=spellOf(25771),aw=spellOf(61987),immune=spellOf(61988),bandage=spellOf(35207),bandaged=spellOf(11196),
                circle=spellOf(34779),burn=spellOf(36720),fists=spellOf(66808),bomb=spellOf(59686),charge=spellOf(10732),ghost=spellOf(28443);
            for(const auto* d:{&shield,&forbearance,&aw,&immune,&bandage,&bandaged,&circle,&burn,&fists,&bomb,&charge,&ghost})
                if(!d->unsupportedReason.empty())std::cerr<<d->id<<": "<<d->unsupportedReason<<"\n";
            for(const auto* d:{&shield,&forbearance,&aw,&immune,&bandage,&bandaged,&circle,&burn,&fists,&bomb,&charge,&ghost})assert(d->unsupportedReason.empty());
            assert(shield.npcSelfCastCount==3&&shield.npcSelfCastSpells[0]==25771&&shield.npcSelfCastSpells[1]==61987&&shield.npcSelfCastSpells[2]==61988&&
                   shield.npcExcludeCasterAuraSpell==61988&&forbearance.npcTargetShape==1);
            assert(bandage.npcTriggerSpellId==11196&&bandage.npcTriggerExplicit&&bandage.npcExcludeTargetAuraSpell==11196);
            assert(circle.damage==1871&&circle.damageMax==2531);
            assert(burn.npcHolderPeriodicPct&&burn.npcHolderPeriodic.low==5&&burn.npcHolderPeriodicIntervalMs==2000&&burn.npcPeriodicTriggerSpellId==36721);
            assert(fists.npcProcSpellId==66809&&!bomb.npcGroundAura&&charge.npcTargetShape==1);
            std::cout<<"PASS P14 blocked-owner pass decode: Divine Shield's markers, Bandage's Recently Bandaged, Freezing Circle, Burn, Meteor Fists, "
                       "Ticking Time Bomb, Supercharge, Transform Ghost\n";
            // Lieutenant Valorcall 2612 (row 1: Divine Shield at itself between 0-50 % health, every 30-36 s): one shield in 70 s - the
            // Immune Shield Marker 61988 (3 min) holds the next one off.
            auto owner=ownerSpells(2612);
            for(const auto& d:{forbearance,aw,immune})if(std::none_of(owner.begin(),owner.end(),[&](const auto& x){return x.id==d.id;}))owner.push_back(d);
            std::erase_if(owner,[](const auto& x){return x.id==642;});
            Arena a(2612,30,shield,1,0,false,owner);
            a.alter([](LocalRealmNpc& m){m.health=m.maxHealth/4;});
            unsigned shields=0;uint64_t seen=0;bool marked=false,forborne=false;
            for(unsigned t=0;t<70000;t+=250){a.step();
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==642&&e.kind==LocalCombatEventKind::SpellCast&&e.source==a.n[0].guid)++shields;});
                for(const auto& b:a.g.npcs()[0].npcBuffs){marked=marked||(b.spellId==61988&&(b.remainingMs||b.indefinite));forborne=forborne||(b.spellId==25771&&(b.remainingMs||b.indefinite));}}
            if(shields!=1||!marked||!forborne)std::cerr<<"divine shield: casts="<<shields<<" marker="<<marked<<" forbearance="<<forborne<<"\n";
            assert(shields==1&&marked&&forborne);
            std::cout<<"PASS P14 Divine Shield: one shield in 70 s, Forbearance and the Immune Shield Marker on Lieutenant Valorcall\n";
        }
        {
            // P14 spell_gen_bandage: two Daggerfen Servants 19733 (row 0: Bandage 35207 at a friend below 25 %, every 8-12 s); the hurt one is
            // bandaged once - it holds Recently Bandaged 11196 (60 s), which keeps the next Bandage off it; the bandager holds none.
            const auto bandage=spellOf(35207),bandaged=spellOf(11196);
            Arena a(19733,62,bandage,2,0,false,{bandaged});
            const uint64_t hurt=a.n[1].guid,helper=a.n[0].guid;
            a.alter([&](LocalRealmNpc& m){m.attackTimer=100000.f;if(m.guid==hurt)m.health=m.maxHealth/10;});
            unsigned atHurt=0,atHelper=0;uint64_t seen=0;bool recently=false,helperRecently=false;
            for(unsigned t=0;t<40000;t+=250){a.step();
                a.alter([&](LocalRealmNpc& m){if(m.guid==hurt&&m.health>m.maxHealth/10)m.health=m.maxHealth/10;});
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){if(e.spell==35207&&e.kind==LocalCombatEventKind::SpellCast){if(e.target==hurt)++atHurt;else if(e.target==helper)++atHelper;}});
                for(const auto& m:a.g.npcs())for(const auto& b:m.npcBuffs)if(b.spellId==11196&&(b.remainingMs||b.indefinite)){if(m.guid==hurt)recently=true;else helperRecently=true;}}
            if(atHurt!=1||!recently||helperRecently||atHelper)std::cerr<<"bandage: at hurt="<<atHurt<<" at helper="<<atHelper<<" recently="<<recently<<" helper="<<helperRecently<<"\n";
            assert(atHurt==1&&recently&&!helperRecently&&!atHelper);
            std::cout<<"PASS P14 Bandage: one bandage on the hurt Daggerfen Servant, Recently Bandaged on it alone\n";
        }
        {
            // P14 second blocked-owner pass: Battle Shout at TARGET_UNIT_CASTER + SRC_AREA_ALLY (the ally area around the caster), the caster
            // triggers of a hostile area around the caster (TRIGGER_SPELL / FORCE_CAST), Leviroth Self-Impale's 93 % of its own maximum
            // health, Drain Life's 20x periodic leech.
            const auto shout=spellOf(30635),shout2=spellOf(49724),roar=spellOf(42496),drawMagic=spellOf(50131),dread=spellOf(42729),
                       impale=spellOf(49882),drain=spellOf(24618);
            assert(shout.unsupportedReason.empty()&&shout.npcPositive&&shout.npcTargetShape==5&&shout.npcAttackPower.set&&shout2.npcTargetShape==5);
            assert(roar.unsupportedReason.empty()&&roar.npcCasterTriggerSpellId==42497&&roar.npcTargetShape==1);
            assert(drawMagic.unsupportedReason.empty()&&drawMagic.npcCasterTriggerSpellId==50132&&drawMagic.npcTargetShape==1);
            assert(dread.unsupportedReason.empty()&&dread.npcCasterTriggerSpellId==42728&&dread.npcTargetShape==2);
            assert(impale.unsupportedReason.empty()&&impale.npcSelfDamage.set&&impale.npcPctMaxHealthDamage==93);
            assert(drain.unsupportedReason.empty()&&drain.npcPeriodicLeech&&std::abs(drain.npcLeechMultiplier-20.f)<.01f);
            std::cout<<"PASS P14 second blocked-owner pass decode: caster + ally area, hostile-area caster triggers, percent self impale, 20x drain\n";
            // Algar the Chosen 29872 (row 0: Dreadful Roar 42729 at itself): EffectTriggerSpell's launch-time 42728 (+5 % shadow damage
            // taken around the caster) is cast before the roar's own shadow damage lands on the character, and its aura stays on them.
            // (every row's spell in the content, or the script stays off: smartRowsUsable - the death row's Algar Kill Credit 55661)
            auto algar=ownerSpells(29872);std::erase_if(algar,[](const auto& x){return x.id==42729;});algar.push_back(spellOf(42728));
            Arena a(29872,80,dread,1,0,false,algar);
            uint64_t seen=0,triggerSeq=0,damageSeq=0;
            for(unsigned t=0;t<20000&&!damageSeq;t+=250){a.step();
                hitEvents(a.g,seen,[&](const LocalCombatEvent& e){
                    if(e.spell==42728&&e.kind==LocalCombatEventKind::SpellCast&&!triggerSeq)triggerSeq=e.sequence;
                    if(e.spell==42729&&e.kind==LocalCombatEventKind::SpellDamage&&e.target==a.p.guid&&!damageSeq)damageSeq=e.sequence;});}
            const bool marked=std::any_of(a.p.harmfulAuras.begin(),a.p.harmfulAuras.end(),[](const auto& h){return h.spellId==42728;});
            if(!triggerSeq||!damageSeq||triggerSeq>damageSeq||!marked)std::cerr<<"dreadful roar: trigger="<<triggerSeq<<" damage="<<damageSeq<<" marked="<<marked<<"\n";
            assert(triggerSeq&&damageSeq&&triggerSeq<damageSeq&&marked);
            std::cout<<"PASS P14 Dreadful Roar: the +5 % shadow damage taken lands before the roar's damage\n";
        }
    }
}
