/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test sets the program name of the error messages twice, with
**  SCOTCH_errorProg(), and checks that the message that
**  SCOTCH_errorPrint() then writes on the standard error stream bears
**  the second name, and nothing of the first one.
**
**  Usage: test_scotch_error_prog first_name second_name
**    Names of at most 31 characters, as longer ones are truncated. An
**    empty second name is for a message without a program name.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "scotch.h"

#define LINEMAX                     256

int
main (
int                 argc,
char *              argv[])
{
  char                linetab[LINEMAX];           /* Message read back  */
  char                wanttab[LINEMAX];           /* Message expected   */
  FILE *              fileptr;
  int                 filenum;                    /* Saved error stream */
  size_t              linesiz;

  if ((argc != 3) || (strlen (argv[1]) > 31) || (strlen (argv[2]) > 31)) { /* No name is set before the two of the test */
    SCOTCH_errorProg  (argv[0]);
    SCOTCH_errorPrint ("usage: %s first_name second_name", argv[0]);
    exit (EXIT_FAILURE);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorProg  (argv[0]);
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  fflush (stderr);
  if (((filenum = dup (STDERR_FILENO)) < 0) ||    /* Messages go to the file */
      (dup2 (fileno (fileptr), STDERR_FILENO) < 0)) {
    SCOTCH_errorProg  (argv[0]);
    SCOTCH_errorPrint ("main: cannot redirect error stream");
    exit (EXIT_FAILURE);
  }

  SCOTCH_errorProg  (argv[1]);
  SCOTCH_errorProg  (argv[2]);
  SCOTCH_errorPrint ("test message");

  fflush (stderr);
  dup2   (filenum, STDERR_FILENO);                /* Messages are seen again */
  close  (filenum);
  SCOTCH_errorProg (argv[0]);                     /* The name of the test, from now on */

  rewind (fileptr);
  linesiz = fread (linetab, 1, LINEMAX - 1, fileptr);
  linetab[linesiz] = '\0';
  if ((linesiz > 0) && (linetab[linesiz - 1] == '\n'))
    linetab[linesiz - 1] = '\0';
  fclose (fileptr);

  sprintf (wanttab, "%s%sERROR: test message", argv[2], (argv[2][0] != '\0') ? ": " : "");
  if (strcmp (linetab, wanttab) != 0) {
    SCOTCH_errorPrint ("main: after program names \"%s\" then \"%s\", message is \"%s\", not \"%s\"",
                       argv[1], argv[2], linetab, wanttab);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
