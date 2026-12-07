/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls the MeTiS v5 compatibility partitioning routines with
**  a number of parts that cannot be honored (zero parts, with a target
**  weight array) and checks that, when the routine reports an error, the
**  objective value handed back to the caller is -1, whichever objective
**  is asked for: the edge cut, or the communication volume (a vsize array
**  and the METIS_OBJTYPE_VOL option).
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"
#define SCOTCH_METIS_VERSION        5
#include "metis.h"                                /* Our "metis.h" file */

#define OBJVALNONE                  123456        /* What the caller had in its variable */

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Num          partnbr;
  SCOTCH_Num          objval;
  SCOTCH_Num          parttab[4];
  SCOTCH_Num          options[METIS_NOPTIONS];
  const SCOTCH_Num *  vsizptr;
  int                 recuval;
  int                 o;

  const SCOTCH_Num    vertnbr    = 4;             /* A path of four vertices */
  const SCOTCH_Num    nconval    = 1;
  const SCOTCH_Num    verttab[5] = { 0, 1, 3, 5, 6 };
  const SCOTCH_Num    edgetab[6] = { 1, 0, 2, 1, 3, 2 };
  const SCOTCH_Num    vsiztab[4] = { 1, 1, 1, 1 };
  const double        awgttab[2] = { 0.5, 0.5 };

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) ||
      ((strcmp (argv[1], "kway") != 0) && (strcmp (argv[1], "recursive") != 0)) ||
      ((strcmp (argv[2], "cut")  != 0) && (strcmp (argv[2], "vol")       != 0))) {
    SCOTCH_errorPrint ("usage: %s kway|recursive cut|vol", argv[0]);
    exit (EXIT_FAILURE);
  }
  recuval = (strcmp (argv[1], "recursive") == 0);

  METIS_SetDefaultOptions (options);
  options[METIS_OPTION_NUMBERING] = 0;
  if (strcmp (argv[2], "vol") == 0) {             /* Communication volume objective */
    options[METIS_OPTION_OBJTYPE] = METIS_OBJTYPE_VOL;
    vsizptr = vsiztab;
  }
  else {                                          /* Edge cut objective */
    options[METIS_OPTION_OBJTYPE] = METIS_OBJTYPE_CUT;
    vsizptr = NULL;
  }

  partnbr = 0;                                    /* Not a number of parts */
  objval  = OBJVALNONE;
  o = (recuval != 0)
      ? METIS_PartGraphRecursive (&vertnbr, &nconval, verttab, edgetab, NULL, vsizptr, NULL,
                                  &partnbr, awgttab, NULL, options, &objval, parttab)
      : METIS_PartGraphKway      (&vertnbr, &nconval, verttab, edgetab, NULL, vsizptr, NULL,
                                  &partnbr, awgttab, NULL, options, &objval, parttab);

  if (o == METIS_OK) {
    SCOTCH_errorPrint ("main: partition into zero weighted parts accepted");
    exit (EXIT_FAILURE);
  }
  if (objval != -1) {
    SCOTCH_errorPrint ("main: objective value is " SCOTCH_NUMSTRING " after an error, not -1%s",
                       objval, (objval == OBJVALNONE) ? " (it was not written)" : "");
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
