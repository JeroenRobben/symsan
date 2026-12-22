// Floating-point encodings shared by solvers/z3-ts.cpp and solvers/z3-solver.cpp.
#pragma once

#include <z3++.h>

namespace symsan {

// LLVM's frem and C's fmod: |r| < |b|, with the sign of a.  z3's fp.rem is the
// IEEE remainder, which rounds a / b to nearest, so it can have the other sign.
static inline z3::expr z3_frem(z3::context &ctx, const z3::expr &a,
                               const z3::expr &b) {
  z3::expr abs_a(ctx, Z3_mk_fpa_abs(ctx, a));
  z3::expr abs_b(ctx, Z3_mk_fpa_abs(ctx, b));
  z3::expr r = z3::rem(abs_a, abs_b);
  z3::expr zero(ctx, Z3_mk_fpa_zero(ctx, a.get_sort(), false));
  z3::expr rm(ctx, Z3_mk_fpa_rne(ctx));
  z3::expr up(ctx, Z3_mk_fpa_add(ctx, rm, r, abs_b)); // exact
  r = z3::ite(z3::expr(ctx, Z3_mk_fpa_lt(ctx, r, zero)), up, r);
  z3::expr negative(ctx, Z3_mk_fpa_is_negative(ctx, a));
  return z3::ite(negative, z3::expr(ctx, Z3_mk_fpa_neg(ctx, r)), r);
}

} // namespace symsan
