// Consistency checks on one run of an instrumented program.
//
// The concrete run says what every symbolic expression has to evaluate to for the
// input that was used, so each step of the symbolic part can be checked against it.
// The checks are those of Coppa and Izzillo, "Testing concolic execution through
// consistency checks" (JSS 211, 2024):
//
//   EXPR  (ChkExpr) the label of an operand, of a loaded value or of a branch
//         condition does not evaluate to the value that the program had.  The
//         evaluator below follows the LLVM language reference and shares no code
//         with the parsers.
//   QUERY (ChkPc) a task of the z3 parser, as it goes to the solver: the input of
//         this run has to satisfy the path constraints and must not satisfy the
//         negated branch condition.
//
// ChkInp needs a second run: `EVENT` lines list the branches that were taken, so a
// script can compare the path of a generated input with the one it was made for
// (tools/consistency/check.py).
//
// Usage: symchk [-t|-l] target input
//   -t  only the EVENT lines
//   -l  the same, with the expression of each branch condition
//
// Output, one finding per line:
//   EXPR <what> <op> <shape> want=<concrete> got=<evaluated> label=<n> addr=<pc>
//   QUERY <path|branch|aux> <shape> label=<n> addr=<pc> <formula>
//   DECLINED <reason>
//   EVENT <branch id> <direction>
//   SUMMARY <counters>
// Exit status: 0 if all is consistent, 1 if not, 2 on an error.

#include "defs.h"
#include "debug.h"
#include "version.h"

#include "dfsan/dfsan.h"

extern "C" {
#include "launch.h"
}

#include "parse-z3.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include <cmath>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace __dfsan;

static dfsan_label_info *table;
static std::vector<uint8_t> input;
static bool trace_only = false, trace_labels = false;
static int findings = 0;

typedef unsigned __int128 u128;
typedef __int128 s128;

// ---- evaluator ---------------------------------------------------------------

// `known` is false for what is not modeled here (string searches and their
// positions) and for what LLVM leaves undefined (division by zero, a shift by the
// width or more, a conversion out of range).
struct Value {
  u128 v = 0;
  bool known = false;
};

static std::unordered_map<dfsan_label, Value> values;
static std::map<uint64_t, std::vector<uint8_t>> tables; // by address

static u128 mask(unsigned bits) {
  return bits >= 128 ? ~(u128)0 : ((u128)1 << bits) - 1;
}

static s128 sign_extend(u128 v, unsigned bits) {
  if (bits == 0 || bits >= 128) return (s128)v;
  u128 sign = (u128)1 << (bits - 1);
  return (s128)((v & mask(bits)) ^ sign) - (s128)sign;
}

static bool is_compare(uint16_t op) {
  return (op & 0xff) == ICmp || (op & 0xff) == FCmp;
}

// `size` of a comparison is that of its operands
static unsigned width_of(dfsan_label l) {
  return is_compare(table[l].op) ? 1 : table[l].size;
}

static Value known(u128 v, unsigned bits) {
  Value r;
  r.v = v & mask(bits);
  r.known = true;
  return r;
}

static Value from_double(double d, unsigned bits) {
  if (std::isnan(d)) return Value(); // which NaN is not specified
  if (bits == 64) { uint64_t u; memcpy(&u, &d, 8); return known(u, 64); }
  float f = (float)d; uint32_t u; memcpy(&u, &f, 4);
  return known(u, 32);
}

static double to_double(u128 v, unsigned bits) {
  if (bits == 64) { uint64_t u = v; double d; memcpy(&d, &u, 8); return d; }
  uint32_t u = v; float f; memcpy(&f, &u, 4);
  return f;
}

