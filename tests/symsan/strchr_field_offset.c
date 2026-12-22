// The distance from the start of a string to a match, for a string that does not
// start at the first input byte.  The parser added the offset in the input, so
// `== 3` was solved with a match at -1.
//
// RUN: printf 'HDR:k=value;zz' > %t.bin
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

  char buf[32] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  fread(buf, 1, 31, fp); // a generated input can be shorter
  fclose(fp);

  const char *val = buf + 4;
  const char *p = strchr(val, '=');
  if (p == NULL) return 0;
  // CHECK-GEN-DAG: from val
  if (p - val == 3) printf("from val\n");
  // CHECK-GEN-DAG: from buf
  if (p - buf == 9) printf("from buf\n");
  // two searches that start at different places
  const char *e = strchr(val + 2, ';');
  // CHECK-GEN-DAG: from p
  if (e != NULL && e - p == 5) printf("from p\n");
  // CHECK-GEN-DAG: value has 3
  if (e != NULL && e - (p + 1) == 3) printf("value has 3\n");
  // a search that starts at the first match
  const char *next = strchr(p + 1, ';');
  // CHECK-GEN-DAG: next at 12
  if (next != NULL && next - buf == 12) printf("next at 12\n");
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
