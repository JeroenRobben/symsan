// The fscanf wrapper reads the input a second time for the labels.  That must not
// change what the program sees: the instrumented one has to print the same.
//
// RUN: printf '12 34 5x15 6' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin > %t.expected
// RUN: FileCheck %s < %t.expected
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: env TAINT_OPTIONS="taint_file=%t.bin" %t.fg %t.bin > %t.actual
// RUN: diff %t.expected %t.actual

#include <errno.h>
#include <stdio.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  FILE *fp = chk_fopen(argv[1], "rb");
  int x = 0, y = 0, z = 0;
  char len[4] = {9, 9, 9, 9};
  // CHECK: positional: 2 34 12
  int n = fscanf(fp, "%2$d %1$d", &x, &y);
  printf("positional: %d %d %d\n", n, x, y);
  // CHECK: length: 5 2 9 9 9
  fscanf(fp, "%d%hhn", &z, &len[0]);
  printf("length: %d %d %d %d %d\n", z, len[0], len[1], len[2], len[3]);
  // CHECK: ungetc: x 95 6
  char c = fgetc(fp);
  fgetc(fp);
  ungetc('9', fp);
  errno = 0;
  fscanf(fp, "%d %d", &x, &y);
  printf("ungetc: %c %d %d %d\n", c, x, y, errno);
  fclose(fp);
  // CHECK: no file: 7 0
  char text[] = "7 ";
  fp = fmemopen(text, sizeof(text), "r");
  errno = 0;
  fscanf(fp, "%d", &x);
  printf("no file: %d %d\n", x, errno);
  fclose(fp);
  // C23 reads a binary number here, but this is not compiled for it
  // CHECK: no binary: 1 0 1 0
  char binary[] = "0b11 0b11";
  int m = sscanf(binary, "%i", &x);
  printf("no binary: %d %d", m, x);
  fp = fmemopen(binary, sizeof(binary), "r");
  m = fscanf(fp, "%i", &x);
  printf(" %d %d\n", m, x);
  fclose(fp);
  return 0;
}
