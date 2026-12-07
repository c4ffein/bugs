/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test gives a null or negative number of threads to the two
**  routines that populate a context with threads, and checks that
**  each of them either refuses it or yields a context that works.
**
**  Usage: test_scotch_context_thread_number spawn|import thrdnbr
**    spawn  : SCOTCH_contextThreadSpawn (thrdnbr), for which such a
**             number means "as many threads as cores"
**    import : SCOTCH_contextThreadImport1 (thrdnbr) then, if it was
**             accepted, SCOTCH_contextThreadImport2 () by the calling
**             thread, the only one of the pool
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
  SCOTCH_Context      contdat;
  int                 thrdnbr;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) ||
      ((strcmp (argv[1], "spawn") != 0) && (strcmp (argv[1], "import") != 0))) {
    SCOTCH_errorPrint ("usage: %s spawn|import thrdnbr", argv[0]);
    exit (EXIT_FAILURE);
  }
  thrdnbr = atoi (argv[2]);

  if (SCOTCH_contextInit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }

  if (strcmp (argv[1], "spawn") == 0) {
    if (SCOTCH_contextThreadSpawn (&contdat, thrdnbr, NULL) != 0) {
      SCOTCH_errorPrint ("main: cannot spawn threads");
      exit (EXIT_FAILURE);
    }
  }
  else {
    if (SCOTCH_contextThreadImport1 (&contdat, thrdnbr) == 0) { /* If thread number accepted          */
      if (SCOTCH_contextThreadImport2 (&contdat, 0) != 0) { /* Calling thread alone must complete it */
        SCOTCH_errorPrint ("main: cannot import thread pool");
        exit (EXIT_FAILURE);
      }
    }
  }

  SCOTCH_contextExit (&contdat);

  exit (EXIT_SUCCESS);
}
