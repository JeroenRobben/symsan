"""angr_side.py DIR: follow the seed's path of every native program DIR/NAME.bin with angr.

The programs call mark(k, condition) at each branch (see gen_cross.py).  There, angr is
asked for an input that follows the same path so far and has the other condition.
Writes DIR/NAME.angr.json: {"marks": [[k, value for the seed, answer], ...]}, where the
answer is a hex input, "unsat" or "unknown".  An input is only a claim: cross.py runs
the program on it.
"""

import glob, json, logging, os, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
import angr
from angr import claripy

logging.disable(logging.CRITICAL)
LIMIT = int(os.environ.get("ANGR_LIMIT", "40"))


def one(path):
    name = path[:-4]
    seed = open(name + ".in", "rb").read()
    marks = []
    out = {"marks": marks, "end": "exit"}
    t0 = time.time()
    try:
        p = angr.Project(path, auto_load_libs=False)
        data = claripy.BVS("input", 8 * len(seed))
        concrete = claripy.Solver()
        concrete.add(data == seed)

        class Mark(angr.SimProcedure):
            def run(self, k, c):
                k = self.state.solver.eval_one(k) & 0xFFFFFFFF
                c = c[31:0] != 0
                now = concrete.satisfiable(extra_constraints=[c])
                other = claripy.Not(c) if now else c
                try:
                    a = (
                        self.state.solver.eval(
                            data, cast_to=bytes, extra_constraints=[other]
                        ).hex()
                        if self.state.solver.satisfiable(extra_constraints=[other])
                        else "unsat"
                    )
                except (
                    angr.errors.SimUnsatError,
                    claripy.errors.ClaripyError,
                    angr.errors.SimSolverError,
                ):
                    a = "unknown"
                marks.append((k, int(now), a))
                json.dump(out, open(name + ".angr.json", "w"))
                self.state.add_constraints(c if now else claripy.Not(c))

        p.hook_symbol("mark", Mark(prototype="void f(int, int)"), replace=True)
        s = p.factory.entry_state(
            args=[path, "/in"],
            fs={"/in": angr.SimFile("/in", content=data, size=len(seed))},
            add_options={
                angr.options.ZERO_FILL_UNCONSTRAINED_MEMORY,
                angr.options.ZERO_FILL_UNCONSTRAINED_REGISTERS,
            },
        )
        s.solver._solver.timeout = 5000
        while True:
            if time.time() - t0 > LIMIT:
                out["end"] = "time"
                break
            f = p.factory.successors(s).flat_successors
            if len(f) > 1:
                f = [
                    x
                    for x in f
                    if concrete.satisfiable(extra_constraints=[x.history.jump_guard])
                ]
            if not f:
                out["end"] = (
                    "exit"
                    if s.history.jumpkind.startswith("Ijk_Sys") or p.is_hooked(s.addr)
                    else "lost"
                )
                break
            s = f[0]
    except Exception as e:
        out["end"] = f"{type(e).__name__}: {e}"[:300]
    out["seconds"] = round(time.time() - t0, 1)
    json.dump(out, open(name + ".angr.json", "w"))
    return os.path.basename(name), out


def child(path):
    "a process each: z3 can take all memory or crash"
    try:
        rc = subprocess.run(
            [sys.executable, __file__, "--one", path], timeout=2 * LIMIT + 30, stderr=-3
        ).returncode
    except subprocess.TimeoutExpired:
        rc = "killed after the time limit"
    f = path[:-4] + ".angr.json"
    o = json.load(open(f)) if os.path.exists(f) else {"marks": []}
    if rc:
        o["end"] = f"process: {rc}"
        json.dump(o, open(f, "w"))
    return os.path.basename(path)[:-4], o


if __name__ == "__main__":
    if sys.argv[1] == "--one":
        import resource

        resource.setrlimit(resource.RLIMIT_AS, (4 << 30, 4 << 30))
        one(sys.argv[2])
        sys.exit()
    with ThreadPoolExecutor(int(os.environ.get("J", "5"))) as ex:
        for n, o in ex.map(child, sorted(glob.glob(sys.argv[1] + "/*.bin"))):
            print(
                n,
                len(o["marks"]),
                "marks,",
                sum(len(m[2]) > 7 for m in o["marks"]),
                "other side reachable,",
                o.get("seconds"),
                "s",
                o["end"],
                flush=True,
            )
