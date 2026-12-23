// Path constraints in the RGD parser (SYMSAN_USE_NESTED).  Two bugs:
// - only the constraints on the last input byte of a condition were used;
// - of a taken `a || b` both sides were kept, although only one has to hold.
//
// RUN: printf '\5\0\0\0M\0' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_USE_NESTED=1 SYMSAN_NO_I2S=1 SYMSAN_USE_Z3=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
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

  unsigned char b[6] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(b, 1, sizeof(b), fp);
  fclose(fp);

  uint16_t x;
  memcpy(&x, b, 2);
  if (b[1] > 1) { printf("guard\n"); return 0; }
  // CHECK-GEN-DAG: reached x
  if (x + b[2] == 600) printf("reached x\n");

  unsigned c = b[4], d = b[5];
  if (c == d) { printf("equal\n"); return 0; }
  // one branch on an `or`, as long as both sides print something
  if (c == 77 || d == 99) {
    // CHECK-ORIG: in or
    // CHECK-GEN-DAG: reached or
    if (c + d == 100) printf("reached or\n");
    else printf("in or\n");
  } else {
    printf("not in or\n");
  }
  return 0;
}
