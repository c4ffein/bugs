#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "scotch.h"
int esmumps_strat1 (const SCOTCH_Num, const SCOTCH_Num, const int, const SCOTCH_Num, const SCOTCH_Num, const double, const int, FILE * const, char * const);
int main (int argc, char **argv) {
  if (!strcmp (argv[1], "prog")) {
    SCOTCH_errorProg ("longprogname");
    SCOTCH_errorProg ("ab");
    SCOTCH_errorPrint ("hello");
  }
  else if (!strcmp (argv[1], "strat")) {
    char buf[4096]; SCOTCH_Strat s; int o;
    esmumps_strat1 (1, 120, atoi (argv[2]), 0, 100000, 0.08, 0, stdout, buf);
    printf ("%s\n", buf);
    SCOTCH_stratInit (&s);
    o = SCOTCH_stratGraphOrder (&s, buf);
    printf ("leorval=%s stratGraphOrder -> %d\n", argv[2], o);
  }
  else if (!strcmp (argv[1], "cmpltw")) {
    SCOTCH_Arch a; FILE *f = fopen (argv[2], "r"); int o;
    SCOTCH_archInit (&a);
    o = SCOTCH_archLoad (&a, f);
    printf ("archLoad -> %d\n", o);
    fclose (f);
  }
  return 0;
}
