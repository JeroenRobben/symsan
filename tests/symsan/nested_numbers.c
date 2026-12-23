// A path constraint must not change the meaning of the number that is solved.
//
// atoi and strtol are solved as a fresh value that takes the place of the text in
// the input.  With nested solving, a branch is also solved together with the
// earlier conditions on the same text.  strtol(.., 16) and atoi were then the same
// value, and the solution for "== 7777" was the text "1e61".  A condition on a
// single character became one on the low byte of the number.
//
// Each of the two numbers is solved twice, alone and with its path constraint.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"00012" b"00034")' > %t.bin
// RUN: clang -O0 -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
//
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_Z3=1 SYMSAN_USE_NESTED=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
//
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_JIGSAW=1 SYMSAN_USE_NESTED=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  char buf[10], a[6] = {0}, b[6] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(buf, 1, sizeof(buf), fp);
  fclose(fp);
  memcpy(a, buf, 5);
  memcpy(b, buf + 5, 5);

  // CHECK-ORIG-NOT: solved
  if (strtol(a, NULL, 16) > 0x5000)
    printf("hex big\n");
  // CHECK-GEN-COUNT-2: solved base
  if (atoi(a) == 7777)
    printf("solved base\n");

  if (b[0] == '-')
    printf("minus\n");
  // CHECK-GEN-COUNT-2: solved character
  if (atoi(b) == 5677) // 0x162d, and 0x2d is '-'
    printf("solved character\n");
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
