/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a path graph of eight vertices and views its
**  mapping onto a line of eight processors (a 8x1 mesh): the first
**  four vertices are on processor 0, the last four on processor 7.
**  Depending on its argument, it checks that:
**  - "parts"    : the part array given to SCOTCH_graphMapInit() holds
**                 after SCOTCH_graphMapView() what it held before;
**  - "dilation" : the dilation that the view prints is measured
**                 between the processors of the mapping: the one cut
**                 edge spans the whole line, at distance 7, which
**                 makes an average of 1 over the 14 arcs of the graph.
**
**  usage: test_scotch_graph_map_view_parts parts|dilation
*/

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define VERTNBR                     8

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
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Mapping      mappdat;
  SCOTCH_Num          verttab[VERTNBR + 1];
  SCOTCH_Num          edgetab[VERTNBR * 2];
  SCOTCH_Num          parttab[VERTNBR];
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenbr;
  FILE *              fileptr;
  char                linetab[256];
  double              dilaavg;                    /* Average dilation per arc */
  long                dilasum;                    /* Sum of edge dilations    */
  int                 dilaflag;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 2) || ((strcmp (argv[1], "parts") != 0) && (strcmp (argv[1], "dilation") != 0))) {
    SCOTCH_errorPrint ("usage: %s parts|dilation", argv[0]);
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0, edgenbr = 0; vertnum < VERTNBR; vertnum ++) { /* Build path graph */
    verttab[vertnum] = edgenbr;
    if (vertnum > 0)
      edgetab[edgenbr ++] = vertnum - 1;
    if (vertnum < (VERTNBR - 1))
      edgetab[edgenbr ++] = vertnum + 1;
    parttab[vertnum] = (vertnum < (VERTNBR / 2)) ? 0 : (VERTNBR - 1); /* Both ends of the line of processors */
  }
  verttab[VERTNBR] = edgenbr;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, NULL, NULL, edgenbr, edgetab, NULL) != 0) {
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

  if (strcmp (argv[1], "parts") == 0) {
    for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
      SCOTCH_Num          partval;

      partval = (vertnum < (VERTNBR / 2)) ? 0 : (VERTNBR - 1);
      if (parttab[vertnum] != partval) {
        SCOTCH_errorPrint ("main: SCOTCH_graphMapView() changed the part of vertex %d from %d to %d",
                           (int) vertnum, (int) partval, (int) parttab[vertnum]);
        exit (EXIT_FAILURE);
      }
    }
  }
  else {
    rewind (fileptr);
    dilaflag = 0;
    while (fgets (linetab, sizeof (linetab), fileptr) != NULL) {
      if (sscanf (linetab, "M CommDilat=%lf (%ld)", &dilaavg, &dilasum) == 2)
        dilaflag = 1;
    }
    if (dilaflag == 0) {
      SCOTCH_errorPrint ("main: no dilation in view");
      exit (EXIT_FAILURE);
    }
    if ((dilasum != (VERTNBR - 1)) ||
        (fabs (dilaavg - (2.0 * (double) (VERTNBR - 1) / (double) edgenbr)) > 1e-6)) {
      SCOTCH_errorPrint ("main: invalid dilation (%f (%ld), should be %f (%d): one cut edge between processors 0 and %d)",
                         dilaavg, dilasum, 2.0 * (double) (VERTNBR - 1) / (double) edgenbr, VERTNBR - 1, VERTNBR - 1);
      exit (EXIT_FAILURE);
    }
  }
  fclose (fileptr);

  SCOTCH_graphMapExit (&grafdat, &mappdat);
  SCOTCH_archExit     (&archdat);
  SCOTCH_graphExit    (&grafdat);

  exit (EXIT_SUCCESS);
}
