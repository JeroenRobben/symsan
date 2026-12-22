// atomicrmw on a floating-point value.  TaintPass had no case for fadd and
// fsub, left the shadow null, and crashed the compiler on
// `atomic_fetch_add(&f, 1.5f)`.  They are labeled like a plain fadd and fsub
// now, so a branch on the sum is solvable.
//
// RUN: rm -rf %t.out
// RUN: mkdir -p %t.out
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x00"*8)' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: %t.uninstrumented %t.out/id-0-0-0 | FileCheck --check-prefix=CHECK-ADD %s
// RUN: %t.uninstrumented %t.out/id-0-0-1 | FileCheck --check-prefix=CHECK-SUB %s

// The operations that are not modeled have to compile too.
// RUN: env KO_USE_FASTGEN=1 %ko-clang -DMINMAX -o %t.minmax %s
// RUN: %t.minmax %t.bin | FileCheck --check-prefix=CHECK-ORIG %s

#include <stdatomic.h>
#include <stdio.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  float in[2];
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(in, sizeof(float), 2, fp);
  fclose(fp);

  static _Atomic float sum, diff;
  atomic_store(&sum, in[0]);
  atomic_store(&diff, in[1]);
#ifdef MINMAX
  __atomic_fetch_max((float *)&sum, 0.5f, __ATOMIC_SEQ_CST);
  __atomic_fetch_min((float *)&diff, 0.5f, __ATOMIC_SEQ_CST);
#else
  atomic_fetch_add(&sum, 1.5f);
  atomic_fetch_sub(&diff, 1.5f);
#endif

  // CHECK-ADD: Add
  if (atomic_load(&sum) == 4.0f) printf("Add\n");
  // CHECK-SUB: Sub
  if (atomic_load(&diff) == 4.0f) printf("Sub\n");
  // CHECK-ORIG-NOT: {{Add|Sub}}
  // CHECK-ORIG: Done
  printf("Done\n");
  return 0;
}
