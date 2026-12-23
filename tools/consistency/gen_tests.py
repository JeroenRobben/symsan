#!/usr/bin/env python3
"""gen_tests.py OUTDIR [SRC BUILD]: SymSan's own tests, with the seeds that the last lit run left behind."""

import os, re, shutil, sys

D = sys.argv[1]
os.makedirs(D, exist_ok=True)
SRC, BUILD = sys.argv[2:4] or ("/work/symsan", "/work/symsan/build")
T = SRC + "/tests/symsan/"
O = BUILD + "/tests/symsan/Output/"
shutil.copy(T + "lib.h", D)
n = 0
skipped = []
for f in sorted(os.listdir(T)):
    if not f.endswith((".c", ".cpp")):
        continue
    s = open(T + f, errors="replace").read()
    seed = O + f + ".tmp.bin"
    # needs special flags or a harness of its own
    if (
        not os.path.exists(seed)
        or not re.search(r"%fgtest|%afltest", s)
        or re.search(
            r"ko-clang.*(-m|-l|-f|-D|-O|-I|%S)|KO_[A-TV-Z]\w*=(?!1 %ko)|UCSAN", s
        )
    ):
        skipped.append(f)
        continue
    b, e = os.path.splitext(f)
    shutil.copy(T + f, D)
    shutil.copy(seed, f"{D}/{b}.in")
    n += 1
print(n, "programs;", len(skipped), "skipped")
