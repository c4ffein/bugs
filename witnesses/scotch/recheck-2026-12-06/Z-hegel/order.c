#include "common.h"
/* argv: kind strat [flag]   kind: grid2 | cliques3 | iso5 | path6 | twinpairs */
int main (int argc, char **argv) {
  SCOTCH_Graph g; SCOTCH_Strat s; SCOTCH_Ordering o; int n = 0, m = 0, i, j, c, rc; SCOTCH_Num eu[256], ev[256];
  SCOTCH_Num permtab[64], peritab[64], rangtab[65], treetab[64], cblknbr = -1;
  if (!strcmp (argv[1], "grid2")) { n = 4; SCOTCH_Num a[] = {0,0,1,2}, b[] = {1,2,3,3}; m = 4; memcpy (eu, a, sizeof a); memcpy (ev, b, sizeof b); }
  else if (!strcmp (argv[1], "cliques")) { int k = atoi (argv[4]), q = atoi (argv[5]); n = k * q; for (c = 0; c < k; c ++) for (i = 0; i < q; i ++) for (j = i + 1; j < q; j ++) { eu[m] = c * q + i; ev[m ++] = c * q + j; } }
  else if (!strcmp (argv[1], "iso")) { n = atoi (argv[4]); m = 0; }
  else if (!strcmp (argv[1], "paths")) { int k = atoi (argv[4]), q = atoi (argv[5]); n = k * q; for (c = 0; c < k; c ++) for (i = 0; i < q - 1; i ++) { eu[m] = c * q + i; ev[m ++] = c * q + i + 1; } }
  if (mkgraph (&g, 0, n, m, eu, ev, NULL)) return 9;
  SCOTCH_stratInit (&s);
  if (!strcmp (argv[2], "FLAG")) { rc = SCOTCH_stratGraphOrderBuild (&s, atoi (argv[3]), 0, 0.2); printf ("stratGraphOrderBuild(flag=%s) rc=%d\n", argv[3], rc); }
  else if (argv[2][0]) { rc = SCOTCH_stratGraphOrder (&s, argv[2]); printf ("stratGraphOrder(\"%s\") rc=%d\n", argv[2], rc); if (rc) return 0; }
  for (i = 0; i < n; i ++) permtab[i] = peritab[i] = -7;
  rc = SCOTCH_graphOrderInit (&g, &o, permtab, peritab, &cblknbr, rangtab, treetab); 
  rc = SCOTCH_graphOrderCompute (&g, &o, &s); printf ("graphOrderCompute rc=%d\n", rc);
  if (rc == 0) {
    int seen[64] = {0}, bad = 0;
    printf ("perm:"); for (i = 0; i < n; i ++) { printf (" %d", (int) permtab[i]); if (permtab[i] < 0 || permtab[i] >= n || seen[permtab[i]] ++) bad = 1; } printf ("\n");
    printf ("peri:"); for (i = 0; i < n; i ++) printf (" %d", (int) peritab[i]); printf ("\ncblknbr=%d perm %s\n", (int) cblknbr, bad ? "NOT A PERMUTATION" : "is a permutation");
    rc = SCOTCH_graphOrderCheck (&g, &o); printf ("graphOrderCheck rc=%d\n", rc);
  }
  SCOTCH_graphOrderExit (&g, &o); SCOTCH_stratExit (&s); SCOTCH_graphExit (&g);
  return 0;
}
