#!/usr/bin/env python3
"""Add the creature definitions the SmartAI family summons to a compiled catalog.

import_world_catalog.py carries a definition for every spawned entry only; a
creature that enters the world through SMART_ACTION_SUMMON_CREATURE or a
SPELL_EFFECT_SUMMON of an installed script (2.38) may never be spawned by the
`creature` table. This tool reads the generator report's `summonEntries`
(tools/local_realm/generate_npc_spell_profiles.py) and appends the missing
definitions to npcs.pack with the same formulas the compiler uses
(import_world_catalog.npc_record): level and stats from creature_template and
creature_classlevelstats, the first model, immunity set, resistances, combat
reach. A summon carries no loot here and is marked `summonOnly`; it never
respawns, so its respawn delay is the compiler's cap. Entries already in the
catalog are left untouched; the manifest fingerprint is refreshed.
2.86: also the kill-objective entries of the catalog's quests that have no
definition (script-credited entries that never spawn).
4.1082: and the vehicle accessories of tools/tests/fixtures/VEHICLE_ACCESSORY_REPORT.json.
"""
from __future__ import annotations
import argparse, collections, json, tarfile, tempfile
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from import_world_catalog import npc_record, NEUTRAL_FACTIONS, AGGRESSIVE_FACTIONS  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402
from patch_trigger_catalog import mark_trigger  # noqa: E402

PORTED_SCRIPT_SUMMONS = {28931, 28498, 21877, 21867,  # P15 Overlord Drakuru's Blightblood Trolls and Lich King (Betrayal 12713), the spirit's Karsius (10639 / 10645)
                         22075, 22074, 19797, 22076,  # P15 Battle of the Crimson Watch's waves (PortLordIllidan, zone_shadowmoon_valley.cpp)
                         11920, 17716, 27788,  # 4.1430 Call Out Injured Soldier (a ported vehicle ability)
                         17870,  # P13 Spellcloth's Summon Netherstorm Backlash (kLocalRecipeCrafterEffects): the Angered Nether-wraith
                         15872, 15873, 15874, 15876, 15877, 15911, 15912, 15914, 15918,  # P15 the rocket clusters' npc_firework (the items' summon at a Cluster Launcher)
                         32839,  # P15 npc_pilgrims_bounty_chair's Sturdy Plate (local_vehicle_scenes.inc updatePilgrimsBountyPlates)
                         28788, 31119,  # 4.1614 the summoning vehicle abilities (Call Salanar 52362, Bloody Meat 58562)
                         28845, 28846, 21073, 21097, 21116, 21109, 25318, 25201, 15209, 15211, 15212, 15307, 15206, 15207, 15208, 15220, 15203, 15204, 15205, 15305, 15378, 15379, 15380, 15381, 15382,
                         15082, 15083, 15084, 15085, 10882, 17102, 23682, 13301, 23928, 28873,
                         22810, 22811, 22812, 22813, 22814, 22815, 20783, 20784, 20785, 20786, 20788, 20789, 20790,
                         22825, 20888, 22827, 22826, 22828, 22920}  # 4.1642 Stasis Chamber Alpha (Thuk the Defiant); go_ethereum_prison / go_ethereum_stasis (their random prisoners); 4.1629 at_nats_landing (the Lurking Shark), spell_q12690_burst_at_the_seams (the Drakkari Chieftain); 4.1625 go_hive_pod (the Hive'Ashi Ambushers); 4.1562 go_pumpkin_shrine (the Headless Horseman); 4.1545 go_sacred_fire_of_life (Arikara), spell_q9452_cast_net (Angry Murloc); 4.1446 go_brazier_of_madness; 4.1233 spell_q12698_the_gift_that_keeps_on_giving, 4.1237 npc_enraged_spirit, 4.1405 go_tadpole_cage, 4.1408 go_wind_stone

