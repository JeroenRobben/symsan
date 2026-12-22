// i2s tries every input value as the operand of a division, also values that the
// program never divides.  INT64_MIN / -1 killed it with SIGFPE.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x00"*7 + b"\x80" + b"\x00"*8 + b"\x05" + b"\x00"*7)' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin

#include <stdint.h>
#include <stdio.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  struct { int64_t y, unused, x; } in;
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(&in, sizeof(in), 1, fp);
  fclose(fp);

  volatile int64_t minus_one = -1; // or clang removes the division
  int64_t divisor = minus_one;
  if (in.x == INT64_MIN) return 0;
  if (in.x / divisor == in.y / 3) printf("equal\n");
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