static bool compare_int(unsigned pred, u128 a, u128 b, unsigned bits) {
  s128 sa = sign_extend(a, bits), sb = sign_extend(b, bits);
  switch (pred) {
    case bveq: return a == b;
    case bvneq: return a != b;
    case bvugt: return a > b;
    case bvuge: return a >= b;
    case bvult: return a < b;
    case bvule: return a <= b;
    case bvsgt: return sa > sb;
    case bvsge: return sa >= sb;
    case bvslt: return sa < sb;
    default: return sa <= sb;
  }
}

// The predicate is a set of outcomes: 1 equal, 2 greater, 4 less, 8 unordered.
static bool compare_fp(unsigned pred, double a, double b) {
  unsigned outcome = std::isnan(a) || std::isnan(b) ? 8 : a == b ? 1 : a > b ? 2 : 4;
  return pred & outcome;
}

static Value evaluate(dfsan_label l);

static Value operand(dfsan_label l, uint64_t constant, unsigned bits) {
  return l ? evaluate(l) : known(constant, bits);
}

static Value evaluate_number(const dfsan_label_info &info) {
  // op1: the base, op2: how many characters were used
  const dfsan_label_info *text = &table[info.l2];
  if (text->op == Load) text = &table[text->l1];
  uint64_t offset = text->op1.i, len = info.op2.i;
  if (text->op != 0 || len == 0 || offset + len > input.size()) return Value();
  std::string s(input.begin() + offset, input.begin() + offset + len);
  unsigned base = info.op1.i & 0xffff;
  errno = 0;
  long long v = strtoll(s.c_str(), nullptr, base);
  if (errno == ERANGE) v = (long long)strtoull(s.c_str(), nullptr, base);
  return known((u128)(s128)v, info.size);
}

