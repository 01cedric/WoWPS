#!/usr/bin/env python3
"""P4 spell_proc HitMask rows (AzerothCore 4e80596, the pinned database with its updates applied).

SpellMgr::CanSpellTriggerProcOnEvent compares the event's hit mask (PROC_HIT_NORMAL 0x1, CRITICAL 0x2, MISS 0x4, FULL_RESIST
0x8, DODGE 0x10, PARRY 0x20, BLOCK 0x40, EVADE 0x80, IMMUNE 0x100, DEFLECT 0x200, ABSORB 0x400, REFLECT 0x800, INTERRUPT
0x1000, FULL_BLOCK 0x2000) with the row's HitMask; a row without one takes the defaults (a taken hit: NORMAL | CRITICAL).
Every row of a non-zero HitMask is written, a negative SpellId (the row of every rank: SpellMgr::LoadSpellProcs walks the
rank chain) as its first rank with `ranked` 1. The decoder reads it for a worn item's or set's proc aura
(LocalSpellDefinition::itemProcHitMask). Output include/game/local_spell_proc_hit_masks_generated.inc:
{spell, hitMask, ranked}, sorted by spell. A rerun writes the same file.

Usage: generate_spell_proc_hit_masks.py --azerothcore <checkout>
"""
import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from build_updated_source_archives import PinnedWorld  # noqa: E402
from import_azerothcore import sql_rows  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--azerothcore', type=Path, required=True)
    ap.add_argument('--include', type=Path, default=HERE.parent.parent / 'include/game')
    a = ap.parse_args()
    rows = {}
    for r in sql_rows(PinnedWorld(a.azerothcore) / 'spell_proc.sql', 'spell_proc'):
        mask = int(r.get('hitmask', 0)) & 0xffffffff
        if not mask:
            continue
        spell = int(r['spellid'])
        rows[abs(spell)] = (mask, 1 if spell < 0 else 0)
    lines = [f'// AzerothCore {PIN} spell_proc rows of a non-zero HitMask (spell, hit mask, ranked: the row of every rank); sorted.']
    lines += [f'{{{s}u,0x{m:x}u,{k}u}},' for s, (m, k) in sorted(rows.items())]
    (a.include / 'local_spell_proc_hit_masks_generated.inc').write_text('\n'.join(lines) + '\n')
    print(len(rows), 'rows')


if __name__ == '__main__':
    main()
