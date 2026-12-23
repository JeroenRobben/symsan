// jigsaw has to read the right input bytes when two reads overlap.
//
// Each input byte has one slot in the argument array, so a read that shares
// bytes with an earlier read does not have consecutive slots.  jigsaw took the
// slot of the first byte and counted on from there: the other bytes came from
// somewhere else, and it reported solutions that do not satisfy the condition.
//
// The three comparisons have the same shape but overlap by 2, 1 and 0 bytes.
// They need different compiled functions, so this also covers the cache.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(bytes([5, 5, 0xe3, 1, 0xfb, 5, 5, 5, 0x16, 5, 5, 0]) * 3)' > %t.bin
// RUN: clang -O0 -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
//
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_JIGSAW=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: %t.uninstrumented %t.out/id-0-0-0 | FileCheck --check-prefix=CHECK-A %s
// RUN: %t.uninstrumented %t.out/id-0-0-1 | FileCheck --check-prefix=CHECK-B %s
// RUN: %t.uninstrumented %t.out/id-0-0-2 | FileCheck --check-prefix=CHECK-C %s

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lib.h"

static int greater(const char *wide, const char *narrow) {
  int64_t a;
  int32_t b;
  memcpy(&a, wide, sizeof(a));
  memcpy(&b, narrow, sizeof(b));
  return a > b;
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  char buf[36] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(buf, 1, sizeof(buf), fp);
  fclose(fp);

  if (greater(buf + 3, buf + 1)) {
    // CHECK-ORIG: a greater
    printf("a greater\n");
  } else {
    // CHECK-A: a not greater
    printf("a not greater\n");
  }
  if (greater(buf + 15, buf + 12)) {
    // CHECK-ORIG: b greater
    printf("b greater\n");
  } else {
    // CHECK-B: b not greater
    printf("b not greater\n");
  }
  if (greater(buf + 24, buf + 32)) {
    // CHECK-ORIG: c greater
    printf("c greater\n");
  } else {
    // CHECK-C: c not greater
    printf("c not greater\n");
  }
  return 0;
}
