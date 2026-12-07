#include <stdint.h>
#include <stdio.h>
#include <scotch.h>
int main(void){ SCOTCH_Num vt[3]={0,1,2}, et[2]={1,0}, p[2]={-7,-7}; SCOTCH_Graph g; SCOTCH_Strat s;
 SCOTCH_graphInit(&g); SCOTCH_graphBuild(&g,0,2,vt,NULL,NULL,NULL,2,et,NULL); SCOTCH_stratInit(&s);
 int a=SCOTCH_stratGraphMap(&s,""); int b=SCOTCH_graphPart(&g,2,&s,p); printf("set=%d part=%d p=[%d %d]\n",a,b,(int)p[0],(int)p[1]); return 0; }
