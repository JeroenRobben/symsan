// Each solver has to write a number that parses to the value it found: also if it
// is longer than the one in the seed, negative, or does not fit in an int.
//
// RUN: printf '12' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_JIGSAW=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_Z3=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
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
  // CHECK-ORIG: 12
  printf("%ld\n", v);
  // CHECK-GEN-DAG: equal
  if (v == 77) printf("equal\n");
  // CHECK-GEN-DAG: negative
  if (v == -5) printf("negative\n");
  // CHECK-GEN-DAG: large
  if (v == 5000000000) printf("large\n");
  // CHECK-GEN-DAG: truncated
  if ((int)v == 123456) printf("truncated\n");
  // atoi returns an int
  // CHECK-GEN-DAG: atoi
  if (atoi(buf) == 78) printf("atoi\n");
  // base 0 accepts a decimal number
  // CHECK-GEN-DAG: base 0
  if (strtol(buf, NULL, 0) == 79) printf("base 0\n");
  return 0;
}
