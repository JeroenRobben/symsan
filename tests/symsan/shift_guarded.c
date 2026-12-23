// clang turns a search in a short string, or a small switch, into
//   c > 63 || !(mask & (1UL << c))
// For a c of 64 or more the shift is undefined, but its result is not used.  The
// parser added `c < 64` to the path constraints in that case too.  They then
// contradict the seed, so nested solving failed and fell back to the last branch
// alone, which leaves the path.
//
// RUN: printf 'x11' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out/* | xargs -n1 %t.uninstrumented | FileCheck --check-prefix=CHECK-GEN %s

#include <stdint.h>
#include <stdio.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  unsigned char c[3];
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(c, 1, 3, fp);
  fclose(fp);

  // is it one of " ;#"?
  uint64_t mask = 1UL << ' ' | 1UL << ';' | 1UL << '#';
  if ((c[0] > 63) | !(mask & (1UL << (c[0] & 255)))) {
    // CHECK-ORIG: other
    printf("other\n");
    if (c[1] != c[2]) {
      printf("not equal\n");
      return 0;
    }
    // needs c[0] > 74
    // CHECK-GEN: sum is 330
    if (c[0] + c[1] == 330) printf("sum is 330\n");
  } else {
    printf("separator\n");
  }
  return 0;
}
