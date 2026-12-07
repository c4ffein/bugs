#include <stdio.h>
#include <stdlib.h>
#include "scotch.h"
int main (int argc, char * argv[])
{
  SCOTCH_Mesh meshdat; FILE * fileptr; int o;
  SCOTCH_meshInit (&meshdat);
  fileptr = fopen (argv[1], "r");
  o = SCOTCH_meshLoad (&meshdat, fileptr, -1);
  fclose (fileptr);
  printf ("load=%d\n", o); fflush (stdout);
  SCOTCH_meshExit (&meshdat);
  printf ("exit done\n");
  return (0);
}
