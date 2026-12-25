#!/usr/bin/env python3
"""Add summoned and pinned static battleground object templates to a local world catalog.

A SmartAI SUMMON_GO row and the spell effects SUMMON_OBJECT_WILD /
SUMMON_OBJECT_SLOT1-4 place a gameobject_template row in the world for a while
(WorldObject::SummonGameObject, Spell::EffectSummonObjectWild /
EffectSummonObject). The shipped catalog carries the placed world objects
alone, so a summoned campfire, bomb or fire was nothing. This tool writes one
file beside the catalog's packs:

  objects.pack  a WPCAT01 keyed pack (gameobject_template entry -> record) of
                every template a creature SmartAI row or a spell a creature
                script casts can summon, with the linked traps those templates
                spawn beside themselves (GameObject::Create's
                GetLinkedGameObjectEntry):
                  u32 type, u32 displayId, f32 size, u32 flags
                  (gameobject_template_addon), u16-prefixed name, 24 x u32
                  data0..data23 (two's complement for the negative ones).

The runtime reads a template's type and data at the summon: GENERIC, GOOBER,
SPELL_FOCUS, TEXT and BUTTON objects stand there for their lifetime, a TRAP
arms after its start delay and casts its spell at the players inside its
diameter (GameObject::Update), a GOOBER's linked trap arrives with it. The
manifest fingerprint is refreshed; the report counts what was carried.
4.73 also carries pinned WSG static flag, buff and gate templates, which are
not reachable through the summon rows above. The DBC-free AB static-only path
adds its pinned banner, node, aura and gate templates without spell discovery.
"""
from __future__ import annotations
import argparse, json, re, struct, tarfile, tempfile
from collections import Counter
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from patch_reputation_catalog import refresh_manifest  # noqa: E402
from patch_gossip_catalog import write_keyed, keyed_pack_index  # noqa: E402
import npc_spell_scripts  # noqa: E402  4.1470 the self-cast lists

AC_SUMMON_GO = 50
CAST_ACTIONS = {11, 85, 86, 134, 75}
OBJECT_EFFECTS = {76, 104, 105, 106, 107}
TRANS_DOOR = 50  # 4.45 SPELL_EFFECT_TRANS_DOOR
# Pinned BattlegroundWS static templates. These are placed by the battleground
# map/scripts rather than summoned by SmartAI/spells, so the normal discovery
# walk cannot see them. Their entries/data still come from the pinned SQL dump.
WSG_STATIC_ENTRIES = {179785, 179786, 179830, 179831, 179871, 179904, 179905,
                      179916, 179917, 179918, 179919, 179920, 179921, 180322}
# Pinned BattlegroundAB static banner, node, aura and gate templates. Like WSG,
# these are created by battleground scripts and cannot be found by summon scans.
ARATHI_STATIC_ENTRIES = {180058, 180059, 180060, 180061, 180087, 180088, 180089,
                         180090, 180091, 180100, 180101, 180102, 180255, 180256}
# The Sunken Temple instance script summons these SQL templates outside
# SmartAI/spell discovery: the sixth-phase Idol and activated-statue lights.
SUNKEN_TEMPLE_STATIC_ENTRIES = {148838, 148937}  # GO_IDOL_OF_HAKKAR, GO_ATALAI_LIGHT2
# 4.948 the other battlegrounds' and the arenas' script-placed templates, the entries their hosts check
# before a match opens (prepare*Objectives): Eye of the Storm (BattlegroundEY), Alterac Valley's banners
# (BattlegroundAV), Strand of the Ancients' gates, sigils, relic, flags, portals and Seaforium
# (BattlegroundSA), Isle of Conquest's banners and gates (BattlegroundIC) and the arena doors, buffs and
# map objects (BattlegroundBE/NA/RL/DS/RV).
EYE_STATIC_ENTRIES = {179871, 179904, 179905, 184080, 184081, 184082, 184083, 184141, 184142, 184493}
ALTERAC_STATIC_ENTRIES = {178364, 178365, 178925, 178940, 178943, 179286, 179287, 179435, 180418}
STRAND_STATIC_ENTRIES = {190722, 190723, 190724, 190726, 190727, 190752, 190753, 191305, 191306, 191307,
                         191308, 191309, 191310, 191311, 192549, 192685, 192687, 192689, 192690, 192691,
                         192819, 192834}
