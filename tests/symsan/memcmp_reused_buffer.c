// Comparisons of the same input with one buffer that gets new contents.  The label
// was found by the address of the buffer, so the second and third comparison were
// solved with the contents of the first.
//
// RUN: printf 'aaaaaaaaaaaaaaaaaaaa' > %t.bin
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
  chk_fread(buf, 1, 20, fp);
  fclose(fp);

  const char *keys[] = {"ABCDEFGHIJKLMNOP", "QRSTUVWXYZ012345", "abcdefghijklmnop"};
  char key[32];
  for (int i = 0; i < 3; i++) {
    strcpy(key, keys[i]);
    // CHECK-GEN-DAG: match 0
    // CHECK-GEN-DAG: match 1
    // CHECK-GEN-DAG: match 2
    if (memcmp(buf, key, 16) == 0) printf("match %d\n", i);
  }
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
