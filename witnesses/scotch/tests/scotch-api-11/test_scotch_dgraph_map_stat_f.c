/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps an 8 x 8 distributed grid onto a complete graph of
**  four vertices, then calls the Fortran interface of
**  SCOTCH_dgraphMapStat(), "scotchfdgraphmapstat", as a Fortran
**  compiler that appends an underscore to external names does. Like
**  every Fortran routine of the library that can fail, it takes a last
**  argument that receives the return value: the test checks that this
**  value is set to zero, and that the statistics are those that the C
**  routine yields.
**
**  usage: test_scotch_dgraph_map_stat_f
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"

#define GRIDDIMX                    8
#define GRIDDIMY                    8
#define PARTNBR                     4

void                        scotchfdgraphmapstat_ (SCOTCH_Dgraph * const, const SCOTCH_Dmapping * const,
                                                   SCOTCH_Num * const, SCOTCH_Num * const, SCOTCH_Num * const, SCOTCH_Num * const, double * const, double * const,
                                                   SCOTCH_Num * const, SCOTCH_Num * const, SCOTCH_Num * const,
                                                   SCOTCH_Num * const, SCOTCH_Num [256], SCOTCH_Num * const, SCOTCH_Num * const, SCOTCH_Num * const,
                                                   int * const);

typedef struct StatData_ {
  SCOTCH_Num                tgtnbr;
  SCOTCH_Num                mapnbr;
  SCOTCH_Num                mapmin;
  SCOTCH_Num                mapmax;
  double                    mapavg;
  double                    mapdlt;
  SCOTCH_Num                ngbsum;
  SCOTCH_Num                ngbmin;
  SCOTCH_Num                ngbmax;
  SCOTCH_Num                cdstmax;
  SCOTCH_Num                cdsttab[256];
  SCOTCH_Num                cmlosum;
  SCOTCH_Num                cmdisum;
  SCOTCH_Num                cmexsum;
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
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Dmapping     mappdat;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num *        partloctab;
  StatData            refedat;                    /* What the C routine yields */
  StatData            statdat;
  int                 o;
#ifdef SCOTCH_PTHREAD
  int                 thrdprolvl;
#endif /* SCOTCH_PTHREAD */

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
  SCOTCH_dgraphSize (&grafdat, NULL, &vertlocnbr, NULL, NULL);
  if ((partloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_archInit  (&archdat)          != 0) ||
      (SCOTCH_archCmplt (&archdat, PARTNBR) != 0) ||
      (SCOTCH_stratInit (&stradat)          != 0)) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphMapInit (&grafdat, &mappdat, &archdat, partloctab) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mapping");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphMapCompute (&grafdat, &mappdat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute mapping");
    exit (EXIT_FAILURE);
  }

  memset (&refedat, 0, sizeof (StatData));
  if (SCOTCH_dgraphMapStat (&grafdat, &mappdat, &refedat.tgtnbr, &refedat.mapnbr, &refedat.mapmin, &refedat.mapmax,
                            &refedat.mapavg, &refedat.mapdlt, &refedat.ngbsum, &refedat.ngbmin, &refedat.ngbmax,
                            &refedat.cdstmax, refedat.cdsttab, &refedat.cmlosum, &refedat.cmdisum, &refedat.cmexsum) != 0) {
    SCOTCH_errorPrint ("main: cannot compute mapping statistics");
    exit (EXIT_FAILURE);
  }
  if (refedat.tgtnbr != PARTNBR) {
    SCOTCH_errorPrint ("main: invalid mapping statistics");
    exit (EXIT_FAILURE);
  }

  memset (&statdat, 0, sizeof (StatData));
  o = 1;                                          /* Not the value of a successful call */
  scotchfdgraphmapstat_ (&grafdat, &mappdat, &statdat.tgtnbr, &statdat.mapnbr, &statdat.mapmin, &statdat.mapmax,
                         &statdat.mapavg, &statdat.mapdlt, &statdat.ngbsum, &statdat.ngbmin, &statdat.ngbmax,
                         &statdat.cdstmax, statdat.cdsttab, &statdat.cmlosum, &statdat.cmdisum, &statdat.cmexsum, &o);
  if (o != 0) {
    SCOTCH_errorPrint ("main: scotchfdgraphmapstat does not set its return value to 0 on success (the value is still %d)", o);
    exit (EXIT_FAILURE);
  }
  if (memcmp (&statdat, &refedat, sizeof (StatData)) != 0) {
    SCOTCH_errorPrint ("main: scotchfdgraphmapstat does not yield the statistics of SCOTCH_dgraphMapStat()");
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphMapExit (&grafdat, &mappdat);
  SCOTCH_stratExit     (&stradat);
  SCOTCH_archExit      (&archdat);
  SCOTCH_dgraphExit    (&grafdat);
  free (partloctab);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
