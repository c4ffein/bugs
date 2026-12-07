/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test copies a file to another one with the file handling routines
**  of the library, which compress or decompress on the fly the files the
**  names of which bear a known extension, as test_common_file_compress.c
**  does.  Once fileBlockClose() has returned, it checks that none of the
**  streams that these routines have opened is left open.  The streams
**  are counted by the preloaded library streamcount.c.
*/

#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE               600
#endif /* _XOPEN_SOURCE */
#ifndef __USE_XOPEN2K
#define __USE_XOPEN2K                             /* For POSIX pthread_barrier_t */
#endif /* __USE_XOPEN2K */

#include "../libscotch/module.h"
#include "../libscotch/common.h"

#include "scotch.h"

#define C_FILENBR                   2             /* Number of files in list */

#define C_BUFFSIZ                   65536

#define C_filepntrinp               fileBlockFile (C_fileTab, 0) /* Input file  */
#define C_filepntrout               fileBlockFile (C_fileTab, 1) /* Output file */

extern int                  streamCountOpen     (void) __attribute__ ((weak));

static File                 C_fileTab[2] = {      /* File array */
                              { FILEMODER },
                              { FILEMODEW } };

int
main (
int                 argc,
char *              argv[])
{
  byte *              bufftab;
  int                 streamnbr;

  errorProg (argv[0]);

  if (argc != 3) {
    errorPrint ("usage: %s infile outfile", argv[0]);
    exit       (EXIT_FAILURE);
  }
  if (streamCountOpen == NULL) {                  /* If stream counting library not preloaded */
    errorPrint ("main: stream counting library not loaded");
    exit       (77);
  }

  if ((bufftab = malloc (C_BUFFSIZ * sizeof (byte))) == NULL) {
    errorPrint ("main: out of memory");
    exit       (EXIT_FAILURE);
  }

  streamnbr = streamCountOpen ();                 /* Streams open before the library opens its own */

  fileBlockInit (C_fileTab, C_FILENBR);           /* Set default stream pointers */
  fileBlockName (C_fileTab, 0) = argv[1];
  fileBlockName (C_fileTab, 1) = argv[2];

  switch (fileBlockOpen (C_fileTab, C_FILENBR)) { /* Open all files */
    case 2 :
      errorPrint ("main: (de)compression method not implemented");
      exit       (77);
    case 1 :
      errorPrint ("main: cannot open files");
      exit       (EXIT_FAILURE);
  }

  while (1) {
    size_t              bytenbr;

    if ((bytenbr = fread (bufftab, 1, C_BUFFSIZ, C_filepntrinp)) == 0) {
      if (ferror (C_filepntrinp)) {
        errorPrint ("main: read error");
        exit       (EXIT_FAILURE);
      }
      break;
    }
    if (fwrite (bufftab, 1, bytenbr, C_filepntrout) != bytenbr) {
      errorPrint ("main: write error");
      exit       (EXIT_FAILURE);
    }
  }

  free (bufftab);

  fileBlockClose (C_fileTab, C_FILENBR);          /* Closes all files and ends the (de)compression tasks */

  streamnbr = streamCountOpen () - streamnbr;
  if (streamnbr != 0) {
    errorPrint ("main: %d stream(s) opened by fileBlockOpen still open after fileBlockClose", streamnbr);
    exit       (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
