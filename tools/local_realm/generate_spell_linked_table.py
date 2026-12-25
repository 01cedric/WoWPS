#!/usr/bin/env python3
"""3.45: spell_linked_spell of AzerothCore 4e80596 as SpellMgr::LoadSpellLinked keeps it.

- include/game/local_spell_linked_generated.inc: {trigger, effect, type} for
  every row, sorted by trigger, effect and type. `trigger` and `effect` are
  signed as in the table: a negative trigger fires when the aura is removed
  (type 0), a negative effect removes that aura instead of casting it; type 0
  is SPELL_LINK_CAST (Spell::_cast), 1 SPELL_LINK_HIT, 2 SPELL_LINK_AURA.

The table is pinned in spell_linked_source.tar.gz (spell_linked_spell.sql of
the pin; `--build-archive` rebuilds it).
"""
from __future__ import annotations

import argparse
import hashlib
import io
import json
import sys
import tarfile
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402

ARCHIVE = HERE / 'spell_linked_source.tar.gz'
ARCHIVE_SHA256 = '00fabc9c6c38aeb1d5e6e1912cc1539c90ea24a59d332ada2e5e7100f5fdd526'
PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'


def build_archive(sql: Path, archive: Path):
    payload = sql.read_bytes()
    with tarfile.open(archive, 'w:gz', format=tarfile.USTAR_FORMAT) as tar:
        info = tarfile.TarInfo('spell_linked_spell.sql')
        info.size, info.mtime, info.mode, info.uname, info.gname = len(payload), 0, 0o644, '', ''
        tar.addfile(info, io.BytesIO(payload))
    return hashlib.sha256(archive.read_bytes()).hexdigest()


def load_rows():
    data = ARCHIVE.read_bytes()
    if hashlib.sha256(data).hexdigest() != ARCHIVE_SHA256:
        raise ValueError('Unexpected spell_linked_spell source archive')
    with tempfile.TemporaryDirectory() as directory, tarfile.open(ARCHIVE) as tar:
        tar.extractall(directory, filter='data')
        return list(sql_rows(Path(directory) / 'spell_linked_spell.sql', 'spell_linked_spell'))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=HERE.parent.parent / 'include/game')
    parser.add_argument('--report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/SPELL_LINKED_TABLE_REPORT.json')
    parser.add_argument('--build-archive', type=Path, metavar='SPELL_LINKED_SPELL_SQL')
    args = parser.parse_args()
    if args.build_archive:
        print(build_archive(args.build_archive, ARCHIVE))
        return
    rows = sorted((r['spell_trigger'], r['spell_effect'], r['type']) for r in load_rows())
    lines = [f'// AzerothCore {PIN} spell_linked_spell: {{trigger, effect, type}}; sorted.']
    lines += ['{%d,%d,%du},' % row for row in rows]
    (args.output / 'local_spell_linked_generated.inc').write_text('\n'.join(lines) + '\n')
    report = {'sourceCommit': PIN, 'rows': len(rows),
              'byType': {str(t): sum(1 for r in rows if r[2] == t) for t in sorted({r[2] for r in rows})},
              'castLinks': sum(1 for r in rows if r[2] == 0 and r[0] > 0 and r[1] > 0)}
    args.report.write_text(json.dumps(report, indent=1, sort_keys=True) + '\n')
    print(json.dumps(report, sort_keys=True))


if __name__ == '__main__':
    main()
