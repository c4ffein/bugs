/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that a block of files in which several streams
**  are compressed or decompressed can be opened, used and closed,
**  and that the tasks that (de)compress do not write what the program
**  itself has to write. It is of interest when these tasks are child
**  processes (COMMON_PTHREAD_FILE not defined).
**
**  Usage: test_common_file_tasks copy|early|stdout infile outfile1 [outfile2]
**    copy   : infile is copied to outfile1 and to outfile2
**    early  : the first bytes of infile are copied to outfile1, and
**             the files are closed before the end of infile is read
**    stdout : outfile2 is made the standard output and a line is
**             printed to it before the files are opened; infile is
**             then copied to outfile1, and outfile2 must only
**             contain the line, once
**  Files are (de)compressed according to their names.
*/

#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"

#include "scotch.h"

#define C_BUFFSIZ                   1024
#define C_LINESTR                   "Line printed before files are opened\n"

static File                 C_fileTab[3] = {      /* File array */
                              { FILEMODER },
                              { FILEMODEW },
                              { FILEMODEW } };

int
main (
int                 argc,
char *              argv[])
{
  byte                bufftab[C_BUFFSIZ];
  int                 filenbr;
  int                 modeval;                    /* 0: copy; 1: early; 2: stdout */

  errorProg (argv[0]);

  if ((argc < 4) || (argc > 5)) {
    errorPrint ("usage: %s copy|early|stdout infile outfile1 [outfile2]", argv[0]);
    exit       (EXIT_FAILURE);
  }
  modeval = (strcmp (argv[1], "copy") == 0) ? 0 : (strcmp (argv[1], "early") == 0) ? 1 : (strcmp (argv[1], "stdout") == 0) ? 2 : -1;
  if ((modeval < 0) || ((modeval == 2) && (argc != 5))) {
    errorPrint ("main: invalid arguments");
    exit       (EXIT_FAILURE);
  }
  filenbr = ((modeval == 2) || (argc == 4)) ? 2 : 3;

  if (modeval == 2) {
    if (freopen (argv[4], "w", stdout) == NULL) {
      errorPrint ("main: cannot redirect standard output");
      exit       (EXIT_FAILURE);
    }
    printf (C_LINESTR);                           /* Stays in the buffer of the stream */
  }

  fileBlockInit (C_fileTab, filenbr);
  fileBlockName (C_fileTab, 0) = argv[2];
  fileBlockName (C_fileTab, 1) = argv[3];
  if (filenbr > 2)
    fileBlockName (C_fileTab, 2) = argv[4];

  switch (fileBlockOpen (C_fileTab, filenbr)) {
    case 2 :
      errorPrint ("main: (de)compression method not implemented");
      exit       (77);
    case 1 :
      errorPrint ("main: cannot open files");
      exit       (EXIT_FAILURE);
  }

  while (1) {
    size_t              bytenbr;
    int                 filenum;

    if ((bytenbr = fread (bufftab, 1, C_BUFFSIZ, fileBlockFile (C_fileTab, 0))) == 0) {
      if (ferror (fileBlockFile (C_fileTab, 0))) {
        errorPrint ("main: read error");
        exit       (EXIT_FAILURE);
      }
      break;
    }
    for (filenum = 1; filenum < filenbr; filenum ++) {
      if (fwrite (bufftab, 1, bytenbr, fileBlockFile (C_fileTab, filenum)) != bytenbr) {
        errorPrint ("main: write error");
        exit       (EXIT_FAILURE);
      }
    }
    if (modeval == 1)                             /* Do not read input file any further */
      break;
  }

  fileBlockClose (C_fileTab, filenbr);            /* Wait for the (de)compression tasks to end */

  if (modeval == 2) {
    FILE *              fileptr;
    size_t              bytenbr;

    if (fclose (stdout) != 0) {
      errorPrint ("main: cannot close standard output");
      exit       (EXIT_FAILURE);
    }
    if ((fileptr = fopen (argv[4], "r")) == NULL) {
      errorPrint ("main: cannot open file");
      exit       (EXIT_FAILURE);
    }
    bytenbr = fread (bufftab, 1, C_BUFFSIZ, fileptr);
    fclose (fileptr);
    if ((bytenbr != strlen (C_LINESTR)) ||
        (memcmp (bufftab, C_LINESTR, bytenbr) != 0)) {
      errorPrint ("main: line printed once before the files are opened is %d times on standard output",
                  (int) (bytenbr / strlen (C_LINESTR)));
      exit       (EXIT_FAILURE);
    }
  }

  exit (EXIT_SUCCESS);
}
