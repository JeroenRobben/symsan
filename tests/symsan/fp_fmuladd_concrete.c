// clang turns `k * 3.0 + x` into llvm.fmuladd.  The product was assumed to be
// symbolic: if it is concrete, 0 was used instead, and x = 10 came out.
//
// RUN: python -c'import struct, sys; sys.stdout.buffer.write(struct.pack("<1d", 0.5))' > %t.bin
// RUN: clang -fno-math-errno -o %t.uninstrumented %s -lm
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -fno-math-errno -o %t.fg %s -lm
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_Z3=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s

#include <math.h>
#include <stdio.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  double x[1];
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(x, sizeof(double), 1, fp);
  fclose(fp);

  double k = argc; // 2, but clang does not know
  // CHECK-GEN: fmuladd
  if (k * 3.0 + x[0] == 10.0) printf("fmuladd\n");
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