static Value compute(const dfsan_label_info &info) {
  const unsigned op = info.op & 0xff, high = info.op >> 8, bits = info.size;
  if (info.op == 0) {
    uint64_t offset = info.op1.i;
    if (bits == 0 || bits > 128 || offset + bits / 8 > input.size()) return Value();
    u128 v = 0;
    for (unsigned i = 0; i < bits / 8; ++i) v |= (u128)input[offset + i] << (8 * i);
    return known(v, bits);
  }
  if (op == Load) { // l2 bytes, the labels of which follow each other from l1 on
    if (info.l2 == 0 || info.l2 > 16) return Value();
    u128 v = 0;
    for (unsigned i = 0; i < info.l2; ++i) {
      Value byte = evaluate(info.l1 + i);
      if (!byte.known) return byte;
      v |= (byte.v & 0xff) << (8 * i);
    }
    return known(v, bits);
  }
  if (op == WideConst) return known((u128)info.op2.i << 64 | info.op1.i, bits);
  if (op == fatoi) return evaluate_number(info);
  if (op == tlookup) {
    Value index = evaluate(info.l1);
    auto it = tables.find(info.op1.i);
    if (!index.known || it == tables.end()) return Value();
    u128 at = index.v * (bits / 8);
    if (at + bits / 8 > it->second.size()) return Value();
    u128 v = 0;
    for (unsigned i = 0; i < bits / 8; ++i) v |= (u128)it->second[at + i] << (8 * i);
    return known(v, bits);
  }
  if (op == Concat) { // l1 is the low part; a constant part has no width of its own
    unsigned low = info.l1 ? width_of(info.l1) : bits - width_of(info.l2);
    Value a = operand(info.l1, info.op1.i, low);
    Value b = operand(info.l2, info.op2.i, bits - low);
    if (!a.known || !b.known) return Value();
    return known((a.v & mask(low)) | b.v << low, bits);
  }

  // one operand
  const dfsan_label only = info.l1 ? info.l1 : info.l2;
  switch (op) {
    case Trunc: case ZExt: case SExt: case BitCast: case IntToPtr: case PtrToInt:
    case Extract: case Not: case Neg: case bitreverse: case cttz: case ctlz:
    case ctpop: case FPToSI: case FPToUI: case SIToFP: case UIToFP: case FPTrunc:
    case FPExt: case fp_neg: case fp_fabs: case fp_sqrt: case fp_round:
    case fp_is_nan: case fp_is_inf: case fp_is_finite: case fp_signbit:
    case fp_lrint: {
      if (only == 0) return Value();
      Value a = evaluate(only);
      if (!a.known) return a;
      const unsigned from = width_of(only);
      const bool fp_from = from == 32 || from == 64, fp_to = bits == 32 || bits == 64;
      switch (op) {
        case Trunc: case ZExt: case BitCast: case IntToPtr: case PtrToInt:
          return known(a.v, bits);
        case SExt: return known((u128)sign_extend(a.v, from), bits);
        case Extract: return known(a.v >> info.op2.i, bits);
        case Not: return known(~a.v, bits);
        case Neg: return known(-a.v, bits);
        case bitreverse: {
          u128 r = 0;
          for (unsigned i = 0; i < bits; ++i) r |= (a.v >> i & 1) << (bits - 1 - i);
          return known(r, bits);
        }
        case cttz: case ctlz: case ctpop: {
          unsigned n = 0;
          if (op == ctpop) for (unsigned i = 0; i < from; ++i) n += a.v >> i & 1;
          else while (n < from && !(a.v >> (op == cttz ? n : from - 1 - n) & 1)) ++n;
          return known(n, bits);
        }
        case SIToFP: case UIToFP: {
          if (!fp_to || from > 64) return Value();
          if (bits == 32) { // straight to float: by way of double it rounds twice
            float f = op == SIToFP ? (float)(int64_t)sign_extend(a.v, from)
                                   : (float)(uint64_t)a.v;
            uint32_t u; memcpy(&u, &f, 4);
            return known(u, 32);
          }
          return from_double(op == SIToFP ? (double)(int64_t)sign_extend(a.v, from)
                                          : (double)(uint64_t)a.v, 64);
        }
        default: break;
      }
      if (!fp_from) return Value();
      const double d = to_double(a.v, from);
      switch (op) {
        case FPToSI: case fp_lrint: {
          double r = op == FPToSI ? std::trunc(d) : std::nearbyint(d);
          if (!(r >= -std::ldexp(1.0, bits - 1) && r < std::ldexp(1.0, bits - 1)))
            return Value();
          return known((u128)(s128)r, bits);
        }
        case FPToUI: {
          double r = std::trunc(d);
          if (!(r >= 0 && r < std::ldexp(1.0, bits))) return Value();
          return known((u128)r, bits);
        }
        case FPTrunc: case FPExt: return fp_to ? from_double(d, bits) : Value();
        case fp_neg: return known(a.v ^ (u128)1 << (bits - 1), bits);
        case fp_fabs: return known(a.v & mask(bits - 1), bits);
        case fp_signbit: return known(a.v >> (from - 1), bits);
        case fp_is_nan: return known(std::isnan(d), bits);
        case fp_is_finite: return known(std::isfinite(d), bits);
        case fp_is_inf: return Value(); // 1 or -1, depending on the function
        case fp_sqrt:
          if (high) return Value();
          return bits == 32 ? from_double(sqrtf((float)d), 32)
                            : from_double(std::sqrt(d), 64);
        case fp_round:
          switch (info.op1.i) {
            case fp_rm_rna: return from_double(std::round(d), bits);
            case fp_rm_rne: return from_double(std::nearbyint(d), bits);
            case fp_rm_rtp: return from_double(std::ceil(d), bits);
            case fp_rm_rtn: return from_double(std::floor(d), bits);
            default: return from_double(std::trunc(d), bits);
          }
        default: return Value();
      }
    }
    default: break;
  }

  // two operands
  switch (op) {
    case Add: case Sub: case Mul: case UDiv: case SDiv: case URem: case SRem:
    case Shl: case LShr: case AShr: case And: case Or: case Xor: case ICmp:
    case FCmp: case FAdd: case FSub: case FMul: case FDiv: case FRem:
    case fp_copysign: break;
    default: return Value();
  }
  Value a = operand(info.l1, info.op1.i, bits), b = operand(info.l2, info.op2.i, bits);
  if (!a.known || !b.known) {
    // one known operand can be enough
    if (op == And && ((a.known && a.v == 0) || (b.known && b.v == 0))) return known(0, bits);
    return Value();
  }
  const s128 sa = sign_extend(a.v, bits), sb = sign_extend(b.v, bits);
  switch (op) {
    case Add: return known(a.v + b.v, bits);
    case Sub: return known(a.v - b.v, bits);
    case Mul: return known(a.v * b.v, bits);
    case UDiv: return b.v ? known(a.v / b.v, bits) : Value();
    case URem: return b.v ? known(a.v % b.v, bits) : Value();
    case SDiv: case SRem:
      if (sb == 0 || (sb == -1 && a.v == (u128)1 << (bits - 1))) return Value();
      return known((u128)(op == SDiv ? sa / sb : sa % sb), bits);
    case Shl: return b.v < bits ? known(a.v << b.v, bits) : Value();
    case LShr: return b.v < bits ? known(a.v >> b.v, bits) : Value();
    case AShr: return b.v < bits ? known((u128)(sa >> b.v), bits) : Value();
    case And: return known(a.v & b.v, bits);
    case Or: return known(a.v | b.v, bits);
    case Xor: return known(a.v ^ b.v, bits);
    case ICmp: return known(compare_int(high, a.v, b.v, bits), 1);
    default: break;
  }
  if (bits != 32 && bits != 64) return Value();
  const double da = to_double(a.v, bits), db = to_double(b.v, bits);
  const float fa = (float)da, fb = (float)db;
  if (op == FCmp) return known(compare_fp(high, da, db), 1);
  if (op == fp_copysign)
    return known((a.v & mask(bits - 1)) | (b.v & (u128)1 << (bits - 1)), bits);
  if (high) return Value(); // another rounding mode
  switch (op) {
    case FAdd: return from_double(bits == 32 ? fa + fb : da + db, bits);
    case FSub: return from_double(bits == 32 ? fa - fb : da - db, bits);
    case FMul: return from_double(bits == 32 ? fa * fb : da * db, bits);
    case FDiv: return from_double(bits == 32 ? fa / fb : da / db, bits);
    default: return from_double(std::fmod(da, db), bits);
  }
}

