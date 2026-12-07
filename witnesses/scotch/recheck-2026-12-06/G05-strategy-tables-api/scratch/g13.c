/* PS2-G13-1: does a failed SCOTCH_graphMap still write the user part array? (run under failmalloc.so) */
#include <stdio.h>
#include <stdlib.h>
#include "scotch.h"
int main (int argc, char ** argv) {
  int w = 16; SCOTCH_Num n = w*w, e = 0, i;
  SCOTCH_Num * vt = malloc ((n+1)*sizeof (SCOTCH_Num));
  SCOTCH_Num * et = malloc (4*n*sizeof (SCOTCH_Num));
  SCOTCH_Num * pt = malloc (n*sizeof (SCOTCH_Num));
  SCOTCH_Graph g; SCOTCH_Arch a; SCOTCH_Strat s; int r, chg = 0, neg = 0; SCOTCH_Num mx = -99;
  for (i=0;i<n;i++){int x=i%w,y=i/w;vt[i]=e; if(x>0)et[e++]=i-1; if(x<w-1)et[e++]=i+1; if(y>0)et[e++]=i-w; if(y<w-1)et[e++]=i+w;}
  vt[n]=e;
  for (i=0;i<n;i++) pt[i] = -7;
  SCOTCH_graphInit (&g); SCOTCH_graphBuild (&g,0,n,vt,NULL,NULL,NULL,e,et,NULL);
  SCOTCH_archInit (&a); SCOTCH_archCmplt (&a,4); SCOTCH_stratInit (&s);
  r = SCOTCH_graphMap (&g, &a, &s, pt);
  for (i=0;i<n;i++) { if (pt[i] != -7) chg ++; if (pt[i] < 0 && pt[i] != -7) neg ++; if (pt[i] > mx) mx = pt[i]; }
  fprintf (stderr, "RESULT ret=%d changed=%d of %d neg=%d maxpart=%d\n", r, chg, (int) n, neg, (int) mx);
  return 0;
}
