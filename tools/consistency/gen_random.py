#!/usr/bin/env python3
"""gen_random.py OUTDIR SEED COUNT: random C programs with a seed input each.

They read a file, compute with overlapping values of all integer types, and use tables
and string functions.  Every branch prints a line.  The same seed gives the same program.
"""

import os
import random
import sys

T = [
    "uint8_t",
    "int8_t",
    "uint16_t",
    "int16_t",
    "uint32_t",
    "int32_t",
    "uint64_t",
    "int64_t",
]


def gen(seed):
    r = random.Random(seed)
    body = []
    nb = [0]
    nv = 0
    vs = []

    def br(c):
        k = nb[0]
        nb[0] += 1
        body.append(f'  if ({c}) printf("B{k}y\\n"); else printf("B{k}n\\n");')

    for i in range(4):
        t = r.choice(T)
        o = r.randrange(0, 16 - 8)
        body.append(f"  {t} v{i}; memcpy(&v{i}, b+{o}, sizeof v{i});")
        vs.append((f"v{i}", t))

    def ex(d):
        if d == 0 or r.random() < 0.2:
            return (
                r.choice(vs)[0]
                if r.random() < 0.75
                else str(
                    r.choice(
                        [
                            0,
                            1,
                            2,
                            3,
                            7,
                            8,
                            15,
                            16,
                            31,
                            100,
                            127,
                            128,
                            255,
                            256,
                            1000,
                            65535,
                        ]
                    )
                )
            )
        o = r.choice(
            [
                "+",
                "-",
                "*",
                "&",
                "|",
                "^",
                "/",
                "%",
                "<<",
                ">>",
                "cast",
                "tern",
                "tab",
                "cmp",
            ]
        )
        a = ex(d - 1)
        c = ex(d - 1)
        if o in "/%":
            return f"({a} {o} ((({c}) & 15) + 1))"
        if o in ("<<", ">>"):
            return f"((uint32_t)({a}) {o} (({c}) & 31))"
        if o == "cast":
            return f"(({r.choice(T)})({a}))"
        if o == "tern":
            return f"(({a}) > ({c}) ? ({a}) : ({c}))"
        if o == "tab":
            return f"tab[({a}) & 15]"
        if o == "cmp":
            return f'(({a}) {r.choice(["<","==",">="])} ({c}))'
        return (
            f"((uint64_t)({a}) {o} ({c}))"
            if o in "*+-" and r.random() < 0.5
            else f"((uint32_t)({a}) {o} (uint32_t)({c}))"
        )

    for i in range(3):
        t = r.choice(T)
        body.append(f'  {t} w{i} = {ex(3)}; printf("w{i} %lld\\n", (long long)w{i});')
        vs.append((f"w{i}", t))
        br(
            f'w{i} {r.choice(["==","!=","<",">",">=","<="])} {r.choice(["0","1","5","42","77","200"])}'
        )
    for i in range(2):
        br(
            f'({ex(2)}) {r.choice(["==","<",">"])} ({ex(2)}) {r.choice(["&&","||"])} ({ex(1)}) {r.choice(["==","!="])} ({ex(1)})'
        )
    o = r.randrange(0, 5)
    S = f"(t+{o})"
    K = [
        ("int len", f"(int)strlen({S})", f"{r.randrange(1,12)}"),
    ]
    for q in range(4):
        z = r.randrange(9)
        c = r.choice(":=;,")
        if z == 0:
            body.append(
                f"  {{ char *p = strchr({S}, '{c}'); int d = p ? (int)(p - t) : -1; printf(\"s %d\\n\", d);"
            )
            br(f"d == {r.randrange(o,14)}")
            body.append("  }")
        elif z == 1:
            k = r.randrange(0, 5)
            m = r.randrange(1, 6)
            body.append(
                f"  {{ char *p = strchr({S}, '='), *e = p ? strchr(p + 1, ';') : 0; long d = p && e ? e - (p + {r.choice([0,1])}) : -9; printf(\"s %ld\\n\", d);"
            )
            br(f"d == {m}")
            body.append("  }")
        elif z == 2:
            br(f'strcmp({S}, "{r.choice(["ab","key=1","x","hello"])}") == 0')
        elif z == 3:
            br(f'strncmp({S}, "{r.choice(["abc","key","GET "])}", 3) == 0')
        elif z == 4:
            br(f"atoi(m+{r.choice([0,4])}) == {r.choice([7,-3,123,99999])}")
        elif z == 5:
            body.append(
                f'  {{ int x=-1; unsigned y=0; int k = sscanf(m, "{r.choice(["%d,%u","%3d,%u","%i,%x"])}", &x, &y); printf("s %d %d %u\\n", k, x, y);'
            )
            br(f"x == {r.choice([5,77,300])}")
            br(f"y == {r.choice([5,34,300])}")
            body.append("  }")
        elif z == 6:
            body.append(
                f'  {{ char *e = m; long x = strtol(m, &e, {r.choice([10,16])}); printf("s %ld %d\\n", x, (int)(e - m));'
            )
            br(f'x > {r.choice([1000,50])} && *e == \'{r.choice(";,")}\'')
            body.append("  }")
        elif z == 7:
            br(f'memcmp(b+{r.randrange(8)}, "{r.choice(["MZ","ELF","qq"])}", 2) == 0')
        else:
            body.append(
                f'  {{ char u[40]; snprintf(u, sizeof u, "%s-%d", {S}, {r.randrange(99)}); printf("s %zu\\n", strlen(u));'
            )
            br(f'u[1] == \'{r.choice("aZ0")}\'')
            body.append("  }")
    src = f"""#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const uint32_t tab[16] = {{{','.join(str(r.randrange(1<<r.choice([4,8,16,32]))) for _ in range(16))}}};
int main(int argc, char **argv) {{
  unsigned char in[64] = {{0}}; FILE *f = fopen(argv[1], "rb"); if (!f) return 1;
  fread(in, 1, 63, f); fclose(f);
  unsigned char b[16]; memcpy(b, in, 16);
  char t[21] = {{0}}, m[12] = {{0}}; memcpy(t, in + 16, 20); memcpy(m, in + 36, 11);
""" + "\n".join(body) + "\n  return 0;\n}\n"
    text = "".join(r.choice("abkeyx:=;,1") for _ in range(20)).encode()
    num = r.choice([b"12,34 77;00", b"640,480;abc", b"0012,9;1234", b"-5,77,1f;0 "])
    seed_in = (
        bytes(r.choice([0, 1, 5, r.randrange(256), r.randrange(256)]) for _ in range(16))
        + text
        + num
    )
    return src, seed_in, nb[0]


if __name__ == "__main__":
    outdir, first, count = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    os.makedirs(outdir, exist_ok=True)
    for seed in range(first, first + count):
        source, data, _ = gen(seed)
        open(f"{outdir}/r{seed}.c", "w").write(source)
        open(f"{outdir}/r{seed}.in", "wb").write(data)
