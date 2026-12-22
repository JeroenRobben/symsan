// i2s inverts `x op C` from one sample.  Its answer has to be checked, because it
// comes first: a wrong one is written out and z3 is not asked.
//
// Each branch below got an input that does not take it.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x01\x00\x00\x00\x03\x45\x05\x05\xe8\x03\x00\x00\x00\x00\x00\x00\x05\x00\x00\x00KEEP")' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_USE_Z3=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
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

  unsigned char b[24];
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(b, 1, sizeof(b), fp);
  fclose(fp);

  uint32_t x;
  uint64_t y, z;
  memcpy(&x, b, sizeof(x));
  memcpy(&y, b + 8, sizeof(y));
  memcpy(&z, b + 16, sizeof(z));

  // CHECK-ORIG: seed
  // multiplication wraps: only 0xaaaaaaad, not 7 / 3
  // CHECK-GEN-DAG: mul
  if (x * 3u == 7u) { printf("mul\n"); return 0; }
  // the inverse of `/` ignored the `| 1`: 2 gives 100 / 3 again
  // CHECK-GEN-DAG: div
  if (100 / (b[4] | 1u) != 33) { printf("div\n"); return 0; }
  // the mask itself, 0xf0, is not below 0x35
  // CHECK-GEN-DAG: and
  if ((b[5] & 0xf0) < 0x35) { printf("and\n"); return 0; }
  // the mask for 8 bytes was 0, and so was the answer
  // CHECK-GEN-DAG: rem
  if (y % 1000 == 1) { printf("rem\n"); return 0; }
  // only the lowest byte matters, and the others must stay
  // CHECK-GEN-DAG: low, KEEP
  if ((uint8_t)z == 42) { printf("low, %.4s\n", b + 20); return 0; }
  printf("seed\n");
  return 0;
}
