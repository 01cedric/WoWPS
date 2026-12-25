#!/usr/bin/env python3
"""Check or refresh the world catalog manifest's file rows (4.948).

LocalWorldCatalog::load refuses a catalog whose manifest names a file that is
missing or whose size differs ("Catalog file size differs from manifest"). The
packing tools each refresh the rows of the files they write; this tool checks
every row against the files on disk (`--check`, exit 1 on a difference) or
rewrites all of them - size and SHA-256 of each .pack/.idx present, no row for a
file that is absent - and recomputes the fingerprint by patch_reputation_catalog's
rule. A rerun writes the same manifest.
"""
from __future__ import annotations
import argparse, hashlib, json, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from patch_reputation_catalog import encode  # noqa: E402


def rows(catalog: Path):
    return {p.name: {'bytes': p.stat().st_size, 'sha256': hashlib.sha256(p.read_bytes()).hexdigest()}
            for p in sorted(catalog.iterdir()) if p.suffix in ('.pack', '.idx')}


def differences(catalog: Path):
    manifest = json.loads((catalog / 'manifest.json').read_text())
    actual, listed = rows(catalog), manifest['files']
    out = []
    for name in sorted(set(actual) | set(listed)):
        if name not in actual: out.append(f'{name}: listed, missing on disk')
        elif name not in listed: out.append(f'{name}: on disk, not listed')
        elif actual[name] != listed[name]: out.append(f'{name}: {listed[name]["bytes"]} listed, {actual[name]["bytes"]} on disk')
    return out


def refresh(catalog: Path) -> int:
    manifest = json.loads((catalog / 'manifest.json').read_text())
    manifest['files'] = rows(catalog)
    base = dict(manifest); base.pop('fingerprint', None)
    manifest['fingerprint'] = int.from_bytes(hashlib.sha256(encode(base)).digest()[:4], 'little') or 1
    (catalog / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n')
    return manifest['fingerprint']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--check', action='store_true', help='report the differences only')
    args = parser.parse_args()
    if args.check:
        found = differences(args.catalog)
        for line in found: print(line)
        sys.exit(1 if found else 0)
    print(f'fingerprint {refresh(args.catalog)}')


if __name__ == '__main__':
    main()
