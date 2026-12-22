// fmod is not the IEEE remainder: the result has the sign of the first operand.
// With z3's fp.rem, `fmod(x, 2) > 1` had no solution, and `< 0` had a wrong one.
//
// RUN: python -c'import struct, sys; sys.stdout.buffer.write(struct.pack("<2d", 0.5, -0.5))' > %t.bin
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

  double x[2];
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(x, sizeof(double), 2, fp);
  fclose(fp);

  if (!(x[0] >= 0.0 && x[0] < 100.0 && x[1] <= 0.0 && x[1] > -100.0)) return 0;
  double r = fmod(x[0], 2.0), s = fmod(x[1], 2.0);
  // CHECK-GEN-DAG: above 1
  if (r > 1.0) printf("above 1\n");
  // CHECK-GEN-DAG: below -1
  if (s < -1.0) printf("below -1\n");
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
