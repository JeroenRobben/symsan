// labs is not instrumented, so it does not write a return label.  Called through a
// pointer, it got the label of the value that the previous call returned.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x07"*4)' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out | count 0

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include "lib.h"

__attribute__((noinline)) static int first(const unsigned char *in) {
  return in[0];
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  unsigned char in[4];
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(in, 1, 4, fp);
  fclose(fp);

  long (*fn)(long) = (long (*)(long))dlsym(RTLD_DEFAULT, "labs");
  if (!fn) return -1;

  volatile int a = first(in);
  // CHECK-ORIG: labs is 7
  if (fn(-7) == 7) printf("labs is 7\n");
  else printf("labs is not 7\n");
  return 0;
}
