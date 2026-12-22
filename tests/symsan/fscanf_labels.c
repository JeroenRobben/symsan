// fscanf had no wrapper.  What it stored kept the label that was there before.  For
// `x == 77` that is byte 0, which `x` was initialized from: fgtest dropped the
// branch, and afltest changed byte 0.
//
// RUN: printf 'a 12 word' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s

#include <stdio.h>
#include <string.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  unsigned char first;
  char word[8] = {0}, rest = '-';
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(&first, 1, 1, fp);
  int x = first;
  // the third conversion fails: the input ends before it
  int n = fscanf(fp, "%d %7s %c", &x, word, &rest);
  fclose(fp);

  // CHECK-ORIG: 2 a 12 word -
  printf("%d %c %d %s %c\n", n, first, x, word, rest);
  // CHECK-GEN-DAG: 2 a 77 word -
  if (x == 77) printf("number\n");
  // CHECK-GEN-DAG: 2 a 12 Zord -
  if (word[0] == 'Z') printf("word\n");
  return 0;
}
