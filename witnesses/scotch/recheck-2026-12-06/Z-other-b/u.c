#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <scotch.h>
#define NX 8
#define N (NX*NX)
int main (int argc, char **argv) {
  static SCOTCH_Num verttab[N+1], edgetab[4*N]; SCOTCH_Graph g; SCOTCH_Num e = 0;
  for (int i = 0; i < N; i ++) { int x = i % NX, y = i / NX; verttab[i] = e;
    if (x > 0) edgetab[e ++] = i - 1; if (x < NX-1) edgetab[e ++] = i + 1; if (y > 0) edgetab[e ++] = i - NX; if (y < NX-1) edgetab[e ++] = i + NX; }
  verttab[N] = e; SCOTCH_graphInit (&g); SCOTCH_graphBuild (&g, 0, N, verttab, NULL, NULL, NULL, e, edgetab, NULL);
  SCOTCH_Strat s; SCOTCH_Arch a; SCOTCH_Num part[N], paro[N], save[N]; SCOTCH_stratInit (&s); SCOTCH_archInit (&a); SCOTCH_archCmplt (&a, 4);
  if (!strcmp (argv[1], "old")) {
    SCOTCH_Num v = atoi (argv[2]);
    for (int i = 0; i < N; i ++) { part[i] = -1; paro[i] = (i % NX) / 2; }
    paro[5] = paro[20] = v;
    int r = SCOTCH_graphRemap (&g, &a, paro, 0.5, NULL, &s, part);
    int h[4] = {0}, o = 0; for (int i = 0; i < N; i ++) { if (part[i] >= 0 && part[i] < 4) h[part[i]] ++; else o ++; }
    printf ("Remap with parotab[5]=parotab[20]=%d: ret=%d parts=[%d %d %d %d] other=%d\n", (int) v, r, h[0], h[1], h[2], h[3], o);
  } else {
    SCOTCH_Mapping m; FILE *f = fopen ("/dev/null", "w");
    for (int i = 0; i < N; i ++) part[i] = (i < N/2) ? 3 : 1;   /* only parts 3 and 1 used, plus two unmapped */
    part[7] = -1; memcpy (save, part, sizeof (part));
    SCOTCH_graphMapInit (&g, &m, &a, part);
    int r = SCOTCH_graphMapView (&g, &m, f);
    printf ("graphMapView ret=%d part array unchanged=%d\n", r, memcmp (save, part, sizeof (part)) == 0);
  }
  return 0;
}
