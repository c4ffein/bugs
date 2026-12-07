#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <mpi.h>
#include "ptscotch.h"
void scotchfdgraphordersavemap_ (const SCOTCH_Dgraph *, const SCOTCH_Dordering *, int *, int *);
void scotchfdgraphordersavetree_ (const SCOTCH_Dgraph *, const SCOTCH_Dordering *, int *, int *);
void scotchfdgraphordersave_ (const SCOTCH_Dgraph *, const SCOTCH_Dordering *, int *, int *);
void scotchfdgraphmapsave_ (const SCOTCH_Dgraph *, SCOTCH_Dmapping *, int *, int *);
int main (int argc, char **argv) {
  int rank, prov; SCOTCH_Dgraph g; SCOTCH_Dordering ord; SCOTCH_Strat st;
  MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &prov);
  MPI_Comm_rank (MPI_COMM_WORLD, &rank);
  int mode = atoi (argv[2]);                      /* 0: SAVE, 1: SAVEMAP, 2: SAVETREE, 3: MAPSAVE */
  int allfd = atoi (argv[3]);                     /* 1: every rank passes a valid fd; 0: non-root passes -1 */
  SCOTCH_dgraphInit (&g, MPI_COMM_WORLD);
  FILE *f = (rank == 0) ? fopen (argv[1], "r") : NULL;
  if (SCOTCH_dgraphLoad (&g, f, -1, 0) != 0) MPI_Abort (MPI_COMM_WORLD, 2);
  SCOTCH_stratInit (&st);
  char name[64]; sprintf (name, "out.%d.%d", mode, rank);
  int fd = ((rank == 0) || allfd) ? open (name, O_WRONLY | O_CREAT | O_TRUNC, 0644) : -1;
  int reva = -77;
  if (mode < 3) {
    SCOTCH_dgraphOrderInit (&g, &ord);
    if (SCOTCH_dgraphOrderCompute (&g, &ord, &st) != 0) MPI_Abort (MPI_COMM_WORLD, 3);
    if (mode == 0) scotchfdgraphordersave_ (&g, &ord, &fd, &reva);
    if (mode == 1) scotchfdgraphordersavemap_ (&g, &ord, &fd, &reva);
    if (mode == 2) scotchfdgraphordersavetree_ (&g, &ord, &fd, &reva);
  }
  else {
    SCOTCH_Arch arch; SCOTCH_Dmapping map; SCOTCH_Num vl, *part;
    SCOTCH_dgraphData (&g, NULL, NULL, &vl, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
    part = malloc ((vl + 1) * sizeof (SCOTCH_Num));
    SCOTCH_archInit (&arch); SCOTCH_archCmplt (&arch, 4);
    SCOTCH_dgraphMapInit (&g, &map, &arch, part);
    if (SCOTCH_dgraphMapCompute (&g, &map, &st) != 0) MPI_Abort (MPI_COMM_WORLD, 3);
    scotchfdgraphmapsave_ (&g, &map, &fd, &reva);
  }
  printf ("rank %d mode %d fd %d -> reva=%d\n", rank, mode, fd, reva); fflush (stdout);
  MPI_Finalize ();
  return 0;
}
