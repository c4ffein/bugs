/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that SCOTCH_graphTabLoad() rejects a mapping file
**  in which a number does not fit in a SCOTCH_Num, instead of loading
**  the mapping with another number in its place.
**
**  The mapping is for a graph without vertex labels. It is written to
**  a temporary file, with the number 2^32 + 2 (2^64 + 2 when SCOTCH_Num
**  is 64-bit wide) at the given place.
**
**  Usage: test_graph_tab_load_range graph_file none|count|label|part
**    none  : "2 / 1 3 / 0 2", all numbers in range: must be loaded
**    count : the number of pairs is out of range
**    label : the vertex label of the pair is out of range
**    part  : the part number of the pair is out of range
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  FILE *              fileptr;
  SCOTCH_Graph        grafdat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        parttab;
  const char *        overptr;                    /* Number that does not fit in a SCOTCH_Num */
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s graph_file none|count|label|part", argv[0]);
    exit (EXIT_FAILURE);
  }

  overptr = (sizeof (SCOTCH_Num) > 4) ? "18446744073709551618" : "4294967298";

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
  if (vertnbr < 3) {
    SCOTCH_errorPrint ("main: graph is too small");
    exit (EXIT_FAILURE);
  }
  if ((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (2)");
    exit (EXIT_FAILURE);
  }
  if (strcmp (argv[2], "none") == 0)
    fprintf (fileptr, "2\n1\t3\n0\t2\n");
  else if (strcmp (argv[2], "count") == 0)
    fprintf (fileptr, "%s\n1\t3\n0\t2\n", overptr);
  else if (strcmp (argv[2], "label") == 0)
    fprintf (fileptr, "1\n%s\t5\n", overptr);
  else if (strcmp (argv[2], "part") == 0)
    fprintf (fileptr, "1\n0\t%s\n", overptr);
  else {
    SCOTCH_errorPrint ("main: invalid argument");
    exit (EXIT_FAILURE);
  }
  rewind (fileptr);

  o = SCOTCH_graphTabLoad (&grafdat, parttab, fileptr);
  fclose (fileptr);

  if (strcmp (argv[2], "none") == 0) {
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot load valid mapping");
      exit (EXIT_FAILURE);
    }
    if ((parttab[0] != 2) || (parttab[1] != 3)) {
      SCOTCH_errorPrint ("main: invalid mapping loaded");
      exit (EXIT_FAILURE);
    }
  }
  else if (o == 0) {
    SCOTCH_errorPrint ("main: mapping with out-of-range %s %s loaded (parts of vertices 0, 1, 2 are %ld, %ld, %ld)",
                       argv[2], overptr, (long) parttab[0], (long) parttab[1], (long) parttab[2]);
    exit (EXIT_FAILURE);
  }

  free (parttab);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
