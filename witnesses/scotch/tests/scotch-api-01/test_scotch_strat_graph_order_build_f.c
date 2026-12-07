/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a graph ordering strategy with
**  SCOTCH_stratGraphOrderBuild(), then with its Fortran interface,
**  "scotchfstratgraphorderbuild", called as a Fortran compiler that
**  appends an underscore to external names does, with the same flags,
**  the same number of nested dissection levels and the same imbalance
**  ratio. The two strategies must be the same: the test compares what
**  SCOTCH_stratSave() writes of each.
**
**  usage: test_scotch_strat_graph_order_build_f
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define LEVLNBR                     7
#define TEXTSIZ                     16384

void                        scotchfstratgraphorderbuild_ (SCOTCH_Strat * const, const SCOTCH_Num * const, const SCOTCH_Num * const, const double * const, int * const);

/* This routine writes a strategy to a
** temporary file and reads back its text.
** It returns:
** - 0   : on success.
** - !0  : on error.
*/

static
int
stratText (
const SCOTCH_Strat * const  straptr,
char * const                texttab)
{
  FILE *              fileptr;
  size_t              textlen;

  if ((fileptr = tmpfile ()) == NULL)
    return (1);
  if (SCOTCH_stratSave (straptr, fileptr) != 0) {
    fclose (fileptr);
    return (1);
  }
  fflush (fileptr);
  rewind (fileptr);
  textlen = fread (texttab, 1, TEXTSIZ - 1, fileptr);
  texttab[textlen] = '\0';
  fclose (fileptr);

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
  SCOTCH_Strat        stradat[2];                 /* Built by the C routine, by the Fortran routine */
  static char         texttab[2][TEXTSIZ];
  SCOTCH_Num          flagval;
  SCOTCH_Num          levlnbr;
  double              balrat;
  int                 revaval;

  SCOTCH_errorProg (argv[0]);

  flagval = SCOTCH_STRATLEVELMAX;                 /* Nested dissection stops at the given level */
  levlnbr = LEVLNBR;
  balrat  = 0.1;

  if ((SCOTCH_stratInit (&stradat[0]) != 0) ||
      (SCOTCH_stratInit (&stradat[1]) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize strategies");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratGraphOrderBuild (&stradat[0], flagval, levlnbr, balrat) != 0) {
    SCOTCH_errorPrint ("main: cannot build strategy (1)");
    exit (EXIT_FAILURE);
  }
  revaval = -1;
  scotchfstratgraphorderbuild_ (&stradat[1], &flagval, &levlnbr, &balrat, &revaval);
  if (revaval != 0) {
    SCOTCH_errorPrint ("main: cannot build strategy (2)");
    exit (EXIT_FAILURE);
  }

  if ((stratText (&stradat[0], texttab[0]) != 0) ||
      (stratText (&stradat[1], texttab[1]) != 0)) {
    SCOTCH_errorPrint ("main: cannot save strategies");
    exit (EXIT_FAILURE);
  }

  if (strcmp (texttab[0], texttab[1]) != 0) {
    fprintf (stderr, "C      : \"%s\"\nFortran: \"%s\"\n", texttab[0], texttab[1]);
    SCOTCH_errorPrint ("main: scotchfstratgraphorderbuild (flagval = 0x%x, levlnbr = %d) does not build the strategy of SCOTCH_stratGraphOrderBuild()",
                       (unsigned int) flagval, (int) levlnbr);
    exit (EXIT_FAILURE);
  }

  SCOTCH_stratExit (&stradat[1]);
  SCOTCH_stratExit (&stradat[0]);

  exit (EXIT_SUCCESS);
}
