#include "common.h"
int main (int argc, char **argv) {
  SCOTCH_Arch org, sub; SCOTCH_Num n = atoi (argv[1]); SCOTCH_Num keep[16]; int i, k = argc - 2, rc;
  for (i = 0; i < k; i ++) keep[i] = atoi (argv[i + 2]);
  SCOTCH_archInit (&org); SCOTCH_archInit (&sub);
  rc = SCOTCH_archCmplt (&org, n); printf ("archCmplt rc=%d\n", rc);
  rc = SCOTCH_archSub (&sub, &org, k, keep); printf ("archSub rc=%d\n", rc);
  if (rc == 0) { printf ("size=%d\n", (int) SCOTCH_archSize (&sub)); SCOTCH_archSave (&sub, stdout); }
  SCOTCH_archExit (&sub); SCOTCH_archExit (&org);
  return 0;
}
