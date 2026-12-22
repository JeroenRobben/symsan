// The sscanf wrapper runs one directive at a time.  It has to stop at the first one
// that does not match, return what sscanf returns, and know %[.  With a %[ the
// wrapper ran past the end of the format and hung.
//
// The instrumented program has to print the same as the native one.
//
// RUN: printf x > %t.bin
// RUN: clang -o %t.uninstrumented %s
// RUN: %t.uninstrumented > %t.expected
// RUN: FileCheck %s < %t.expected
// RUN: env KO_USE_FASTGEN=1 %ko-clang -o %t.fg %s
// RUN: env TAINT_OPTIONS="taint_file=%t.bin output_dir=%t.out" timeout -s KILL 20 %t.fg > %t.actual
// RUN: diff %t.expected %t.actual

#include <stdio.h>
#include <string.h>
#include "lib.h"

static void scan(const char *in, const char *fmt) {
  char buf[32] = {0}, a[16] = "-", b[16] = "-";
  int n = -1;
  strcpy(buf, in);
  int r = sscanf(buf, fmt, a, b, &n);
  printf("'%s' '%s': %d %s %s %d\n", in, fmt, r, a, b, n);
}

int main() {
  // CHECK: length: 2 9 9 9
  char len[4] = {9, 9, 9, 9};
  sscanf("12", "%*d%hhn", &len[0]);
  printf("length: %d %d %d %d\n", len[0], len[1], len[2], len[3]);

  // CHECK: positional: 2 34 12
  int first = 0, second = 0, items = sscanf("12 34", "%2$d %1$d", &first, &second);
  printf("positional: %d %d %d\n", items, first, second);

  // CHECK: allocated: 1 word
  char *word = NULL;
  items = sscanf("word", "%ms", &word);
  printf("allocated: %d %s\n", items, word);

  int n = 0;
  char c = '-', buf[] = "x5";
  // CHECK: number: 0 0 -
  int r = sscanf(buf, "%d%c", &n, &c);
  printf("number: %d %d %c\n", r, n, c);

  // CHECK: 'a=b' '%1[a-z]=%1[a-z]%n': 2 a b 3
  scan("a=b", "%1[a-z]=%1[a-z]%n");
  // CHECK: 'a:b' '%1[a-z]=%1[a-z]%n': 1 a - -1
  scan("a:b", "%1[a-z]=%1[a-z]%n");
  // CHECK: 'port=80' '%15[^=]=%15s%n': 2 port 80 7
  scan("port=80", "%15[^=]=%15s%n");
  // CHECK: 'x]y' '%15[^]]]%15s%n': 2 x y 3
  scan("x]y", "%15[^]]]%15s%n");
  // CHECK: ']-y' '%15[]-]%15s%n': 2 ]- y 3
  scan("]-y", "%15[]-]%15s%n");
  // CHECK: 'ab cd ef' '%*s %s %s%n': 2 cd ef 8
  scan("ab cd ef", "%*s %s %s%n");
  // CHECK: '  ' '%s %s%n': -1 - - -1
  scan("  ", "%s %s%n");
  // CHECK: '' 'x%s%s%n': -1 - - -1
  scan("", "x%s%s%n");
  // CHECK: 'ab' '%s %s%n': 1 ab - -1
  scan("ab", "%s %s%n");
  // CHECK: '50% b' '%2s%% %s%n': 2 50 b 5
  scan("50% b", "%2s%% %s%n");
  return 0;
}
