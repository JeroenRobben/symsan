// memcmp cases for which i2s wrote an input that does not take the branch.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"aaaaaaaa\x01\x02\x03\x04\x05\x06")' > %t.bin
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

int (*volatile cmp)(const void *, const void *, size_t) = memcmp;

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  unsigned char b[14];
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(b, 1, sizeof(b), fp);
  fclose(fp);

  // To make equal buffers differ, i2s added 8 to a byte.  The shift drops that.
  static const unsigned char six[8] = {6, 6, 6, 6, 6, 6, 6, 6};
  unsigned char hi[8];
#pragma clang loop vectorize(disable) unroll(disable)
  for (int i = 0; i < 8; i++) hi[i] = b[i] >> 4;
  // CHECK-GEN-DAG: differs
  if (cmp(hi, six, 8) != 0) { printf("differs\n"); return 0; }

  // Neither buffer is constant.  i2s took the 'A' for the constant one and copied
  // it, with zeros after it, over b[8..11].
  const unsigned char *in = b + 8;
  unsigned char mixed[4] = {in[4], 'A', in[5], 'G'};
  // CHECK-GEN-DAG: equal
  if (cmp(mixed, in, 4) == 0) { printf("equal\n"); return 0; }

  // CHECK-ORIG: seed
  printf("seed\n");
  return 0;
}
