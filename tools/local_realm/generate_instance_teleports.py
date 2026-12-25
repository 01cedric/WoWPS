#!/usr/bin/env python3
"""4.1705 instance teleporters a player uses, from AzerothCore 4e80596 data (no C++ script involved).

GameObject::Use of a GAMEOBJECT_TYPE_SPELLCASTER (22, data0) or a GOOBER (10, data10) casts its spell at the user; a
gossip option whose SMART_EVENT_GOSSIP_SELECT (62) row has SMART_ACTION_INVOKER_CAST (134) makes the chooser cast it. When
that spell's only effect is SPELL_EFFECT_TELEPORT_UNITS (5) to TARGET_DEST_DB (spell_target_position) on the map the
object or creature stands on, the cast is a near teleport of the user - what local_instance_teleporters.inc runs for the
rows below. A spell with further effects and the teleporters already ported by hand are left out.

P16 a destination on an instance map that every spawn of the object or creature lies outside (the Portal to Inner Maraudon
in Desolace, the Orb of Command and Lothos Riftwaker in Blackrock Mountain): Player::TeleportTo to another map is an instance
entry - MapMgr::PlayerCannotEnter and the instance's binding, as an entrance trigger (LocalGameplay::enterInstanceAt) - in
the *_ENTRIES sections, the same row layouts.

Output: include/game/local_instance_teleports_generated.inc
  LOCAL_INSTANCE_GO_TELEPORTS     {object entry, spell, map, x, y, z, o}
  LOCAL_INSTANCE_GOSSIP_TELEPORTS {source (0 creature, 1 object), entry, menu, option, spell, map, x, y, z, o}
  LOCAL_INSTANCE_GO_ENTRIES / LOCAL_INSTANCE_GOSSIP_ENTRIES (P16) the cross-map rows

Usage: generate_instance_teleports.py <client dbc directory> --azerothcore <checkout>
"""
from __future__ import annotations
import argparse, struct, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows as _rows  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
OUT = ROOT / 'include/game/local_instance_teleports_generated.inc'
HAND_PORTED = {28444, 64014, 64024, 64025, 64028, 64029, 64030, 64031, 64032, 65042,
               70781, 70856, 70857, 70858, 70859, 70860, 70861}  # local_instance_teleporters.inc (4.1633)
EFFECT_TELEPORT_UNITS, TARGET_DEST_DB = 5, 17
# P14 F5 the Sunwell Plateau's teleporter creatures cast a scripted spell at the chooser (SMART_ACTION_CAST at the invoker: Teleport to Apex Point
# 46877, spell_sunwell_teleport) whose SCRIPT_EFFECT makes the hit PLAYER cast the teleport at itself (46881 ...): the same near teleport of the user.
SCRIPT_TELEPORTS = {46877: 46881, 46879: 46883, 46880: 46884}


def rows(path, table):
    return list(_rows(path, table))


def archive_rows(archive, table):
    """P14 the table from the realm's source archive (the pinned base dumps with the data/sql/updates files applied)."""
    import tarfile
    import tempfile
    with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / archive) as tar:
        tar.extract(table + '.sql', directory, filter='data')
        return list(_rows(Path(directory) / (table + '.sql'), table))


def spell_rows(directory: Path):
    blob = (directory / 'Spell.dbc').read_bytes()
    _, count, fields, size, _ = struct.unpack_from('<4s4I', blob)
    return {r[0]: r for r in (struct.unpack_from(f'<{fields}I', blob, 20 + i * size) for i in range(count))}


def teleport_spells(dbc_dir: Path, base: Path):
    """spell -> (map, x, y, z, o) of a spell whose one effect is TELEPORT_UNITS to its spell_target_position row."""
    spells = spell_rows(dbc_dir)
    dest = {(r['id'], r['effectindex']): (r['mapid'], r['positionx'], r['positiony'], r['positionz'], r['orientation'])
            for r in rows(base / 'spell_target_position.sql', 'spell_target_position')}
    out = {}
    for sid, r in spells.items():
        effects = [k for k in range(3) if r[71 + k]]
        if len(effects) != 1 or r[71 + effects[0]] != EFFECT_TELEPORT_UNITS:
            continue
        k = effects[0]
        if TARGET_DEST_DB not in (r[86 + k], r[89 + k]) or (sid, k) not in dest:
            continue
        out[sid] = dest[(sid, k)]
    return out


