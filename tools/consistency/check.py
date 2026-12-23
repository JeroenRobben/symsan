#!/usr/bin/env python3
"""Consistency checks of SymSan on many programs (needs symchk, see driver/symchk.cpp).

  check.py [-j JOBS] [-m MODES] [-w WORKDIR] [-o OUT.json] DIR

DIR holds NAME.c or NAME.cpp with a seed NAME.in.  For every program:
  EXPR, QUERY  symchk on the seed, and on the generated inputs (FuzExpr)
  INPUT        a generated input does not take the branch it was made for, though
               it follows the same path up to there (ChkInp)
  PATH         it leaves the path before the branch.  Expected without nested
               constraints; with them, the solver may have fallen back to the branch
               alone, which SymSan does on purpose.
  OUTPUT       the instrumented program prints something else than the native one
"""

import argparse, collections, glob, json, os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

B = os.environ.get("SYMSAN_BIN", "/work/symsan/inst/bin") + "/"
MODES = {
    "fg": ("fgtest", {}),
    "i2s": ("afltest", {}),
    "z3": (
        "afltest",
        {"SYMSAN_NO_I2S": "1", "SYMSAN_USE_Z3": "1", "SYMSAN_USE_NESTED": "1"},
    ),
    "jig": (
        "afltest",
        {"SYMSAN_NO_I2S": "1", "SYMSAN_USE_JIGSAW": "1", "SYMSAN_USE_NESTED": "1"},
    ),
}


def run(a, t, env=None, **k):
    try:
        p = subprocess.run(
            a,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            stdin=subprocess.DEVNULL,
            timeout=t,
            env={**os.environ, **(env or {})},
            **k,
        )
        return p.returncode, p.stdout.decode("latin1"), p.stderr.decode("latin1")
    except subprocess.TimeoutExpired as e:
        return "timeout", (e.stdout or b"").decode("latin1"), ""


def events(exe, inp):
    rc, out, _ = run([B + "symchk", "-t", exe, inp], 20)
    return [tuple(l.split()[1:3]) for l in out.split("\n") if l.startswith("EVENT")]


def key(line):
    "what identifies a cause: everything up to the values, without widths of inputs"
    return re.sub(r" (want|label|addr)=.*", "", line)


