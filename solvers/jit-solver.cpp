#include "llvm/Support/TargetSelect.h"
#include "llvm/Target/TargetMachine.h"

#include "solver.h"
#include "ast.h"
#include "atoi.h"
#include "jigsaw/rgdJit.h"
#include "jigsaw/jit.h"
#include "wheels/lockfreehash/lprobe/hash_table.h"

using namespace rgd;

#define DEBUG 0

#if !DEBUG
#undef DEBUGF
#define DEBUGF(_str...) do { } while (0)
#elif !defined (DEBUGF)
#define DEBUGF(_str...) do { fprintf(stderr, _str); } while (0)
#endif

#ifndef WARNF
#define WARNF(_str...) do { fprintf(stderr, _str); } while (0)
#endif

static const uint64_t kUsToS = 1000000;

static uint64_t getTimeStamp() {
  struct timeval tv;
  gettimeofday(&tv, NULL);
  return tv.tv_sec * kUsToS + tv.tv_usec;
}

extern std::unique_ptr<GradJit> JIT;

struct myKV {
  std::shared_ptr<AstNode> node;
  test_fn_type fn;
  myKV(std::shared_ptr<AstNode> anode, test_fn_type f) : node(anode), fn(f) {}
};

struct myHash {
  using eType = struct myKV*;
  using kType = std::shared_ptr<AstNode>;
  eType empty() {return nullptr;}
  kType getKey(eType v) {return v->node;}
  int hash(kType v) {return v->hash();} //hash64_2(v);}
  //int hash(kType v) {return hash64_2(v);}
  //int cmp(kType v, kType b) {return (v > b) ? 1 : ((v == b) ? 0 : -1);}
  int cmp(kType v, kType b) {return (isEqualAst(*v,*b)) ? 0 : -1;}
  bool replaceQ(eType, eType) {return 0;}
  eType update(eType v, eType) {return v;}
  bool cas(eType* p, eType o, eType n) {return pbbs::atomic_compare_and_swap(p, o, n);}
};

static pbbs::Table<myHash> fCache(8000016, myHash(), 1.3);

JITSolver::JITSolver(): uuid(0) {
  llvm::InitializeNativeTarget();
  llvm::InitializeNativeTargetAsmPrinter();
  llvm::InitializeNativeTargetAsmParser();

  JIT = std::move(GradJit::Create().get());
}

bool JITSolver::jit_constraints(std::shared_ptr<SearchTask> task) {
  uint64_t start;
  for (size_t i = 0, n = task->size(); i < n; i++) {
    auto &c = task->constraints(i);
    DEBUGF("process constraint %d (fn=%p)\n", c->ast->label(), c->fn);
    // jit the AST into a native function if haven't done so
    if (c->fn == nullptr) {
      struct myKV *res = fCache.find(c->ast);
      if (res == nullptr) {
        cache_misses++;
        DEBUGF("jit constraint %d\n", c->ast->label());
        uint64_t id = ++uuid;
        start = getTimeStamp();
        if (addFunction(c->get_root(), c->local_map, id) != 0) {
          // jigsaw is integer-only and rejects unsupported (e.g. floating-point)
          // roots by returning non-zero here.  The caller turns this into
          // TIMEOUT rather than ERROR so the driver advances to the next
          // (FP-aware z3) solver -- ERROR sets out_buf=NULL and stops the
          // solver chain.
          WARNF("failed to add function\n");
          return false;
        }
        process_time += (getTimeStamp() - start);
        start = getTimeStamp();
        auto fn = performJit(id);
        jit_time += (getTimeStamp() - start);
        auto kv = new struct myKV(c->ast, fn);
        if (!fCache.insert(kv))
          delete kv;
        const_cast<Constraint*>(c.get())->fn = fn; // XXX: workaround, no concurrent access
      } else {
        cache_hits++;
        const_cast<Constraint*>(c.get())->fn = res->fn; // XXX: workaround
      }
    }
  }
  return true;
}

solver_result_t
JITSolver::solve(std::shared_ptr<SearchTask> task,
                 const uint8_t *in_buf, size_t in_size,
                 uint8_t *out_buf, size_t &out_size) {

  auto base_task = task->base_task;
  uint64_t start;
  while (base_task != nullptr) {
    // no need to solve
    if (base_task->skip_next) {
      DEBUGF("skipping task\n");
      task->skip_next = true; // set the flag for following tasks
      out_size = in_size;
      memcpy(out_buf, in_buf, in_size);
      if (base_task->solved) {
        for (auto const &[offset, value] : base_task->solution) {
          out_buf[offset] = value;
        }
        return SOLVER_SAT;
      } else {
        return SOLVER_UNSAT;
      }
    } else if (base_task->solved) {
      task->load_hint();
    }
    base_task = base_task->base_task;
  }

  // jigsaw is integer-only; a root it cannot compile returns TIMEOUT rather
  // than ERROR so the driver advances to the next (FP-aware z3) solver --
  // ERROR sets out_buf=NULL and stops the solver chain.
  // (Now DECLINE, which the driver treats the same way and which distinguishes
  // this from the gd_entry() failure below.  The two used to be one code and
  // they mean opposite things: this one is codegen refusing a shape, near-free,
  // and it is the case where the next rung is most likely to succeed; that one
  // is a search that spent its entire budget.)
  if (!jit_constraints(task))
    return SOLVER_DECLINE;

  // solve the task
  start = getTimeStamp();
  bool res = gd_entry(task);
  solving_time += (getTimeStamp() - start);
  if (res) {
    DEBUGF("solved\n");
    out_size = in_size;
    memcpy(out_buf, in_buf, in_size);
    for (auto const &[offset, value] : task->solution) {
      DEBUGF("generate_input offset:%zu => %u\n", offset, value);
      out_buf[offset] = value;
    }
    symsan::write_numbers(task->atoi_info(), task->solution, in_buf, in_size,
                          out_buf, out_size);
    num_solved++;
    return SOLVER_SAT;
  } else {
    DEBUGF("timeout\n");
    num_timeout++;
    return SOLVER_TIMEOUT;
  }
}

void JITSolver::print_stats(int fd) {
  dprintf(fd, "JIT solver stats:\n");
  dprintf(fd, "  cache hits: %lu\n", cache_hits.load());
  dprintf(fd, "  cache misses: %lu\n", cache_misses.load());
  dprintf(fd, "  num solved: %lu\n", num_solved.load());
  dprintf(fd, "  num timeout: %lu\n", num_timeout.load());
  dprintf(fd, "  process time: %lu\n", process_time.load());
  dprintf(fd, "  jit  time: %lu\n", jit_time.load());
  dprintf(fd, "  solving time: %lu\n", solving_time.load());
}
