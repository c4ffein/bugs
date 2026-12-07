#include <stdio.h>
#include <stdlib.h>
#include "scotch.h"
int main (int argc, char **argv) {
  int m = atoi (argv[1]);
  if (m == 0) { for (int i = 0; i < 5; i ++) printf ("%ld ", (long) SCOTCH_randomVal (1000)); printf ("\n"); }
  if (m == 1) { printf ("%ld\n", (long) SCOTCH_randomVal (0)); }
  if (m == 2) { SCOTCH_randomReset (); for (int i = 0; i < 5; i ++) printf ("%ld ", (long) SCOTCH_randomVal (-5)); printf ("\n"); }
  if (m == 3) { FILE *f = fopen (argv[2], "r"); printf ("load=%d\n", SCOTCH_randomLoad (f)); for (int i = 0; i < 5; i ++) printf ("%ld ", (long) SCOTCH_randomVal (1000)); printf ("\n"); }
  if (m == 4) { SCOTCH_randomReset (); for (int i = 0; i < 5; i ++) printf ("%ld ", (long) SCOTCH_randomVal (1000)); printf ("\n"); SCOTCH_randomSave (stdout); }
  return 0;
}
