#!/usr/bin/env python3
"""4.1955 Package 19 audio: every PlaySound name the original 3.3.5a interface asks for, against SoundEntries.dbc.

The interface plays its sounds by name - PlaySound("igMainMenuOpen") - and the client finds the row of
SoundEntries.dbc whose Name matches, case-insensitive, and plays one of its files. This client resolves them the same
way (audio::UiSoundManager::playByName: 3.3.5a layout 0 ID, 1 SoundType, 2 Name, 3..12 File[0..9], 23 DirectoryBase;
the first row of a name that names a file). A name with no such row is a sound the original interface waits on in vain.

Counted: every string literal passed to PlaySound in the interface's Lua and XML, comments stripped - including the
literals of a conditional argument (`isChecked and "a" or "b"`). A numeric argument is a SoundEntries id and is checked
as one. StaticPopup.lua's PlaySound(info.sound) plays the `sound = "..."` field of a StaticPopupDialogs entry, so those
fields are read as names of that call site. Any other non-literal argument is listed apart with its site.

A name the client's own SoundEntries.dbc does not hold is listed as having no row: the original client plays nothing
for it either (AlarmClockWarning1 is one - the table has AlarmClockWarning2 and 3 only).

Both inputs are the user's own client data and are not in this repository:
  --interface DIR   FrameXML and the Blizzard_* addons, extracted from the interface MPQs (Interface: 30300)
  --dbc DIR         the client's DBFilesClient directory (SoundEntries.dbc), or WOWPS_DBC_DIR

usage: ui_sound_name_census.py --interface DIR [--dbc DIR] [--list] [--report FILE]
"""
import argparse
import json
import os
import re
import struct
from pathlib import Path

PLAY = re.compile(r'\bPlaySound\s*\(\s*(?:"([^"]*)"|\'([^\']*)\'|([^)]*))\)')


def strip_lua_comments(text: str) -> str:
    text = re.sub(r'--\[(=*)\[.*?\]\1\]', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)
    return re.sub(r'--[^\n]*', '', text)


def sound_entries(dbc_dir: Path):
    """SoundEntries names (upper-cased) that name at least one file, and those that name none."""
    raw = (dbc_dir / 'SoundEntries.dbc').read_bytes()
    magic, records, fields, size, strings = struct.unpack_from('<4s4I', raw, 0)
    if magic != b'WDBC' or fields < 24:
        raise SystemExit(f'SoundEntries.dbc: unexpected header {magic!r}, {fields} fields')
    table = raw[20 + records * size:]

    def string(off):
        end = table.find(b'\0', off)
        return table[off:end].decode('utf-8', 'replace')

    playable, silent, all_ids = {}, set(), set()
    for r in range(records):
        row = struct.unpack_from(f'<{fields}I', raw, 20 + r * size)
        all_ids.add(row[0])
        name = string(row[2]).upper()
        if not name:
            continue
        files = [string(row[f]) for f in range(3, 13) if row[f]]
        files = [f for f in files if f]
        if files:
            playable.setdefault(name, row[0])
        else:
            silent.add(name)
    return playable, silent - set(playable), all_ids


LITERAL = re.compile(r'"([^"]*)"|\'([^\']*)\'')
POPUP_SOUND = re.compile(r'^\s*sound\s*=\s*"([^"]*)"', re.M)


def asked(interface: Path):
    names, ids, dynamic = {}, {}, []
    for p in sorted(interface.rglob('*')):
        if not (p.is_file() and p.suffix in ('.lua', '.xml')):
            continue
        text = strip_lua_comments(p.read_text(errors='replace'))
        for i, line in enumerate(text.splitlines(), 1):
            for m in PLAY.finditer(line):
                where = f'{p.relative_to(interface)}:{i}'
                literal = m.group(1) if m.group(1) is not None else m.group(2)
                if literal is not None:
                    names.setdefault(literal.upper(), []).append(where)
                    continue
                arg = m.group(3).strip()
                if not arg:
                    continue
                if arg.isdigit():
                    ids.setdefault(int(arg), []).append(where)
                elif LITERAL.search(arg):
                    for lm in LITERAL.finditer(arg):
                        names.setdefault((lm.group(1) or lm.group(2) or '').upper(), []).append(where)
                elif p.name == 'StaticPopup.lua' and arg == 'info.sound':
                    for sm in POPUP_SOUND.finditer(text):
                        names.setdefault(sm.group(1).upper(), []).append(where + ' (StaticPopupDialogs sound)')
                else:
                    dynamic.append((where, arg))
    names.pop('', None)
    return names, ids, dynamic


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('--interface', required=True)
    ap.add_argument('--dbc', default=os.environ.get('WOWPS_DBC_DIR'))
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--report', type=Path)
    a = ap.parse_args()
    if not a.dbc:
        raise SystemExit('give --dbc or WOWPS_DBC_DIR')
    names, ids, dynamic = asked(Path(a.interface))
    if not names:
        raise SystemExit('no PlaySound literals under ' + a.interface)
    playable, silent, all_ids = sound_entries(Path(a.dbc))
    missing_ids = sorted(i for i in ids if i not in all_ids)
    resolved = sorted(n for n in names if n in playable)
    no_file = sorted(n for n in names if n in silent)
    missing = sorted(n for n in names if n not in playable and n not in silent)
    calls = sum(len(v) for v in names.values())
    print(f'PlaySound names {len(names)} ({calls} call sites); resolved {len(resolved)} '
          f'({100.0 * len(resolved) / len(names):.2f}%); row without a file {len(no_file)}; no row {len(missing)}; '
          f'ids {len(ids)} (missing {len(missing_ids)}); other non-literal call sites {len(dynamic)}')
    if a.list:
        for n in no_file:
            print(f'  no file  {n:32s} {names[n][0]}')
        for n in missing:
            print(f'  no row   {n:32s} {names[n][0]}')
        for i in missing_ids:
            print(f'  no id    {i:<32d} {ids[i][0]}')
        for where, arg in dynamic:
            print(f'  dynamic  {where:44s} PlaySound({arg})')
    if a.report:
        a.report.write_text(json.dumps({
            'names': len(names), 'resolved': len(resolved), 'rowWithoutFile': no_file, 'noRow': missing,
            'ids': sorted(ids), 'missingIds': missing_ids,
            'dynamic': [{'site': w, 'argument': g} for w, g in dynamic],
            'rowIds': {n: playable[n] for n in resolved}}, indent=1))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
