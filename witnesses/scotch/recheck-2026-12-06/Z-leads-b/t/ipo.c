#define _GNU_SOURCE
#include <dlfcn.h>
#include "module.h"
#include "common.h"
#include "parser.h"
#include "graph.h"
#include "arch.h"
#include "mapping.h"
#include "kgraph.h"
#include "kgraph_map_df.h"
int
kgraphMapDf (Kgraph * restrict const grafptr, const KgraphMapDfParam * const paraptr)
{
  static int callnbr = 0;
  int (*real) (Kgraph *, const KgraphMapDfParam *) = dlsym (RTLD_NEXT, "_SCOTCHkgraphMapDf");
  if (callnbr ++ < 3) {
    Anum i, diff = 0; Gnum v, same = 0, idxsame = 0, n = 0;
    fprintf (stderr, "[ipo] kgraphMapDf call %d: vertnbr=%d m.domnnbr=%d r.m.domnnbr=%d r.m.parttax=%p r.m.domntab=%p\n", callnbr, (int) grafptr->s.vertnbr, (int) grafptr->m.domnnbr, (int) grafptr->r.m.domnnbr, (void *) grafptr->r.m.parttax, (void *) grafptr->r.m.domntab);
    if (grafptr->r.m.parttax != NULL) {
      fprintf (stderr, "[ipo] idx: m-term / r.m-term :");
      for (i = 0; i < grafptr->m.domnnbr; i ++) {
        Anum tm = (archDomSize (grafptr->m.archptr, &grafptr->m.domntab[i]) == 1) ? archDomNum (grafptr->m.archptr, &grafptr->m.domntab[i]) : -1;
        Anum to = (i < grafptr->r.m.domnnbr) ? archDomNum (grafptr->r.m.archptr, &grafptr->r.m.domntab[i]) : -2;
        if (tm != to) diff ++;
        if (i < 12) fprintf (stderr, " %d:%d/%d", (int) i, (int) tm, (int) to);
      }
      fprintf (stderr, "\n[ipo] domain slots whose terminal differs between m and r.m: %d of %d\n", (int) diff, (int) grafptr->m.domnnbr);
      for (v = grafptr->s.baseval; v < grafptr->s.vertnnd - grafptr->m.domnnbr; v ++) { /* Skip anchors */
        Anum po = grafptr->r.m.parttax[v], pc = grafptr->m.parttax[v];
        if (po < 0) continue;
        n ++;
        if (po == pc) idxsame ++;
        if (archDomNum (grafptr->m.archptr, &grafptr->m.domntab[pc]) == archDomNum (grafptr->r.m.archptr, &grafptr->r.m.domntab[po])) same ++;
      }
      fprintf (stderr, "[ipo] vertices with old part: %d; index-equal (what Df tests): %d; really same terminal: %d\n", (int) n, (int) idxsame, (int) same);
    }
  }
  return (real (grafptr, paraptr));
}
