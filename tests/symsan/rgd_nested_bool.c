// A comparison of a bool with an input byte, on the path to another branch.  jigsaw
// cannot solve it.  With SYMSAN_USE_NESTED, that must not make it drop the path of
// the later branch: a solution without the guard has b[2] > 1.
//
// RUN: printf '\7\3\1' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_USE_NESTED=1 SYMSAN_NO_I2S=1 SYMSAN_USE_JIGSAW=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s

#include <stdio.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  unsigned char b[3];
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(b, 1, sizeof(b), fp);
  fclose(fp);

  if (b[2] > 1) { printf("guard\n"); return 0; }
  unsigned is_large = b[0] > 5;
  if (is_large == b[1]) printf("same\n");
  // CHECK-GEN: sum
  if (b[1] * 3 + b[2] == 301) printf("sum\n");
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
