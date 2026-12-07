/* GRA-15: reach the kgraphMapFm "imbalance must be fought" fallback: edge-less weighted graph, no frontier, unbalanced */
#include <stdio.h>
#include <stdlib.h>
#include "scotch.h"
int main (int argc, char ** argv) {
  SCOTCH_Num n = 3, vt[4] = {0,0,0,0}, vl[3] = {10,1,1}, et[1] = {0}, pt[3];
  SCOTCH_Graph g; SCOTCH_Arch a; SCOTCH_Strat s; int r;
  SCOTCH_graphInit (&g); SCOTCH_graphBuild (&g,0,n,vt,NULL,vl,NULL,0,et,NULL);
  SCOTCH_archInit (&a); SCOTCH_archCmplt (&a,2); SCOTCH_stratInit (&s);
  if (SCOTCH_stratGraphMap (&s, argv[1]) != 0) { puts ("strat err"); return 3; }
  r = SCOTCH_graphMap (&g, &a, &s, pt);
  printf ("ret=%d parts=%d %d %d\n", r, (int) pt[0], (int) pt[1], (int) pt[2]);
  SCOTCH_stratExit (&s); SCOTCH_archExit (&a); SCOTCH_graphExit (&g);
  return 0;
}
