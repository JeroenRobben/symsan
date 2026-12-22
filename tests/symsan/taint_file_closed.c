// Only the taint file is tainted: not stdin before the file is opened, and not
// an anonymous mapping (fd -1) after it is closed.
//
// RUN: python -c'import sys; sys.stdout.buffer.write(b"\x00"*4)' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented %t.bin < %t.bin | FileCheck --check-prefix=CHECK-ORIG %s
// RUN: env KO_USE_Z3=1 %ko-clang -o %t.z3 %s
// RUN: rm -rf %t.out && mkdir -p %t.out
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" %t.z3 %t.bin < %t.bin
// RUN: ls %t.out | count 0

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stdio.h>
#include "lib.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [file]\n", argv[0]);
    return -1;
  }

  unsigned char in[4];
  unsigned char other[4];
  if (read(0, other, 4) != 4) return -1;

  int fd = open(argv[1], O_RDONLY);
  if (read(fd, in, 4) != 4) return -1;
  close(fd);

  unsigned char *map = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
                            MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (map == MAP_FAILED) return -1;

  if (other[2] == 'X') printf("stdin has X\n");
  if (map[2] == 'X') printf("map has X\n");
  // CHECK-ORIG: done
  printf("done\n");
  return 0;
}