# 4.1431 the Cursed Egg traps' hatchlings: 185212 (spell 38865) the Malevolent Hatchling, 185208 (38854) the Redeemed Hatchling.
# 4.1667 the Ogre Remains' trap (186334, Summon Stonemaul Spirit 42421): the Stonemaul Spirit (Spirits of Stonemaul Hold - the
# Energized Totem 33091 is the remains' key; the goober was refused only for want of this definition).
GOOBER_TRAP_SUMMONS = {22337, 22339, 23786}
PORTED_SCRIPT_SUMMONS |= {22923, 22275}  # 4.1744 go_apexis_relic's Simon Game Bunny, the bunny's Apexis Guardian (PortSimonBunny)
PORTED_SCRIPT_SUMMONS |= {9683}  # 4.1789 at_scent_larkorwi's Lar'korwi Mate (an admitted area trigger port)
PORTED_SCRIPT_SUMMONS |= {15362}  # 4.1962 at_malfurion_stormrage's Malfurion Stormrage (an admitted area trigger port)
PORTED_SCRIPT_SUMMONS |= {15625}  # 4.1790 at_twilight_grove's Twilight Corrupter (an admitted area trigger port)
PORTED_SCRIPT_SUMMONS |= {15368}  # 4.1814 the Steam Tonk's Drop Mine 25024: the Tonk Mine (local_possess.inc possessAbility)
# 4.1835 go_southfury_moonstone's Rizzle Sprysprocket (4.1739, Chasing the Moonstone 10994): the stone's use summons her
# (LocalGameplay npcSummonAt), which refuses an entry without a definition - she never spawns, so had none until now.
PORTED_SCRIPT_SUMMONS |= {23002}
# 4.1841 instance_blackrock_spire's CreatureLooted (LocalGameplay's skinning): The Beast skinned summons Finkle Einhorn 10776.
PORTED_SCRIPT_SUMMONS |= {10776}
# P15 go_skull_pile's descendants (LocalGameplay skullPileSelect): Gezzarak, Darkscreecher Akkarai, Karrog, Vakkiz.
PORTED_SCRIPT_SUMMONS |= {23161, 23162, 23163, 23165}
# P15 the Serpent Statue's Naga Beam (LocalGameplay delayedObjectSummons; Book of the Ancients 6027): Lord Kragaru.
PORTED_SCRIPT_SUMMONS |= {12369}
# P15 the Fumpers' serverside summons (patch_quest_catalog SCRIPTED_ITEM_RECORDS 39238 / 39246): the Sand Gnome, the Mature Bone
# Sifter, Hai'Shulud.
PORTED_SCRIPT_SUMMONS |= {22482, 22483, 22038}
# P15 the Nether-wraith Beacon's serverside Summon Furious Nether-wraith 39111 (SCRIPTED_ITEM_RECORDS 39105): 22408.
PORTED_SCRIPT_SUMMONS |= {22408}
# P15 the Nether Drake Egg's Nether Whelp and the entries npc_nether_drake's UpdateEntry turns it into (PortNetherDrake).
PORTED_SCRIPT_SUMMONS |= {20021, 21817, 21820, 21821, 21823}
# P4 Blackblade of Shahram's chance-on-hit Shahram 16602 (an item combat spell, not an on-use one item_use_summons reads):
# Shahram 10718, the endless guardian whose SmartAI local_pet.hpp's kLocalItemGuardianScripts carries.
PORTED_SCRIPT_SUMMONS |= {10718}
# P15 the Musty Coffin's Summon Escort 52775 (patch_quest_catalog SPELLCASTER_SUMMON_USES 190949): Malmortis 28948.
PORTED_SCRIPT_SUMMONS |= {28948}
# P16 the instance creatures the realm's boss / instance ports create without a spawn row (npcSummonAt and
# npcUpdateTemplate refuse an entry without a definition, so these never appeared and their encounters never credited):
# Majordomo Executus 12018 (the doused runes' summon, local_boss_ports_raids_old.inc - boss_majordomo_executus's
# instance_molten_core spawn), High Priestess Arlokk 14515 (go_gong_of_bethekk, local_boss_ports_p16b.inc), Svala
# Sorrowgrave 26668 (boss_svala's UpdateEntry, local_boss_ports_northrend5b.inc), Arelas Brightstar 35005 (the Alliance
# announcer's UpdateEntry, local_boss_ports_toch.inc), the marked Immortal Guardian 36064 (UpdateEntry, local_boss_ports_uld5.inc),
# Svalna's revived captains 37491 / 37493 / 37494 / 37495 (npcReviveAs, local_instance_npc_ports.inc) and Lady Deathwhisper's
# reanimated / deformed / empowered cultists 38009 / 38135 / 38010 / 38136 (local_boss_ports_icc.inc reanimatedEntry and the
# Dark Transformation / Empowerment UpdateEntry).
PORTED_SCRIPT_SUMMONS |= {12018, 14515, 26668, 35005, 36064, 37491, 37493, 37494, 37495, 38009, 38135, 38010, 38136}
# P16 instance_blackrock_spire's Solakar waves (local_instance_ports.inc blackrockSpireSolakarSummon): the Rookery Guardian 10258,
# the Rookery Hatcher 10683 and Solakar Flamewreath 10264.
PORTED_SCRIPT_SUMMONS |= {10258, 10683, 10264}
# P16 instance_karazhan's optional boss (local_instance_ports.inc karazhanUnitDeath): Hyakiss the Lurker 16179, Shadikith the Glider
# 16180, Rokad the Ravager 16181; instance_culling_of_stratholme's heroic Guardian of Time summon: the Infinite Corruptor 32273.
PORTED_SCRIPT_SUMMONS |= {16179, 16180, 16181, 32273}

