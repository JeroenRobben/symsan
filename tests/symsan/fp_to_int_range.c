// A conversion to an integer is only defined for some values.  That has to hold in
// a constraint that uses the conversion, but not in the ones after it.
//
// RUN: python -c'import struct, sys; sys.stdout.buffer.write(struct.pack("<2d", 1.0, 1.5))' > %t.bin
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

  if (x[0] >= 0.0 && x[0] < 1000.0) {
    // CHECK-GEN-DAG: seven
    if ((int)x[0] == 7) printf("seven\n");
  }
  // not possible if (int)x[0] has to be defined
  // CHECK-GEN-DAG: big
  if (x[0] > 1e12) printf("big\n");

  // the fraction is dropped first, so (unsigned)-0.5 is defined
  if (x[1] > -1.0 && x[1] < 100.0) {
    unsigned u = (unsigned)x[1];
    // CHECK-GEN-DAG: negative fraction
    if (u == 0 && x[1] < 0.0) printf("negative fraction\n");
  }
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
