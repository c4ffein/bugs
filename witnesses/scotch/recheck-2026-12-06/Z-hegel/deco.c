#include "common.h"
/* argv[1]: "tri" (weighted triangle) | "path" ; argv[2]: base */
int main (int argc, char **argv) {
  SCOTCH_Graph g; SCOTCH_Arch a; SCOTCH_Strat s; int rc;
  SCOTCH_Num base = atoi (argv[2]);
  if (!strcmp (argv[1], "tri")) {
    SCOTCH_Num eu[] = {0, 0, 2}, ev[] = {1, 2, 1}, el[] = {10, 1, 1};
    if (mkgraph (&g, base, 3, 3, eu, ev, el)) return 9;
  } else {
    int n = atoi (argv[3]); SCOTCH_Num eu[64], ev[64]; int i;
    for (i = 0; i < n - 1; i ++) { eu[i] = i; ev[i] = i + 1; }
    if (mkgraph (&g, base, n, n - 1, eu, ev, NULL)) return 9;
  }
  SCOTCH_archInit (&a); SCOTCH_stratInit (&s);
  rc = SCOTCH_archBuild0 (&a, &g, 0, NULL, &s);
  printf ("archBuild0 rc=%d\n", rc);
  if (rc == 0) SCOTCH_archSave (&a, stdout);
  SCOTCH_archExit (&a); SCOTCH_stratExit (&s); SCOTCH_graphExit (&g);
  return 0;
}
