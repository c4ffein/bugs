#include <stdio.h>
#include <stdlib.h>
#include <mpi.h>
#include <ptscotch.h>
int main (int argc, char **argv) {
  int rank, size, thr; MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thr);
  MPI_Comm_rank (MPI_COMM_WORLD, &rank); MPI_Comm_size (MPI_COMM_WORLD, &size);
  const int NL = 40; SCOTCH_Num N = NL * size, base = rank * NL;
  SCOTCH_Num vert[NL+1], edge[2*NL], part[NL], e = 0;
  for (int i = 0; i < NL; i ++) { SCOTCH_Num v = base + i; vert[i] = e; edge[e ++] = (v + N - 1) % N; edge[e ++] = (v + 1) % N; }
  vert[NL] = e;
  SCOTCH_Dgraph g; SCOTCH_dgraphInit (&g, MPI_COMM_WORLD);
  SCOTCH_dgraphBuild (&g, 0, NL, NL, vert, NULL, NULL, NULL, e, e, edge, NULL, NULL);
  int chk = SCOTCH_dgraphCheck (&g);
  for (int mode = 0; mode < 2; mode ++) {
    SCOTCH_Strat s; SCOTCH_stratInit (&s);
    int r1 = mode ? SCOTCH_stratDgraphMap (&s, "") : 0;
    for (int i = 0; i < NL; i ++) part[i] = -7;
    int r2 = SCOTCH_dgraphPart (&g, 4, &s, part);
    int h[4] = {0}, o = 0; for (int i = 0; i < NL; i ++) { if (part[i] >= 0 && part[i] < 4) h[part[i]] ++; else o ++; }
    printf ("rank %d chk=%d %s: set=%d part=%d parts=[%d %d %d %d] other=%d\n", rank, chk, mode ? "strat \"\"" : "default", r1, r2, h[0], h[1], h[2], h[3], o);
    SCOTCH_stratExit (&s);
  }
  { SCOTCH_Strat s; SCOTCH_stratInit (&s); int r1 = SCOTCH_stratDgraphOrder (&s, "");
    SCOTCH_Dordering o; SCOTCH_dgraphOrderInit (&g, &o); int r2 = SCOTCH_dgraphOrderCompute (&g, &o, &s);
    SCOTCH_Num perm[NL]; SCOTCH_dgraphOrderPerm (&g, &o, perm); int id = 1; for (int i = 0; i < NL; i ++) if (perm[i] != base + i) id = 0;
    printf ("rank %d dorder strat \"\": set=%d compute=%d identity=%d\n", rank, r1, r2, id); }
  MPI_Finalize (); return 0;
}
