#!/usr/bin/env python3
"""gen_csmith.py OUTDIR SEED COUNT: Csmith programs whose globals depend on the input.

Csmith programs have no input.  Before func_1() runs, integer globals are XORed with
bytes of the input file, so an input of zeros gives the original program.  At the end
the globals are printed and compared, instead of put in a checksum: a CRC of
everything has no branch that a solver could do something about.
"""

import os, random, re, subprocess, sys

D, S, N = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
os.makedirs(D, exist_ok=True)
INC = next(
    p
    for p in ("/usr/include/csmith", "/usr/include/csmith-2.3.0", "/usr/include")
    if os.path.exists(p + "/csmith.h")
)
HEAD = """#include <string.h>
static unsigned char input_[256]; static unsigned pos_;
static void sym_(volatile void *p, unsigned n) { while (n--) { *(volatile unsigned char *)p ^= input_[pos_++ % 64]; p = (volatile char *)p + 1; } }
static void out_(long long v, const char *name) { printf("%s %lld\\n", name, v); }
#define OUT(e, name, k) do { long long v_ = (long long)(e); out_(v_, name); if (v_ == (k)) printf("%s equal\\n", name); if ((v_ & 255) > ((k) & 127)) printf("%s above\\n", name); } while (0)
"""


def make(seed):
    r = random.Random(seed)
    c = subprocess.run(
        [
            "csmith",
            "--seed",
            str(seed),
            "--no-argc",
            "--quiet",
            "--max-funcs",
            str(r.randrange(1, 5)),
            "--max-block-depth",
            str(r.randrange(1, 4)),
            "--max-expr-complexity",
            str(r.randrange(2, 8)),
            "--max-block-size",
            str(r.randrange(2, 5)),
            "--max-array-len-per-dim",
            "6",
            "--no-packed-struct",
        ],
        capture_output=True,
        text=True,
        timeout=20,
    ).stdout
    syms = []
    for m in re.finditer(
        r"^static (volatile )?(u?int\d+_t) (g_\d+)((?:\[\d+\])*) = ", c, re.M
    ):
        syms.append(m[3] + re.sub(r"\d+", "0", m[4]))
    if not syms:
        return None
    r.shuffle(syms)
    syms = syms[:6]
    n = [0]

    def out(m):
        n[0] += 1
        return (
            f"OUT({m[1]}, {m[2]}, {r.choice([0,1,5,42,77,200,-1,-7,1000,65535,r.getrandbits(31)])}LL);"
            if n[0] <= 12
            else ";"
        )

    c = re.sub(r'transparent_crc\((.*), (".*?"), print_hash_value\);', out, c)
    c = re.sub(r"if \(print_hash_value\) printf\(.*\);", ";", c)
    c = re.sub(r"platform_main_end\(.*\);", "", c)
    c = c.replace("int main (void)", "int main (int argc, char **argv)").replace(
        "crc32_gentab();",
        '{ FILE *f_ = fopen(argv[1], "rb"); if (f_) { fread(input_, 1, 64, f_); fclose(f_); } }\n    '
        + " ".join(f"sym_(&{s}, sizeof {s});" for s in syms),
    )
    c = re.sub(
        r'(#include "csmith.h"\n)',
        lambda m: m[1].replace('"csmith.h"', '"' + INC + '/csmith.h"') + HEAD,
        c,
    )
    return c, (
        bytes(64)
        if r.random() < 0.5
        else bytes(r.choice([0, 0, 1, 255, r.randrange(256)]) for _ in range(64))
    )


made = 0
seed = S
while made < N:
    x = make(seed)
    if x and len(x[0]) < 14000:
        # drop programs that do not end by themselves
        p = f"{D}/c{seed}"
        open(p + ".c", "w").write(x[0])
        open(p + ".in", "wb").write(x[1])
        ok = (
            subprocess.run(
                [
                    "clang-18",
                    "-w",
                    "-O1",
                    "-fsanitize=undefined,address",
                    "-fno-sanitize-recover=undefined",
                    p + ".c",
                    "-o",
                    p + ".bin",
                ],
                stderr=-3,
            ).returncode
            == 0
        )
        try:
            ok = (
                ok
                and subprocess.run(
                    [p + ".bin", p + ".in"], stdout=-3, stderr=-3, timeout=2
                ).returncode
                == 0
            )
        except subprocess.TimeoutExpired:
            ok = False
        if os.path.exists(p + ".bin"):
            os.remove(p + ".bin")
        if ok:
            made += 1
        else:
            os.remove(p + ".c")
            os.remove(p + ".in")
    seed += 1
print(made, "programs, seeds", S, "to", seed - 1)
