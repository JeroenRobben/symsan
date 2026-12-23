// A branch on a number has to respect the earlier branches on the same number.
//
// RUN: printf '5000' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s

#include <stdio.h>
#include <stdlib.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  char buf[32] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  fread(buf, 1, sizeof(buf) - 1, fp);
  fclose(fp);

  long v = strtol(buf, NULL, 10);
  if (v > 1000) {
    // CHECK-ORIG: large
    printf("large\n");
    // CHECK-GEN: target
    if (v % 256 == 7) printf("target\n");
  }
  return 0;
}
