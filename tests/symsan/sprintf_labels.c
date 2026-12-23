// The NUL that sprintf writes is concrete, but kept the label of what was in the
// buffer before.  A comparison of the result then had contradicting constraints and
// was not solved.  In truncated output, too few characters were labelled.
//
// RUN: printf 'abcdefgh12345678' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -fno-builtin -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env SYMSAN_USE_Z3=1 TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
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
  chk_fread(buf, 1, 16, fp);
  fclose(fp);

  char word[8] = {0};
  memcpy(word, buf + 2, 6);

  // buf + 6 still has the label of that input byte: snprintf writes a NUL there
  snprintf(buf, sizeof(buf), "%.6s", word);
  // CHECK-GEN-DAG: string
  if (strcmp(buf, "WXYZUV") == 0) printf("string\n");

  // cut off after three characters
  char small[4];
  snprintf(small, sizeof(small), "%s", word);
  // CHECK-GEN-DAG: small
  if (strcmp(small, "XYZ") == 0) printf("small\n");
  // CHECK-ORIG: cdefgh cde
  printf("%s %s\n", buf, small);
  return 0;
}
