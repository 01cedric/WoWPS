#!/usr/bin/env python3
"""4.948 the packaged world catalog loads: every manifest row names a file on disk of that size and hash."""
import subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
result = subprocess.run([sys.executable, str(ROOT / 'tools/local_realm/refresh_catalog_manifest.py'), '--check'],
                        capture_output=True, text=True)
if result.returncode:
    print(result.stdout + result.stderr)
    print('FAIL catalog manifest differs from its files')
    sys.exit(1)
print('PASS catalog manifest matches every packaged file')