def collect(dbc_dir: Path, ac: Path):
    base = ac / 'data/sql/base/db_world'
    tele = teleport_spells(dbc_dir, base)
    instance_maps = {r['map'] for r in rows(base / 'instance_template.sql', 'instance_template')}
    go_maps, cr_maps = {}, {}
    for g in rows(base / 'gameobject.sql', 'gameobject'):
        go_maps.setdefault(g['id'], set()).add(g['map'])
    for c in rows(base / 'creature.sql', 'creature') + archive_rows('world_source_sql.tar.gz', 'creature'):
        cr_maps.setdefault(c['id1'], set()).add(c['map'])

    def same_map(maps, spell):
        return spell in tele and spell not in HAND_PORTED and maps and maps == {tele[spell][0]} and tele[spell][0] in instance_maps

    # P16 Map.dbc InstanceType (field 2): a cross-map entry leads into a dungeon (1) or raid (2); a battleground's own
    # teleporters (the Isle of Conquest's) belong to its battleground port.
    blob = (dbc_dir / 'Map.dbc').read_bytes()
    _, count, fields, size, _ = struct.unpack_from('<4s4I', blob)
    dungeon_maps = {r[0] for r in (struct.unpack_from(f'<{fields}I', blob, 20 + i * size) for i in range(count)) if r[2] in (1, 2)}

    def cross_map(maps, spell):  # P16 every spawn outside the destination dungeon or raid map
        return spell in tele and spell not in HAND_PORTED and maps and tele[spell][0] not in maps and \
            tele[spell][0] in instance_maps and tele[spell][0] in dungeon_maps

    go_rows, go_entries = [], []
    for t in rows(base / 'gameobject_template.sql', 'gameobject_template'):
        spell = t['data0'] if t['type'] == 22 else t['data10'] if t['type'] == 10 else 0
        if t['type'] == 10 and (t['data1'] or t['data2'] or t['data12']):
            continue  # a quest-gated goober, one with an event or a linked trap: not a plain teleporter
        if spell and not t['scriptname'] and not t['ainame']:
            if same_map(go_maps.get(t['entry']), spell):
                go_rows.append((t['entry'], spell, *tele[spell]))
            elif cross_map(go_maps.get(t['entry']), spell):
                go_entries.append((t['entry'], spell, *tele[spell]))
    gossip_rows, gossip_entries = [], []
    # P14 the gossip rows the update files added (the Sunwell Plateau's Archmage Kalecgos-side teleporter 37523: Teleport to the
    # Sunwell Plateau 70746), and the INVOKER_CAST a gossip-select row reaches through its LINK (SmartScript::ProcessEvent runs
    # the linked rows of an event with the same invoker): the cast row of the chain stands for the select row.
    smart = rows(base / 'smart_scripts.sql', 'smart_scripts') + archive_rows('world_script_source_sql.tar.gz', 'smart_scripts')
    by_id = {(s['source_type'], s['entryorguid'], s['id']): s for s in smart}
    selects = []
    for s in smart:
        if s['event_type'] != 62 or s['source_type'] not in (0, 1) or s['entryorguid'] <= 0:
            continue
        seen, row = set(), s
        while row is not None and id(row) not in seen:
            seen.add(id(row))
            if row['action_type'] == 134 or (row['action_type'] == 11 and row['target_type'] == 7 and row['action_param1'] in SCRIPT_TELEPORTS):
                selects.append((s, row))
            row = by_id.get((row['source_type'], row['entryorguid'], row['link'])) if row['link'] else None
    for s, cast in selects:
        spell = SCRIPT_TELEPORTS.get(cast['action_param1'], cast['action_param1']) if cast['action_type'] == 11 else cast['action_param1']
        maps = (cr_maps if s['source_type'] == 0 else go_maps).get(s['entryorguid'])
        row = (s['source_type'], s['entryorguid'], s['event_param1'], s['event_param2'], spell)
        if same_map(maps, spell):
            gossip_rows.append((*row, *tele[spell]))
        elif cross_map(maps, spell):
            gossip_entries.append((*row, *tele[spell]))
    return sorted(set(go_rows)), sorted(set(gossip_rows)), sorted(set(go_entries)), sorted(set(gossip_entries))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('dbc', type=Path)
    p.add_argument('--azerothcore', type=Path, required=True)
    a = p.parse_args()
    go_rows, gossip_rows, go_entries, gossip_entries = collect(a.dbc, a.azerothcore)
    f = lambda v: '%.4ff' % v
    lines = ['// AzerothCore ' + PIN + ' instance teleporters (gameobject_template spells, gossip-select INVOKER_CAST rows) whose spell is',
             '// one TELEPORT_UNITS to spell_target_position on the same instance map; generated by tools/local_realm/generate_instance_teleports.py.',
             '#ifdef LOCAL_INSTANCE_GO_TELEPORTS']
    lines += ['{%du,%du,%du,%s,%s,%s,%s},' % (e, s, m, f(x), f(y), f(z), f(o)) for e, s, m, x, y, z, o in go_rows]
    lines += ['#endif', '#ifdef LOCAL_INSTANCE_GOSSIP_TELEPORTS']
    lines += ['{%du,%du,%du,%du,%du,%du,%s,%s,%s,%s},' % (st, e, menu, opt, s, m, f(x), f(y), f(z), f(o))
              for st, e, menu, opt, s, m, x, y, z, o in gossip_rows]
    lines += ['#endif', '#ifdef LOCAL_INSTANCE_GO_ENTRIES']
    lines += ['{%du,%du,%du,%s,%s,%s,%s},' % (e, s, m, f(x), f(y), f(z), f(o)) for e, s, m, x, y, z, o in go_entries]
    lines += ['#endif', '#ifdef LOCAL_INSTANCE_GOSSIP_ENTRIES']
    lines += ['{%du,%du,%du,%du,%du,%du,%s,%s,%s,%s},' % (st, e, menu, opt, s, m, f(x), f(y), f(z), f(o))
              for st, e, menu, opt, s, m, x, y, z, o in gossip_entries]
    lines += ['#endif']
    OUT.write_text('\n'.join(lines) + '\n')
    print(f'{len(go_rows)} object teleporters, {len(gossip_rows)} gossip teleports, '
          f'{len(go_entries)} object / {len(gossip_entries)} gossip instance entries')


if __name__ == '__main__':
    main()
