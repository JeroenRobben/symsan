// An atomic max or min stores one of two values, and which one depends on a
// comparison.  Without that comparison as a constraint, the branches below were
// solved with an input for which the other operand is stored.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\xc8\x10\x00\x00")' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env KO_USE_Z3=1 %ko-clang -o %t.z3 %s
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %t.z3 %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  unsigned char b[4];
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(b, 1, sizeof(b), fp);
  fclose(fp);

  int hi = b[0], lo = b[1];
  __atomic_fetch_max(&hi, 100, __ATOMIC_SEQ_CST);
  __atomic_fetch_min(&lo, 100, __ATOMIC_SEQ_CST);

  // CHECK-GEN-DAG: Max
  if ((hi & 0x7f) == 50) { printf("Max\n"); return 0; }  // only 178, not 50
  // CHECK-GEN-DAG: Min
  if (lo % 100 == 30) { printf("Min\n"); return 0; }     // only 30, not 130
  // CHECK-ORIG: Bad
  printf("Bad\n");
  return 0;
}
