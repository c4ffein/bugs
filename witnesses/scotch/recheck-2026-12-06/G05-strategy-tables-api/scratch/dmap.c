/* PS2-G05-1: distributed mapping with an incomplete user strategy, via the API (as dgpart does) */
#include <stdio.h>
#include <stdlib.h>
#include <mpi.h>
#include "ptscotch.h"
int main (int argc, char ** argv) {
  SCOTCH_Dgraph g; SCOTCH_Arch a; SCOTCH_Strat s; SCOTCH_Dmapping m; int r, rank, prov; FILE * f;
  MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &prov);
  MPI_Comm_rank (MPI_COMM_WORLD, &rank);
  SCOTCH_dgraphInit (&g, MPI_COMM_WORLD);
  f = (rank == 0) ? fopen (argv[1], "r") : NULL;
  r = SCOTCH_dgraphLoad (&g, f, -1, 0); if (r) { fprintf (stderr, "load %d\n", r); MPI_Abort (MPI_COMM_WORLD, 1); }
  SCOTCH_archInit (&a); SCOTCH_archCmplt (&a, 9);
  SCOTCH_stratInit (&s);
  r = SCOTCH_stratDgraphMap (&s, argv[2]); fprintf (stderr, "[%d] strat ret=%d\n", rank, r);
  r = SCOTCH_dgraphMapInit (&g, &m, &a, NULL); fprintf (stderr, "[%d] mapInit ret=%d\n", rank, r);
  r = SCOTCH_dgraphMapCompute (&g, &m, &s); fprintf (stderr, "[%d] mapCompute ret=%d\n", rank, r);
  f = (rank == 0) ? fopen ("/dev/null", "w") : NULL;
  r = SCOTCH_dgraphMapSave (&g, &m, f); fprintf (stderr, "[%d] mapSave ret=%d\n", rank, r);
  MPI_Finalize ();
  return (0);
}
