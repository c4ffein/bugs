/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a path graph with the given base value, maps each of
**  its vertices onto the part given for it on the command line, and
**  checks the smallest and largest part pseudo-diameters that
**  SCOTCH_graphMapView() prints. In a path, the diameter of a part made
**  of consecutive vertices is their number minus one.
**
**  Usage: test_scotch_graph_map_view_diam base_value diam_min diam_max part ...
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define VERTNBRMAX                  16

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Mapping      mappdat;
  SCOTCH_Num          verttab[VERTNBRMAX + 1];
  SCOTCH_Num          edgetab[VERTNBRMAX * 2];
  SCOTCH_Num          parttab[VERTNBRMAX];
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenbr;
  SCOTCH_Num          partnbr;
  FILE *              fileptr;
  char                linetab[256];
  long                diamminref;
  long                diammaxref;
  long                diammin;
  long                diammax;
  int                 diamflag;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 5) || (argc > VERTNBRMAX + 4)) {
    SCOTCH_errorPrint ("usage: %s base_value diam_min diam_max part ...", argv[0]);
    exit (EXIT_FAILURE);
  }
  baseval    = (SCOTCH_Num) atol (argv[1]);
  diamminref = atol (argv[2]);
  diammaxref = atol (argv[3]);
  vertnbr    = (SCOTCH_Num) (argc - 4);

  for (vertnum = 0, edgenbr = 0, partnbr = 0; vertnum < vertnbr; vertnum ++) { /* Build path graph and part array */
    verttab[vertnum] = baseval + edgenbr;
    if (vertnum > 0)
      edgetab[edgenbr ++] = baseval + vertnum - 1;
    if (vertnum < (vertnbr - 1))
      edgetab[edgenbr ++] = baseval + vertnum + 1;
    parttab[vertnum] = (SCOTCH_Num) atol (argv[vertnum + 4]);
    if (parttab[vertnum] >= partnbr)
      partnbr = parttab[vertnum] + 1;
  }
  verttab[vertnbr] = baseval + edgenbr;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, baseval, vertnbr, verttab, NULL, NULL, NULL, edgenbr, edgetab, NULL) != 0) {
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
  if (SCOTCH_archCmplt (&archdat, partnbr) != 0) {
    SCOTCH_errorPrint ("main: cannot create architecture");
    exit (EXIT_FAILURE);
  }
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

  rewind (fileptr);
  diamflag = 0;
  while (fgets (linetab, sizeof (linetab), fileptr) != NULL) {
    if (sscanf (linetab, "M PartDiam min=%ld max=%ld", &diammin, &diammax) == 2)
      diamflag = 1;
  }
  fclose (fileptr);

  if (diamflag == 0) {
    SCOTCH_errorPrint ("main: no part pseudo-diameter in view");
    exit (EXIT_FAILURE);
  }
  if ((diammin != diamminref) || (diammax != diammaxref)) {
    SCOTCH_errorPrint ("main: invalid part pseudo-diameters (min=%ld max=%ld, should be min=%ld max=%ld)",
                       diammin, diammax, diamminref, diammaxref);
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphMapExit (&grafdat, &mappdat);
  SCOTCH_archExit     (&archdat);
  SCOTCH_graphExit    (&grafdat);

  exit (EXIT_SUCCESS);
}
