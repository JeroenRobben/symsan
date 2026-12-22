// The default case of a switch is a path constraint too: no case matched.
//
// The seed takes the default, so the last branch can only be reached with 7: 6
// has the same upper bits but returns from the switch.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x05\x00\x00\x00")' > %t.bin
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

  switch (b[0]) {
  case 6:  printf("six\n");      return 0;
  case 19: printf("nineteen\n"); return 0;
  case 42: printf("answer\n");   return 0;
  }

  if (b[0] >> 1 == 3) {
    // CHECK-GEN: Good
    printf("Good\n");
    return 0;
  }
  // CHECK-ORIG: Bad
  printf("Bad\n");
  return 0;
}