CONQUEST_STATIC_ENTRIES = {195130, 195132, 195133, 195144, 195145, 195149, 195150, 195151, 195152, 195153,
                           195154, 195155, 195156, 195157, 195158, 195334, 195335, 195336, 195337, 195338,
                           195339, 195340, 195341, 195342, 195343, 195391, 195392, 195393, 195394, 195396,
                           195397, 195398, 195399, 195494, 195495, 195496, 195698, 195699, 195700,
                           # 4.950 the workshop and keep Seaforium piles and their charges
                           195235, 195237, 195331, 195332, 195333}
# 4.952 BattlefieldWG's WGGameObjectBuilding (walls, keep towers, gate, last door, southern towers; not in the
# gameobject table) and the Titan Relic.
WINTERGRASP_STATIC_ENTRIES = {190219, 190220, 191795, 191796, 191799, 191800, 191801, 191802, 191803, 191804,
                              191806, 191807, 191808, 191809, 190369, 190370, 190371, 190372, 190374, 190376,
                              190221, 190373, 190377, 190378, 191797, 191798, 191805, 190356, 190357, 190358,
                              190375, 191810, 192829,
                              190763, 192951}  # 4.955 the defenders' portals and vehicle teleporters
ARENA_STATIC_ENTRIES = {183970, 183971, 183972, 183973, 183977, 183978, 183979, 183980, 184663, 184664,
                        185917, 185918, 191877, 192387, 192388, 192389, 192390, 192393, 192394, 192642,
                        192643, 192704, 192705, 194395, 194582, 194583, 194584, 194585, 194586, 194587}
STATIC_BATTLEGROUND_ENTRIES = (WSG_STATIC_ENTRIES | ARATHI_STATIC_ENTRIES | EYE_STATIC_ENTRIES | ALTERAC_STATIC_ENTRIES |
                               STRAND_STATIC_ENTRIES | CONQUEST_STATIC_ENTRIES | ARENA_STATIC_ENTRIES |
                               WINTERGRASP_STATIC_ENTRIES)
STATIC_GAMEPLAY_ENTRIES = STATIC_BATTLEGROUND_ENTRIES | SUNKEN_TEMPLE_STATIC_ENTRIES
# 3.12 spell_magmadar_lava_bomb (generate_npc_spell_profiles.LAVA_BOMB_SPELLS):
# the dummy's hit unit casts the summon spell - its object is the bomb's.
LAVA_BOMB_SPELLS = {19411: 20494, 20474: 20495}
# GameObjectTemplate types (SharedDefines.h).
GO_BUTTON, GO_CHEST, GO_GENERIC, GO_TRAP, GO_SPELL_FOCUS, GO_TEXT, GO_GOOBER = 1, 3, 5, 6, 8, 9, 10
# GameObjectTemplate::GetLinkedGameObjectEntry: the data field naming a linked trap.
LINKED_TRAP_FIELD = {GO_CHEST: 7, GO_SPELL_FOCUS: 2, GO_GOOBER: 12}
MAX_NAME = 255


def load_tables(scripts: Path):
    tables = {}
    with tempfile.TemporaryDirectory() as directory, tarfile.open(scripts) as tar:
        for name in ('gameobject_template', 'gameobject_template_addon', 'smart_scripts', 'gameobject_summon_groups'):
            tar.extract(name + '.sql', directory, filter='data')
            tables[name] = list(sql_rows(Path(directory) / (name + '.sql'), name))
    return tables


