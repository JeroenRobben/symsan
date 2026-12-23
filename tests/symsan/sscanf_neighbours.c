// %hhu writes one byte and %hd two.  Four were labelled, so the fields next to them
// seemed to depend on the input, and it was changed for nothing.
//
// RUN: printf '17 9' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out | count 0

#include <stdio.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  char buf[8] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(buf, 1, 4, fp);
  fclose(fp);

  struct { unsigned char r, g; short h, next; } c = {0};
  sscanf(buf, "%hhu %hd", &c.r, &c.h);
  if (c.g == 1) printf("g is 1\n");
  if (c.next == 1) printf("next is 1\n");

  // CHECK-ORIG: 17 0 9 0
  printf("%d %d %d %d\n", c.r, c.g, c.h, c.next);
  return 0;
}
