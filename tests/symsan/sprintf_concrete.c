// What sprintf writes for %d, %c and so on is concrete.  The bytes kept the labels of
// what was in the buffer before, so the input was changed for nothing.
//
// RUN: printf '12-ff678' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -fno-builtin -o %t.fg %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %fgtest %t.fg %t.bin
// RUN: ls %t.out | count 0

#include <stdio.h>
#include <string.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  char buf[16] = {0};
  FILE *fp = chk_fopen(argv[1], "rb");
  chk_fread(buf, 1, 8, fp);
  fclose(fp);

  snprintf(buf, sizeof(buf), "%d%c%x", 12, '-', 255);
  if (strcmp(buf, "13-ff") == 0) printf("13\n");
  // CHECK-ORIG: 12-ff
  printf("%s\n", buf);
  return 0;
}
