// Floating-point encodings shared by solvers/z3-ts.cpp and solvers/z3-solver.cpp.
#pragma once

#include <cmath>
#include <unordered_set>
#include <vector>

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

// The conditions under which the conversions to an integer in e are defined.
// fp.to_sbv and fp.to_ubv can have any result for other operands, so a solution
// would not mean anything.
static inline z3::expr_vector z3_fp_to_int_ranges(z3::context &ctx,
                                                  const z3::expr &e) {
  z3::expr_vector ranges(ctx);
  std::unordered_set<unsigned> seen;
  std::vector<z3::expr> todo{e};
  while (!todo.empty()) {
    z3::expr t = todo.back();
    todo.pop_back();
    if (!t.is_app() || !seen.insert(t.id()).second) continue;
    for (unsigned i = 0; i < t.num_args(); ++i) todo.push_back(t.arg(i));
    Z3_decl_kind kind = t.decl().decl_kind();
    if (kind != Z3_OP_FPA_TO_SBV && kind != Z3_OP_FPA_TO_UBV) continue;

    const bool is_signed = kind == Z3_OP_FPA_TO_SBV;
    const bool truncates =
        t.arg(0).decl().decl_kind() == Z3_OP_FPA_RM_TOWARD_ZERO;
    z3::expr fp = t.arg(1);
    z3::sort sort = fp.get_sort();
    const unsigned precision = Z3_fpa_get_sbits(ctx, sort);
    const unsigned bits = t.get_sort().bv_size() - (is_signed ? 1 : 0);
    auto num = [&](double d) {
      return z3::expr(ctx, Z3_mk_fpa_numeral_double(ctx, d, sort));
    };
    // the bounds below can be infinite in a small format such as half
    ranges.push_back(!z3::expr(ctx, Z3_mk_fpa_is_infinite(ctx, fp)));
    // The integers are in [min, 2^bits).  Truncation also allows the fractions
    // below min, but min - 1 may not exist in this format.
    const double min = is_signed ? -std::ldexp(1.0, bits) : 0.0;
    if (truncates && (!is_signed || bits < precision))
      ranges.push_back(z3::expr(ctx, Z3_mk_fpa_gt(ctx, fp, num(min - 1.0))));
    else
      ranges.push_back(z3::expr(ctx, Z3_mk_fpa_geq(ctx, fp, num(min))));
    // Other rounding modes can round up to 2^bits.
    if (truncates || bits > precision)
      ranges.push_back(z3::expr(ctx,
          Z3_mk_fpa_lt(ctx, fp, num(std::ldexp(1.0, bits)))));
    else
      ranges.push_back(z3::expr(ctx,
          Z3_mk_fpa_leq(ctx, fp, num(std::ldexp(1.0, bits) - 1.0))));
  }
  return ranges;
}

} // namespace symsan