def spell_table(dbc: Path):
    """3.12: Spell.dbc plus the serverside spells (spell_dbc) the creature
    decoder knows - the Lava Bomb's summon spells 20494 / 20495 are such rows."""
    from generate_npc_spell_profiles import serverside_spells
    spells = dbc_table(dbc / 'Spell.dbc')
    spells.update(serverside_spells())
    return spells


def dbc_table(path: Path):
    data = path.read_bytes()
    magic, count, fields, size, strings = struct.unpack_from('<4s4I', data)
    assert magic == b'WDBC' and fields * 4 == size and len(data) == 20 + count * size + strings
    return {row[0]: row for row in (struct.unpack_from('<' + str(fields) + 'I', data, 20 + i * size) for i in range(count))}


def as_int(value):
    return value - (1 << 32) if value & 0x80000000 else value


def summoned_entries(tables, spells):
    """The template entries SUMMON_GO rows and the object effects of the cast spells name."""
    entries = Counter()
    seen_spells = set()

    def spell_objects(spell, depth=0):
        row = spells.get(spell)
        if row is None or spell in seen_spells:
            return
        seen_spells.add(spell)
        for k in range(3):
            # 4.1142 and TRANS_DOOR (Spell::EffectTransmitted), which the creature decoder places alike.
            if row[71 + k] in OBJECT_EFFECTS | {TRANS_DOOR} and as_int(row[110 + k]) > 0:
                entries[('spell', as_int(row[110 + k]))] += 1
            trigger = row[116 + k]
            # 4.1111 and TRIGGER_MISSILE (32): Spell::EffectTriggerMissileSpell casts it at the destination.
            if trigger and depth < 1 and (row[71 + k] in (32, 64, 140) or (row[71 + k] == 6 and row[95 + k] in (23, 42))):
                spell_objects(trigger, depth + 1)
        # P14 F7 and the spell a SPELL_LINK_HIT row has the unit hit cast on itself (Spell::DoTriggersOnSpellHit: the Darkclaw Bat's 62068 ->
        # Summon Darkclaw Guano 43307, whose chest 186325 the catalog must carry).
        if depth < 1:
            from generate_npc_spell_profiles import load_spell_rules
            for linked in load_spell_rules()['hitLinks'].get(spell, ()):
                if linked > 0:
                    spell_objects(linked, depth + 1)
        # P14 F5 and the casts a script's self-cast / target-cast / tick-cast list makes (spell_mammoth_explosion 54581 -> the Main Mammoth Meat 57444's chest).
        if depth < 1:
            for lists in (npc_spell_scripts.SELF_CAST_LISTS, npc_spell_scripts.TARGET_CAST_LISTS, npc_spell_scripts.TICK_CAST_LISTS):
                for table in lists.values():
                    for cast in table.get(spell, ((), 0))[0]:
                        spell_objects(cast, depth + 1)
    for r in tables['smart_scripts']:
        # 3.08: the object scripts' (source_type 1) SUMMON_GO rows too
        if r['source_type'] not in (0, 1, 9):
            continue
        if r['action_type'] == AC_SUMMON_GO and r['action_param1'] > 0:
            entries[('row', r['action_param1'])] += 1
        elif r['action_type'] in CAST_ACTIONS and r['action_param1'] > 0:
            spell_objects(r['action_param1'])
    # 4.1281 the objects an object script's SUMMON_GAMEOBJECT_GROUP (241) places (gameobject_summon_groups of its entry).
    called = {(r['entryorguid'], r['action_param1']) for r in tables['smart_scripts']
              if r['source_type'] == 1 and r['action_type'] == 241 and r['entryorguid'] > 0}
    # P14 and a creature script's (source_type 0, or a timed list 9): its summoner rows (SUMMONER_TYPE_CREATURE 0) of a group
    # some creature row calls - a spawn guid's or a list's owner entry is not resolved here, so every creature summoner's
    # group of that number is carried (a template more in the catalog changes nothing).
    creature_called = {r['action_param1'] for r in tables['smart_scripts'] if r['source_type'] in (0, 9) and r['action_type'] == 241}
    for m in tables.get('gameobject_summon_groups', ()):
        if (m['summonertype'] == 1 and (m['summonerid'], m['groupid']) in called) or \
                (m['summonertype'] == 0 and m['groupid'] in creature_called):
            entries[('group', m['entry'])] += 1
    # 4.45: the objects a character's trainer spell places - the hunter traps
    # (SUMMON_OBJECT_SLOT1-4) and the mage's portals (TRANS_DOOR,
    # Spell::EffectTransmitted) - so the client can draw them.
    trained = HERE.parent.parent / 'include/game/local_trainer_spells_generated.inc'
    if trained.exists():
        for spell in sorted({int(m) for m in re.findall(r'^(\d+),$', trained.read_text(), re.M)}):
            row = spells.get(spell)
            if row is None:
                continue
            for k in range(3):
                if row[71 + k] in OBJECT_EFFECTS | {TRANS_DOOR} and as_int(row[110 + k]) > 0:
                    entries[('class', as_int(row[110 + k]))] += 1
    # P13 and the objects a character's item use places (the on-use spells of local_item_use_spells_generated.inc and the
    # spell each triggers): Spell::EffectTransmitted / EffectSummonObjectWild need the template - the Dalaran wines' and
    # cheeses' casks and platters, the city banners, the feasts, the ragdolls (TRANS_DOOR 50).
    used = HERE.parent.parent / 'include/game/local_item_use_spells_generated.inc'
    if used.exists():
        for spell in sorted({int(m) for m in re.findall(r'^\{\d+u?,(\d+)', used.read_text(), re.M)}):
            spell_objects(spell)
    # 4.1165 the spawns an event script respawns (generate_event_scripts.py's report: RESPAWN_GAMEOBJECT).
    for entry in event_respawn_entries():
        entries[('event', entry)] += 1
    for entry in smart_respawn_entries():
        entries[('smart', entry)] += 1
    for entry in item_object_entries(HERE.parent.parent / 'assets/local_realm/catalog'):
        entries[('item', entry)] += 1  # 4.1171
    for entry in FIREWORK_SHOW_OBJECTS:
        entries[('script', entry)] += 1  # P15
    # 3.12: the spells the hand-ported C++ scripts cast (creature_ports.json).
    ports_file = HERE / 'creature_ports.json'
    if ports_file.exists():
        for port in json.loads(ports_file.read_text()).get('ports', []):
            for spell in port.get('spells', []):
                spell_objects(spell)
                if spell in LAVA_BOMB_SPELLS:
                    spell_objects(LAVA_BOMB_SPELLS[spell])
                # 4.1470 and a self-cast list's spells (npc_spell_scripts.SELF_CAST_LISTS: Ragnaros' Lava Burst traps 178088).
                for lists in npc_spell_scripts.SELF_CAST_LISTS.values():
                    for cast in lists.get(spell, ((), 0))[0]:
                        spell_objects(cast)
            # 4.1470 and the objects the port places itself (its "objects": Heigan's Plague Fissures, Kurinnaxx's Sand Trap,
            # the Ossirian Crystals, the Four Horsemen Chest).
            for entry in port.get('objects', []):
                entries[('port', entry)] += 1
    return entries


