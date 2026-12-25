#!/usr/bin/env python3
"""Require successful individual PKG checks, not only PkgTool's exit code."""
import re
import subprocess
import sys


def validation_passed(output: str, returncode: int) -> bool:
    # LibOrbisPkg's pkg_validate prints ERROR/WARN but can still exit zero.
    # Missing keys, unknown outcomes or no checks are not full validation.
    results = re.findall(r"^\s*\[([A-Z]+)\]", output, re.MULTILINE)
    failure = re.search(r"^\s*(?:error|fatal|exception|unhandled)\b", output, re.MULTILINE | re.IGNORECASE)
    return returncode == 0 and not failure and bool(results) and all(x == "OK" for x in results)


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: validate_pkg.py PKGTOOL PACKAGE", file=sys.stderr)
        return 2
    process = subprocess.run([sys.argv[1], "pkg_validate", "--verbose", sys.argv[2]],
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             text=True, errors="replace")
    print(process.stdout, end="")
    if not validation_passed(process.stdout, process.returncode):
        print("ERROR: package validation incomplete or failed", file=sys.stderr)
        return 1
    print("PASS package validation: all reported checks OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
