#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <scotch.h>
/* build graph from undirected edge list (0-based ends), optional loads, with base */
static int mkgraph (SCOTCH_Graph *g, SCOTCH_Num base, SCOTCH_Num n, SCOTCH_Num m, const SCOTCH_Num *eu, const SCOTCH_Num *ev, const SCOTCH_Num *el) {
  SCOTCH_Num *vert = calloc (n + 2, sizeof (SCOTCH_Num)), *edge = malloc ((2 * m + 1) * sizeof (SCOTCH_Num)), *edlo = el ? malloc ((2 * m + 1) * sizeof (SCOTCH_Num)) : NULL;
  SCOTCH_Num *pos = calloc (n + 1, sizeof (SCOTCH_Num)); SCOTCH_Num i;
  for (i = 0; i < m; i ++) { vert[eu[i] + 1] ++; vert[ev[i] + 1] ++; }
  for (i = 0; i < n; i ++) vert[i + 1] += vert[i];
  for (i = 0; i < m; i ++) {
    SCOTCH_Num a = vert[eu[i]] + pos[eu[i]] ++, b = vert[ev[i]] + pos[ev[i]] ++;
    edge[a] = ev[i] + base; edge[b] = eu[i] + base;
    if (el) { edlo[a] = el[i]; edlo[b] = el[i]; }
  }
  for (i = 0; i <= n; i ++) vert[i] += base;
  SCOTCH_graphInit (g);
  if (SCOTCH_graphBuild (g, base, n, vert, NULL, NULL, NULL, 2 * m, edge, edlo) != 0) return 1;
  return SCOTCH_graphCheck (g);
}