# P15 the firework objects go_firework_show summons (Events/firework_show/firework_show.h eFireworks; the show schedules of
# generate_firework_shows.py name only these).
FIREWORK_SHOW_OBJECTS = {180703, 180704, 180707, 180708, 180720, 180721, 180722, 180723, 180724, 180725, 180726, 180727, 180728,
                         180729, 180730, 180731, 180733, 180736, 180737, 180738, 180739, 180740, 180741}


def event_respawn_entries():
    report = HERE.parent.parent / 'tools/tests/fixtures/EVENT_SCRIPT_REPORT.json'
    return json.loads(report.read_text()).get('respawnObjects', []) if report.exists() else []


def smart_respawn_entries():
    """The world spawns not spawned by default that an installed SmartAI row respawns (SMART_ACTION_RESPAWN_TARGET;
    generate_npc_spell_profiles.py's local_smart_respawn_objects_generated.inc): GameObject::Respawn shows the spawn's own
    template, so the runtime's placeObject needs it (Denalan's Sprouted Fronds 7510, the Goodsteel Ledger 173266)."""
    path = HERE.parent.parent / 'include/game/local_smart_respawn_objects_generated.inc'
    return sorted({int(m) for m in re.findall(r'^\{\d+u,(\d+)u,', path.read_text(), re.M)}) if path.exists() else []


