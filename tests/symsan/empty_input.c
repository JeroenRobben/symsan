// An empty input file is valid: the program runs, without any symbolic bytes.
//
// The runtime aborted at startup ("CHECK failed: fsize > 0").  Solvers can produce
// an empty file, for example for strlen(buf) == 0.
//
// RUN: rm -f %t.bin && touch %t.bin
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: env TAINT_OPTIONS="taint_file=%t.bin" %t.fg %t.bin | FileCheck %s
// RUN: env TAINT_OPTIONS="taint_file=stdin" %t.fg /dev/stdin < %t.bin | FileCheck %s
// RUN: env KO_USE_Z3=1 %ko-clang -o %t.z3 %s
// RUN: env TAINT_OPTIONS="taint_file=%t.bin" %t.z3 %t.bin | FileCheck %s

#include <stdio.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  char buf[8] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  size_t n = fread(buf, 1, sizeof(buf), fp);
  fclose(fp);

  // CHECK: read 0
  printf("read %zu\n", n);
  if (buf[0] == 'A') printf("A\n");
  return 0;
}
