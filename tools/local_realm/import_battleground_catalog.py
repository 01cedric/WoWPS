#!/usr/bin/env python3
"""Mechanically generate bounded PvP server metadata from pinned AC base SQL.

No SQL execution, no invented DBC rows, no client/hardware acceptance claim.
Client Map/BattlemasterList/PvPDifficulty admission remains a separate join.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import math
from pathlib import Path
from import_azerothcore import PINNED_COMMIT, REPOSITORY, sql_rows


def integer(row, name, maximum=0xFFFFFFFF):
    v = row[name]
    if type(v) is not int or not 0 <= v <= maximum:
        raise ValueError(f"invalid integer {name}: {v!r}")
    return v


def finite(row, name):
    v = row[name]
    if type(v) not in (int, float) or not math.isfinite(v) or abs(v) > 100000:
        raise ValueError(f"invalid finite coordinate {name}: {v!r}")
    return float(v)


def generate(directory):
    tables = {}
    hashes = {}
    for table in ('battleground_template', 'battlemaster_entry', 'game_graveyard'):
        path = directory / (table + '.sql')
        if path.stat().st_size > 5 * 1024 * 1024:
            raise ValueError('oversized source SQL')
        tables[table] = list(sql_rows(path, table))
        if not tables[table] or len(tables[table]) > 20000:
            raise ValueError('invalid source row count')
        hashes[table] = hashlib.sha256(path.read_bytes()).hexdigest()
    templates = []
    ids = set()
    referenced = set()
    for r in tables['battleground_template']:
        identifier = integer(r, 'id')
        if not identifier or identifier in ids or len(ids) >= 32:
            raise ValueError('duplicate/invalid BG ID')
        ids.add(identifier)
        lo, hi = integer(r, 'minlvl', 80), integer(r, 'maxlvl', 80)
        minimum, maximum = integer(r, 'minplayersperteam', 40), integer(r, 'maxplayersperteam', 40)
        start_a, start_h = integer(r, 'alliancestartloc'), integer(r, 'hordestartloc')
        if not lo or lo > hi or minimum > maximum or bool(start_a) != bool(start_h):
            raise ValueError('invalid profile bounds/sites')
        if start_a:
            referenced.update((start_a, start_h))
        templates.append((identifier, minimum, maximum, lo, hi, start_a, start_h,
                          finite(r, 'alliancestarto'), finite(r, 'hordestarto'), integer(r, 'weight', 255)))
    sites = {}
    all_site_ids = set()
    for r in tables['game_graveyard']:
        identifier = integer(r, 'id')
        if not identifier or identifier in all_site_ids:
            raise ValueError('duplicate/invalid source site')
        all_site_ids.add(identifier)
        if identifier in referenced:
            sites[identifier] = (identifier, integer(r, 'map'), finite(r, 'x'), finite(r, 'y'), finite(r, 'z'))
    if sites.keys() != referenced:
        raise ValueError('unresolved BG start site references')
    for r in templates:
        if r[5] and sites[r[5]][1] != sites[r[6]][1]:
            raise ValueError('BG start maps differ')
    bindings = []
    entries = set()
    for r in tables['battlemaster_entry']:
        entry, profile = integer(r, 'entry'), integer(r, 'bg_template')
        if not entry or entry in entries or profile not in ids or len(entries) >= 2048:
            raise ValueError('invalid battlemaster binding')
        entries.add(entry)
        bindings.append((entry, profile))
    def array(name, typ, rows):
        def value(v):
            return f'{v:.9f}f' if type(v) is float else f'{v}u'
        lines = [f'inline constexpr std::array<{typ}, {len(rows)}> {name}{{{{']
        lines.extend('    {' + ', '.join(value(v) for v in r) + '},' for r in sorted(rows))
        lines.append('}};')
        return '\n'.join(lines)
    header = '\n'.join((
        '#pragma once', '#include "game/local_battleground.hpp"',
        '// Mechanically generated from pinned AC base SQL; no authored sites.',
        f'// Commit {PINNED_COMMIT}; source hashes in tools/tests/fixtures/BATTLEGROUND_CATALOG_SOURCE.json.',
        'namespace wowee::game {',
        'struct LocalBgTemplateRow { uint32_t id, minTeam, maxTeam, minLevel, maxLevel, allianceStart, hordeStart; float allianceO, hordeO; uint32_t weight; };',
        'struct LocalBgStartSite { uint32_t id, map; float x, y, z; };',
        array('kPinnedLocalBgTemplates', 'LocalBgTemplateRow', templates),
        array('kPinnedLocalBgStartSites', 'LocalBgStartSite', list(sites.values())),
        array('kPinnedLocalBattlemasters', 'LocalBgBattlemaster', bindings),
        '} // namespace wowee::game', ''))
    report = dict(commit=PINNED_COMMIT, repository=REPOSITORY, sourceHashes=hashes,
                  sourceURLs={t: f'{REPOSITORY}/blob/{PINNED_COMMIT}/data/sql/base/db_world/{t}.sql' for t in tables},
                  sourceRows={t: len(r) for t, r in tables.items()}, outputTemplates=len(templates),
                  outputReferencedSites=len(sites), outputBindings=len(bindings),
                  scope='Pinned server metadata only; original12340 DBC joins and physical PS4 tests not certified')
    return header, report


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('sql_directory', type=Path)
    ap.add_argument('header', type=Path)
    ap.add_argument('report', type=Path)
    ap.add_argument('--check', action='store_true')
    args = ap.parse_args()
    header, report = generate(args.sql_directory)
    report_text = json.dumps(report, indent=2, sort_keys=True) + '\n'
    if args.check:
        if args.header.read_text() != header or args.report.read_text() != report_text:
            raise SystemExit('generated PvP metadata differs from source')
    else:
        # Mechanical source-data generation, not hand-written code replacement.
        args.header.write_text(header, encoding='utf-8')
        args.report.write_text(report_text, encoding='utf-8')
    print(f"PASS{report['outputTemplates']} server templates/{report['outputReferencedSites']} referenced sites/{report['outputBindings']} bindings")


if __name__ == '__main__':
    main()
