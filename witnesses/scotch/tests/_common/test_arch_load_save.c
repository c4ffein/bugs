/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a valid target architecture file, checks its size
**  and, when asked to, whether it is variable-sized, saves it, loads the
**  saved file back and checks it describes the same architecture.
**
**  Usage: test_arch_load_save target_file size [variable]
**    size     : expected SCOTCH_archSize(), or -1 not to check it
**    variable : expected SCOTCH_archVar(), 0 or 1
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

static
void
archFileLoad (
SCOTCH_Arch * const         archptr,
const char * const          nameptr)
{
  FILE *              fileptr;

  if ((fileptr = fopen (nameptr, "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archInit (archptr) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archLoad (archptr, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot load architecture");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         archdat;
  FILE *              fileptr;
  SCOTCH_Num          sizeval;
  SCOTCH_Num          archsiz;
  int                 archvar;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) && (argc != 4)) {
    SCOTCH_errorPrint ("usage: %s target_file size [variable]", argv[0]);
    exit (EXIT_FAILURE);
  }
  sizeval = (SCOTCH_Num) atol (argv[2]);

  archFileLoad (&archdat, argv[1]);
  archsiz = SCOTCH_archSize (&archdat);
  archvar = SCOTCH_archVar  (&archdat);
  if ((sizeval >= 0) && (archsiz != sizeval)) {
    SCOTCH_errorPrint ("main: invalid architecture size (%ld, should be %ld)", (long) archsiz, (long) sizeval);
    exit (EXIT_FAILURE);
  }
  if ((argc == 4) && (archvar != atoi (argv[3]))) {
    SCOTCH_errorPrint ("main: invalid variable-sized flag (%d, should be %d)", archvar, atoi (argv[3]));
    exit (EXIT_FAILURE);
  }

  if ((fileptr = fopen ("arch_saved.tgt", "w")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open output file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archSave (&archdat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save architecture");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_archExit (&archdat);

  archFileLoad (&archdat, "arch_saved.tgt");
  if ((SCOTCH_archSize (&archdat) != archsiz) ||
      (SCOTCH_archVar  (&archdat) != archvar)) {
    SCOTCH_errorPrint ("main: saved architecture differs from the loaded one");
    exit (EXIT_FAILURE);
  }
  SCOTCH_archExit (&archdat);

  exit (EXIT_SUCCESS);
}
