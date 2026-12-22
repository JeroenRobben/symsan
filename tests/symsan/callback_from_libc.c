// twalk calls visit from libc, which does not write argument labels.  visit read
// the ones of an earlier call: mix() in main, or mix() in visit itself.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x07"*4)' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out | count 0

#include <search.h>
#include <stdio.h>
#include "lib.h"

static unsigned char in[4];
static int leaves, others;

__attribute__((noinline)) static int mix(int a, int b, int c) {
  return a ^ (b << 1) ^ (c << 2);
}

static int compare(const void *a, const void *b) {
  return *(const int *)a - *(const int *)b;
}

static void visit(const void *node, VISIT which, int depth) {
  if (which == leaf) leaves++;
  else others++;
  volatile int m = mix(in[0] - 4, in[1] - 4, in[2] - 4);
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(in, 1, 4, fp);
  fclose(fp);

  static int keys[] = {5, 6};
  void *root = NULL;
  tsearch(&keys[0], &root, compare);
  tsearch(&keys[1], &root, compare);

  volatile int m = mix(in[0] - 7, in[1] - 7, in[2] - 7);
  twalk(root, visit);
  // CHECK-ORIG: leaves 1, others 3
  printf("leaves %d, others %d\n", leaves, others);
  return 0;
}
