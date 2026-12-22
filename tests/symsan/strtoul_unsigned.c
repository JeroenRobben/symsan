// Text for numbers from functions that return an unsigned one.  "-1294967296" has the
// value of 3000000000 as well, but programs often check for a digit first, and it is
// longer than a field of 10 characters.  Also, strchr on the same text must not make
// the solver replace the NUL that it writes after a shorter number.
//
// RUN: printf '0000000077abc k=1234' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_Z3=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_NO_I2S=1 SYMSAN_USE_JIGSAW=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  char buf[32] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  fread(buf, 1, sizeof(buf) - 1, fp); // a generated input can have another size
  fclose(fp);

  if (buf[0] != '-') {
    unsigned x = strtoul(buf, NULL, 10);
    // CHECK-GEN-DAG: int
    if (x == 3000000000u) printf("int\n");
    // CHECK-GEN-DAG: long
    if (strtoul(buf, NULL, 10) == 0xfffffffffffffff0ul) printf("long\n");
    unsigned field = 0;
    sscanf(buf, "%10u", &field);
    // CHECK-GEN-DAG: field
    if (field == 3000000001u) printf("field\n");
  }
  char *key = strchr(buf + 14, '=');
  // CHECK-GEN-DAG: after key
  if (key != NULL && strtoul(buf + 16, NULL, 16) == 7) printf("after key\n");
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
