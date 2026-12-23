// Arguments that are passed on the stack: structs of more than 16 bytes, and
// variadic arguments after the sixth.  The callee read the labels that an earlier
// function had left there.  With the one for uninitialized memory, fgtest ended at
// `table[t.kind & 3]` and generated nothing.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x01\x02\x03\x04"*2)' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_Z3=1 %ko-clang -o %t.z3 %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %t.z3 %t.bin
// RUN: ls %t.out | count 2
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out | count 2
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "lib.h"

struct token { long kind; const char *text; int len; int line; };
static const char table[4] = "abcd";

__attribute__((noinline)) static void dirty(int v) {
  volatile int tmp[128];
  for (int i = 0; i < 128; i++) tmp[i] = v;
}

__attribute__((noinline)) static void use(int n, struct token t, struct token u) {
  // CHECK-ORIG: kind b c
  printf("kind %c %c\n", table[t.kind & 3], table[u.kind & 3]);
  // CHECK-GEN-DAG: len {{[0-9]+}} is 1234
  if (t.len == 1234) printf("len %d is 1234\n", n);
  // CHECK-GEN-DAG: line {{[0-9]+}} is 4321
  if (u.line == 4321) printf("line %d is 4321\n", n);
}

// the double and the first five variadic integers are passed in registers
__attribute__((noinline)) static int last(int n, double d, ...) {
  va_list ap;
  va_start(ap, d);
  int r = 0;
  while (n--) r = va_arg(ap, int);
  va_end(ap);
  return r;
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  int in[2];
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(in, 4, 2, fp);
  fclose(fp);

  dirty(in[0]);
  // these do not depend on the input
  if (last(9, 0.5, 1, 2, 3, 4, 5, 6, 7, 8, argc + 7) != 9) printf("wrong\n");
  dirty(in[0]);
  struct token t = {1, "t", in[0], argc}, u = {argc, "u", argc, in[1]};
  use(argc, t, u);
  return 0;
}
