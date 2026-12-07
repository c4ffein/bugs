#include "common.h"
/* argv: strat n(path) parts */
int main (int argc, char **argv) {
  SCOTCH_Graph g; SCOTCH_Strat s; int n = atoi (argv[2]), i, rc; SCOTCH_Num eu[64], ev[64], part[64];
  for (i = 0; i < n - 1; i ++) { eu[i] = i; ev[i] = i + 1; }
  if (mkgraph (&g, 0, n, n - 1, eu, ev, NULL)) return 9;
  SCOTCH_stratInit (&s);
  if (argv[1][0]) { rc = SCOTCH_stratGraphMap (&s, argv[1]); printf ("stratGraphMap(\"%s\") rc=%d\n", argv[1], rc); if (rc) return 0; }
  for (i = 0; i < n; i ++) part[i] = -7;
  rc = SCOTCH_graphPart (&g, atoi (argv[3]), &s, part); printf ("graphPart rc=%d\n", rc);
  for (i = 0; i < n; i ++) printf ("%d ", (int) part[i]); printf ("\n");
  return 0;
}
