/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test asks SCOTCH_archBuild0() for the decomposition-defined
**  architecture of the vertices of a graph that a list names.
**
**  Usage: test_scotch_arch_build0_list accept|reject graph_file vertnum...
**    accept : the list is valid: the routine must succeed, and the
**             architecture have as many terminals as the list holds
**             vertices
**    reject : one of the vertex numbers is not a vertex number of the
**             graph: the routine must return an error. The architecture
**             is then freed, as a caller that frees all that it
**             initialized does
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define LISTSIZ                     64

int
main (
int                 argc,
char *              argv[])
{
  FILE *              fileptr;
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          listtab[LISTSIZ];
  SCOTCH_Num          listnbr;
  int                 rejeval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 4) || (argc > (3 + LISTSIZ)) ||
      ((strcmp (argv[1], "accept") != 0) && (strcmp (argv[1], "reject") != 0))) {
    SCOTCH_errorPrint ("usage: %s accept|reject graph_file vertnum...", argv[0]);
    exit (EXIT_FAILURE);
  }
  rejeval = (strcmp (argv[1], "reject") == 0);

  for (listnbr = 0; listnbr < (argc - 3); listnbr ++)
    listtab[listnbr] = (SCOTCH_Num) atol (argv[listnbr + 3]);

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_archBuild0 (&archdat, &grafdat, listnbr, listtab, &stradat);

  if (rejeval != 0) {
    if (o == 0) {
      SCOTCH_errorPrint ("main: invalid vertex list accepted");
      exit (EXIT_FAILURE);
    }
  }
  else {
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot build architecture");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_archSize (&archdat) != listnbr) {
      SCOTCH_errorPrint ("main: invalid architecture size");
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_archExit  (&archdat);
  SCOTCH_stratExit (&stradat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
