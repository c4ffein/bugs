#include <stdio.h>
#include <stdlib.h>
#include <scotch.h>
int main (int argc, char ** argv) {
  SCOTCH_Context * c = SCOTCH_contextAlloc ();
  int * coretab = malloc (1 * sizeof (int));      /* one entry only */
  int o;
  coretab[0] = 0;
  SCOTCH_contextInit (c);
  o = SCOTCH_contextThreadSpawn (c, atoi (argv[1]), coretab);
  printf ("spawn (%d, coretab[1]) returned %d\n", atoi (argv[1]), o);
  SCOTCH_contextExit (c);
  return 0;
}
