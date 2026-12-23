// A number that is a part of the input.  What comes after it has to stay, and has
// to move if the number gets shorter or longer.
//
// RUN: printf '640,480x' > %t.bin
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

  // `end` is not initialized: strtol does that
  char *end;
  long v = strtol(buf, &end, 10);
  // CHECK-ORIG: 640 ,480x
  // CHECK-GEN-DAG: 7 ,480x
  // CHECK-GEN-DAG: 12345 ,480x
  printf("%ld %s\n", v, end);
  if (v == 7) printf("shorter\n");
  if (v == 12345) printf("longer\n");
  // CHECK-GEN-DAG: 640 ;480x
  if (*end == ';') printf("separator\n");

  int w = 0, h = 0;
  if (sscanf(buf, "%d,%d", &w, &h) != 2) return 0;
  // CHECK-GEN-DAG: 640 ,9x
  if (h == 9) printf("height\n");
  return 0;
}
