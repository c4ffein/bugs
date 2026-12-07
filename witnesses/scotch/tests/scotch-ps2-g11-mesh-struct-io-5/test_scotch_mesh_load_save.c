/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a mesh file with SCOTCH_meshLoad(), saves the mesh
**  with SCOTCH_meshSave(), and checks that what is written is what was
**  read, line for line. The file must be laid out as SCOTCH_meshSave()
**  writes: one vertex per line, fields separated by tabulations.
**
**  usage: test_scotch_mesh_load_save mesh_file
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define LINESIZ                     1024

/* This routine removes the end of line. */

static
void
lineChop (
char * const                lineptr)
{
  lineptr[strcspn (lineptr, "\r\n")] = '\0';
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
  SCOTCH_Mesh         meshdat;
  FILE *              fileptr;                    /* The file as it is    */
  FILE *              savefileptr;                /* The mesh, saved back */
  char                linetab[LINESIZ];
  char                savelinetab[LINESIZ];
  int                 linenum;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s mesh_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_meshInit (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mesh");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (1)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshLoad (&meshdat, fileptr, -1) != 0) {
    SCOTCH_errorPrint ("main: cannot load mesh");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshCheck (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: invalid mesh");
    exit (EXIT_FAILURE);
  }

  if ((savefileptr = fopen ("saved.msh", "w+")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (2)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshSave (&meshdat, savefileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save mesh");
    exit (EXIT_FAILURE);
  }

  rewind (fileptr);
  rewind (savefileptr);
  for (linenum = 1; fgets (linetab, LINESIZ, fileptr) != NULL; linenum ++) {
    if (fgets (savelinetab, LINESIZ, savefileptr) == NULL) {
      SCOTCH_errorPrint ("main: the saved mesh ends before line %d of the file", linenum);
      exit (EXIT_FAILURE);
    }
    lineChop (linetab);
    lineChop (savelinetab);
    if (strcmp (linetab, savelinetab) != 0) {
      SCOTCH_errorPrint ("main: line %d of the file, \"%s\", is saved back as \"%s\"", linenum, linetab, savelinetab);
      exit (EXIT_FAILURE);
    }
  }
  if (fgets (savelinetab, LINESIZ, savefileptr) != NULL) {
    SCOTCH_errorPrint ("main: the saved mesh has more lines than the %d of the file", linenum - 1);
    exit (EXIT_FAILURE);
  }
  fclose (savefileptr);
  fclose (fileptr);

  SCOTCH_meshExit (&meshdat);

  exit (EXIT_SUCCESS);
}
