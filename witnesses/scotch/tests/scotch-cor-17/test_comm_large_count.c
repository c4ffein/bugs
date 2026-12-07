/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks the wrappers of the MPI collective communication
**  routines that take their counts as Gnum's (commGatherv (),
**  commScatterv (), commAllgatherv ()) when one process alone cannot
**  take part in the communication: a count that it gives does not fit
**  in an int, or it cannot allocate its int count arrays. All the
**  processes must then return, and return the same error. A process
**  that returns alone leaves the other ones in the collective call.
**
**  The wrappers only do something when Gnum is wider than int: the
**  test is skipped when it is not.
**
**  Usage: mpirun -np 3 test_comm_large_count gather|scatter|allgather none|table|scalar|alloc
**    none   : all counts are valid: data must be transmitted
**    table  : one entry of the count array of one process is 2^33
**             (the root process, or process 1 for allgather)
**    scalar : the own count of process 1 is 2^33
**    alloc  : the allocation-failure shim is armed; FI_RANK and FI_NTH
**             select the process and the allocation that fails
*/

#include <mpi.h>
#include <string.h>

#ifndef SCOTCH_PTSCOTCH
#define SCOTCH_PTSCOTCH                           /* For the MPI definitions of common.h */
#endif /* SCOTCH_PTSCOTCH */

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/comm.h"

#include "ptscotch.h"
#include "../_common/fishim.h"

