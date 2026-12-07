#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <scotch.h>
/* nx*ny grid graph */
static void grid (int nx, int ny, SCOTCH_Num **vp, SCOTCH_Num **ep, SCOTCH_Num *vn, SCOTCH_Num *en) {
  int n = nx*ny, e = 0; SCOTCH_Num *v = malloc((n+1)*sizeof *v), *ed = malloc(4*n*sizeof *ed);
  for (int y=0;y<ny;y++) for (int x=0;x<nx;x++) { int i=y*nx+x; v[i]=e;
    if (x>0) ed[e++]=i-1; if (x<nx-1) ed[e++]=i+1; if (y>0) ed[e++]=i-nx; if (y<ny-1) ed[e++]=i+nx; }
  v[n]=e; *vp=v; *ep=ed; *vn=n; *en=e;
}
