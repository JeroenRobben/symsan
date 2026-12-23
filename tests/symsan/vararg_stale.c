// The caller's instrumentation does not label variadic arguments.  va_arg read
// what an earlier function had left in the same stack memory.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x07"*4)' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_Z3=1 %ko-clang -o %t.z3 %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %t.z3 %t.bin
// RUN: ls %t.out | count 1
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s

#include <stdarg.h>
#include <stdio.h>
#include "lib.h"

__attribute__((noinline)) static int checksum(const unsigned char *in) {
  volatile int tmp[128];
  int s = 0;
  for (int i = 0; i < 128; i++) tmp[i] = in[i % 4];
  for (int i = 0; i < 128; i++) s += tmp[i];
  return s;
}

__attribute__((noinline)) static int sum(int n, ...) {
  va_list ap;
  va_start(ap, n);
  int r = va_arg(ap, int);
  va_list rest;
  va_copy(rest, ap);
  for (int i = 1; i < n; i++) r += va_arg(rest, int);
  va_end(rest);
  va_end(ap);
  return r;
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

  volatile int s = checksum(in);
  // CHECK-ORIG: sum is 21
  if (sum(3, 7, 7, 7) == 21) printf("sum is 21\n");
  else printf("sum is not 21\n");
  // this one does depend on the input, and was not reached by fgtest
  // CHECK-GEN: byte is A
  if (in[0] == 'A') printf("byte is A\n");
  return 0;
}
