// jigsaw evaluates a constraint on many inputs while it searches, also on ones
// the program never divides by.  Below it tries x = -1, and INT_MIN / -1 and
// INT_MIN % -1 trap on x86 just like a division by 0, which killed the solver
// with SIGFPE.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x01\x00\x00\x00")' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_JIGSAW=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: %t.uninstrumented %t.out/id-0-0-1 | FileCheck --check-prefix=CHECK-GEN %s

// The remainder.  With x = -2 in the seed the search tries -1 right away.
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\xfe\xff\xff\xff")' > %t.rem.bin
// RUN: env KO_USE_FASTGEN=1 %ko-clang -DREMAINDER -o %t.rem.fg %s
// RUN: rm -rf %t.rem && mkdir -p %t.rem
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_JIGSAW=1 TAINT_OPTIONS="taint_file=%t.rem.bin output_dir=%t.rem" %afltest %t.rem.fg %t.rem.bin

#include <limits.h>
#include <stdio.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  int x;
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(&x, sizeof(x), 1, fp);
  fclose(fp);

  if (x == 0 || x == -1) return 0;
#ifdef REMAINDER
  if (INT_MIN % x == -5) {
#else
  if (INT_MIN / x == 0x40000000) {
#endif
    // CHECK-GEN: Good
    printf("Good\n");
  } else {
    // CHECK-ORIG: Bad
    printf("Bad\n");
  }
  return 0;
}
