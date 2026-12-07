#include <stdio.h>
#include <stdint.h>
#include <mpi.h>
#include <ptscotch.h>
int main (int argc, char **argv) {
  MPI_Init(&argc,&argv);
  for (int base = -2; base <= 2; base++) {
    SCOTCH_Dmesh m; SCOTCH_Num velm[3] = {0,3,6}, eelm[6] = {0,1,2,1,2,3};
    if (base > 0) { for (int i=0;i<3;i++) velm[i]+=base; for (int i=0;i<6;i++) eelm[i]+=base; }
    if (base < 0) { for (int i=0;i<3;i++) velm[i]+=base; for (int i=0;i<6;i++) eelm[i]+=base; }
    int oi = SCOTCH_dmeshInit(&m, MPI_COMM_WORLD);
    int o = SCOTCH_dmeshBuildAdm(&m, base, 2, velm, 6, eelm, 4);
    printf("base=%d dmeshInit=%d dmeshBuildAdm ret=%d\n", base, oi, o); fflush(stdout);
    SCOTCH_dmeshExit(&m);
  }
  MPI_Finalize(); return 0;
}
