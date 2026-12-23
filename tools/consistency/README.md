# Consistency checks for SymSan

These scripts look for wrong expressions, wrong queries and wrong solutions, without
knowing the right answer in advance: everything is compared with a concrete run. The
idea is from Coppa and Izzillo, "Testing concolic execution through consistency checks"
(JSS 211, 2024).

| Check | What is compared | Report |
|---|---|---|
| expressions (ChkExpr) | each label, evaluated for the current input, with the value in the program | `EXPR` |
| queries (ChkPc) | the path constraints must hold for the current input, the negated branch must not | `QUERY` |
| solutions (ChkInp) | a generated input has to flip the branch it was made for | `INPUT` |
| other inputs (FuzExpr) | the first two checks again, on generated inputs | |
| output | the instrumented program prints the same as the native one | `OUTPUT` |

The first two are done by `symchk` (`driver/symchk.cpp`). It has its own evaluator and does
not use the parsers for the expressions. The runtime option `check_values=FILE` records
the values that it needs.

## Use

Build and install SymSan, then:

    export SYMSAN_BIN=/path/to/inst/bin
    ./gen_random.py /tmp/programs 1 40       # or gen_csmith.py, or gen_tests.py
    ./check.py -w /tmp/work /tmp/programs

    symchk ./program input                   # one program (built with KO_USE_FASTGEN=1)
    symchk -l ./program input                # its symbolic branches, as expressions

- `gen_random.py`: arithmetic on overlapping values, tables and string functions.
- `gen_csmith.py`: Csmith programs. They have no input, so global variables are XORed with
  the input before the program starts, and compared with constants at the end.
- `gen_tests.py`: SymSan's own tests, after a run of the test suite.

## Comparison with angr

The checks above cannot see a branch that SymSan does not solve. angr can:

    ./gen_cross.py /tmp/cross 1 20
    cd /tmp/cross
    for f in r*.c; do clang -w -O1 -DCALL_MARK $f mark.s -o ${f%.c}.bin; done
    angr_side.py /tmp/cross                  # needs Python with angr
    cross.py /tmp/cross

angr follows the path of the seed and looks for an input for the other side of each branch.
SymSan gets two rounds. Neither is trusted: every input is run with the native program.

## Results that are not bugs

- `INPUT i2s` for a condition with `&&`: i2s reports a solution if it solves one part.
- `INPUT` for a condition of which a part cannot be parsed: see `strict_clauses`.
- "left path": without SYMSAN_USE_NESTED, only the branch itself is solved.
- "declined: unsupported operator": z3 does not model table lookups. jigsaw does not either.
  angr finds such branches and SymSan often does not.
- "unmodeled": `symchk` does not evaluate string searches. "undecided": z3 does not reduce
  the query to true or false.
- `QUERY path` with a constraint `count < width` for a shift: if the seed's count is larger,
  the solver has to step into the range, so this one does not hold for the seed.
