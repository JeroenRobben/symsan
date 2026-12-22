// Each byte that sscanf writes gets the label of the input it comes from, and the
// bytes it only reads keep theirs.
//
// Each branch below needs an input with that byte changed.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"v=5;  ab cde 17 9")' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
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
  fread(buf, 1, sizeof(buf) - 1, fp);
  fclose(fp);

  int v = 0;
  char word[8] = {0}, chars[3] = {0};
  struct { unsigned char r; short h; } c = {0};
  sscanf(buf, "v=%d;%7s %3c %hhu %hd", &v, word, chars, &c.r, &c.h);

  // literal text is only read
  // CHECK-GEN-DAG: literal
  if (buf[0] == 'w') printf("literal\n");
  // %s skips the white space first
  // CHECK-GEN-DAG: word
  if (word[1] == 'Y') printf("word\n");
  // %3c writes three characters
  // CHECK-GEN-DAG: chars
  if (chars[2] == 'Z') printf("chars\n");
  // CHECK-GEN-DAG: byte 8 9
  if (c.r == 8) printf("byte%s\n", buf + 12); // the space stays
  // CHECK-GEN-DAG: half
  if (c.h == 3) printf("half\n");

  // %ms stores a pointer as well, here to a variable that is not initialized
  char *copy;
  if (sscanf(buf + 5, "%ms", &copy) == 1) {
    // CHECK-GEN-DAG: allocated
    if (copy[0] == 'X') printf("allocated\n");
    free(copy);
  }

  // CHECK-ORIG: 5 ab 17 9
  printf("%d %s %d %d\n", v, word, c.r, c.h);
  return 0;
}
