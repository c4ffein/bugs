/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test views the mapping of a path graph of four vertices onto two
**  parts while making every memory allocation of SCOTCH_graphMapView()
**  fail in turn, and checks that each failure is reported: the routine
**  allocates its own arrays, then work arrays for the pseudo-diameter of
**  each part, and a view whose diameters could not be computed must not
**  be given as valid.
**
**  Usage: test_scotch_graph_map_view_alloc
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"
#include "../_common/fishim.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Mapping      mappdat;
  SCOTCH_Num          verttab[5] = { 0, 1, 3, 5, 6 };
  SCOTCH_Num          edgetab[6] = { 1, 0, 2, 1, 3, 2 };
  SCOTCH_Num          parttab[4] = { 0, 0, 1, 1 };
  FILE *              fileptr;
  void * volatile     dummptr;
  long                failnum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 1) {
    SCOTCH_errorPrint ("usage: %s", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }

  dummptr = malloc (1 << 20);                     /* TRICK: the shim serves the first small blocks of a process from a  */
  free (dummptr);                                 /* buffer of its own, uncounted, until it is asked for a larger block */

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, 4, verttab, NULL, NULL, NULL, 6, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archCmplt (&archdat, 2) != 0) {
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

  for (failnum = 0; ; failnum ++) {
    fiArm (failnum);
    o = SCOTCH_graphMapView (&grafdat, &mappdat, fileptr);
    if (fiDisarm () == 0) {                       /* No allocation left to fail */
      if (o != 0) {
        SCOTCH_errorPrint ("main: cannot view mapping");
        exit (EXIT_FAILURE);
      }
      break;
    }
    if (o == 0) {
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    }
  }
  if (failnum < 3) {                              /* The arrays of the view and the work arrays of each part, at least */
    SCOTCH_errorPrint ("main: only %ld allocations were made to fail", failnum);
    exit (EXIT_FAILURE);
  }

  fclose (fileptr);
  SCOTCH_graphMapExit (&grafdat, &mappdat);
  SCOTCH_archExit     (&archdat);
  SCOTCH_graphExit    (&grafdat);

  exit (EXIT_SUCCESS);
}