static Value evaluate(dfsan_label label) {
  // operands have smaller labels, so filling in ascending order avoids recursion
  auto it = values.find(label);
  if (it != values.end()) return it->second;
  std::vector<dfsan_label> todo{label};
  while (!todo.empty()) {
    dfsan_label l = todo.back();
    if (values.count(l)) { todo.pop_back(); continue; }
    const dfsan_label_info &info = table[l];
    std::vector<dfsan_label> needs;
    if ((info.op & 0xff) == Load && info.op != 0) {
      for (unsigned i = 0; i < info.l2 && i < 16; ++i) needs.push_back(info.l1 + i);
    } else if (info.op != 0) {
      if (info.l1) needs.push_back(info.l1);
      if (info.l2) needs.push_back(info.l2);
    }
    size_t before = todo.size();
    for (dfsan_label n : needs) {
      if (n >= l) { values[l] = Value(); break; } // not an operand
      if (!values.count(n)) todo.push_back(n);
    }
    if (todo.size() == before && !values.count(l)) {
      values[l] = compute(info);
      todo.pop_back();
    }
  }
  return values[label];
}

// ---- reports -----------------------------------------------------------------

static const char *op_name(unsigned op) {
  static const std::map<unsigned, const char *> names{
#define OP(x) {x, #x}
      OP(Not), OP(Neg), OP(Load), OP(Trunc), OP(ZExt), OP(SExt), OP(BitCast),
      OP(IntToPtr), OP(PtrToInt), OP(Extract), OP(Concat), OP(Add), OP(Sub), OP(Mul),
      OP(UDiv), OP(SDiv), OP(URem), OP(SRem), OP(Shl), OP(LShr), OP(AShr), OP(And),
      OP(Or), OP(Xor), OP(ICmp), OP(FCmp), OP(FAdd), OP(FSub), OP(FMul), OP(FDiv),
      OP(FRem), OP(FPToSI), OP(FPToUI), OP(SIToFP), OP(UIToFP), OP(FPTrunc),
      OP(FPExt), OP(fmemcmp), OP(fsize), OP(fatoi), OP(fstrlen), OP(fstrchr),
      OP(fstrrchr), OP(fstrstr), OP(fstrpbrk), OP(fstr_off), OP(fsubstr),
      OP(fstrcat), OP(fstrcmp), OP(fprefixof), OP(fsuffixof), OP(fp_neg),
      OP(fp_fabs), OP(fp_sqrt), OP(fp_round), OP(fp_min), OP(fp_max),
      OP(fp_copysign), OP(tlookup), OP(bitreverse), OP(WideConst), OP(fstr_ptr),
      OP(cttz), OP(ctlz), OP(ctpop)};
#undef OP
  auto it = names.find(op);
  return op == 0 ? "in" : it == names.end() ? "?" : it->second;
}

