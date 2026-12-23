// A constant divided by an input value.  i2s used to solve `C / x == r` as
// x = C / r, so a quotient of 0 killed the solver with SIGFPE.  As the AFL++
// custom mutator, that ended afl-fuzz.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x01\x00\x00\x00"*3)' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: %t.uninstrumented %t.out/id-0-0-8 | FileCheck --check-prefix=CHECK-U0 %s
// RUN: %t.uninstrumented %t.out/id-0-0-9 | FileCheck --check-prefix=CHECK-S0 %s
// RUN: %t.uninstrumented %t.out/id-0-0-10 | FileCheck --check-prefix=CHECK-M1 %s

#include <stdint.h>
#include <stdio.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  struct { uint32_t a; int32_t b, c; } in;
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(&in, sizeof(in), 1, fp);
  fclose(fp);

  if (in.a == 0 || in.b == 0 || in.c == 0) return 0;

  // CHECK-ORIG-NOT: {{unsigned|signed|minus}}
  // CHECK-ORIG: Done
  int zero = argc - 2; // a constant 0 would let clang remove the division
  if (100 / in.a == zero) printf("unsigned 0\n");  // CHECK-U0: unsigned 0
  if (-100 / in.b == zero) printf("signed 0\n");   // CHECK-S0: signed 0
  if (100 / in.c == zero - 1) printf("minus 1\n"); // CHECK-M1: minus 1
  printf("Done\n");
  return 0;
}
