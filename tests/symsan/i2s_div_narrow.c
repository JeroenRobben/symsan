// The divisor is an input value that is narrower than the division, so C / r has
// to be computed at the width of the division.  And in a memcmp of multiplied
// bytes, i2s divided by an input byte, which can be 0.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x0a\x00\x0a\x10" + bytes(8))' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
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

  struct { uint8_t a, pad; int16_t b; uint8_t c[8]; } in;
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(&in, sizeof(in), 1, fp);
  fclose(fp);

  if (in.a == 0 || in.b == 0) return 0;

  // CHECK-GEN-DAG: byte
  if (1000u / in.a == 5) printf("byte\n");
  // CHECK-GEN-DAG: short
  if (100000 / in.b == 50) printf("short\n");

  uint8_t want[8] = {7, 7, 7, 7, 7, 7, 7, 7}, h[8];
  // volatile: do not vectorize the loop
  for (volatile int i = 0; i < 8; i++) h[i] = in.c[i] * 6;
  int (*volatile cmp)(const void *, const void *, size_t) = memcmp;
  // 7 is not a multiple of 6: the solver only has to survive this
  if (cmp(h, want, 8) == 0) printf("equal\n");
  // CHECK-ORIG: Done
  printf("Done\n");
  return 0;
}
