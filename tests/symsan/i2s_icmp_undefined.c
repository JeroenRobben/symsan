// i2s checks its guess by computing the comparison again.  Two cases in which that
// gives no value: the guess makes a divisor zero, so it is wrong, and a number from
// atoi, whose text i2s must not take for the value.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\xff\xff\xff\xaf\x05\x00\x00\x0012\x00\x00")' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_USE_Z3=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  unsigned char b[12];
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(b, 1, sizeof(b), fp);
  fclose(fp);

  uint32_t x, y;
  char number[5] = {0};
  memcpy(&x, b, sizeof(x));
  memcpy(&y, b + 4, sizeof(y));
  memcpy(number, b + 8, 4);

  // CHECK-GEN-DAG: number
  if ((uint32_t)atoi(number) * 2 == y) printf("number\n");
  volatile uint32_t dividend = 0x90000000u; // or clang removes the division
  uint32_t divisor = x << 28;
  // CHECK-GEN-DAG: quotient
  if (divisor != 0 && dividend / divisor == 9) printf("quotient\n");
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
