/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds by hand a distributed mapping of a distributed
**  graph onto a complete graph, one fragment per process that maps
**  all the local vertices onto the first domain, and saves it with
**  dmapSave().
**
**    complete : the mapping is saved, and the file names every vertex
**               of the graph once
**    extra    : the fragment of the first process holds one vertex
**               twice, so that the mapping holds one vertex more than
**               the graph
**    nopart   : the fragment of the first process has no part array
**
**  A mapping which is not a mapping of the graph must be rejected, and
**  it must be so on every process: every process returns, and every
**  process returns an error.
**
**  Usage: test_dmap_save_reject graph_file complete|extra|nopart mapping_file
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/arch.h"
#include "../libscotch/dgraph.h"
#include "../libscotch/dmapping.h"

#include "ptscotch.h"

#define PARTNBR                     4             /* Size of the target architecture */

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  int                 thrdprolvl;
  SCOTCH_Dgraph       grafdat;
  Dgraph *            grafptr;
  SCOTCH_Arch         archdat;
  Dmapping            mappdat;
  DmappingFrag *      fragptr;
  FILE *              fileptr;
  Gnum                vertlocnbr;                 /* Number of vertices of the local fragment */
  Gnum                vertlocnum;
  Gnum                vertlocadj;
  int                 reduloctab[2];
  int                 reduglbtab[2];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize MPI");
    exit (EXIT_FAILURE);
  }

  if ((argc != 4) ||
      ((strcmp (argv[2], "complete") != 0) && (strcmp (argv[2], "extra") != 0) && (strcmp (argv[2], "nopart") != 0))) {
    SCOTCH_errorPrint ("usage: %s graph_file complete|extra|nopart mapping_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);
  grafptr = (Dgraph *) &grafdat;

  if ((SCOTCH_archInit  (&archdat)          != 0) ||
      (SCOTCH_archCmplt (&archdat, PARTNBR) != 0)) {
    SCOTCH_errorPrint ("main: cannot create architecture");
    exit (EXIT_FAILURE);
  }
  if (dmapInit (&mappdat, (Arch *) &archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mapping");
    exit (EXIT_FAILURE);
  }

  vertlocnbr = grafptr->vertlocnbr;
  if ((proclocnum == 0) && (argv[2][0] == 'e'))   /* First process claims one vertex more than it has */
    vertlocnbr ++;

  if ((fragptr = memAlloc (sizeof (DmappingFrag))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory (1)");
    exit (EXIT_FAILURE);
  }
  fragptr->vertnbr = vertlocnbr;
  fragptr->vnumtab = memAlloc (vertlocnbr * sizeof (Gnum));
  fragptr->parttab = ((proclocnum == 0) && (argv[2][0] == 'n')) /* First process provides no part array */
                     ? NULL : memAlloc (vertlocnbr * sizeof (Anum));
  fragptr->domnnbr = 1;
  fragptr->domntab = memAlloc (sizeof (ArchDom));
  if ((fragptr->vnumtab == NULL) || (fragptr->domntab == NULL) ||
      ((fragptr->parttab == NULL) && ((proclocnum != 0) || (argv[2][0] != 'n')))) {
    SCOTCH_errorPrint ("main: out of memory (2)");
    exit (EXIT_FAILURE);
  }
  archDomFrst ((Arch *) &archdat, &fragptr->domntab[0]);
  vertlocadj = grafptr->procvrttab[proclocnum];   /* Global number of first local vertex */
  for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
    fragptr->vnumtab[vertlocnum] = vertlocadj + (vertlocnum % grafptr->vertlocnbr); /* Extra vertex is the first one again */
    if (fragptr->parttab != NULL)
      fragptr->parttab[vertlocnum] = 0;
  }
  dmapAdd (&mappdat, fragptr);

  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[3], "w+")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open mapping file");
    exit (EXIT_FAILURE);
  }

  o = dmapSave (&mappdat, grafptr, fileptr);

  reduloctab[0] = (o != 0) ? 1 : 0;
  reduloctab[1] = 0;
  if ((argv[2][0] == 'c') && (o == 0) && (proclocnum == 0)) { /* Read back what was saved */
    long                vertglbnbr;
    long                vertglbnum;
    long                vertval;
    long                termval;
    int *               flagtab;

    if ((flagtab = calloc (grafptr->vertglbnbr, sizeof (int))) == NULL) {
      SCOTCH_errorPrint ("main: out of memory (3)");
      exit (EXIT_FAILURE);
    }
    rewind (fileptr);
    if ((fscanf (fileptr, "%ld", &vertglbnbr) != 1) ||
        (vertglbnbr != (long) grafptr->vertglbnbr))
      reduloctab[1] = 1;
    for (vertglbnum = 0; (reduloctab[1] == 0) && (vertglbnum < vertglbnbr); vertglbnum ++) {
      if ((fscanf (fileptr, "%ld%ld", &vertval, &termval) != 2) ||
          (vertval < (long) grafptr->baseval) || (vertval >= (long) (grafptr->baseval + grafptr->vertglbnbr)) ||
          (flagtab[vertval - grafptr->baseval] ++ != 0) ||
          (termval != 0))
        reduloctab[1] = 1;
    }
    free (flagtab);
  }
  if (fileptr != NULL)
    fclose (fileptr);

  if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_SUM, proccomm) != MPI_SUCCESS) { /* Processes meet again, if all of them returned */
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (argv[2][0] == 'c') {
    if (reduglbtab[0] != 0) {
      SCOTCH_errorPrint ("main: cannot save complete mapping");
      exit (EXIT_FAILURE);
    }
    if (reduglbtab[1] != 0) {
      SCOTCH_errorPrint ("main: saved mapping does not name every vertex of the graph once");
      exit (EXIT_FAILURE);
    }
  }
  else if (reduglbtab[0] != procglbnbr) {
    SCOTCH_errorPrint ("main: invalid mapping rejected on %d of %d processes only", reduglbtab[0], procglbnbr);
    exit (EXIT_FAILURE);
  }

  dmapExit (&mappdat);                            /* Frees the arrays of the fragments */
  SCOTCH_archExit   (&archdat);
  SCOTCH_dgraphExit (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
