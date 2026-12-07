/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test induces a subgraph with SCOTCH_graphInduceList() while the
**  preloaded allocation shim (allocshim.c) makes an allocation of the
**  routine fail.  The routine must either report the error or return a
**  graph that is valid.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

extern long                 fi_failed           (void) __attribute__ ((weak));

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        orggrafdat;
  SCOTCH_Graph        indgrafdat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          orgvertnbr;
  SCOTCH_Num          indvertnbr;
  SCOTCH_Num          indvertnum;
  SCOTCH_Num          indedgenbr;
  SCOTCH_Num *        indedgetab;
  SCOTCH_Num *        indvnumtab;
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  if (fi_failed == NULL)                          /* No allocation can fail without the shim */
    exit (77);

  if (SCOTCH_graphInit (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (1)");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&orggrafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  SCOTCH_graphData (&orggrafdat, &baseval, &orgvertnbr, NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  indvertnbr = orgvertnbr / 2;                    /* Keep first half of the vertices */
  if ((indvnumtab = malloc ((indvertnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (indvertnum = 0; indvertnum < indvertnbr; indvertnum ++)
    indvnumtab[indvertnum] = indvertnum + baseval;

  if (SCOTCH_graphInit (&indgrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (2)");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_graphInduceList (&orggrafdat, indvertnbr, indvnumtab, &indgrafdat);

  if (fi_failed () == 0) {                        /* Allocation to fail no longer exists: nothing was tested */
    SCOTCH_errorPrint ("main: no allocation failed");
    exit (77);
  }

  if (o == 0) {                                   /* If induced graph is said to be valid */
    SCOTCH_graphData (&indgrafdat, NULL, NULL, NULL, NULL, NULL, NULL, &indedgenbr, &indedgetab, NULL);
    if ((indedgenbr > 0) && (indedgetab == NULL)) {
      SCOTCH_errorPrint ("main: induced graph has " SCOTCH_NUMSTRING " arcs and no edge array", indedgenbr);
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_graphCheck (&indgrafdat) != 0) {
      SCOTCH_errorPrint ("main: invalid induced graph");
      exit (EXIT_FAILURE);
    }
  }

  free (indvnumtab);
  SCOTCH_graphExit (&indgrafdat);
  SCOTCH_graphExit (&orggrafdat);

  exit (EXIT_SUCCESS);
}