def check(src, opt):
    name = os.path.splitext(os.path.basename(src))[0]
    w = os.path.join(opt.work, name)
    shutil.rmtree(w, ignore_errors=True)
    os.makedirs(w)
    os.chdir("/")
    cc = "++" if src.endswith(".cpp") else ""
    exe = w + "/prog"
    seed = src.rsplit(".", 1)[0] + ".in"
    inc = ["-I", os.path.dirname(src), "-w", "-lm", "-lpthread"]
    res = {"found": [], "stats": collections.Counter()}

    def report(kind, text, inp):
        res["found"].append((kind + " " + text, inp))

    if run(["clang" + cc + "-18", "-O1", src, "-o", w + "/native"] + inc, 60)[0] != 0:
        res["error"] = "native build"
        return name, res
    rc, _, err = run(
        [B + "ko-clang" + cc, src, "-o", exe] + inc, 90, {"KO_USE_FASTGEN": "1"}
    )
    if rc != 0:
        report(
            "BUILD",
            (re.findall(r"(Assertion.*|error:.*|LLVM ERROR.*)", err) or [str(rc)])[0][
                :150
            ],
            "",
        )
        return name, res

    def symchk(inp):
        rc, out, err = run([B + "symchk", exe, inp], 60)
        st = res["stats"]
        for l in out.split("\n"):
            if l.startswith(("EXPR", "QUERY")):
                report("", l, inp)
            elif l.startswith("DECLINED"):
                st["declined: " + l.split(" ", 2)[2]] += int(l.split()[1])
            elif l.startswith("SUMMARY"):
                for k, v in re.findall(r"(\w+)=(\d+)", l):
                    st[k] += int(v)
        if rc not in (0, 1):
            report("CHECKER", f"{rc} {err[-120:]}", inp)
        for d in re.findall(r"(FATAL.*|Assertion.*|AddressSanitizer.*)", err):
            report("RUNTIME", re.sub(r"0x[0-9a-f]+|\d+", "N", d)[:120], inp)

    native = run([w + "/native", seed], 10)
    inst = run([exe, seed], 20, {"TAINT_OPTIONS": "taint_file=" + seed})
    if native[0] != "timeout" and native[:2] != inst[:2]:
        report("OUTPUT", f"exit {native[0]} vs {inst[0]}", seed)
    symchk(seed)
    base = events(exe, seed)
    generated = []
    for mode in opt.modes.split(","):
        drv, env = MODES[mode]
        o = f"{w}/out-{mode}"
        os.makedirs(o)
        rc, out, err = run(
            [B + drv, exe, seed],
            opt.timeout,
            {
                **env,
                "SYMSAN_VERBOSE": "1",
                "TAINT_OPTIONS": f"taint_file={seed} output_dir={o}",
            },
        )
        if rc == "timeout":
            res["stats"]["timeout " + mode] += 1
        elif rc != 0:
            report("SOLVER", f"{mode} exit {rc} " + err[-80:].strip(), seed)
        i = -1
        dry = {}
        for l in out.split("\n"):
            if l.startswith("solving label"):
                i += 1 if not l.startswith("solving label 0 ") else 0
            elif l.startswith("tainted GEP"):
                i_gep = True
                dry["gep"] = True
            m = re.match(r"generate #(\d+) output", l)
            if m and not dry.get("gep"):
                dry[int(m[1])] = i
            if l.startswith("solving label"):
                dry["gep"] = False
        for n, i in dry.items():
            p = f"{o}/id-0-0-{n}"
            if n == "gep" or not os.path.exists(p) or not 0 <= i < len(base):
                continue
            res["stats"]["inputs " + mode] += 1
            generated.append(p)
            new = events(exe, p)
            cid, r = base[i]
            if new[:i] != base[:i]:
                res["stats"]["left path " + mode] += 1
                res.setdefault("path", []).append((mode, i, p))
                continue
            if len(new) > i and new[i][0] == cid and new[i][1] == r:
                report("INPUT", f"{mode} branch not flipped", p)
                res["found"][-1] += (i,)
            else:
                res["stats"]["flipped " + mode] += 1
    # FuzExpr: other inputs show errors that the seed hides
    seen = set()
    for p in generated:
        d = open(p, "rb").read()
        if d in seen or len(seen) >= opt.fuzz:
            continue
        seen.add(d)
        symchk(p)
        a, b = run([w + "/native", p], 10), run(
            [exe, p], 20, {"TAINT_OPTIONS": "taint_file=" + p}
        )
        if a[0] != "timeout" and a[:2] != b[:2]:
            report("OUTPUT", f"exit {a[0]} vs {b[0]}", p)
    res["stats"]["fuzzed"] = len(seen)
    return name, res


def main():
    a = argparse.ArgumentParser()
    a.add_argument("dir")
    a.add_argument("-j", type=int, default=8)
    a.add_argument("-m", "--modes", default="fg,i2s,z3,jig")
    a.add_argument("-o")
    a.add_argument("-w", "--work", default="/tmp/check")
    a.add_argument("--fuzz", type=int, default=12)
    a.add_argument("-t", "--timeout", type=int, default=30)
    a.add_argument("-k", default="")
    opt = a.parse_args()
    files = sorted(
        f
        for f in glob.glob(os.path.abspath(opt.dir) + "/*.c*")
        if os.path.exists(f.rsplit(".", 1)[0] + ".in") and re.search(opt.k, f)
    )
    with ThreadPoolExecutor(opt.j) as p:
        R = dict(p.map(lambda f: check(f, opt), files))
    total = collections.Counter()
    C = collections.defaultdict(list)
    for n, r in R.items():
        total.update(r["stats"])
        for f in r["found"]:
            C[key(f[0].strip())].append((n,) + tuple(f))
    print(
        len(files),
        "programs;",
        ", ".join(
            f"{k} {v}"
            for k, v in sorted(total.items())
            if not k.startswith(("exit", "declined"))
        ),
    )
    for k, v in total.most_common():
        if k.startswith("declined:"):
            print("  ", v, k)
    print(
        len({n for v in C.values() for n, *_ in v}),
        "programs with findings,",
        len(C),
        "kinds",
    )
    for k, v in sorted(C.items(), key=lambda x: -len({y[0] for y in x[1]})):
        print(
            f'{len({y[0] for y in v}):4} {v[0][0]:16} {v[0][1].strip()[:260]}  [{os.path.relpath(v[0][2] or "/",opt.work) if v[0][2].startswith(opt.work) else "seed"}]'
        )
    if opt.o:
        json.dump(R, open(opt.o, "w"))


main()
