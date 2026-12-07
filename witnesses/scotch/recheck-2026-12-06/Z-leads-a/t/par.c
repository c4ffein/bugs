#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mpi.h>
#include "ptscotch.h"
/* ring of 8 vertices, 4 per rank on 2 ranks */
int main (int argc, char **argv) {
  int rank, size, o, i;
  SCOTCH_Dgraph g, r;
  SCOTCH_Num vert[5], edge[8], edlo[8], part[4];
  int thr;
  MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thr);
  MPI_Comm_rank (MPI_COMM_WORLD, &rank); MPI_Comm_size (MPI_COMM_WORLD, &size);
  for (i = 0; i < 4; i ++) {
    SCOTCH_Num v = rank * 4 + i;
    vert[i] = 2 * i;
    edge[2 * i] = (v + 7) % 8; edge[2 * i + 1] = (v + 1) % 8;
    edlo[2 * i] = edlo[2 * i + 1] = 1;
    part[i] = rank;
  }
  vert[4] = 8;
  SCOTCH_dgraphInit (&g, MPI_COMM_WORLD);
  if (!strcmp (argv[1], "stat")) {
    SCOTCH_Num a,b,c; double d,e;
    o = SCOTCH_dgraphBuild (&g, 0, 4, 4, vert, NULL, NULL, NULL, 8, 8, edge, NULL, (rank == 0) ? edlo : NULL);
    printf ("[%d] dgraphBuild mixed edlo -> %d\n", rank, o); fflush (stdout);
    if (o == 0) {
      o = SCOTCH_dgraphStat (&g, &a,&b,&c,&d,&e, &a,&b,&d,&e, &a,&b,&c,&d,&e);
      printf ("[%d] dgraphStat -> %d\n", rank, o); fflush (stdout);
    }
  }
  else if (!strcmp (argv[1], "sent")) {
    SCOTCH_Context c; SCOTCH_Dgraph b, sav; SCOTCH_Dgraph *p;
    o = SCOTCH_dgraphBuild (&g, 0, 4, 4, vert, NULL, NULL, NULL, 8, 8, edge, NULL, NULL);
    SCOTCH_contextInit (&c);
    if (atoi (argv[2])) { o = SCOTCH_contextBindDgraph (&c, &g, &b); p = &b; } else p = &g;
    memcpy (&sav, p, sizeof (sav));
    SCOTCH_dgraphInit (&r, MPI_COMM_WORLD);
    o = SCOTCH_dgraphRedist (p, part, (argc > 3) ? NULL : (SCOTCH_Num *) p, 0, 0, &r);
    printf ("[%d] bound=%s redist with sentinel permgsttab -> %d ; graph container %s\n", rank, argv[2], o, memcmp (&sav, p, sizeof (sav)) ? "OVERWRITTEN" : "intact"); fflush (stdout);
  }
  else {
    o = SCOTCH_dgraphBuild (&g, 0, 4, 4, vert, NULL, NULL, NULL, 8, 8, edge, NULL, NULL);
    printf ("[%d] dgraphBuild -> %d, check %d\n", rank, o, SCOTCH_dgraphCheck (&g)); fflush (stdout);
    if (rank == 0) part[2] = atoi (argv[2]);
    SCOTCH_dgraphInit (&r, MPI_COMM_WORLD);
    o = SCOTCH_dgraphRedist (&g, part, NULL, 0, 0, &r);
    printf ("[%d] dgraphRedist -> %d\n", rank, o); fflush (stdout);
  }
  MPI_Finalize ();
  return 0;
}