def item_object_entries(catalog: Path):
    """4.1171 the templates a catalog item's use summons (items.pack useEvent.objectEntry, patch_quest_catalog)."""
    from patch_quest_catalog import read_pack
    out = set()
    for name, key in (('items.pack', 'useEvent'), ('qobjects.pack', 'useSpell')):  # 4.1186 and a goober's data10 spell
        path = catalog / name
        if path.exists():
            out |= {v[key]['objectEntry'] for v in read_pack(path).values() if v.get(key, {}).get('objectEntry')}
    return sorted(out)


def merge_event_objects(catalog: Path, tables):
    """4.1165 the event-respawned templates (event_respawn_entries) into the existing objects.pack;
    4.1171 and the item-summoned ones (item_object_entries); the SmartAI-respawned world spawns (smart_respawn_entries)."""
    templates = {r['entry']: r for r in tables['gameobject_template']}
    addons = {r['entry']: r for r in tables['gameobject_template_addon']}
    data, index = keyed_pack_index(catalog / 'objects.pack')
    records = {entry: data[offset:offset + length] for entry, (offset, length) in index.items()}
    added = 0
    from patch_quest_catalog import PORTED_SCRIPT_CHESTS  # 4.1237 the ported scripts' chests
    for entry in sorted(set(event_respawn_entries()) | set(smart_respawn_entries()) | set(item_object_entries(catalog)) |
                        PORTED_SCRIPT_CHESTS | FIREWORK_SHOW_OBJECTS):
        if entry not in records and entry in templates:
            records[entry] = record(templates[entry], addons.get(entry))
            added += 1
    write_keyed(catalog / 'objects.pack', records)
    fingerprint = refresh_manifest(catalog)
    return {'added': added, 'objects': len(records), 'fingerprint': fingerprint}


def record(template, addon):
    name = template['name'].encode('utf-8')[:MAX_NAME]
    data = [int(template['data%d' % i]) & 0xffffffff for i in range(24)]
    return (struct.pack('<IIfI', template['type'], template['displayid'], float(template['size']), (addon['flags'] if addon else 0) & 0xffffffff) +
            struct.pack('<H', len(name)) + name + struct.pack('<24I', *data))


def patch(catalog: Path, tables, spells, static_entries=STATIC_GAMEPLAY_ENTRIES):
    templates = {r['entry']: r for r in tables['gameobject_template']}
    addons = {r['entry']: r for r in tables['gameobject_template_addon']}
    wanted = summoned_entries(tables, spells)
    counts = Counter()
    records = {}
    gossip_go_entries = {r['entry'] for r in tables['gameobject_template']
                         if r['type'] == 2 and r.get('data3', 0)}
    queue = sorted({entry for _, entry in wanted} | set(static_entries) | gossip_go_entries)
    while queue:
        entry = queue.pop()
        if entry in records:
            continue
        template = templates.get(entry)
        if template is None:
            counts['missing'] += 1
            continue
        records[entry] = record(template, addons.get(entry))
        counts['type%d' % template['type']] += 1
        linked = LINKED_TRAP_FIELD.get(template['type'])
        if linked is not None and int(template['data%d' % linked]) > 0:
            counts['linkedTraps'] += 1
            queue.append(int(template['data%d' % linked]))
    write_keyed(catalog / 'objects.pack', records)
    fingerprint = refresh_manifest(catalog)
    return {'objects': len(records), 'rowEntries': len({e for (kind, e) in wanted if kind == 'row'}),
            'spellEntries': len({e for (kind, e) in wanted if kind == 'spell'}),
            'classEntries': len({e for (kind, e) in wanted if kind == 'class'}),
            'staticEntries': len(set(static_entries) & records.keys()),
            'gossipGameObjectEntries': len(gossip_go_entries & records.keys()),
            **dict(sorted(counts.items())), 'fingerprint': fingerprint}


