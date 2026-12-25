#!/usr/bin/env python3
"""Print the effect columns of Spell.dbc rows (build 12340) for quick review.

Usage: spell_row_dump.py <dbc dir> <spell id> [...]
Columns (0-based, 3.3.5a layout): mechanic 3, duration index 40, effect 71-73, die sides 74-76,
base points 80-82, effect mechanic 83-85, implicit target A 86-88 / B 89-91, aura 95-97,
misc value 110-112, trigger spell 116-118, name 136 (enUS).
"""
import struct, sys
from pathlib import Path


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    data = (Path(sys.argv[1]) / "Spell.dbc").read_bytes()
    _, n, fields, size, _ = struct.unpack("<4s4I", data[:20])
    strings = data[20 + n * size:]
    rows = {}
    for i in range(n):
        o = 20 + i * size
        rows[struct.unpack_from("<I", data, o)[0]] = o
    def s(off):
        return strings[off:strings.index(b"\0", off)].decode("utf-8", "replace")
    for arg in sys.argv[2:]:
        sid = int(arg)
        if sid not in rows:
            print(sid, "missing")
            continue
        o = rows[sid]
        u = lambda c: struct.unpack_from("<I", data, o + 4 * c)[0]
        i = lambda c: struct.unpack_from("<i", data, o + 4 * c)[0]
        tri = lambda c, signed=False: tuple((i if signed else u)(c + k) for k in range(3))
        print(sid, s(u(136)), "mech", u(3), "dur", u(40), "eff", tri(71), "aura", tri(95), "emech", tri(83),
              "tgtA", tri(86), "tgtB", tri(89), "bp", tri(80, True), "die", tri(74), "misc", tri(110), "trig", tri(116))


if __name__ == "__main__":
    main()
