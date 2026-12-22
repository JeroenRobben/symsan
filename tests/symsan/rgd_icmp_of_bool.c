// The result of a comparison compared with an input byte.  The parser replaced
// that with the constant false, and solved only the other half of the condition.
//
// RUN: printf '\7\1a' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_Z3=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// jigsaw does not know such a comparison, and has to solve the other half
// RUN: printf '\7\2Z' > %t.half
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_JIGSAW=1 TAINT_OPTIONS="taint_file=%t.half output_dir=%t.out" %afltest %t.fg %t.half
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

  unsigned char b[3] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(b, 1, sizeof(b), fp);
  fclose(fp);

  int big = b[0] > 5;
  // CHECK-ORIG: same
  // CHECK-GEN: different
  if (big == b[1] || b[2] == 'Z') printf("same\n");
  else printf("different\n");
  return 0;
}
