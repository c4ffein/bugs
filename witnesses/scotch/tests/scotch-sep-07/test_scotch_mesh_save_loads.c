/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a mesh without vertex labels, saves it with
**  SCOTCH_meshSave(), and reads the file that was written: it must hold
**  the numbers and the base values of the elements and of the nodes of
**  the mesh then, for every element and every node, its load when the
**  mesh has loads, its degree and its neighbors.
**
**  Usage: test_scotch_mesh_save_loads mesh_file output_mesh_file
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

/* This routine reads one number from the
** file that was saved.
*/

static
SCOTCH_Num
testRead (
FILE * const                fileptr)
{
  long                dataval;

  if (fscanf (fileptr, "%ld", &dataval) != 1) {
    SCOTCH_errorPrint ("testRead: the file saved is too short");
    exit (EXIT_FAILURE);
  }

  return ((SCOTCH_Num) dataval);
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Mesh         meshdat;
  SCOTCH_Num          velmbas;
  SCOTCH_Num          vnodbas;
  SCOTCH_Num          velmnbr;
  SCOTCH_Num          vnodnbr;
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        vendtab;
  SCOTCH_Num *        velotab;                    /* Loads of the elements, if any         */
  SCOTCH_Num *        vnlotab;                    /* Loads of the nodes, if any            */
  SCOTCH_Num *        vlbltab;
  SCOTCH_Num          edgenbr;
  SCOTCH_Num *        edgetab;
  SCOTCH_Num          baseval;
  SCOTCH_Num          flagval;                    /* Flags of the file saved               */
  SCOTCH_Num          typebastab[2];              /* Base values of elements and of nodes  */
  SCOTCH_Num          typenbrtab[2];              /* Numbers of elements and of nodes      */
  SCOTCH_Num *        typelotab[2];               /* Load arrays of elements and of nodes  */
  const char *        typenamtab[2] = { "element", "node" };
  int                 typenum;                    /* Kind of vertices: 0 for elements      */
  FILE *              fileptr;
  int                 i;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s mesh_file output_mesh_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_meshInit (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mesh");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshLoad (&meshdat, fileptr, -1) != 0) {
    SCOTCH_errorPrint ("main: cannot load mesh");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  if (SCOTCH_meshCheck (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: invalid mesh");
    exit (EXIT_FAILURE);
  }

  SCOTCH_meshData (&meshdat, &velmbas, &vnodbas, &velmnbr, &vnodnbr, &verttab, &vendtab,
                   &velotab, &vnlotab, &vlbltab, &edgenbr, &edgetab, NULL);
  if (vlbltab != NULL) {
    SCOTCH_errorPrint ("main: meshes with vertex labels are not handled");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = fopen (argv[2], "w")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open output file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshSave (&meshdat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save mesh");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open output file");
    exit (EXIT_FAILURE);
  }

  if (testRead (fileptr) != 1) {                  /* Version of the format */
    SCOTCH_errorPrint ("main: invalid version number in the file saved");
    exit (EXIT_FAILURE);
  }
  if ((testRead (fileptr) != velmnbr) ||
      (testRead (fileptr) != vnodnbr) ||
      (testRead (fileptr) != edgenbr) ||
      (testRead (fileptr) != velmbas) ||
      (testRead (fileptr) != vnodbas)) {
    SCOTCH_errorPrint ("main: the file saved does not have the sizes or the base values of the mesh");
    exit (EXIT_FAILURE);
  }
  flagval = testRead (fileptr);
  if (flagval != (((velotab != NULL) || (vnlotab != NULL)) ? 1 : 0)) { /* No labels, no edge loads, vertex loads if the mesh has some */
    SCOTCH_errorPrint ("main: the file saved does not have the flags of the mesh");
    exit (EXIT_FAILURE);
  }

  baseval       = (velmbas < vnodbas) ? velmbas : vnodbas;
  typebastab[0] = velmbas;
  typenbrtab[0] = velmnbr;
  typelotab[0]  = velotab;
  typebastab[1] = vnodbas;
  typenbrtab[1] = vnodnbr;
  typelotab[1]  = vnlotab;

  for (i = 0, typenum = (velmbas <= vnodbas) ? 0 : 1; /* For the two kinds of vertices, in the order of their numbers */
       i < 2; i ++, typenum ^= 1) {
    SCOTCH_Num          typenum2;                 /* Number of a vertex among the vertices of its kind */

    for (typenum2 = 0; typenum2 < typenbrtab[typenum]; typenum2 ++) {
      SCOTCH_Num          vertnum;                /* Un-based index of the vertex */
      SCOTCH_Num          edgenum;
      SCOTCH_Num          dataval;

      vertnum = typebastab[typenum] - baseval + typenum2;

      if (flagval != 0) {
        SCOTCH_Num          veloval;

        veloval = (typelotab[typenum] != NULL) ? typelotab[typenum][typenum2] : 1;
        dataval = testRead (fileptr);
        if (dataval != veloval) {
          SCOTCH_errorPrint ("main: %s %ld was saved with load %ld, instead of %ld",
                             typenamtab[typenum], (long) typenum2, (long) dataval, (long) veloval);
          exit (EXIT_FAILURE);
        }
      }

      if (testRead (fileptr) != (vendtab[vertnum] - verttab[vertnum])) {
        SCOTCH_errorPrint ("main: %s %ld was not saved with its degree",
                           typenamtab[typenum], (long) typenum2);
        exit (EXIT_FAILURE);
      }
      for (edgenum = verttab[vertnum]; edgenum < vendtab[vertnum]; edgenum ++) { /* Neighbors are numbered among the vertices of their kind */
        if (testRead (fileptr) != (edgetab[edgenum - baseval] - typebastab[typenum ^ 1] + baseval)) {
          SCOTCH_errorPrint ("main: %s %ld was not saved with its neighbors",
                             typenamtab[typenum], (long) typenum2);
          exit (EXIT_FAILURE);
        }
      }
    }
  }
  fclose (fileptr);

  SCOTCH_meshExit (&meshdat);

  exit (EXIT_SUCCESS);
}