def merge_gossip_gameobjects(catalog: Path, tables):
    """Carry the SQL templates for GO owners whose data3 names a gossip menu.

    This is DBC-independent: the menu owner pack and the object template are
    both server SQL facts, and the runtime needs the template when drawing the
    placed object as well as when preparing its conversation.
    """
    templates = {r['entry']: r for r in tables['gameobject_template']
                 if r['type'] == 2 and r.get('data3', 0)}
    addons = {r['entry']: r for r in tables['gameobject_template_addon']
              if r['entry'] in templates}
    data, index = keyed_pack_index(catalog / 'objects.pack')
    records = {entry: data[offset:offset + length]
               for entry, (offset, length) in index.items()}
    added = 0
    for entry, template in sorted(templates.items()):
        expected = record(template, addons.get(entry))
        if entry in records:
            if records[entry] != expected:
                raise ValueError('existing gossip gameobject %d conflicts with pinned SQL' % entry)
        else:
            records[entry] = expected
            added += 1
    write_keyed(catalog / 'objects.pack', records)
    fingerprint = refresh_manifest(catalog)
    type_counts = Counter(row[0] for row in catalog_objects(catalog).values())
    return {'added': added, 'gossipGameObjectEntries': len(templates),
            'objects': len(records), **{'type%d' % kind: count for kind, count in sorted(type_counts.items())},
            'fingerprint': fingerprint}


def catalog_objects(catalog: Path):
    """What the catalog's objects.pack carries: entry -> (type, displayId, size, flags, name, data[24])."""
    out = {}
    if not (catalog / 'objects.pack').exists():
        return out
    data, index = keyed_pack_index(catalog / 'objects.pack')
    for entry, (offset, length) in index.items():
        at = offset
        kind, display, size, flags = struct.unpack_from('<IIfI', data, at); at += 16
        n, = struct.unpack_from('<H', data, at); at += 2
        name = data[at:at + n].decode('utf-8'); at += n
        values = struct.unpack_from('<24I', data, at); at += 96
        assert at == offset + length
        out[entry] = (kind, display, size, flags, name, [as_int(v) for v in values])
    return out


def merge_arathi_static(catalog: Path, tables):
    """Add only pinned AB templates, preserving every existing object blob.

    This path needs the pinned SQL snapshot but deliberately does not need the
    user's original Spell.dbc: AB static objects are not spell discoveries.
    """
    templates = {}
    for row in tables['gameobject_template']:
        if row['entry'] in ARATHI_STATIC_ENTRIES:
            if row['entry'] in templates:
                raise ValueError('duplicate Arathi template %d' % row['entry'])
            templates[row['entry']] = row
    if templates.keys() != ARATHI_STATIC_ENTRIES:
        raise ValueError('pinned SQL is missing Arathi templates: %s' %
                         sorted(ARATHI_STATIC_ENTRIES - templates.keys()))
    addons = {}
    for row in tables['gameobject_template_addon']:
        if row['entry'] in ARATHI_STATIC_ENTRIES:
            if row['entry'] in addons:
                raise ValueError('duplicate Arathi addon %d' % row['entry'])
            addons[row['entry']] = row

    data, index = keyed_pack_index(catalog / 'objects.pack')
    records = {entry: data[offset:offset + length]
               for entry, (offset, length) in index.items()}
    added = 0
    for entry in sorted(ARATHI_STATIC_ENTRIES):
        expected = record(templates[entry], addons.get(entry))
        if entry in records:
            if records[entry] != expected:
                raise ValueError('existing object %d conflicts with pinned SQL' % entry)
        else:
            records[entry] = expected
            added += 1
    write_keyed(catalog / 'objects.pack', records)
    fingerprint = refresh_manifest(catalog)
    return {'added': added, 'arathiEntries': len(ARATHI_STATIC_ENTRIES),
            'objects': len(records), 'fingerprint': fingerprint}


