/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps a distributed graph onto a complete graph of the given
**  number of vertices, gives the same mapping to the same graph loaded
**  on the first process as a centralized graph, and checks that
**  SCOTCH_dgraphMapView() prints what SCOTCH_graphMapView() prints: for
**  each line start given on the command line, the lines of the two views
**  that begin with it (after "M" and a tabulation) must be the same.
**  The two routines describe one mapping of one graph with the same
**  statistics.
**
**  The graph is loaded with base value 0 whatever the one of its file.
**  The views do not depend on it, but with another base the default
**  mapping strategy subtracts it from a null pointer when uncoarsening
**  (bgraphBipartMlUncoarsen ()), where a library built with
**  UndefinedBehaviorSanitizer stops before any view is printed.
**
**  Usage: test_scotch_dgraph_map_view graph_file part_nbr line_start ...
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"

#define LINESIZ                     256

/* This routine reads from the given view the next
** line that begins with the given string, after the
** "M\t" that begins every line of a view.
** It returns:
** - 1  : if a line was found.
** - 0  : if there is no such line any more.
*/

static
int
viewLineNext (
FILE * const                fileptr,
const char * const          keyptr,
char * const                lineptr)              /* Line found, without its beginning and its end of line */
{
  char                bufftab[LINESIZ];

  while (fgets (bufftab, LINESIZ, fileptr) != NULL) {
    if ((strncmp (bufftab, "M\t", 2) == 0) &&
        (strncmp (bufftab + 2, keyptr, strlen (keyptr)) == 0)) {
      bufftab[strcspn (bufftab, "\n")] = '\0';
      strcpy (lineptr, bufftab + 2);
      return (1);
    }
  }

  return (0);
}

/* This routine compares the lines of the two views
** that begin with the given string.
** It returns:
** - 0  : if both views have the same such lines, and at least one.
** - 1  : if not; the difference has been printed.
*/

