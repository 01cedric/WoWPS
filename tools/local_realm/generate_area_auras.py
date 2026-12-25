#!/usr/bin/env python3
"""The remaining spell_area auras (4.1601).

AzerothCore's spell_area gives a character the auras of the rows that fit it
(SpellArea::IsFitToRequirements: the zone or area, race, gender, the status of
a start and an end quest, an aura held or not): Player::UpdateZoneDependentAuras
and UpdateAreaDependentAuras cast an autocast row's spell on entering, and
SpellInfo::CheckLocation removes an aura of a spell with spell_area rows once
no row of the character's zone or area fits any more.

The realm already carries three kinds of these rows elsewhere:
- the phase spells (SPELL_AURA_PHASE; tools/local_realm/patch_phase_catalog.py,
  phaseareas.idx),
- the invisibility detections (generate_creature_invisibility.py),
- the consumables' area-bound buffs and their marker auras
  (generate_item_area_buffs.py),
plus the Wintergrasp spells its battlefield runs (57940, 58730).

This tool writes every other spell_area row to
include/game/local_area_auras_generated.inc:
  {spell, area, questStart, questStartStatus, questEnd, questEndStatus,
   auraSpell, raceMask, gender, autocast}, sorted; a rerun writes the same file.
Which of the spells the realm can hold is the spell import's decision
(local_spell_import.hpp decodes each as a triggered aura and keeps it only when
its effects are supported); the runtime (LocalGameplay updateAreaAuras) casts
and removes the kept ones.

Usage: generate_area_auras.py <client dbc directory>
"""
from __future__ import annotations
import re, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from patch_phase_catalog import spell_area_rows, phase_masks  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
ROOT = HERE.parent.parent
# Wintergrasp's battlefield owns these (local_wintergrasp*.inc): Essence of Wintergrasp, its Restricted Flight Area.
BATTLEFIELD_SPELLS = {57940, 58730}


def carried_elsewhere():
    out = set(BATTLEFIELD_SPELLS)
    inv = (ROOT / 'include/game/local_creature_invisibility_generated.inc').read_text()
    seg = inv[inv.find('LOCAL_AREA_INVIS_DETECT_ROWS'):]
    out |= {int(x) for x in re.findall(r'^\s*\{(\d+)u', seg, re.M)}
    buffs = (ROOT / 'include/game/local_item_area_buffs_generated.inc').read_text()
    for m in re.finditer(r'^\{(\d+)u,(\d+)u,', buffs, re.M):
        out.add(int(m.group(1)))
        out.add(int(m.group(2)))
    return out


def linked_auras():
    """4.1854 spell_linked_spell rows of type 2 (SPELL_LINK_AURA) with a positive trigger and effect: (trigger, effect)."""
    import tarfile
    import tempfile
    from import_azerothcore import sql_rows
    with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'spell_rules_source_sql.tar.gz') as tar:
        tar.extract('spell_linked_spell.sql', directory, filter='data')
        return [(r['spell_trigger'], r['spell_effect']) for r in sql_rows(Path(directory) / 'spell_linked_spell.sql', 'spell_linked_spell')
                if r['type'] == 2 and r['spell_trigger'] > 0 and r['spell_effect'] > 0]


