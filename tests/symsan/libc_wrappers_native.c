// The wrappers in dfsan_custom.cpp have to do what the function they replace
// does.  Everything printed here is independent of the solver, so the
// instrumented program must print exactly what the native one prints.
//
//   open          passed its va_list as the mode of a new file, and changed the
//                 errno if it failed
//   realloc       freed the old block also when the allocation failed
//   reallocarray  copied past the end of the old block when growing it
//   recvfrom      passed 0 as the size of the address buffer
//   mmap          labeled ~2^64 bytes for an offset past the end of the file
//
// RUN: python -c'print("A"*20)' > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: rm -f %t.new && %t.uninstrumented %t.bin %t.new | FileCheck %s
// RUN: rm -f %t.new && env TAINT_OPTIONS="taint_file=%t.bin" %t.fg %t.bin %t.new | FileCheck %s

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include "lib.h"

static void test_open(const char *path) {
  struct stat st;
  umask(022);

  int fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, 0640);
  fstat(fd, &st);
  printf("open %04o\n", st.st_mode & 07777);
  close(fd);
  unlink(path);

  fd = openat(AT_FDCWD, path, O_CREAT | O_WRONLY | O_TRUNC, 0600);
  fstat(fd, &st);
  printf("openat %04o\n", st.st_mode & 07777);
  close(fd);

  errno = 0;
  fd = open(path, O_CREAT | O_EXCL | O_WRONLY, 0600);
  printf("open %d %s\n", fd, errno == EEXIST ? "EEXIST" : "other");
}

static void test_realloc(size_t huge) {
  char *p = malloc(16);
  strcpy(p, "kept");
  if (!realloc(p, huge)) printf("realloc %s\n", p);
  if (!reallocarray(p, huge, 1)) printf("reallocarray %s\n", p);
  free(p);

  p = malloc(1 << 20);
  p[0] = 'g';
  p[(1 << 20) - 1] = 'w';
  p = reallocarray(p, 64 << 20, 1);
  printf("grown %c%c\n", p[0], p[(1 << 20) - 1]);
  free(p);
}

static void test_recvfrom(void) {
  int rx = socket(AF_INET, SOCK_DGRAM, 0), tx = socket(AF_INET, SOCK_DGRAM, 0);
  struct sockaddr_in to = {0}, from = {0};
  socklen_t len = sizeof(to);
  char buf[16];

  to.sin_family = AF_INET;
  to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  bind(rx, (struct sockaddr *)&to, sizeof(to));
  getsockname(rx, (struct sockaddr *)&to, &len);
  sendto(tx, "ping", 4, 0, (struct sockaddr *)&to, sizeof(to));
  len = sizeof(from);
  ssize_t n = recvfrom(rx, buf, sizeof(buf), 0, (struct sockaddr *)&from, &len);
  printf("recvfrom %zd family %d len %u\n", n, from.sin_family == AF_INET,
         (unsigned)len);
  close(rx);
  close(tx);
}

static void test_mmap(const char *path) {
  int fd = open(path, O_RDONLY);
  void *p = mmap(NULL, 4096, PROT_READ, MAP_PRIVATE, fd, 1 << 20);
  printf("mmap %s\n", p == MAP_FAILED ? "failed" : "ok");
  close(fd);
}

int main(int argc, char **argv) {
  if (argc < 3) {
    fprintf(stderr, "Usage: %s [file] [new file]\n", argv[0]);
    return -1;
  }

  // CHECK: open 0640
  // CHECK-NEXT: openat 0600
  // CHECK-NEXT: open -1 EEXIST
  test_open(argv[2]);
  // CHECK-NEXT: realloc kept
  // CHECK-NEXT: reallocarray kept
  // CHECK-NEXT: grown gw
  test_realloc(SIZE_MAX / 2 + argc);
  // CHECK-NEXT: recvfrom 4 family 1 len 16
  test_recvfrom();
  // CHECK-NEXT: mmap ok
  test_mmap(argv[1]);
  return 0;
}