#define DATANBR                     ((Gnum) 1 << 17) /* Beyond the size of messages sent at once */
#define DATABIG                     ((Gnum) (((UINT64) 1) << 33)) /* Does not fit in an int      */
#define ROOTNUM                     0

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  int                 procnum;
  Gnum *              cnttab;                     /* Count array        */
  Gnum *              dsptab;                     /* Displacement array */
  Gnum *              loctab;                     /* Local data         */
  Gnum *              glbtab;                     /* Global data        */
  Gnum                loccnt;                     /* Local count        */
  Gnum                datanum;
  int                 routval;                    /* 0: gather; 1: scatter; 2: allgather */
  int                 faultval;                   /* 0: none; 1: table; 2: scalar; 3: alloc */
  int                 reduloctab[4];
  int                 reduglbtab[4];
  int                 o;

  errorProg (argv[0]);

  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    errorPrint ("main: cannot initialize MPI");
    exit       (EXIT_FAILURE);
  }

  if (argc != 3) {
    errorPrint ("usage: %s gather|scatter|allgather none|table|scalar|alloc", argv[0]);
    exit       (EXIT_FAILURE);
  }
  routval  = (strcmp (argv[1], "gather") == 0) ? 0 : (strcmp (argv[1], "scatter") == 0) ? 1 : (strcmp (argv[1], "allgather") == 0) ? 2 : -1;
  faultval = (strcmp (argv[2], "none")   == 0) ? 0 : (strcmp (argv[2], "table")   == 0) ? 1 :
             (strcmp (argv[2], "scalar") == 0) ? 2 : (strcmp (argv[2], "alloc")   == 0) ? 3 : -1;
  if ((routval < 0) || (faultval < 0)) {
    errorPrint ("main: invalid argument");
    exit       (EXIT_FAILURE);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if ((sizeof (Gnum) == sizeof (int)) ||          /* If wrappers are the MPI routines themselves */
      (procglbnbr < 2)                ||
      ((faultval == 3) && (fiLoaded () == 0))) {
    MPI_Finalize ();
    exit (77);
  }

  if (((cnttab = malloc (procglbnbr * sizeof (Gnum))) == NULL) ||
      ((dsptab = malloc (procglbnbr * sizeof (Gnum))) == NULL) ||
      ((loctab = malloc (DATANBR * sizeof (Gnum)))    == NULL) ||
      ((glbtab = malloc (procglbnbr * DATANBR * sizeof (Gnum))) == NULL)) {
    errorPrint ("main: out of memory");
    MPI_Abort  (proccomm, EXIT_FAILURE);
  }

  loccnt = DATANBR;
  for (procnum = 0; procnum < procglbnbr; procnum ++) {
    cnttab[procnum] = DATANBR;
    dsptab[procnum] = procnum * DATANBR;
  }
  for (datanum = 0; datanum < DATANBR; datanum ++) /* Local data are for gathering */
    loctab[datanum] = proclocnum * DATANBR + datanum;
  for (datanum = 0; datanum < (procglbnbr * DATANBR); datanum ++) /* Global data are for scattering */
    glbtab[datanum] = (routval == 1) ? datanum : -1;
  if (routval == 1)
    memset (loctab, ~0, DATANBR * sizeof (Gnum));

  if ((faultval == 1) && (proclocnum == ((routval == 2) ? 1 : ROOTNUM)))
    cnttab[1] = DATABIG;
  if ((faultval == 2) && (proclocnum == 1))
    loccnt = DATABIG;

  if (faultval == 3)
    fiArm (-1);                                   /* Allocation number and process are given by the environment */
  switch (routval) {
    case 0 :
      o = commGatherv (loctab, loccnt, COMM_INT, glbtab, cnttab, dsptab, COMM_INT, ROOTNUM, proccomm);
      break;
    case 1 :
      o = commScatterv (glbtab, cnttab, dsptab, COMM_INT, loctab, loccnt, COMM_INT, ROOTNUM, proccomm);
      break;
    default :
      o = commAllgatherv (loctab, loccnt, COMM_INT, glbtab, cnttab, dsptab, COMM_INT, proccomm);
  }
  reduloctab[2] = (faultval == 3) ? fiDisarm () : 0;

  reduloctab[0] =                                 /* All processes agree on what they got */
  reduloctab[1] = (o == MPI_SUCCESS) ? 0 : 1;
  reduloctab[3] = 0;
  if ((faultval == 0) && (o == MPI_SUCCESS)) {    /* Check transmitted data */
    if (routval == 1) {
      for (datanum = 0; datanum < DATANBR; datanum ++) {
        if (loctab[datanum] != (proclocnum * DATANBR + datanum))
          reduloctab[3] = 1;
      }
    }
    else if ((routval == 2) || (proclocnum == ROOTNUM)) {
      for (datanum = 0; datanum < (procglbnbr * DATANBR); datanum ++) {
        if (glbtab[datanum] != datanum)
          reduloctab[3] = 1;
      }
    }
  }
  if ((MPI_Allreduce (&reduloctab[0], &reduglbtab[0], 1, MPI_INT, MPI_MIN, proccomm) != MPI_SUCCESS) ||
      (MPI_Allreduce (&reduloctab[1], &reduglbtab[1], 2, MPI_INT, MPI_MAX, proccomm) != MPI_SUCCESS) ||
      (MPI_Allreduce (&reduloctab[3], &reduglbtab[3], 1, MPI_INT, MPI_MAX, proccomm) != MPI_SUCCESS)) {
    errorPrint ("main: communication error");
    MPI_Abort  (proccomm, EXIT_FAILURE);
  }

  o = 0;
  if ((faultval == 3) && (reduglbtab[2] == 0)) {
    errorPrint ("main: no allocation was made to fail");
    o = 1;
  }
  else if (reduglbtab[0] != reduglbtab[1]) {
    errorPrint ("main: %s: some processes got an error and others did not", argv[1]);
    o = 1;
  }
  else if ((faultval == 0) && (reduglbtab[1] != 0)) {
    errorPrint ("main: %s: valid communication failed", argv[1]);
    o = 1;
  }
  else if ((faultval == 0) && (reduglbtab[3] != 0)) {
    errorPrint ("main: %s: invalid data received", argv[1]);
    o = 1;
  }
  else if ((faultval != 0) && (reduglbtab[1] == 0)) {
    errorPrint ("main: %s: no process got an error", argv[1]);
    o = 1;
  }

  free (glbtab);
  free (loctab);
  free (dsptab);
  free (cnttab);

  MPI_Finalize ();
  exit ((o == 0) ? EXIT_SUCCESS : EXIT_FAILURE);
}
