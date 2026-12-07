/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a path graph of eight vertices with the given base
**  value and views its remapping on a line of eight processors (a 8x1
**  mesh): the first four vertices go from processor 7 to processor 0,
**  the last four from processor 0 to processor 7. It checks the
**  migration statistics that SCOTCH_graphRemapView() prints: all eight
**  vertices migrate, each across the whole line, that is, at distance 7.
**
**  Usage: test_scotch_graph_remap_view base_value
*/

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define VERTNBR                     8

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Mapping      mappdat;                    /* New mapping */
  SCOTCH_Mapping      mapodat;                    /* Old mapping */
  SCOTCH_Num          verttab[VERTNBR + 1];
  SCOTCH_Num          edgetab[VERTNBR * 2];
  SCOTCH_Num          parttab[VERTNBR] = { 0, 0, 0, 0, 7, 7, 7, 7 };
  SCOTCH_Num          parotab[VERTNBR] = { 7, 7, 7, 7, 0, 0, 0, 0 };
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenbr;
  FILE *              fileptr;
  char                linetab[256];
  long                migrnbr;
  double              migrdist;
  int                 migrflag;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s base_value", argv[0]);
    exit (EXIT_FAILURE);
  }
  baseval = (SCOTCH_Num) atol (argv[1]);

  for (vertnum = 0, edgenbr = 0; vertnum < VERTNBR; vertnum ++) { /* Build path graph */
    verttab[vertnum] = baseval + edgenbr;
    if (vertnum > 0)
      edgetab[edgenbr ++] = baseval + vertnum - 1;
    if (vertnum < (VERTNBR - 1))
      edgetab[edgenbr ++] = baseval + vertnum + 1;
  }
  verttab[VERTNBR] = baseval + edgenbr;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, baseval, VERTNBR, verttab, NULL, NULL, NULL, edgenbr, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archMesh2 (&archdat, VERTNBR, 1) != 0) {
    SCOTCH_errorPrint ("main: cannot create architecture");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_graphMapInit (&grafdat, &mappdat, &archdat, parttab) != 0) ||
      (SCOTCH_graphMapInit (&grafdat, &mapodat, &archdat, parotab) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize mappings");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphRemapView (&grafdat, &mappdat, &mapodat, 1.0, NULL, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot view remapping");
    exit (EXIT_FAILURE);
  }

  rewind (fileptr);
  migrflag = 0;
  while (fgets (linetab, sizeof (linetab), fileptr) != NULL) {
    if (sscanf (linetab, "M MigrNbr=%ld", &migrnbr) == 1)
      migrflag |= 1;
    if (sscanf (linetab, "M AvgMigrDist=%lf", &migrdist) == 1)
      migrflag |= 2;
  }
  fclose (fileptr);

  if (migrflag != 3) {
    SCOTCH_errorPrint ("main: no migration statistics in view");
    exit (EXIT_FAILURE);
  }
  if (migrnbr != VERTNBR) {
    SCOTCH_errorPrint ("main: invalid number of migrated vertices (%ld, should be %d)", migrnbr, VERTNBR);
    exit (EXIT_FAILURE);
  }
  if (fabs (migrdist - (double) (VERTNBR - 1)) > 1e-6) {
    SCOTCH_errorPrint ("main: invalid average migration distance (%f, should be %f)", migrdist, (double) (VERTNBR - 1));
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphMapExit (&grafdat, &mapodat);
  SCOTCH_graphMapExit (&grafdat, &mappdat);
  SCOTCH_archExit     (&archdat);
  SCOTCH_graphExit    (&grafdat);

  exit (EXIT_SUCCESS);
}
