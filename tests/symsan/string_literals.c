// Concrete strings in string constraints.  They were given to z3 as C strings that
// can contain escapes: "\\u0041" was read as "A", and a table with a NUL was cut
// off there.  And strcat to an empty string was not parsed at all.
//
// RUN: printf 'xhelloab' > %t.bin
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

char table[4] = {'w', 0, 'x', 'z'};

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  char buf[32] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  fread(buf, 1, 31, fp); // a generated input can be shorter
  fclose(fp);

  // CHECK-GEN-DAG: escape
  if (strstr(buf + 1, "\\u0041") != NULL) printf("escape\n");

  char c = buf[0];
  if (c >= 'x' && c <= 'z') {
    // CHECK-GEN-DAG: last in table
    char *entry = memchr(table, c, sizeof(table));
    if (entry != NULL && entry - table == 3) printf("last in table\n");
  }

  char name[32];
  name[argc - 2] = 0; // an empty string
  strncat(name, buf, 10);
  // CHECK-GEN-DAG: concat
  if (strcmp(name, "superuser") == 0) printf("concat\n");
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
