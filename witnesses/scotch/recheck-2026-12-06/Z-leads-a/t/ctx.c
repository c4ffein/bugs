#include <stdio.h>
#include <stdlib.h>
#include "scotch.h"
extern void *__libc_malloc (size_t);
static int armed = 0;
void *malloc (size_t n) { if (armed) { armed = 0; fprintf (stderr, "failing malloc(%zu)\n", n); return NULL; } return __libc_malloc (n); }
int main (void) {
  SCOTCH_Context c; int o;
  armed = 1;
  o = SCOTCH_contextInit (&c);
  armed = 0;
  fprintf (stderr, "contextInit -> %d\n", o);
  SCOTCH_contextExit (&c);
  fprintf (stderr, "contextExit returned\n");
  return 0;
}
