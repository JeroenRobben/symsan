#!/usr/bin/env python3
"""cross.py DIR: compare SymSan with the answers of angr_side.py (DIR/NAME.angr.json).

For every mark on the seed's path: did angr, and did any SymSan solver, produce an input
that really has the other condition there, with the same marks before it?  Everything is
decided by running the native program."""

import collections, glob, json, os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

D = os.path.abspath(sys.argv[1])
B = os.environ.get("SYMSAN_BIN", "/work/symsan/inst/bin") + "/"
ROUND2 = int(os.environ.get("ROUND2", "16"))  # inputs of the second round
N1 = {"SYMSAN_NO_I2S": "1"}
MODES = {
    "fgtest": ("fgtest", {}),
    "i2s": ("afltest", {}),
    "z3": ("afltest", {**N1, "SYMSAN_USE_Z3": "1", "SYMSAN_USE_NESTED": "1"}),
    "jigsaw": ("afltest", {**N1, "SYMSAN_USE_JIGSAW": "1", "SYMSAN_USE_NESTED": "1"}),
}


def run(a, t, env={}):
    try:
        p = subprocess.run(
            a, stdout=-1, stderr=-3, stdin=-3, timeout=t, env={**os.environ, **env}
        )
        return p.stdout.decode("latin1")
    except subprocess.TimeoutExpired:
        return ""


def marks(exe, f):
    return [
        (int(a), b == "y")
        for a, b in re.findall(r"^B(\d+)([yn])$", run([exe, f], 10), re.M)
    ]


def one(js):
    n = js[: -len(".angr.json")]
    a = json.load(open(js))
    w = n + ".d"
    shutil.rmtree(w, ignore_errors=True)
    os.makedirs(w)
    seed = n + ".in"
    subprocess.run(["clang-18", "-w", "-O1", n + ".c", "-o", w + "/native"], check=True)
    subprocess.run(
        [B + "ko-clang", "-w", n + ".c", "-o", w + "/fg"],
        check=True,
        env={**os.environ, "KO_USE_FASTGEN": "1"},
    )
    base = marks(w + "/native", seed)
    rows = []
    found = collections.defaultdict(set)
    if [(k, bool(v)) for k, v, _ in a["marks"]] != base[: len(a["marks"])]:
        return os.path.basename(n), "angr left the path", []

    def flips(f):
        m = marks(w + "/native", f)
        for i, (x, y) in enumerate(zip(m, base)):
            if x != y:
                return i if x[0] == y[0] else None

    # Round 2 starts from the outputs of round 1, as a fuzzer does: a run follows one side
    # of a select, and one length of a number, where angr can look at all of them.
    inputs = [(1, seed)]
    seen = {open(seed, "rb").read()}
    for rnd, inp in inputs:
        for mode, (drv, env) in MODES.items():
            o = f"{w}/{mode}-{inputs.index((rnd,inp))}"
            os.makedirs(o)
            run(
                [B + drv, w + "/fg", inp],
                20,
                {**env, "TAINT_OPTIONS": f"taint_file={inp} output_dir={o}"},
            )
            for f in sorted(glob.glob(o + "/*")):
                i = flips(f)
                d = open(f, "rb").read()
                if i is not None:
                    found[i].add(mode if rnd == 1 else "round2")
                if rnd == 1 and d not in seen and len(inputs) <= ROUND2:
                    seen.add(d)
                    inputs.append((2, f))
    for i, (k, v, ans) in enumerate(a["marks"]):
        if ans not in ("unsat", "unknown"):
            f = f"{w}/angr-{k}"
            open(f, "wb").write(bytes.fromhex(ans))
            ans = "yes" if flips(f) == i else "wrong"
        rows.append((k, ans, sorted(found[i])))
    return os.path.basename(n), a["end"], rows


C = collections.Counter()
S = collections.Counter()
out = []
with ThreadPoolExecutor(4) as p:
    for n, end, rows in p.map(one, sorted(glob.glob(D + "/*.angr.json"))):
        for k, ans, f in rows:
            C[ans, "SymSan yes" if f else "SymSan no"] += 1
            S.update(f)
            if (ans == "yes") != bool(f) or ans == "wrong":
                out.append(f'{n} B{k}: angr {ans}, SymSan {",".join(f) or "no"}')
        if not rows:
            out.append(f"{n}: {end}")
for k, v in sorted(C.items()):
    print(f"{v:5} angr {k[0]:8} {k[1]}")
print("by solver:", dict(S))
print("\n".join(out))
