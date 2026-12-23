// Numbers in records.  Writing one must not damage what comes after it: the next
// number, which is closer than the size of a long, fields at fixed offsets, or a
// number that follows without a separator.
// (jigsaw and z3 of the RGD solvers keep the value of a number in the 8 bytes from
// its start, so w and h share some.  They only find values that agree in those.)
//
// RUN: printf '640,480 rest00000012MAGIC1234' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_Z3=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_JIGSAW=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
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

  char buf[64] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  fread(buf, 1, sizeof(buf) - 1, fp); // a generated input can have another size
  fclose(fp);

  char *end = buf;
  long w = strtol(buf, &end, 10);
  long h = *end == ',' ? strtol(buf + (end - buf) + 1, &end, 10) : 0;
  // CHECK-GEN-DAG: size ok, rest
  if ((w > 1000) & (h % 7 == 3)) printf("size ok,%.5s\n", end);

  if (memcmp(buf + 20, "MAGIC", 5) == 0) {
    char count[9] = {0};
    memcpy(count, buf + 12, 8);
    // CHECK-GEN-DAG: count 7
    if (atoi(count) == 7) printf("count 7\n");
    unsigned x = 0, y = 0;
    sscanf(buf + 25, "%2x%2x", &x, &y);
    // CHECK-GEN-DAG: x 5, y 34
    if (x == 5) printf("x 5, y %x\n", y);
  }
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
