#!/usr/bin/env python3
"""gen_cross.py OUTDIR SEED COUNT: the gen_random.py programs, for the comparison with angr.

Every marked branch becomes MARK(k, condition).  && and || become & and |, so that the
condition is one value and angr does not already choose a part of it.  Lines that only
print values are removed (angr is slow at formatting symbolic numbers)."""

import os, re, subprocess, sys

D = sys.argv[1]
subprocess.run(
    [
        sys.executable,
        os.path.dirname(os.path.abspath(__file__)) + "/gen_random.py",
        *sys.argv[1:],
    ],
    check=True,
    stdout=-3,
)
HEAD = """#ifdef CALL_MARK
extern void mark(int k, int c);
#define MARK(k, c) mark(k, (c) ? 1 : 0)
#else
#define MARK(k, c) do { if (c) printf("B%dy\\n", k); else printf("B%dn\\n", k); fflush(stdout); } while (0)
#endif
"""
for f in sorted(os.listdir(D)):
    if not f.endswith(".c"):
        continue
    s = open(D + "/" + f).read()
    lines = []
    for l in s.split("\n"):
        m = re.match(
            r'(\s*)if \((.*)\) printf\("B(\d+)y\\n"\); else printf\("B\3n\\n"\);(.*)$', l
        )
        if m:
            l = f'{m[1]}MARK({m[3]}, ({m[2].replace("&&","&").replace("||","|")}));{m[4]}'
        else:
            l = re.sub(r' printf\("(w\d+|s)[^;]*\);', "", l)
        lines.append(l)
    i = max(k for k, l in enumerate(lines) if l.startswith("#include"))
    open(D + "/" + f, "w").write(
        "\n".join(lines[: i + 1]) + "\n" + HEAD + "\n".join(lines[i + 1 :])
    )
open(D + "/mark.s", "w").write(
    '.globl mark\nmark: ret\n.section .note.GNU-stack,"",@progbits\n'
)