// The operations of a label, without values, so that one cause gives one line.
static std::string shape(dfsan_label l, int depth) {
  if (l == 0) return "c";
  const dfsan_label_info &info = table[l];
  std::string s = op_name(info.op == 0 ? 0 : info.op & 0xff);
  if (is_compare(info.op)) s += std::to_string(info.op >> 8);
  s += "." + std::to_string(info.size);
  if (info.op == 0 || info.op == Load || depth == 0) return s;
  return s + "(" + shape(info.l1, depth - 1) + "," + shape(info.l2, depth - 1) + ")";
}

static std::string hex(u128 v) {
  char buf[40];
  if (v >> 64) snprintf(buf, sizeof(buf), "0x%lx%016lx", (uint64_t)(v >> 64), (uint64_t)v);
  else snprintf(buf, sizeof(buf), "0x%lx", (uint64_t)v);
  return buf;
}

// The whole expression, with constants and input offsets, for a human reader.
static std::string expression(dfsan_label l, int depth) {
  const dfsan_label_info &info = table[l];
  if (info.op == 0) return "in[" + std::to_string(info.op1.i) + "]";
  std::string s = op_name(info.op & 0xff);
  if (is_compare(info.op)) s += std::to_string(info.op >> 8);
  s += "." + std::to_string(info.size);
  if ((info.op & 0xff) == Load)
    return "in[" + std::to_string(table[info.l1].op1.i) + "+" + std::to_string(info.l2) + "]";
  if (depth == 0) return s + "(..)";
  auto side = [&](dfsan_label o, uint64_t c) { return o ? expression(o, depth - 1) : hex(c); };
  return s + "(" + side(info.l1, info.op1.i) + ", " + side(info.l2, info.op2.i) + ")";
}

static struct { size_t values, unmodeled, queries, query_unmodeled, declined; } count;

static void check_label(const char *what, unsigned op, dfsan_label l, u128 concrete,
                        unsigned bits, uptr addr) {
  static std::set<std::string> seen;
  count.values++;
  Value v = evaluate(l);
  if (!v.known) { count.unmodeled++; return; }
  if ((v.v & mask(bits)) == (concrete & mask(bits))) return;
  // the operands are checked on their own: report the innermost wrong one only,
  // and once per place in the program
  std::string line = std::string("EXPR ") + what + " " + op_name(op) + " " + shape(l, 3);
  if (!seen.insert(line + std::to_string(addr)).second) return;
  printf("%s want=%s got=%s label=%u addr=0x%lx\n", line.c_str(),
         hex(concrete & mask(bits)).c_str(), hex(v.v & mask(bits)).c_str(), l, addr);
  findings++;
}

