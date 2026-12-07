#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scotch.h"
int main (int argc, char **argv) {
  int m = atoi (argv[1]);
  SCOTCH_Num v0[7] = {0,3,6,7,9,11,12}, e0[12] = {2,3,4, 3,4,5, 0, 0,1, 0,1, 1}, w0[2] = {3,5};
  SCOTCH_Num *vert = malloc (sizeof (v0)), *edge = malloc (sizeof (e0)), *velo = malloc (sizeof (w0));
  memcpy (vert, v0, sizeof (v0)); memcpy (edge, e0, sizeof (e0)); memcpy (velo, w0, sizeof (w0));
  SCOTCH_Mesh mesh; SCOTCH_Graph g;
  SCOTCH_meshInit (&mesh); SCOTCH_graphInit (&g);
  if (m == 1) vert[6] = 14;                       /* last node's end index 2 past the edge array */
  if (m == 3) vert[6] = 12;
  int o = SCOTCH_meshBuild (&mesh, 0, 2, 2, 4, vert, NULL, (m >= 2) ? velo : NULL, NULL, NULL, (m == 3) ? 999 : 12, edge);
  printf ("meshBuild=%d\n", o); fflush (stdout);
  o = SCOTCH_meshCheck (&mesh);
  printf ("meshCheck=%d\n", o); fflush (stdout);
  if (m == 2 || m == 0) {
    o = SCOTCH_meshGraphDual (&mesh, &g, 2);
    printf ("meshGraphDual=%d\n", o); fflush (stdout);
    SCOTCH_Num vn, en; SCOTCH_graphSize (&g, &vn, &en);
    printf ("dual: %d vertices %d arcs\n", (int) vn, (int) en);
    o = SCOTCH_graphCheck (&g);
    printf ("graphCheck(dual)=%d\n", o);
  }
  return 0;
}
