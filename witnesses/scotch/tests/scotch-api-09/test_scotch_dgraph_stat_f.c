/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls the Fortran interface of SCOTCH_dgraphStat() under
**  the three lower-case names that Fortran compilers give to the
**  external routine "scotchfdgraphstat" (as it is, with one underscore
**  appended, with two), on a 4 x 4 grid, and checks that each of them
**  exists and yields the statistics that the C routine yields.
**
**  The names are weak references: the program also links with a
**  library that does not define them, and says which one is missing.
**
**  usage: test_scotch_dgraph_stat_f
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"

#define GRIDDIMX                    4
#define GRIDDIMY                    4

typedef void                DgraphStatF         (const SCOTCH_Dgraph * const,
                                                 SCOTCH_Num * const, SCOTCH_Num * const, SCOTCH_Num * const, double *, double *,
                                                 SCOTCH_Num * const, SCOTCH_Num * const, double *, double *,
                                                 SCOTCH_Num * const, SCOTCH_Num * const, SCOTCH_Num * const, double *, double *,
                                                 int * const);

extern DgraphStatF          scotchfdgraphstat   __attribute__ ((weak));
extern DgraphStatF          scotchfdgraphstat_  __attribute__ ((weak));
extern DgraphStatF          scotchfdgraphstat__ __attribute__ ((weak));

typedef struct StatData_ {
  SCOTCH_Num                velomin;
  SCOTCH_Num                velomax;
  SCOTCH_Num                velosum;
  double                    veloavg;
  double                    velodlt;
  SCOTCH_Num                degrmin;
  SCOTCH_Num                degrmax;
  double                    degravg;
  double                    degrdlt;
  SCOTCH_Num                edlomin;
  SCOTCH_Num                edlomax;
  SCOTCH_Num                edlosum;
  double                    edloavg;
  double                    edlodlt;
} StatData;

/*********************/
/*                   */
/* The main routine. */
/*                   */
/*********************/

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Dgraph       grafdat;
  StatData            refedat;                    /* What the C routine yields */
  int                 namenum;
#ifdef SCOTCH_PTHREAD
  int                 thrdprolvl;
#endif /* SCOTCH_PTHREAD */

  const struct {
    const char *            name;
    DgraphStatF *           func;
  }                   nametab[3] = { { "scotchfdgraphstat",   scotchfdgraphstat   },
                                     { "scotchfdgraphstat_",  scotchfdgraphstat_  },
                                     { "scotchfdgraphstat__", scotchfdgraphstat__ } };

  SCOTCH_errorProg (argv[0]);

#ifdef SCOTCH_PTHREAD
  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (1)");
    exit (EXIT_FAILURE);
  }
#else /* SCOTCH_PTHREAD */
  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (2)");
    exit (EXIT_FAILURE);
  }
#endif /* SCOTCH_PTHREAD */

  if (SCOTCH_dgraphInit (&grafdat, MPI_COMM_WORLD) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphBuildGrid3D (&grafdat, 0, GRIDDIMX, GRIDDIMY, 1, 1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot build grid graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphStat (&grafdat, &refedat.velomin, &refedat.velomax, &refedat.velosum, &refedat.veloavg, &refedat.velodlt,
                         &refedat.degrmin, &refedat.degrmax, &refedat.degravg, &refedat.degrdlt,
                         &refedat.edlomin, &refedat.edlomax, &refedat.edlosum, &refedat.edloavg, &refedat.edlodlt) != 0) {
    SCOTCH_errorPrint ("main: cannot compute graph statistics");
    exit (EXIT_FAILURE);
  }
  if ((refedat.velosum != GRIDDIMX * GRIDDIMY) || (refedat.degrmin != 2) || (refedat.degrmax != 4)) {
    SCOTCH_errorPrint ("main: invalid graph statistics");
    exit (EXIT_FAILURE);
  }

  for (namenum = 0; namenum < 3; namenum ++) {
    StatData            statdat;
    int                 o;

    if (nametab[namenum].func == NULL) {
      SCOTCH_errorPrint ("main: the library does not define the Fortran routine \"%s\"", nametab[namenum].name);
      exit (EXIT_FAILURE);
    }

    o = 1;
    nametab[namenum].func (&grafdat, &statdat.velomin, &statdat.velomax, &statdat.velosum, &statdat.veloavg, &statdat.velodlt,
                           &statdat.degrmin, &statdat.degrmax, &statdat.degravg, &statdat.degrdlt,
                           &statdat.edlomin, &statdat.edlomax, &statdat.edlosum, &statdat.edloavg, &statdat.edlodlt, &o);
    if (o != 0) {
      SCOTCH_errorPrint ("main: \"%s\" returns an error", nametab[namenum].name);
      exit (EXIT_FAILURE);
    }
    if ((statdat.velomin != refedat.velomin) || (statdat.velomax != refedat.velomax) || (statdat.velosum != refedat.velosum) ||
        (statdat.veloavg != refedat.veloavg) || (statdat.velodlt != refedat.velodlt) ||
        (statdat.degrmin != refedat.degrmin) || (statdat.degrmax != refedat.degrmax) ||
        (statdat.degravg != refedat.degravg) || (statdat.degrdlt != refedat.degrdlt) ||
        (statdat.edlomin != refedat.edlomin) || (statdat.edlomax != refedat.edlomax) || (statdat.edlosum != refedat.edlosum) ||
        (statdat.edloavg != refedat.edloavg) || (statdat.edlodlt != refedat.edlodlt)) {
      SCOTCH_errorPrint ("main: \"%s\" does not yield the statistics of SCOTCH_dgraphStat()", nametab[namenum].name);
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_dgraphExit (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
