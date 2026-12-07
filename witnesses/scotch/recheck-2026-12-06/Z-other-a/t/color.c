#include "common.h"
int main (void) {
  int bad = 0, tests = 0;
  for (int t=0;t<200;t++) {
    /* sparse random graph: path + few random chords, symmetric */
    int n = 50 + t*5; srand(t);
    int m = n-1 + n/10; int (*pr)[2] = malloc(m*sizeof *pr); int k=0;
    for (int i=0;i<n-1;i++) { pr[k][0]=i; pr[k][1]=i+1; k++; }
    while (k<m) { int a=rand()%n,b=rand()%n; if (abs(a-b)<2) continue; int d=0; for(int j=n-1;j<k;j++) if((pr[j][0]==a&&pr[j][1]==b)||(pr[j][0]==b&&pr[j][1]==a)) d=1; if(d) continue; pr[k][0]=a;pr[k][1]=b;k++; }
    SCOTCH_Num *deg=calloc(n+1,sizeof *deg), *v=malloc((n+1)*sizeof *v), *e=malloc(2*m*sizeof *e);
    for (int j=0;j<m;j++){deg[pr[j][0]]++;deg[pr[j][1]]++;}
    v[0]=0; for(int i=0;i<n;i++) v[i+1]=v[i]+deg[i];
    SCOTCH_Num *pos=malloc(n*sizeof *pos); for(int i=0;i<n;i++) pos[i]=v[i];
    for (int j=0;j<m;j++){e[pos[pr[j][0]]++]=pr[j][1]; e[pos[pr[j][1]]++]=pr[j][0];}
    SCOTCH_Graph g; SCOTCH_graphInit(&g); SCOTCH_graphBuild(&g,0,n,v,v+1,NULL,NULL,2*m,e,NULL);
    if (SCOTCH_graphCheck(&g)) { puts("check fail"); return 1; }
    SCOTCH_Num *col=malloc(n*sizeof *col), nc;
    if (SCOTCH_graphColor(&g,col,&nc,0)) { puts("color fail"); return 1; }
    for (int i=0;i<n;i++) { if (col[i]<0||col[i]>=nc) bad++; for (int j=v[i];j<v[i+1];j++) if (col[e[j]]==col[i]) bad++; }
    tests++; SCOTCH_graphExit(&g);
  }
  printf("graphColor: %d sparse graphs, %d invalid entries/conflicts\n", tests, bad);
  return 0;
}
