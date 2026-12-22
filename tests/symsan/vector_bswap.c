// llvm.bswap on a vector.  TaintPass asked the vector type for its integer bit
// width and crashed the compiler.  Vectors are not tracked, so the only claim
// here is that the program builds and computes the same value.
//
// RUN: python -c'print("ABCD"*4)' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: env TAINT_OPTIONS="taint_file=%t.bin" %t.fg %t.bin | FileCheck %s

#include <stdint.h>
#include <stdio.h>
#include "lib.h"

typedef uint32_t v4u32 __attribute__((vector_size(16)));

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  v4u32 v;
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(&v, sizeof(v), 1, fp);
  fclose(fp);

  // InstCombine turns this into llvm.bswap.v4i32
  v = (v >> 24) | ((v >> 8) & 0xff00) | ((v << 8) & 0xff0000) | (v << 24);
  // CHECK: 41424344
  printf("%08x\n", v[argc]);
  return 0;
}
