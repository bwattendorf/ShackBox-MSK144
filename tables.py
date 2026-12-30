#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""msk_tables.h from WSJT-X's lib/ldpc_128_90_*.f90 (GPL-3)."""
import re, sys, pathlib
up = pathlib.Path(sys.argv[1]); N, K, M = 128, 90, 38
p = (up / "ldpc_128_90_reordered_parity.f90").read_text()
def nums(name): return [int(x) for x in re.findall(r"\d+", re.search(r"data\s+%s\s*/(.*?)/" % name, p, re.S).group(1))]
g = re.findall(r'"([0-9a-f]+)"', (up / "ldpc_128_90_generator.f90").read_text())
mn, nm, nrw = nums("Mn"), nums("Nm"), nums("nrw")
assert len(g) == M and len(mn) == 3 * N and len(nm) == 11 * M and len(nrw) == M
for r in range(M):
    row = nm[r*11:r*11+11]; assert sum(x > 0 for x in row) == nrw[r]
    for b in row:
        if b: assert r + 1 in mn[(b-1)*3:b*3]
def bits(h):
    b = "".join(format(int(c, 16), "04b") for c in h)[:K]; b += "0" * (96 - len(b))
    return [int(b[i:i+8], 2) for i in range(0, 96, 8)]
row = lambda v: "{" + ",".join(map(str, v)) + "},\n"
s = "/* SPDX-License-Identifier: GPL-3.0-only\n * Made by tables.py from WSJT-X's lib: do not edit */\n"
s += "static const uint8_t gen[38][12] = {\n" + "".join(row(bits(h)) for h in g) + "};\n"
s += "static const uint8_t mn[128][3] = {\n" + "".join(row(mn[i:i+3]) for i in range(0, 384, 3)) + "};\n"
s += "static const uint8_t nm[38][11] = {\n" + "".join(row(nm[r*11:r*11+11]) for r in range(M)) + "};\n"
pathlib.Path(sys.argv[2]).write_text(s)
