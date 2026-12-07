#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scotch.h"
/* path graph of 4 vertices, base 1, labels 10,20,30,40 */
int main (int argc, char **argv) {
  SCOTCH_Graph g; SCOTCH_Num base = atoi (argv[1]);
  SCOTCH_Num n = 4;
  SCOTCH_Num *vert = malloc (5 * sizeof (SCOTCH_Num)), *edge = malloc (6 * sizeof (SCOTCH_Num)), *vlbl = malloc (4 * sizeof (SCOTCH_Num));
  SCOTCH_Num v0[5] = {0,1,3,5,6}, e0[6] = {1,0,2,1,3,2}, l0[4] = {10,20,30,40};
  for (int i = 0; i < 5; i ++) vert[i] = v0[i] + base;
  for (int i = 0; i < 6; i ++) edge[i] = e0[i] + base;
  memcpy (vlbl, l0, sizeof (l0));
  SCOTCH_graphInit (&g);
  if (SCOTCH_graphBuild (&g, base, n, vert, NULL, NULL, (argc > 3) ? NULL : vlbl, 6, edge, NULL) != 0) return 2;
  if (SCOTCH_graphCheck (&g) != 0) return 3;
  SCOTCH_Num *part = malloc (4 * sizeof (SCOTCH_Num));
  FILE *f = fopen (argv[2], "r");
  int o = SCOTCH_graphTabLoad (&g, part, f);
  printf ("ret=%d part= %d %d %d %d\n", o, (int) part[0], (int) part[1], (int) part[2], (int) part[3]);
  return 0;
}
