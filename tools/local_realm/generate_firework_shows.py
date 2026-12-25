#!/usr/bin/env python3
"""P15 the Midsummer Fireworks Spectacular (go_firework_show, Events/firework_show).

AzerothCore's go_firework_show runs on the Cheer Speakers (gameobject 180749) whose spawn row carries the script name: the
show of the speaker's (map, zone) - FireworkShowStore, ten city shows, each a list of launch points and a schedule of
{time in ms, firework object, launch point} - starts at the full hour (minutes 0-11 of the local time, a late start fast-
forwarded) and summons each firework object at its point, which leaves at once (its explosion). Inputs: the AzerothCore
checkout's src/server/scripts/Events/firework_show/*.h (the show data) and data/sql/base/db_world gameobject.sql /
game_event_gameobject.sql (the speakers and their game event). Output:

    include/game/local_firework_shows_generated.inc
        kLocalFireworkSpawns {x, y, z, o} of every show in turn; kLocalFireworkSchedule {ms, object, global point index};
        kLocalFireworkShows {map, zone, schedule begin / end, reveler entries}; kLocalFireworkSpeakers {spawn guid, map,
        x, y, z, game event, show index}.

The speaker's zone (GameObject::GetZoneId) is matched here to the show of its map whose launch points are nearest (every
speaker stands among its city's points; the report line prints the distances). A rerun writes the same file.
"""
from __future__ import annotations
import argparse, math, re, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
SPEAKER = 180749
# firework_show.cpp FireworkShowStore: (map, zone (AreaDefines.h)) -> the show's header.
STORE = [(0, 1, 'Ironforge'), (0, 33, 'BootyBay'), (0, 1497, 'Undercity'), (0, 1519, 'Stormwind'), (1, 141, 'Teldrassil'),
         (1, 1637, 'Orgrimmar'), (1, 1638, 'ThunderBluff'), (530, 3430, 'Silvermoon'), (530, 3557, 'Exodar'),
         (530, 3703, 'Shattrath')]
NUM = r'(-?[0-9.]+)f?'


def enum_values(text):
    return {m.group(1): int(m.group(2)) for m in re.finditer(r'\b([A-Z_0-9]+)\s*=\s*(\d+)', text)}


def parse_show(path, enums):
    text = path.read_text()
    spawns_block = re.search(r'FireworkShowGameobject const \w+\[\]\s*=\s*\{(.*?)\n\};', text, re.S).group(1)
    spawns = [tuple(float(v) for v in m.groups()) for m in
              re.finditer(r'\{\s*' + r'\s*,\s*'.join([NUM] * 8) + r'\s*\}', spawns_block)]
    sched_block = re.search(r'FireworkShowScheduleEntry const \w+\[\]\s*=\s*\{(.*?)\n\};', text, re.S).group(1)
    schedule = [(int(m.group(1)), enums[m.group(2)], int(m.group(3))) for m in
                re.finditer(r'\{\s*(\d+)\s*,\s*([A-Z_0-9]+)\s*,\s*(\d+)\s*\}', sched_block)]
    revelers = re.search(r'\.revelerId\s*=\s*\{([^}]*)\}', text, re.S).group(1)
    reveler_ids = [enums.get(t.strip(), int(t.strip()) if t.strip().isdigit() else 0) for t in revelers.split(',') if t.strip()]
    return spawns, schedule, (reveler_ids + [0, 0])[:2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('azerothcore', type=Path)
    parser.add_argument('--include', type=Path, default=HERE.parent.parent / 'include/game')
    args = parser.parse_args()
    show_dir = args.azerothcore / 'src/server/scripts/Events/firework_show'
    enums = enum_values((show_dir / 'firework_show.h').read_text())
    shows, all_spawns, all_schedule = [], [], []
    for map_id, zone, name in sorted(STORE):
        spawns, schedule, revelers = parse_show(show_dir / f'firework_show_{name}.h', enums)
        base = len(all_spawns)
        all_spawns.extend(spawns)
        begin = len(all_schedule)
        # SpawnNextFirework skips an entry whose point index is past the list (posIdx < size); kept as is, the runtime checks.
        all_schedule.extend((ts, go, base + idx if idx < len(spawns) else 0xffffffff) for ts, go, idx in schedule)
        shows.append((map_id, zone, begin, len(all_schedule), base, len(all_spawns), revelers, name))
    db = args.azerothcore / 'data/sql/base/db_world'
    events = {}
    for r in sql_rows(db / 'game_event_gameobject.sql', 'game_event_gameobject'):
        events.setdefault(r['guid'], r.get('evententry', r.get('eventEntry', 0)))
    speakers, report = [], []
    for r in sorted(sql_rows(db / 'gameobject.sql', 'gameobject'), key=lambda r: r['guid']):
        if r['id'] != SPEAKER or r.get('scriptname') != 'go_firework_show':
            continue
        best = None
        for index, (map_id, zone, begin, end, sb, se, revelers, name) in enumerate(shows):
            if map_id != r['map'] or sb == se:
                continue
            d = min(math.hypot(x - r['position_x'], y - r['position_y']) for x, y, *_ in all_spawns[sb:se])
            if best is None or d < best[0]:
                best = (d, index, name)
        if best is None:
            continue
        report.append(f"{r['guid']}:{best[2]}:{best[0]:.0f}")
        speakers.append((r['guid'], r['map'], r['position_x'], r['position_y'], r['position_z'], events.get(r['guid'], 0), best[1]))
    def f(v):
        text = f'{v:.9g}'
        return text + ('f' if any(c in text for c in '.e') else '.0f')
    out = [f'// AzerothCore {PIN} go_firework_show (src/server/scripts/Events/firework_show) and its Cheer Speakers '
           f'(gameobject 180749, game_event_gameobject); generated by tools/local_realm/generate_firework_shows.py.',
           '// speakers -> show (nearest launch points, yd): ' + ' '.join(report),
           'inline constexpr LocalFireworkSpawn kLocalFireworkSpawns[] = {']
    out += ['{' + ','.join(f(v) for v in s[:4]) + '},' for s in all_spawns]
    out += ['};', 'inline constexpr LocalFireworkScheduleEntry kLocalFireworkSchedule[] = {']
    out += [f'{{{ts}u,{go}u,{idx}u}},' for ts, go, idx in all_schedule]
    out += ['};', 'inline constexpr LocalFireworkShow kLocalFireworkShows[] = {']
    out += [f'{{{m}u,{z}u,{b}u,{e}u,{{{rv[0]}u,{rv[1]}u}}}}, // {name}' for m, z, b, e, sb, se, rv, name in shows]
    out += ['};', 'inline constexpr LocalFireworkSpeaker kLocalFireworkSpeakers[] = {']
    out += [f'{{{g}u,{m}u,{f(x)},{f(y)},{f(z)},{ev}u,{i}u}},' for g, m, x, y, z, ev, i in speakers]
    out += ['};']
    (args.include / 'local_firework_shows_generated.inc').write_text('\n'.join(out) + '\n')
    print({'shows': len(shows), 'spawns': len(all_spawns), 'schedule': len(all_schedule), 'speakers': report})


if __name__ == '__main__':
    main()
