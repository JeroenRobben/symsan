// A select on bools is a logical AND only if its false operand is the constant
// false.  Here both operands depend on the input, and the one the seed selects
// is false.  Taken for `b[0] > 10 && b[1] == 5`, the constraint b[2] != 6 was
// lost, and the last branch was solved with b[2] = 6, which returns earlier.
//
// The second half is the same for a logical OR: both operands are true.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x05c0\x00")' > %t.bin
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

  _Bool x = b[0] > 10 ? b[1] == 5 : b[2] == 6;
  _Bool y = b[0] < 9 ? b[1] > 0x53 : b[3] == 0;
  if (x) { printf("x\n"); return 0; }
  if (!y) { printf("not y\n"); return 0; }

  // CHECK-GEN-DAG: Good1
  if (b[2] >> 1 == 3) { printf("Good1\n"); return 0; }
  // b[0] stays 5, so b[1] > 0x53 has to hold.  0x50 to 0x53 are wrong here.
  // CHECK-GEN-DAG: Good2
  if (b[0] * 256 + (b[1] >> 3) == 5 * 256 + 10) { printf("Good2\n"); return 0; }
  // CHECK-ORIG: Bad
  printf("Bad\n");
  return 0;
}
