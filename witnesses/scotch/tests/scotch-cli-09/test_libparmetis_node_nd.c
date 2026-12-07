/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a 16 x 16 grid, distributed by blocks of rows over
**  the processes, with ParMETIS_V3_NodeND(), and checks that the status
**  the routine returns is the one of the ordering: METIS_OK when the
**  order array holds a permutation of the vertices, on any number of
**  processes and whether the caller wants the separator sizes or not,
**  and an error when the ordering could not be computed.
**
**  usage: test_libparmetis_node_nd sizes|nosizes|alloc
**    sizes   : the sizes array is given. When the number of processes is
**              a power of two, it must sum to the number of vertices
**    nosizes : the sizes array is NULL
**    alloc   : like sizes, on one process, every memory allocation of
**              the routine being made to fail in turn (with fishim.so;
**              FI_FROM restricts them to the ones of the nested
**              dissection method, without which there is no ordering)
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mpi.h>

#include "ptscotch.h"
#include "parmetis.h"                             /* Our "parmetis.h" file */
#include "../_common/fishim.h"

#define GRIDDIM                     16
#define VERTGLBNBR                  (GRIDDIM * GRIDDIM)

/* This routine tells whether the order arrays of
** the processes make up a permutation of the
** vertices. It is collective.
*/

static
int
checkOrder (
const SCOTCH_Num            vertlocnbr,
const SCOTCH_Num * const    permloctab)
{
  int                 flagloctab[VERTGLBNBR];     /* Number of times each index is used, on this process */
  int                 flagglbtab[VERTGLBNBR];     /* Number of times each index is used, on all of them  */
  SCOTCH_Num          vertnum;
  int                 o;

  memset (flagloctab, 0, VERTGLBNBR * sizeof (int));
  for (vertnum = 0; vertnum < vertlocnbr; vertnum ++) {
    if ((permloctab[vertnum] >= 0) && (permloctab[vertnum] < VERTGLBNBR))
      flagloctab[permloctab[vertnum]] ++;
  }
  if (MPI_Allreduce (flagloctab, flagglbtab, VERTGLBNBR, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("checkOrder: communication error");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0, o = 1; vertnum < VERTGLBNBR; vertnum ++) {
    if (flagglbtab[vertnum] != 1)
      o = 0;
  }

  return (o);
}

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
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  int                 procnum;
  int                 thrdprolvl;
  SCOTCH_Num *        vtxdist;
  SCOTCH_Num *        sizetab;
  SCOTCH_Num          xadj[VERTGLBNBR + 1];
  SCOTCH_Num          adjncy[VERTGLBNBR * 4];
  SCOTCH_Num          order[VERTGLBNBR];
  SCOTCH_Num          options[3] = { 0, 0, 0 };
  SCOTCH_Num          numflag = 0;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          vertglbnum;
  SCOTCH_Num          edgelocnum;
  long                failnum;
  int                 sizeflag;
  int                 failflag;
  int                 permflag;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize MPI");
    exit (EXIT_FAILURE);
  }

  if ((argc != 2) ||
      ((strcmp (argv[1], "sizes") != 0) && (strcmp (argv[1], "nosizes") != 0) && (strcmp (argv[1], "alloc") != 0))) {
    SCOTCH_errorPrint ("usage: %s sizes|nosizes|alloc", argv[0]);
    exit (EXIT_FAILURE);
  }
  sizeflag = (strcmp (argv[1], "nosizes") != 0);
  failflag = (strcmp (argv[1], "alloc") == 0);

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if (failflag != 0) {
    if (procglbnbr != 1) {
      SCOTCH_errorPrint ("main: allocation failures are for one process");
      exit (EXIT_FAILURE);
    }
    if (fiLoaded () == 0) {
      SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
      exit (77);
    }
  }

  if (((vtxdist = malloc ((procglbnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((sizetab = malloc ((procglbnbr * 2) * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (procnum = 0; procnum <= procglbnbr; procnum ++) /* Whole rows of the grid on each process */
    vtxdist[procnum] = ((GRIDDIM * procnum) / procglbnbr) * GRIDDIM;
  vertlocnbr = vtxdist[proclocnum + 1] - vtxdist[proclocnum];

  for (vertlocnum = edgelocnum = 0, vertglbnum = vtxdist[proclocnum];
       vertlocnum < vertlocnbr; vertlocnum ++, vertglbnum ++) {
    xadj[vertlocnum] = edgelocnum;
    if ((vertglbnum % GRIDDIM) > 0)
      adjncy[edgelocnum ++] = vertglbnum - 1;
    if ((vertglbnum % GRIDDIM) < (GRIDDIM - 1))
      adjncy[edgelocnum ++] = vertglbnum + 1;
    if (vertglbnum >= GRIDDIM)
      adjncy[edgelocnum ++] = vertglbnum - GRIDDIM;
    if (vertglbnum < (VERTGLBNBR - GRIDDIM))
      adjncy[edgelocnum ++] = vertglbnum + GRIDDIM;
  }
  xadj[vertlocnbr] = edgelocnum;

  for (failnum = 0; ; failnum ++) {
    memset (order, ~0, VERTGLBNBR * sizeof (SCOTCH_Num));

    if (failflag != 0)
      fiArm (failnum);
    o = ParMETIS_V3_NodeND (vtxdist, xadj, adjncy, &numflag, options, order, (sizeflag != 0) ? sizetab : NULL, &proccomm);
    if ((failflag == 0) || (fiDisarm () == 0))    /* No allocation left to fail */
      break;

    if (o == METIS_OK) {
      SCOTCH_errorPrint ("main: ParMETIS_V3_NodeND returned METIS_OK though the ordering failed (allocation %ld)", failnum);
      exit (EXIT_FAILURE);
    }
  }
  if ((failflag != 0) && (failnum == 0)) {
    SCOTCH_errorPrint ("main: no allocation was made to fail");
    exit (77);
  }

  permflag = checkOrder (vertlocnbr, order);
  if ((o == METIS_OK) && (permflag == 0)) {
    SCOTCH_errorPrint ("main: ParMETIS_V3_NodeND returned METIS_OK and the order array is not a permutation");
    exit (EXIT_FAILURE);
  }
  if (o != METIS_OK) {
    SCOTCH_errorPrint ("main: ParMETIS_V3_NodeND returned %d on %d processes, %s the sizes array, %s",
                       o, procglbnbr, (sizeflag != 0) ? "with" : "without",
                       (permflag != 0) ? "and the order array is a permutation" : "and computed no ordering");
    exit (EXIT_FAILURE);
  }

  if ((sizeflag != 0) && ((procglbnbr & (procglbnbr - 1)) == 0)) { /* Sizes of the parts and of the separators of the top levels */
    SCOTCH_Num          sizesum;
    int                 sizenum;

    for (sizenum = 0, sizesum = 0; sizenum < (2 * procglbnbr - 1); sizenum ++) {
      if (sizetab[sizenum] < 0) {
        SCOTCH_errorPrint ("main: invalid size");
        exit (EXIT_FAILURE);
      }
      sizesum += sizetab[sizenum];
    }
    if (sizesum != VERTGLBNBR) {
      SCOTCH_errorPrint ("main: sizes sum to %ld for %ld vertices", (long) sizesum, (long) VERTGLBNBR);
      exit (EXIT_FAILURE);
    }
  }

  free (sizetab);
  free (vtxdist);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