TABLES = ['creature_template', 'creature_template_model', 'creature_model_info', 'creature_classlevelstats',
          'creature_immunities', 'creature_template_resistance']


def load_tables(archive: Path):
    tables = {}
    with tempfile.TemporaryDirectory() as directory, tarfile.open(archive) as tar:
        for table in TABLES:
            tar.extract(table + '.sql', directory, filter='data')
            tables[table] = list(sql_rows(Path(directory) / (table + '.sql'), table))
    return tables


def patch(catalog: Path, entries, tables, summoned=frozenset()):
    npcs = read_pack(catalog / 'npcs.pack')
    templates = {r['entry']: r for r in tables['creature_template']}
    stats = {(r['level'], r['class']): r for r in tables['creature_classlevelstats']}
    models = {}
    for r in sorted(tables['creature_template_model'], key=lambda r: r['idx']):
        if r['creaturedisplayid']:
            models.setdefault(r['creatureid'], r)
    model_info = {r['displayid']: r for r in tables['creature_model_info']}
    immunities = {r['id']: r for r in tables['creature_immunities']}
    resistances = collections.defaultdict(lambda: [0] * 6)
    for r in tables['creature_template_resistance']:
        if not 1 <= r['school'] <= 6:
            raise ValueError(f"creature_template_resistance school out of range: {r}")
        resistances[r['creatureid']][r['school'] - 1] = max(0, min(65535, r['resistance'] or 0))
    added, present, skipped = [], 0, []
    for e in sorted(entries):
        if e in npcs:
            present += 1
            continue
        t = templates.get(e)
        # 4.1149 a vehicle template the generator summons is a plain creature (its plain_vehicles).
        if t is None or e not in models or (t['vehicleid'] and e not in summoned):
            skipped.append(e)
            continue
        hostile = t['faction'] in NEUTRAL_FACTIONS | AGGRESSIVE_FACTIONS and not t['npcflag']
        record = npc_record(e, t, stats, models, model_info, immunities, resistances, 300, hostile=hostile,
                            aggressive_faction=t['faction'] in AGGRESSIVE_FACTIONS, quest_giver=False, loot=[])
        record['summonOnly'] = True
        # 2.65: a summoned trigger is not selectable and never a threat holder.
        if t['flags_extra'] & 128:
            mark_trigger(record)
        npcs[e] = record
        added.append(e)
    write_pack(catalog / 'npcs.pack', npcs)
    fingerprint = refresh_manifest(catalog)
    return {'added': added, 'alreadyPresent': present, 'skipped': skipped, 'fingerprint': fingerprint, 'npcs': len(npcs)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/SUMMON_CATALOG_REPORT.json')
    args = parser.parse_args()
    entries, summoned = summon_sources(args.catalog, args.report)
    result = patch(args.catalog, sorted(entries), load_tables(args.archive), summoned)
    args.output_report.write_text(json.dumps(result, indent=1) + '\n')
    print(json.dumps({k: (len(v) if isinstance(v, list) else v) for k, v in result.items()}))


def summon_sources(catalog: Path, report: Path = HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'):
    """(entries, summoned): the entries this tool defines, and those a realm source summons (P16 boss_census.py reads the
    latter as the summon side of a boss's reachability; `entries` adds the quest kill credits, which summon nothing)."""
    entries = set(json.loads(report.read_text())['summonEntries'])
    summoned = frozenset(entries)
    # 2.86: the kill objectives of catalog quests a script credits
    # (KilledMonsterCredit of an entry that never spawns, such as a credit
    # bunny) need the entry's definition for its name.
    quests = read_pack(catalog / 'quests.pack')
    entries |= {o['entry'] for q in quests.values() for o in q['objectives'] if o['type'] == 'kill'}
    # 4.1162 the creatures the realm's event_scripts summon (generate_event_scripts.py).
    event_report = HERE.parent.parent / 'tools/tests/fixtures/EVENT_SCRIPT_REPORT.json'
    if event_report.exists():
        events = set(json.loads(event_report.read_text()).get('summonEntries', []))
        entries |= events
        summoned |= events
    # 4.1175 the creatures a catalog item's use summons (items.pack useEvent.creatureEntry, patch_quest_catalog).
    if (catalog / 'items.pack').exists():
        uses = {v['useEvent']['creatureEntry'] for v in read_pack(catalog / 'items.pack').values()
                if v.get('useEvent', {}).get('creatureEntry')}
        # 4.1780 and a random pick's entries (useEvent.creatureChoices: Fresh Chum's sharks).
        uses |= {e for v in read_pack(catalog / 'items.pack').values() for e in v.get('useEvent', {}).get('creatureChoices', ())}
        # 4.1402 and a location branch's summon (useEvent.branches[].summon).
        uses |= {b['summon'] for v in read_pack(catalog / 'items.pack').values() for b in v.get('useEvent', {}).get('branches', ()) if b.get('summon')}
        # 4.1398 and the entry an item aura's expiry changes its target to (useEvent.expireEntry: Creature::UpdateEntry).
        uses |= {v['useEvent']['expireEntry'] for v in read_pack(catalog / 'items.pack').values()
                 if v.get('useEvent', {}).get('expireEntry')}
        entries |= uses
        summoned |= uses
    # 4.1780 and every placed goober's data10 summon (the quest report's gooberSummons), its object written or not yet.
    quest_report = HERE.parent.parent / 'tools/tests/fixtures/QUEST_EXPANSION_REPORT.json'
    if quest_report.exists():
        uses = set(json.loads(quest_report.read_text()).get('gooberSummons', []))
        entries |= uses
        summoned |= uses
    # 4.1186 and the ones a catalog goober's data10 spell summons (qobjects.pack useSpell.creatureEntry).
    if (catalog / 'qobjects.pack').exists():
        uses = {v['useSpell']['creatureEntry'] for v in read_pack(catalog / 'qobjects.pack').values()
                if v.get('useSpell', {}).get('creatureEntry')}
        # 4.1193 and a chest trap's creatures (qobjects.pack trapSummon.entry).
        uses |= {v['trapSummon']['entry'] for v in read_pack(catalog / 'qobjects.pack').values() if 'trapSummon' in v}
        uses |= {e for v in read_pack(catalog / 'qobjects.pack').values() for e in v.get('trapSummon', {}).get('entries', ())}  # P16
        entries |= uses
        summoned |= uses
    # 4.1442 and an instance chest trap's creatures (iobjects.pack trapSummon.entry).
    if (catalog / 'iobjects.pack').exists():
        uses = {v['trapSummon']['entry'] for v in read_pack(catalog / 'iobjects.pack').values() if 'trapSummon' in v}
        uses |= {e for v in read_pack(catalog / 'iobjects.pack').values() for e in v.get('trapSummon', {}).get('entries', ())}  # P16
        # 4.1774 and a usable instance-catalog goober's data10 summon (iobjects.pack useSpell.creatureEntry: the Power Converter's
        # Electromental).
        uses |= {v['useSpell']['creatureEntry'] for v in read_pack(catalog / 'iobjects.pack').values()
                 if v.get('usable') and (v.get('useSpell') or {}).get('creatureEntry')}
        entries |= uses
        summoned |= uses
    # 4.1206 the escort a quest's source spell summons at the acceptance (quests.pack sourceSummon.entry).
    uses = {q['sourceSummon']['entry'] for q in quests.values() if q.get('sourceSummon', {}).get('entry')}
    uses |= {q['sourceCompanion']['entry'] for q in quests.values() if q.get('sourceCompanion', {}).get('entry')}  # P15
    # 4.1209 and the companions the companion items teach (local_companion_items_generated.inc's creature column).
    companions = HERE.parent.parent / 'include/game/local_companion_items_generated.inc'
    if companions.exists():
        uses |= {int(line.strip('{},\n').split(',')[2].rstrip('u')) for line in companions.read_text().splitlines() if line.startswith('{')}
    # 4.1233 the creatures the ported spell scripts summon (src/game/local_gameplay.cpp): the Gift of the Harvester's
    # Scarlet Ghoul and Scarlet Ghost.
    uses |= PORTED_SCRIPT_SUMMONS
    # 4.1431 the creatures a goober's linked trap summons (patch_quest_catalog.goober_objects' trapSummon): their goober is
    # written only once its quest is kept, which needs the creature's definition first.
    uses |= GOOBER_TRAP_SUMMONS
    entries |= uses
    summoned |= uses
    # 4.1082 the accessories Vehicle::InstallAllAccessories summons onto the spawned vehicles.
    accessory_report = HERE.parent.parent / 'tools/tests/fixtures/VEHICLE_ACCESSORY_REPORT.json'
    if accessory_report.exists():
        accessories = set(json.loads(accessory_report.read_text()).get('accessoryEntries', []))
        entries |= accessories
        # 4.1598 an accessory that is itself a vehicle (the siege engines' turrets, the Bountiful Table's chairs and holders)
        # enters the world as one (Unit::CreateVehicleKit on the summon): its definition keeps its vehicle, as a summoned
        # vehicle's does.
        summoned |= accessories
    return entries, set(summoned)


if __name__ == '__main__':
    main()