def refresh_objects_row(catalog: Path) -> int:
    """The objects.pack row and the fingerprint only (patch_reputation_catalog's rule); the other rows stay."""
    import hashlib
    from patch_reputation_catalog import encode
    manifest = json.loads((catalog / 'manifest.json').read_text())
    pack = catalog / 'objects.pack'
    manifest['files']['objects.pack'] = {'bytes': pack.stat().st_size, 'sha256': hashlib.sha256(pack.read_bytes()).hexdigest()}
    base = dict(manifest); base.pop('fingerprint', None)
    manifest['fingerprint'] = int.from_bytes(hashlib.sha256(encode(base)).digest()[:4], 'little') or 1
    (catalog / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n')
    return manifest['fingerprint']


def merge_battleground_static(catalog: Path, tables):
    """4.948 every battleground and arena static template, preserving every existing object blob."""
    templates = {r['entry']: r for r in tables['gameobject_template'] if r['entry'] in STATIC_BATTLEGROUND_ENTRIES}
    if templates.keys() != STATIC_BATTLEGROUND_ENTRIES:
        raise ValueError('pinned SQL is missing battleground templates: %s' %
                         sorted(STATIC_BATTLEGROUND_ENTRIES - templates.keys()))
    addons = {r['entry']: r for r in tables['gameobject_template_addon'] if r['entry'] in STATIC_BATTLEGROUND_ENTRIES}
    data, index = keyed_pack_index(catalog / 'objects.pack')
    records = {entry: data[offset:offset + length] for entry, (offset, length) in index.items()}
    added = 0
    for entry in sorted(STATIC_BATTLEGROUND_ENTRIES):
        expected = record(templates[entry], addons.get(entry))
        if entry in records:
            if records[entry] != expected:
                raise ValueError('existing object %d conflicts with pinned SQL' % entry)
        else:
            records[entry] = expected
            added += 1
    write_keyed(catalog / 'objects.pack', records)
    fingerprint = refresh_objects_row(catalog)
    type_counts = Counter(row[0] for row in catalog_objects(catalog).values())
    return {'added': added, 'battlegroundEntries': len(STATIC_BATTLEGROUND_ENTRIES), 'objects': len(records),
            **{'type%d' % kind: count for kind, count in sorted(type_counts.items())}, 'fingerprint': fingerprint}


def merge_sunken_temple_static(catalog: Path, tables):
    """Carry the map-script-summoned Sunken Temple objects without client DBCs."""
    templates = {r['entry']: r for r in tables['gameobject_template']
                 if r['entry'] in SUNKEN_TEMPLE_STATIC_ENTRIES}
    if templates.keys() != SUNKEN_TEMPLE_STATIC_ENTRIES:
        raise ValueError('pinned SQL is missing Sunken Temple templates: %s' %
                         sorted(SUNKEN_TEMPLE_STATIC_ENTRIES - templates.keys()))
    addons = {r['entry']: r for r in tables['gameobject_template_addon']
              if r['entry'] in SUNKEN_TEMPLE_STATIC_ENTRIES}
    data, index = keyed_pack_index(catalog / 'objects.pack')
    records = {entry: data[offset:offset + length]
               for entry, (offset, length) in index.items()}
    added = 0
    for entry in sorted(SUNKEN_TEMPLE_STATIC_ENTRIES):
        expected = record(templates[entry], addons.get(entry))
        if entry in records:
            if records[entry] != expected:
                raise ValueError('existing Sunken Temple object %d conflicts with pinned SQL' % entry)
        else:
            records[entry] = expected
            added += 1
    write_keyed(catalog / 'objects.pack', records)
    fingerprint = refresh_manifest(catalog)
    type_counts = Counter(row[0] for row in catalog_objects(catalog).values())
    return {'added': added, 'sunkenTempleEntries': len(SUNKEN_TEMPLE_STATIC_ENTRIES),
            'objects': len(records), **{'type%d' % kind: count for kind, count in sorted(type_counts.items())},
            'fingerprint': fingerprint}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dbc', type=Path, nargs='?', help='directory containing the WotLK 3.3.5a Spell.dbc')
    parser.add_argument('--script-archive', type=Path, default=HERE / 'world_script_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/OBJECT_CATALOG_REPORT.json')
    parser.add_argument('--arathi-static-only', action='store_true',
                        help='merge pinned Arathi Basin static templates without Spell.dbc discovery')
    parser.add_argument('--gossip-gameobjects-only', action='store_true',
                        help='merge pinned GO gossip templates without Spell.dbc discovery')
    parser.add_argument('--battleground-static-only', action='store_true',
                        help='merge every pinned battleground and arena static template without Spell.dbc discovery')
    parser.add_argument('--event-objects-only', action='store_true',
                        help='merge the event-respawned templates (EVENT_SCRIPT_REPORT.json) without Spell.dbc discovery')
    parser.add_argument('--sunken-temple-static-only', action='store_true',
                        help='merge pinned Sunken Temple script-spawn templates without Spell.dbc discovery')
    args = parser.parse_args()
    tables = load_tables(args.script_archive)
    if args.arathi_static_only:
        result = merge_arathi_static(args.catalog, tables)
        print(json.dumps(result))
        return
    if args.battleground_static_only:
        result = merge_battleground_static(args.catalog, tables)
        report = json.loads(args.output_report.read_text())
        report.update({k: v for k, v in result.items() if k.startswith('type') or k == 'objects'})
        report['staticEntries'] = len(STATIC_GAMEPLAY_ENTRIES)
        report['battlegroundEntries'] = result['battlegroundEntries']
        args.output_report.write_text(json.dumps(report, indent=1) + '\n')
        print(json.dumps(result))
        return
    if args.event_objects_only:
        result = merge_event_objects(args.catalog, tables)
        report = json.loads(args.output_report.read_text())
        report['objects'] = result['objects']
        # 4.1747 keep the per-type counts coherent with the merged pack too (the event objects add types the full pass
        # counted before the merge, so typeN lagged the pack: test_object_catalog's 88 != 84).
        for key in [k for k in report if k.startswith('type') and k[4:].isdigit()]:
            del report[key]
        report.update({'type%d' % kind: count for kind, count in
                       sorted(Counter(row[0] for row in catalog_objects(args.catalog).values()).items())})
        report['eventEntries'] = len(event_respawn_entries())
        args.output_report.write_text(json.dumps(report, indent=1) + '\n')
        print(json.dumps(result))
        return
    if args.gossip_gameobjects_only:
        result = merge_gossip_gameobjects(args.catalog, tables)
        args.output_report.write_text(json.dumps(result, indent=1) + '\n')
        print(json.dumps(result))
        return
    if args.sunken_temple_static_only:
        result = merge_sunken_temple_static(args.catalog, tables)
        # Keep the report coherent with the merged pack; the normal full
        # generator reproduces the same data when Spell.dbc is available.
        report = json.loads(args.output_report.read_text())
        report.update({k: v for k, v in result.items() if k.startswith('type') or k == 'objects'})
        report['staticEntries'] = len(STATIC_GAMEPLAY_ENTRIES)
        report['sunkenTempleEntries'] = result['sunkenTempleEntries']
        args.output_report.write_text(json.dumps(report, indent=1) + '\n')
        print(json.dumps(result))
        return
    if args.dbc is None:
        parser.error('dbc is required unless a DBC-free static or gossip merge is selected')
    result = patch(args.catalog, tables, spell_table(args.dbc))
    args.output_report.write_text(json.dumps(result, indent=1) + '\n')
    print(json.dumps(result))


if __name__ == '__main__':
    main()
