// Arrays inside a constant array are not tables for an index that selects the
// outer entry.  TaintPass took E[i].kind, T[i][2] and T[row][i] for a lookup in
// the first entry's array, so i2s inverted the wrong bytes: for `kind == 42` it
// wrote 1, the position of '*' (42) in E[0].name.
//
// Only a lookup in a known row is one: T[0][i].
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x00"*4)' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %afltest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s

// Each input has to reach the branch it was generated for.  The ones for the
// bounds check print "out of range".
// CHECK-GEN-NOT: Miss

#include <stdio.h>
#include "lib.h"

struct entry {
  char name[4];
  unsigned char kind;
};

static const struct entry E[32] = {[0] = {"a*", 1}, [9] = {"ef", 42}};
static const unsigned char T[96][8] = {
    [0] = {1, 2, 3, 'Z', 5, 6, 7, 8}, [5] = {0, 0, 'Z', 0, 0, 0, 'Y', 0}};

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  unsigned char b[4];
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(b, 1, sizeof(b), fp);
  fclose(fp);

  if (b[0] >= 32 || b[1] >= 96) { printf("out of range\n"); return 0; }
  volatile int five = 5;
  int row = five;

  int found = 0;
  if (E[b[0]].kind == 42) found = 1;
  if (T[b[1]][2] == 'Z') found = 1;
  if (T[row][b[2] & 7] == 'Y') found = 1;
  // CHECK-GEN: Good
  if (T[0][b[3] & 7] == 'Z') { printf("Good\n"); return 0; }

  // CHECK-ORIG: Miss
  // CHECK-GEN-NOT: Miss
  printf(found ? "Found\n" : "Miss\n");
  return 0;
}
