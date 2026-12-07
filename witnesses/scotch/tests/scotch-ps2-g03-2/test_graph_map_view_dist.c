/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps the vertices of a graph, in turn, onto the terminal
**  domains of the target architecture of the given file, and outputs the
**  statistics of this mapping with SCOTCH_graphMapView().  The file
**  describes an architecture some distances of which are not positive:
**  either SCOTCH_archLoad() rejects it, or the view must be computed
**  without any memory error, which is for the sanitizers to tell.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Mapping      mappdat;
  SCOTCH_Num *        parttab;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          archsiz;
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s graph_file target_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (1)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_graphSize (&grafdat, &vertnbr, NULL);

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (2)");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_archLoad (&archdat, fileptr);
  fclose (fileptr);
  if (o != 0) {                                   /* An architecture that is rejected cannot harm */
    SCOTCH_archExit  (&archdat);
    SCOTCH_graphExit (&grafdat);
    exit (EXIT_SUCCESS);
  }
  archsiz = SCOTCH_archSize (&archdat);

  if ((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) /* Neighbors are on distinct terminal domains */
    parttab[vertnum] = vertnum % archsiz;

  if (SCOTCH_graphMapInit (&grafdat, &mappdat, &archdat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mapping");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphMapView (&grafdat, &mappdat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot view mapping");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  SCOTCH_graphMapExit (&grafdat, &mappdat);
  SCOTCH_archExit     (&archdat);
  SCOTCH_graphExit    (&grafdat);
  free                (parttab);

  exit (EXIT_SUCCESS);
}
