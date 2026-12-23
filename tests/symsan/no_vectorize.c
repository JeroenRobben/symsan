// ko-clang builds at -O3, and TaintPass does not track vectors, so ko-clang has
// to turn both vectorizers off.  It passed the flags before its own -O3, which
// turned them on again: the loop below became one <16 x i8> lshr, its result
// had no labels, and fgtest saw no events at all.
//
// RUN: rm -rf %t.out
// RUN: mkdir -p %t.out
// RUN: python -c'print("A"*16)' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: %t.uninstrumented %t.out/id-0-0-0 | FileCheck --check-prefix=CHECK-GEN %s

// The target's own -O flag must not turn them on either.  This always worked.
// RUN: rm -rf %t.o2 && mkdir -p %t.o2
// RUN: env KO_DONT_OPTIMIZE=1 KO_USE_FASTGEN=1 %ko-clang -O2 -o %t.o2.fg %s
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.o2" %fgtest %t.o2.fg %t.bin
// RUN: %t.uninstrumented %t.o2/id-0-0-0 | FileCheck --check-prefix=CHECK-GEN %s

#include <stdio.h>
#include <string.h>
#include "lib.h"

static const unsigned char want[16] = {1, 2,  3,  4,  5,  6,  7,  8,
                                       9, 10, 11, 12, 13, 14, 15, 1};

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  unsigned char in[16], out[16];
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(in, 1, sizeof(in), fp);
  fclose(fp);

  for (int i = 0; i < 16; i++)
    out[i] = in[i] >> 4;

  if (memcmp(out, want, sizeof(out)) == 0) {
    // CHECK-GEN: Good
    printf("Good\n");
  } else {
    // CHECK-ORIG: Bad
    printf("Bad\n");
  }
  return 0;
}