// ---- queries -----------------------------------------------------------------

namespace symsan {
class ConsistencyChecker {
public:
  ConsistencyChecker(z3::context &c, Z3ParserSolver &p) : ctx(c), parser(p) {}

  void check(const z3_task_t &task, dfsan_label label, uptr addr) {
    count.queries++;
    // A string variable stands for bytes of the input; whether a NUL ends it
    // depends on the function, so a query has to be right for one reading.
    int verdict[2];
    for (int cut = 0; cut < 2; ++cut) {
      strings = false;
      verdict[cut] = check(task, cut);
      if (!strings || verdict[cut] == 0) { verdict[1] = verdict[cut]; break; }
    }
    if (verdict[1] == -1) { count.query_unmodeled++; return; }
    if (verdict[1] == 0) return;
    static const char *kind[] = {"", "aux", "path", "branch"};
    printf("QUERY %s %s label=%u addr=0x%lx %s\n", kind[verdict[1]],
           shape(label, 3).c_str(), label, addr, culprit.c_str());
    findings++;
  }

private:
  z3::context &ctx;
  Z3ParserSolver &parser;
  bool strings = false;
  std::string culprit;

  void constants(const z3::expr &e, std::map<std::string, z3::expr> &found,
                 std::set<unsigned> &seen) {
    std::vector<z3::expr> todo{e};
    while (!todo.empty()) {
      z3::expr x = todo.back();
      todo.pop_back();
      if (!x.is_app() || !seen.insert(x.id()).second) continue;
      if (x.num_args() == 0 && x.decl().decl_kind() == Z3_OP_UNINTERPRETED)
        found.emplace(x.decl().name().str(), x);
      for (unsigned i = 0; i < x.num_args(); ++i) todo.push_back(x.arg(i));
    }
  }

  // what the input of this run gives for a variable of the parser
  bool value_of(const std::string &name, const z3::expr &var, bool cut, z3::expr &out) {
    unsigned in, offset, len;
    int base, flags;
    unsigned long n;
    if (sscanf(name.c_str(), "input-%u-%u", &in, &offset) == 2) {
      if (offset >= input.size()) return false;
      out = ctx.bv_val((unsigned)input[offset], 8);
      return true;
    }
    if (sscanf(name.c_str(), "atoi-%u-%u-%d-%lu-%d", &in, &offset, &base, &n, &flags) == 5) {
      if (n == 0 || offset + n > input.size()) return false;
      std::string s(input.begin() + offset, input.begin() + offset + n);
      errno = 0;
      long long v = strtoll(s.c_str(), nullptr, base);
      if (errno == ERANGE) v = (long long)strtoull(s.c_str(), nullptr, base);
      out = ctx.bv_val((uint64_t)v, var.get_sort().bv_size());
      return true;
    }
    if (sscanf(name.c_str(), "strlen-%u-%u-%lu", &in, &offset, &n) == 3) {
      out = ctx.bv_val((uint64_t)n, var.get_sort().bv_size());
      return true;
    }
    if (sscanf(name.c_str(), "str-%u-%u-%u", &in, &offset, &len) == 3) {
      strings = true;
      if (offset + len > input.size()) return false;
      std::vector<unsigned> chars(input.begin() + offset, input.begin() + offset + len);
      if (cut) chars.erase(std::find(chars.begin(), chars.end(), 0u), chars.end());
      out = z3::expr(ctx, Z3_mk_u32string(ctx, chars.size(), chars.data()));
      return true;
    }
    if (name == "fsize") {
      out = ctx.bv_val((uint64_t)input.size(), var.get_sort().bv_size());
      return true;
    }
    return false; // an auxiliary variable: the solver may choose
  }

