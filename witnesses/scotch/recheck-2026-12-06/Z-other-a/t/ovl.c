#include "common.h"
int main (int argc, char **argv) {
  SCOTCH_Num *v,*e,vn,en; grid(10,10,&v,&e,&vn,&en);
  SCOTCH_Graph g; SCOTCH_Strat s; SCOTCH_Num *part = malloc(vn*sizeof *part);
  for (int i=0;i<vn;i++) part[i] = 7777;
  SCOTCH_graphInit(&g); SCOTCH_graphBuild(&g,0,vn,v,v+1,NULL,NULL,en,e,NULL);
  SCOTCH_stratInit(&s);
  int os = SCOTCH_stratGraphPartOvl(&s, argv[1]);
  int o = SCOTCH_graphPartOvl(&g, 4, &s, part);
  int un = 0; for (int i=0;i<vn;i++) if (part[i]==7777) un++;
  printf("strat='%s' stratret=%d partovl ret=%d untouched=%d/%d part[0..4]=%d %d %d %d %d\n", argv[1], os, o, un, (int)vn, (int)part[0],(int)part[1],(int)part[2],(int)part[3],(int)part[4]);
  return 0;
}
