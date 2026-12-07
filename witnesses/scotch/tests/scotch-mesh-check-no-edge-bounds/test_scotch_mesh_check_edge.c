/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a small mesh with SCOTCH_meshBuild(): two
**  triangles (elements 0 and 1) that share an edge, on four nodes
**  (vertices 2 to 5), twelve arcs in a compact edge array.
**
**    valid : the mesh as it is; SCOTCH_meshCheck() must accept it
**    vend  : the last index of the vertex array is 14 instead of 12:
**            the last node ends two cells past the edge array
**    more  : the number of arcs is given as 999 instead of 12
**    less  : the number of arcs is given as 10 instead of 12
**
**  The mesh of the last three is not consistent: SCOTCH_meshBuild()
**  or SCOTCH_meshCheck() must report it, and must not read the edge
**  array past its end to do so.
**
**  Usage: test_scotch_mesh_check_edge valid|vend|more|less
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define VELMNBR                     2
#define VNODNBR                     4
#define EDGENBR                     12

static const SCOTCH_Num     verttab[VELMNBR + VNODNBR + 1] = { 0, 3, 6, 7, 9, 11, 12 };
static const SCOTCH_Num     edgetab[EDGENBR] = { 2, 3, 4,    /* Element 0 */
                                                 3, 4, 5,    /* Element 1 */
                                                 0,          /* Node 2    */
                                                 0, 1,       /* Node 3    */
                                                 0, 1,       /* Node 4    */
                                                 1 };        /* Node 5    */

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Mesh         meshdat;
  SCOTCH_Num *        verttax;                    /* Arrays are allocated, for a memory checker to see what is read past them */
  SCOTCH_Num *        edgetax;
  SCOTCH_Num          edgenbr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s valid|vend|more|less", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (((verttax = malloc (sizeof (verttab))) == NULL) ||
      ((edgetax = malloc (sizeof (edgetab))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  memcpy (verttax, verttab, sizeof (verttab));
  memcpy (edgetax, edgetab, sizeof (edgetab));
  edgenbr = EDGENBR;

  if (strcmp (argv[1], "vend") == 0)
    verttax[VELMNBR + VNODNBR] = EDGENBR + 2;
  else if (strcmp (argv[1], "more") == 0)
    edgenbr = 999;
  else if (strcmp (argv[1], "less") == 0)
    edgenbr = EDGENBR - 2;
  else if (strcmp (argv[1], "valid") != 0) {
    SCOTCH_errorPrint ("main: invalid test name");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_meshInit (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mesh");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_meshBuild (&meshdat, 0, VELMNBR, VELMNBR, VNODNBR, verttax, NULL, NULL, NULL, NULL, edgenbr, edgetax);
  if (o == 0)
    o = SCOTCH_meshCheck (&meshdat);

  if (strcmp (argv[1], "valid") == 0) {
    if (o != 0) {
      SCOTCH_errorPrint ("main: valid mesh not accepted");
      exit (EXIT_FAILURE);
    }
  }
  else if (o == 0) {
    SCOTCH_errorPrint ("main: mesh of %d arcs, said to have %ld, the vertex array of which ends at %ld, accepted by SCOTCH_meshBuild() and SCOTCH_meshCheck()",
                       EDGENBR, (long) edgenbr, (long) verttax[VELMNBR + VNODNBR]);
    exit (EXIT_FAILURE);
  }

  SCOTCH_meshExit (&meshdat);
  free (edgetax);
  free (verttax);

  exit (EXIT_SUCCESS);
}