  // 0 right, -1 undecided, 1 aux, 2 path or 3 branch constraint wrong
  int check(const z3_task_t &task, bool cut) {
    std::map<std::string, z3::expr> vars;
    std::set<unsigned> seen;
    for (const auto &e : task) constants(e, vars, seen);
    for (const auto &e : parser.aux_constraints_) constants(e, vars, seen);
    z3::expr_vector from(ctx), to(ctx);
    for (auto &v : vars) {
      z3::expr value(ctx);
      if (value_of(v.first, v.second, cut, value)) { from.push_back(v.second); to.push_back(value); }
    }
    auto at_input = [&](z3::expr e) { return e.substitute(from, to).simplify(); };

    // Without the branch, the input of this run is a solution.  First every
    // constraint alone, to name the wrong one.
    z3::solver solver(ctx);
    solver.set("timeout", 3000u);
    int kind = 1;
    auto add = [&](const z3::expr &e) {
      z3::expr v = at_input(e);
      if (v.is_false()) { culprit = text(e); return false; }
      if (!v.is_true()) solver.add(v);
      return true;
    };
    for (const auto &e : parser.aux_constraints_) if (!add(e)) return kind;
    kind = 2;
    for (size_t i = 1; i < task.size(); ++i) if (!add(task[i])) return kind;
    if (solver.assertions().size()) {
      z3::check_result r = solver.check();
      if (r == z3::unsat) { culprit = "together"; return kind; }
      if (r == z3::unknown) return -1;
    }
    z3::expr branch = at_input(task[0]);
    if (branch.is_false()) return 0;
    if (!branch.is_true()) {
      solver.add(branch);
      z3::check_result r = solver.check();
      if (r != z3::sat) return r == z3::unsat ? 0 : -1;
      // auxiliary variables that nothing ties to the input
      return -1;
    }
    culprit = text(task[0]);
    return 3;
  }

  static std::string text(const z3::expr &e) {
    std::string s = e.simplify().to_string(), out;
    for (char c : s) if (c != '\n' && !(c == ' ' && !out.empty() && out.back() == ' ')) out += c;
    return out.substr(0, 300);
  }
};
} // namespace symsan

// ---- the run -----------------------------------------------------------------

static bool read_payload(void *buf, size_t size) {
  return symsan_read_event(buf, size, 0) == (ssize_t)size;
}

