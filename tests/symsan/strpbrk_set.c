// strpbrk() finds the first of all characters in the set.
//
// The z3 parser searched only for the first character of the set.  If the seed has
// another one, the path constraint was wrong as well: here, that there is a ':'.
//
// RUN: printf 'ab=def;ghij' > %t.bin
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

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  char buf[16] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  fread(buf, 1, sizeof(buf) - 1, fp); // a generated input can have another size
  fclose(fp);

  char *p = strpbrk(buf, ":;=");
  // CHECK-GEN-DAG: none
  if (p == NULL) {
    printf("none\n");
    return 0;
  }
  // CHECK-GEN-DAG: at 5
  if (p - buf == 5) printf("at 5\n");
  // a search that starts after the first match
  // CHECK-GEN-DAG: no other
  if (strpbrk(p + 1, ":;=") == NULL) printf("no other\n");
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
