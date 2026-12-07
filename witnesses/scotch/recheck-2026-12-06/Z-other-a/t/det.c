#include "common.h"
/* usage: det mode thrdnbr ; mode 0 = context w/o option, 1 = context with DETERMINISTIC=1, 2 = no context */
int main (int argc, char **argv) {
  int mode = atoi(argv[1]), thr = atoi(argv[2]), nx = argc > 3 ? atoi(argv[3]) : 300;
  SCOTCH_Num *v,*e,vn,en; grid(nx,nx,&v,&e,&vn,&en);
  unsigned long hs[10]; int distinct = 0;
  for (int r=0;r<10;r++) {
    SCOTCH_Graph g, b; SCOTCH_Strat s; SCOTCH_Context c; SCOTCH_Num *part = malloc(vn*sizeof *part);
    SCOTCH_graphInit(&g); SCOTCH_graphBuild(&g,0,vn,v,v+1,NULL,NULL,en,e,NULL);
    SCOTCH_stratInit(&s);
    int o;
    if (mode < 2) {
      SCOTCH_contextInit(&c);
      if (mode == 1 && SCOTCH_contextOptionSetNum(&c, SCOTCH_OPTIONNUMDETERMINISTIC, 1)) { puts("setnum fail"); return 1; }
      SCOTCH_Num dv, fv; SCOTCH_contextOptionGetNum(&c, SCOTCH_OPTIONNUMDETERMINISTIC, &dv); SCOTCH_contextOptionGetNum(&c, SCOTCH_OPTIONNUMRANDOMFIXEDSEED, &fv);
      if (r == 0) printf("opt deterministic=%d fixedseed=%d\n", (int)dv, (int)fv);
      if (SCOTCH_contextThreadSpawn(&c, thr, NULL)) { puts("spawn fail"); return 1; }
      SCOTCH_graphInit(&b);
      if (SCOTCH_contextBindGraph(&c,&g,&b)) { puts("bind fail"); return 1; }
      o = SCOTCH_graphPart(&b, 8, &s, part);
      SCOTCH_graphExit(&b); SCOTCH_contextExit(&c);
    } else o = SCOTCH_graphPart(&g, 8, &s, part);
    if (o) { puts("part fail"); return 1; }
    unsigned long h = 1469598103934665603UL; for (int i=0;i<vn;i++) h = (h ^ (unsigned long)part[i]) * 1099511628211UL;
    int k; for (k=0;k<r;k++) if (hs[k]==h) break; if (k==r) distinct++; hs[r]=h;
    SCOTCH_stratExit(&s); SCOTCH_graphExit(&g); free(part);
  }
  printf("mode=%d thr=%d n=%d distinct_results_in_10_runs=%d\n", mode, thr, (int)vn, distinct);
  return 0;
}