def area_quest_completes(dbc: Path, spells):
    """4.1647 spell -> quest of the spells (of the given set) whose only effect is QUEST_COMPLETE (16) at TARGET_UNIT_CASTER
    (or no target), unscripted (no spell_script_names entry, no spell_scripts row)."""
    import tarfile
    from patch_vehicle_catalog import dbc_rows
    from generate_npc_spell_profiles import spell_script_names
    rows = dbc_rows(dbc / 'Spell.dbc')
    scripted = set(spell_script_names())
    with tarfile.open(HERE / 'spell_script_source_sql.tar.gz') as tar:
        text = tar.extractfile('spell_scripts.sql').read().decode('utf-8', 'replace')
    script_rows = {int(m.group(1)) for m in re.finditer(r'\((\d+),', text)}
    out = {}
    for spell in sorted(spells):
        row = rows.get(spell)
        if row is None or spell in scripted or spell in script_rows:
            continue
        effects = [k for k in range(3) if row[71 + k]]
        if len(effects) == 1 and row[71 + effects[0]] == 16 and row[86 + effects[0]] in (0, 1) and not row[89 + effects[0]] and row[110 + effects[0]]:
            out[spell] = row[110 + effects[0]]
    return out


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    masks = phase_masks(Path(sys.argv[1]))
    skip = carried_elsewhere()
    rows = []
    for r in spell_area_rows():
        if r['spell'] in masks or r['spell'] in skip:
            continue
        rows.append((r['spell'], r['area'], r['quest_start'], r['quest_start_status'] & 0xffffffff, r['quest_end'],
                     r['quest_end_status'] & 0xffffffff, r['aura_spell'], r['racemask'] & 0xffffffff, r['gender'] & 0xff,
                     1 if r['autocast'] else 0))
    # 4.1854 spell_linked_spell type 2 (SPELL_LINK_AURA, SpellMgr::LoadSpellLinked; Aura::HandleAuraSpecificMods /
    # Unit::_ApplyAura): applying an aura applies the linked aura with it and removing it removes the linked one. A row's
    # spell with such a positive link gives its linked spell the same rows, so both come and go together - the Dragonmaw
    # Illusion 40214 of Ally of the Netherwing (11013) and its 40216 FORCE_REACTION to the Illidari Dragonmaw (52), which
    # lets the character talk to the Netherwing Ledge Dragonmaw. A linked spell with spell_area rows of its own keeps them.
    own = {r[0] for r in rows} | set(masks) | skip
    linked = {}
    for link in linked_auras():
        linked.setdefault(link[0], []).append(link[1])
    for r in list(rows):
        for target in linked.get(r[0], ()):
            if target not in own and r[9]:  # an autocast row casts the spell; the others' auras come from elsewhere
                rows.append((target,) + r[1:])
    rows = sorted(set(rows))
    out = ['// AzerothCore ' + PIN + ' spell_area rows of the spells no other realm table carries (spell, area, questStart,',
           '// questStartStatus, questEnd, questEndStatus, auraSpell, raceMask, gender, autocast); generated by',
           '// tools/local_realm/generate_area_auras.py.']
    for row in rows:
        out.append('{%du,%du,%du,%du,%du,%du,%d,%du,%du,%s},' % (row[:9] + ('true' if row[9] else 'false',)))
    (ROOT / 'include/game/local_area_auras_generated.inc').write_text('\n'.join(out) + '\n')
    # 4.1647 the rows' spells whose only effect is SPELL_EFFECT_QUEST_COMPLETE (16) at the caster, with no SpellScript and
    # no spell_scripts row: Spell::EffectQuestComplete (Player::AreaExploredOrEventHappens of the MiscValue quest) on the
    # character the row casts it on - the Alcaz Survey Credit 42316 (11142), Locate Mosswalker Quest Complete 54057 (12578).
    # include/game/local_area_quest_completes_generated.inc: {spell, quest}; the runtime's updateAreaAuras credits the
    # quest when an autocast row fits, and patch_quest_catalog.py counts the quest's event as credited.
    completes = area_quest_completes(Path(sys.argv[1]), {r[0] for r in rows})
    lines = ['// 4.1647 spell_area spells whose only effect is SPELL_EFFECT_QUEST_COMPLETE at the caster {spell, quest}; generated by',
             '// tools/local_realm/generate_area_auras.py.']
    lines += ['{%du,%du},' % (spell, quest) for spell, quest in sorted(completes.items())]
    (ROOT / 'include/game/local_area_quest_completes_generated.inc').write_text('\n'.join(lines) + '\n')
    print(f'{len(rows)} rows of {len({r[0] for r in rows})} spells')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
