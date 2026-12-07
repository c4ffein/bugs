/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test writes the view of a mapping of a path of eight vertices
**  onto a 8 x 1 mesh with one of SCOTCH_graphMapViewRaw(),
**  SCOTCH_graphRemapView() and SCOTCH_graphRemapViewRaw(), then with
**  the Fortran interface of the same routine, called as a Fortran
**  compiler that appends an underscore to external names does. Like
**  SCOTCH_graphMapView() and its "scotchfgraphmapview", each routine
**  has a Fortran interface, which writes the same text to the file
**  whose descriptor it is given.
**
**  The Fortran names are weak references: the program also links with
**  a library that does not define them, and says which one is missing.
**
**  usage: test_scotch_graph_map_view_f mapviewraw|remapview|remapviewraw
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define VERTNBR                     8
#define TEXTSIZ                     8192

int                         SCOTCH_graphMapViewRaw (const SCOTCH_Graph * const, const SCOTCH_Mapping * const, FILE * const); /* The header may lack it: the business of check.sh */

void                        scotchfgraphmapviewraw_ (const SCOTCH_Graph * const, const SCOTCH_Mapping * const, const int * const, int * const) __attribute__ ((weak));
void                        scotchfgraphremapview_ (const SCOTCH_Graph * const, const SCOTCH_Mapping * const, const SCOTCH_Mapping * const, const double * const, SCOTCH_Num * const, const int * const, int * const) __attribute__ ((weak));
void                        scotchfgraphremapviewraw_ (const SCOTCH_Graph * const, const SCOTCH_Mapping * const, const SCOTCH_Mapping * const, const double * const, SCOTCH_Num * const, const int * const, int * const) __attribute__ ((weak));

/* This routine reads back what was written
** to a file. It returns the number of
** characters read.
*/

static
size_t
fileText (
FILE * const                fileptr,
char * const                texttab)
{
  size_t              textlen;

  fflush (fileptr);
  rewind (fileptr);
  textlen = fread (texttab, 1, TEXTSIZ - 1, fileptr);
  texttab[textlen] = '\0';

  return (textlen);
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
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Mapping      mappdat;                    /* New mapping */
  SCOTCH_Mapping      mapodat;                    /* Old mapping */
  SCOTCH_Num          verttab[VERTNBR + 1];
  SCOTCH_Num          edgetab[VERTNBR * 2];
  SCOTCH_Num          parttab[VERTNBR];
  SCOTCH_Num          parotab[VERTNBR];
  SCOTCH_Num          vmlotab[VERTNBR];           /* Vertex migration costs */
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  double              emraval = 2.0;
  FILE *              filetab[2];                 /* What the C routine writes, what the Fortran routine writes */
  static char         texttab[2][TEXTSIZ];
  const char *        nameptr;
  int                 fileval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s mapviewraw|remapview|remapviewraw", argv[0]);
    exit (EXIT_FAILURE);
  }

  for (vertnum = edgenum = 0; vertnum < VERTNBR; vertnum ++) { /* Build path graph */
    verttab[vertnum] = edgenum;
    if (vertnum > 0)
      edgetab[edgenum ++] = vertnum - 1;
    if (vertnum < (VERTNBR - 1))
      edgetab[edgenum ++] = vertnum + 1;
    parttab[vertnum] = (vertnum < (VERTNBR / 2)) ? 0 : (VERTNBR - 1); /* The two halves on the two ends of the mesh */
    parotab[vertnum] = (VERTNBR - 1) - parttab[vertnum]; /* Formerly on the other end                               */
    vmlotab[vertnum] = vertnum + 1;
  }
  verttab[VERTNBR] = edgenum;

  if ((SCOTCH_graphInit  (&grafdat) != 0) ||
      (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, NULL, NULL, edgenum, edgetab, NULL) != 0)) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_archInit  (&archdat) != 0) ||
      (SCOTCH_archMesh2 (&archdat, VERTNBR, 1) != 0)) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_graphMapInit (&grafdat, &mappdat, &archdat, parttab) != 0) ||
      (SCOTCH_graphMapInit (&grafdat, &mapodat, &archdat, parotab) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize mappings");
    exit (EXIT_FAILURE);
  }

  if (((filetab[0] = tmpfile ()) == NULL) ||
      ((filetab[1] = tmpfile ()) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open temporary files");
    exit (EXIT_FAILURE);
  }
  fileval = fileno (filetab[1]);

  o = 1;                                          /* Not the value of a successful call */
  if (strcmp (argv[1], "mapviewraw") == 0) {
    nameptr = "scotchfgraphmapviewraw";
    if (SCOTCH_graphMapViewRaw (&grafdat, &mappdat, filetab[0]) != 0) {
      SCOTCH_errorPrint ("main: cannot view mapping (1)");
      exit (EXIT_FAILURE);
    }
    if (scotchfgraphmapviewraw_ != NULL)
      scotchfgraphmapviewraw_ (&grafdat, &mappdat, &fileval, &o);
    else
      nameptr = NULL;
  }
  else if (strcmp (argv[1], "remapview") == 0) {
    nameptr = "scotchfgraphremapview";
    if (SCOTCH_graphRemapView (&grafdat, &mappdat, &mapodat, emraval, vmlotab, filetab[0]) != 0) {
      SCOTCH_errorPrint ("main: cannot view mapping (2)");
      exit (EXIT_FAILURE);
    }
    if (scotchfgraphremapview_ != NULL)
      scotchfgraphremapview_ (&grafdat, &mappdat, &mapodat, &emraval, vmlotab, &fileval, &o);
    else
      nameptr = NULL;
  }
  else if (strcmp (argv[1], "remapviewraw") == 0) {
    nameptr = "scotchfgraphremapviewraw";
    if (SCOTCH_graphRemapViewRaw (&grafdat, &mappdat, &mapodat, emraval, vmlotab, filetab[0]) != 0) {
      SCOTCH_errorPrint ("main: cannot view mapping (3)");
      exit (EXIT_FAILURE);
    }
    if (scotchfgraphremapviewraw_ != NULL)
      scotchfgraphremapviewraw_ (&grafdat, &mappdat, &mapodat, &emraval, vmlotab, &fileval, &o);
    else
      nameptr = NULL;
  }
  else {
    SCOTCH_errorPrint ("main: invalid routine name");
    exit (EXIT_FAILURE);
  }

  if (nameptr == NULL) {
    SCOTCH_errorPrint ("main: the library does not define the Fortran routine \"scotchfgraph%s\"", argv[1]);
    exit (EXIT_FAILURE);
  }
  if (o != 0) {
    SCOTCH_errorPrint ("main: \"%s\" returns an error", nameptr);
    exit (EXIT_FAILURE);
  }
  if (fileText (filetab[0], texttab[0]) == 0) {
    SCOTCH_errorPrint ("main: empty mapping view");
    exit (EXIT_FAILURE);
  }
  fileText (filetab[1], texttab[1]);
  if (strcmp (texttab[0], texttab[1]) != 0) {
    SCOTCH_errorPrint ("main: \"%s\" does not write what the C routine writes", nameptr);
    exit (EXIT_FAILURE);
  }

  fclose (filetab[0]);
  fclose (filetab[1]);
  SCOTCH_graphMapExit (&grafdat, &mapodat);
  SCOTCH_graphMapExit (&grafdat, &mappdat);
  SCOTCH_archExit     (&archdat);
  SCOTCH_graphExit    (&grafdat);

  exit (EXIT_SUCCESS);
}