static
int
viewCompare (
FILE * const                cviwptr,              /* View of centralized mapping */
FILE * const                dviwptr,              /* View of distributed mapping */
const char * const          keyptr)
{
  char                clintab[LINESIZ];
  char                dlintab[LINESIZ];
  int                 linenbr;

  rewind (cviwptr);
  rewind (dviwptr);
  for (linenbr = 0; viewLineNext (cviwptr, keyptr, clintab) != 0; linenbr ++) {
    if (viewLineNext (dviwptr, keyptr, dlintab) == 0) {
      SCOTCH_errorPrint ("main: no \"%s\" line in distributed view for \"%s\" of centralized view", keyptr, clintab);
      return (1);
    }
    if (strcmp (clintab, dlintab) != 0) {
      SCOTCH_errorPrint ("main: views differ: centralized \"%s\", distributed \"%s\"", clintab, dlintab);
      return (1);
    }
  }
  if (linenbr == 0) {
    SCOTCH_errorPrint ("main: no \"%s\" line in centralized view", keyptr);
    return (1);
  }
  if (viewLineNext (dviwptr, keyptr, dlintab) != 0) {
    SCOTCH_errorPrint ("main: \"%s\" of distributed view not in centralized view", dlintab);
    return (1);
  }

  return (0);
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
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Dgraph       dgrfdat;                    /* Distributed graph                    */
  SCOTCH_Dmapping     dmapdat;
  SCOTCH_Graph        cgrfdat;                    /* Same graph, centralized on process 0 */
  SCOTCH_Mapping      cmapdat;
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num *        partloctab;
  SCOTCH_Num *        partglbtab;
  int *               sizetab;                    /* Sizes of local part arrays, in bytes */
  int *               disptab;
  int                 sizeval;
  FILE *              fileptr;
  FILE *              cviwptr;                    /* View of centralized mapping */
  FILE *              dviwptr;                    /* View of distributed mapping */
  int                 argnum;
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

  if (argc < 4) {
    SCOTCH_errorPrint ("usage: %s graph_file part_nbr line_start ...", argv[0]);
    exit (EXIT_FAILURE);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  SCOTCH_randomProc (proclocnum);                 /* Record process number to initialize pseudo-random seed */

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archCmplt (&archdat, (SCOTCH_Num) atol (argv[2])) != 0) {
    SCOTCH_errorPrint ("main: cannot create architecture");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphInit (&dgrfdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize distributed graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file (1)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&dgrfdat, fileptr, 0, 0) != 0) { /* TRICK: base 0, whatever the base of the file; see above */
    SCOTCH_errorPrint ("main: cannot load distributed graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);

  SCOTCH_dgraphSize (&dgrfdat, &vertglbnbr, &vertlocnbr, NULL, NULL);

  if ((partloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory (1)");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphMapInit (&dgrfdat, &dmapdat, &archdat, partloctab) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize distributed mapping");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphMapCompute (&dgrfdat, &dmapdat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute distributed mapping");
    exit (EXIT_FAILURE);
  }

  partglbtab = NULL;                              /* Gather mapping on process 0, as bytes: vertices are numbered by process */
  sizetab    = NULL;
  disptab    = NULL;
  if (proclocnum == 0) {
    if (((partglbtab = malloc ((vertglbnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
        ((sizetab    = malloc (procglbnbr * 2   * sizeof (int)))        == NULL)) {
      SCOTCH_errorPrint ("main: out of memory (2)");
      exit (EXIT_FAILURE);
    }
    disptab = sizetab + procglbnbr;
  }
  sizeval = (int) (vertlocnbr * sizeof (SCOTCH_Num));
  if (MPI_Gather (&sizeval, 1, MPI_INT, sizetab, 1, MPI_INT, 0, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot communicate (1)");
    exit (EXIT_FAILURE);
  }
  if (proclocnum == 0) {
    int                 procnum;

    for (procnum = 0, sizeval = 0; procnum < procglbnbr; procnum ++) {
      disptab[procnum] = sizeval;
      sizeval += sizetab[procnum];
    }
  }
  if (MPI_Gatherv (partloctab, (int) (vertlocnbr * sizeof (SCOTCH_Num)), MPI_BYTE,
                   partglbtab, sizetab, disptab, MPI_BYTE, 0, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot communicate (2)");
    exit (EXIT_FAILURE);
  }

  cviwptr = NULL;
  dviwptr = NULL;
  if (proclocnum == 0) {                          /* View centralized mapping on process 0 */
    if (SCOTCH_graphInit (&cgrfdat) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize centralized graph");
      exit (EXIT_FAILURE);
    }
    if ((fileptr = fopen (argv[1], "r")) == NULL) {
      SCOTCH_errorPrint ("main: cannot open graph file (2)");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_graphLoad (&cgrfdat, fileptr, 0, 0) != 0) {
      SCOTCH_errorPrint ("main: cannot load centralized graph");
      exit (EXIT_FAILURE);
    }
    fclose (fileptr);

    if (SCOTCH_graphMapInit (&cgrfdat, &cmapdat, &archdat, partglbtab) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize centralized mapping");
      exit (EXIT_FAILURE);
    }
    if (((cviwptr = tmpfile ()) == NULL) ||
        ((dviwptr = tmpfile ()) == NULL)) {
      SCOTCH_errorPrint ("main: cannot open temporary files");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_graphMapView (&cgrfdat, &cmapdat, cviwptr) != 0) {
      SCOTCH_errorPrint ("main: cannot view centralized mapping");
      exit (EXIT_FAILURE);
    }
  }

  if (SCOTCH_dgraphMapView (&dgrfdat, &dmapdat, dviwptr) != 0) {
    SCOTCH_errorPrint ("main: cannot view distributed mapping");
    exit (EXIT_FAILURE);
  }

  o = EXIT_SUCCESS;
  if (proclocnum == 0) {                          /* Compare views */
    SCOTCH_Num          vertnum;

    for (vertnum = 1; vertnum < vertglbnbr; vertnum ++) {
      if (partglbtab[vertnum] != partglbtab[0])
        break;
    }
    if (vertnum >= vertglbnbr) {                  /* Without cut edges, the views have nothing to tell */
      SCOTCH_errorPrint ("main: mapping uses one part only");
      o = 77;
    }
    for (argnum = 3; (argnum < argc) && (o == EXIT_SUCCESS); argnum ++) {
      if (viewCompare (cviwptr, dviwptr, argv[argnum]) != 0)
        o = EXIT_FAILURE;
    }

    fclose (cviwptr);
    fclose (dviwptr);
    SCOTCH_graphMapExit (&cgrfdat, &cmapdat);
    SCOTCH_graphExit    (&cgrfdat);
    free (sizetab);
    free (partglbtab);
  }

  SCOTCH_dgraphMapExit (&dgrfdat, &dmapdat);
  SCOTCH_dgraphExit    (&dgrfdat);
  SCOTCH_stratExit     (&stradat);
  SCOTCH_archExit      (&archdat);
  free (partloctab);

  if (MPI_Bcast (&o, 1, MPI_INT, 0, proccomm) != MPI_SUCCESS) { /* All processes end with the result of the comparison */
    SCOTCH_errorPrint ("main: cannot communicate (3)");
    exit (EXIT_FAILURE);
  }

  MPI_Finalize ();
  exit (o);
}
