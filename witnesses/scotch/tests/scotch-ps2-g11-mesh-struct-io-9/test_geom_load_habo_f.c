/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads each of the matrices of a Harwell-Boeing file that
**  holds several, once with the C routine and once with its Fortran
**  interface, called as a Fortran compiler calls it. The "string"
**  argument is the rank of the matrix to read: both must load the same
**  graph, or the same mesh.
**
**  usage: test_geom_load_habo_f graph|mesh file
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define RANKNBR                     2             /* Number of matrices in the file */

/* The Fortran interfaces of SCOTCH_graphGeomLoadHabo() and of
** SCOTCH_meshGeomLoadHabo(): every argument by reference, and the
** length of the character string by value after the last of them.
*/

void                        SCOTCHFGRAPHGEOMLOADHABO (SCOTCH_Graph * const, SCOTCH_Geom * const, const int * const, const int * const, const char * const, int * const, const int);
void                        SCOTCHFMESHGEOMLOADHABO (SCOTCH_Mesh * const, SCOTCH_Geom * const, const int * const, const int * const, const char * const, int * const, const int);

/* This routine loads the matrix of the given rank and
** yields its three sizes: vertices, zero and arcs for a
** graph; elements, nodes and arcs for a mesh.
** It returns:
** - 0   : if the matrix has been loaded.
** - !0  : on error.
*/

static
int
habLoad (
const int                   meshflag,             /* Load a mesh, not a graph         */
const int                   fortflag,             /* Use the Fortran interface        */
const char * const          fileptr,              /* Name of the file                 */
const int                   ranknum,              /* Rank of the matrix in the file   */
SCOTCH_Num * const          sizetab)              /* Sizes of what has been loaded    */
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Mesh         meshdat;
  SCOTCH_Geom         geomdat;
  FILE *              fileptr1;
  FILE *              fileptr2;
  char                ranktab[2];                 /* A Fortran string has no end marker */
  int                 filenum1;
  int                 filenum2;
  int                 o;

  ranktab[0] = '0' + ranknum;                     /* The rank, in a string of length 1 */
  ranktab[1] = '7';                               /* What follows it in memory         */

  if (((fileptr1 = fopen (fileptr, "r")) == NULL) || /* The wrappers want two valid handles */
      ((fileptr2 = fopen (fileptr, "r")) == NULL)) {
    SCOTCH_errorPrint ("habLoad: cannot open file");
    exit (EXIT_FAILURE);
  }
  filenum1 = fileno (fileptr1);
  filenum2 = fileno (fileptr2);

  if ((SCOTCH_graphInit (&grafdat) != 0) ||
      (SCOTCH_meshInit  (&meshdat) != 0) ||
      (SCOTCH_geomInit  (&geomdat) != 0)) {
    SCOTCH_errorPrint ("habLoad: cannot initialize structures");
    exit (EXIT_FAILURE);
  }

  sizetab[0] =
  sizetab[1] =
  sizetab[2] = 0;
  o = -1;
  if (meshflag == 0) {
    if (fortflag == 0) {
      ranktab[1] = '\0';
      o = SCOTCH_graphGeomLoadHabo (&grafdat, &geomdat, fileptr1, fileptr2, ranktab);
    }
    else
      SCOTCHFGRAPHGEOMLOADHABO (&grafdat, &geomdat, &filenum1, &filenum2, ranktab, &o, 1);
    if (o == 0)
      SCOTCH_graphSize (&grafdat, &sizetab[0], &sizetab[2]);
  }
  else {
    if (fortflag == 0) {
      ranktab[1] = '\0';
      o = SCOTCH_meshGeomLoadHabo (&meshdat, &geomdat, fileptr1, fileptr2, ranktab);
    }
    else
      SCOTCHFMESHGEOMLOADHABO (&meshdat, &geomdat, &filenum1, &filenum2, ranktab, &o, 1);
    if (o == 0)
      SCOTCH_meshSize (&meshdat, &sizetab[0], &sizetab[1], &sizetab[2]);
  }

  SCOTCH_geomExit  (&geomdat);
  SCOTCH_meshExit  (&meshdat);
  SCOTCH_graphExit (&grafdat);
  fclose (fileptr2);
  fclose (fileptr1);

  return (o);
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
  SCOTCH_Num          sizetab[RANKNBR][3];        /* What the C routine loads         */
  SCOTCH_Num          forttab[3];                 /* What the Fortran interface loads */
  int                 meshflag;
  int                 ranknum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) || ((strcmp (argv[1], "graph") != 0) && (strcmp (argv[1], "mesh") != 0))) {
    SCOTCH_errorPrint ("usage: %s graph|mesh file", argv[0]);
    exit (EXIT_FAILURE);
  }
  meshflag = (strcmp (argv[1], "mesh") == 0);

  for (ranknum = 0; ranknum < RANKNBR; ranknum ++) { /* What the file holds, from the C routine */
    if (habLoad (meshflag, 0, argv[2], ranknum, sizetab[ranknum]) != 0) {
      SCOTCH_errorPrint ("main: cannot load the %s of rank %d with the C routine", argv[1], ranknum);
      exit (EXIT_FAILURE);
    }
  }
  if (memcmp (sizetab[0], sizetab[1], sizeof (sizetab[0])) == 0) {
    SCOTCH_errorPrint ("main: the two matrices of the file must differ in size");
    exit (EXIT_FAILURE);
  }

  for (ranknum = 0; ranknum < RANKNBR; ranknum ++) { /* The same through the Fortran interface */
    o = habLoad (meshflag, 1, argv[2], ranknum, forttab);
    if (o != 0) {
      SCOTCH_errorPrint ("main: the Fortran interface cannot load the %s of rank %d (%d)", argv[1], ranknum, o);
      exit (EXIT_FAILURE);
    }
    if (memcmp (forttab, sizetab[ranknum], sizeof (forttab)) != 0) {
      SCOTCH_errorPrint ("main: Fortran interface, %s of rank \"%d\": loaded sizes (%ld,%ld,%ld)%s, not (%ld,%ld,%ld)",
                         argv[1], ranknum,
                         (long) forttab[0], (long) forttab[1], (long) forttab[2],
                         (memcmp (forttab, sizetab[0], sizeof (forttab)) == 0) ? ", those of rank 0" : "",
                         (long) sizetab[ranknum][0], (long) sizetab[ranknum][1], (long) sizetab[ranknum][2]);
      exit (EXIT_FAILURE);
    }
  }

  exit (EXIT_SUCCESS);
}
