// jigsaw compiles one function for equal ASTs.  Which bits an Extract takes, and
// which node a repeated subexpression is, were not part of the comparison, so the
// second branch of each pair was solved with the function of the first.
//
// RUN: printf '\1\1\1\1\2\2\2\2\3\3\3\3' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_DONT_OPTIMIZE=1 KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_JIGSAW=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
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

  unsigned char b[12] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(b, 1, sizeof(b), fp);
  fclose(fp);

  uint32_t x, y, z;
  memcpy(&x, b, 4);
  memcpy(&y, b + 4, 4);
  memcpy(&z, b + 8, 4);

  volatile uint32_t v = x + y;
  volatile unsigned char *p = (volatile unsigned char *)&v;
  // CHECK-GEN-DAG: byte 1
  if (p[1] == 0x12) printf("byte 1\n");
  // CHECK-GEN-DAG: byte 2
  if (p[2] == 0x34) printf("byte 2\n");

  uint32_t t = x + y;
  uint32_t u = t + z;
  // CHECK-GEN-DAG: minus t
  if (u - t == 100) printf("minus t\n");
  // CHECK-GEN-DAG: minus z
  if (u - z == 200) printf("minus z\n");
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