int main(int argc, char *argv[]) {
  if (argc == 4 && (!strcmp(argv[1], "-t") || !strcmp(argv[1], "-l"))) {
    trace_only = true;
    trace_labels = argv[1][1] == 'l';
    argv++; argc--;
  }
  if (argc != 3) {
    fprintf(stderr, "Usage: symchk [-t|-l] target input\n");
    return 2;
  }
  char *target = argv[1], *path = argv[2];
  FILE *f = fopen(path, "rb");
  if (!f) { perror(path); return 2; }
  int c;
  while ((c = fgetc(f)) != EOF) input.push_back(c);
  fclose(f);

  void *base = symsan_init(target, uniontable_size);
  if (base == (void *)-1) { perror("symsan_init"); return 2; }
  table = (dfsan_label_info *)base;
  char log[] = "/tmp/symchk-XXXXXX";
  int log_fd = mkstemp(log);
  if (log_fd < 0) { perror(log); return 2; }
  if (!trace_only) symsan_set_runtime_options((std::string("check_values=") + log).c_str());
  symsan_set_bounds_check(1);
  char *args[] = {target, path, nullptr};
  symsan_set_input(path);
  symsan_set_args(2, args);
  int in = open(path, O_RDONLY);
  if (symsan_run(in) != 0) { fprintf(stderr, "cannot run %s\n", target); return 2; }

  z3::context ctx;
  symsan::Z3ParserSolver parser(base, uniontable_size, ctx);
  symsan::ConsistencyChecker checker(ctx, parser);
  std::vector<symsan::input_t> inputs{{input.data(), input.size()}};
  parser.restart(inputs);

  std::vector<pipe_msg> conditions; // evaluated at the end, with all tables known
  std::map<std::string, int> declined;
  pipe_msg msg;
  bool stream_ok = true;
  while (stream_ok && symsan_read_event(&msg, sizeof(msg), 0) > 0) {
    switch (msg.msg_type) {
      case cond_type: {
        if (msg.label == 0) break; // the end of a loop
        printf("EVENT %u %lu", msg.id, msg.result);
        if (trace_labels) printf(" %s", expression(msg.label, 12).c_str());
        printf("\n");
        if (trace_only) break;
        conditions.push_back(msg);
        std::vector<uint64_t> tasks;
        if (parser.parse_cond(msg.label, msg.result, msg.flags & F_ADD_CONS, tasks) != 0) {
          count.declined++;
          declined[parser.last_error()]++;
        }
        for (uint64_t id : tasks) checker.check(*parser.retrieve_task(id), msg.label, msg.addr);
        break;
      }
      case gep_type: {
        gep_msg gep;
        if (!(stream_ok = read_payload(&gep, sizeof(gep))) || trace_only) break;
        std::vector<uint64_t> tasks;
        if (gep.index_label) {
          pipe_msg index = msg;
          index.msg_type = gep_type;
          index.label = gep.index_label;
          index.result = gep.index;
          conditions.push_back(index);
        }
        parser.parse_gep(gep.ptr_label, gep.ptr, gep.index_label, gep.index, gep.num_elems,
                         gep.elem_size, gep.current_offset, false, tasks);
        for (uint64_t id : tasks) checker.check(*parser.retrieve_task(id), gep.index_label, msg.addr);
        break;
      }
      case memcmp_type: {
        if (!msg.flags) break;
        std::vector<uint8_t> buf(sizeof(memcmp_msg) + msg.result);
        if ((stream_ok = read_payload(buf.data(), buf.size())))
          parser.record_memcmp(msg.label, ((memcmp_msg *)buf.data())->content, msg.result);
        break;
      }
      case table_type: {
        std::vector<uint8_t> buf(sizeof(table_msg) + msg.result);
        if (!(stream_ok = read_payload(buf.data(), buf.size()))) break;
        table_msg *t = (table_msg *)buf.data();
        parser.record_table(t->ptr, t->content, msg.result);
        tables[t->ptr].assign(t->content, t->content + msg.result);
        break;
      }
      case add_constraint_type:
        if (!trace_only) {
          conditions.push_back(msg);
          parser.add_constraints(msg.label, msg.result);
        }
        break;
      case minimize_type:
        parser.record_minimize(msg.label);
        break;
      default: break;
    }
  }
  int status = 0;
  symsan_get_exit_status(&status);

  if (!trace_only) {
    struct check_value record;
    while (read(log_fd, &record, sizeof(record)) == sizeof(record)) {
      unsigned bits = record.bits ? record.bits : width_of(record.label);
      check_label(record.bits ? "load" : "operand", record.op & 0xff, record.label,
                  record.value, std::min(bits, 64u), record.addr);
    }
    for (const pipe_msg &m : conditions)
      check_label(m.msg_type == cond_type ? "branch" : m.msg_type == gep_type ? "index" : "constraint",
                  table[m.label].op & 0xff, m.label, m.result,
                  std::min(width_of(m.label), 64u), m.addr);
    for (auto &d : declined) printf("DECLINED %d %s\n", d.second, d.first.c_str());
  }
  printf("SUMMARY values=%zu unmodeled=%zu queries=%zu undecided=%zu declined=%zu findings=%d exit=%s%d\n",
         count.values, count.unmodeled, count.queries, count.query_unmodeled, count.declined,
         findings, WIFSIGNALED(status) ? "signal" : "",
         WIFSIGNALED(status) ? WTERMSIG(status) : WEXITSTATUS(status));
  unlink(log);
  symsan_destroy();
  fflush(stdout);
  _exit(findings ? 1 : 0); // z3 is slow to clean up
}
