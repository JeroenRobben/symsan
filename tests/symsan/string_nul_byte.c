// NUL bytes in inputs of string functions.  A byte that was searched for in a
// table could not be 0 in any later branch.  And if 0 was the solution for a byte
// of a string, 'A' was written to the input.
//
// RUN: printf 'xbcdef' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// RUN: env KO_USE_Z3=1 %ko-clang -o %t.z3 %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %t.z3 %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s

#include <stdio.h>
#include <string.h>
#include "lib.h"

char seps[3] = {',', ';', ':'};

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  char buf[32] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  fread(buf, 1, 31, fp); // a generated input can be shorter
  fclose(fp);

  // CHECK-GEN-DAG: zero 0
  if (memchr(seps, buf[0], sizeof(seps)) == NULL) {
    if (buf[0] == 0) printf("zero 0\n");
  }
  char *p = strchr(buf + 1, ':');
  // CHECK-GEN-DAG: zero 3
  if (buf[1] != 0 && buf[2] != 0 && buf[3] == 0) printf("zero 3\n");
  if (p != NULL) printf("found\n");
  // CHECK-GEN-DAG: one of 4 and 5
  if ((buf[4] == 0) | (buf[5] == 0)) printf("one of 4 and 5\n");
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
