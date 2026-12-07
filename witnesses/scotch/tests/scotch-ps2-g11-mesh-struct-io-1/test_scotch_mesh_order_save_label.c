/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a small mesh with vertex labels, elements first,
**  orders its nodes, and saves the ordering with SCOTCH_meshOrderSave(),
**  SCOTCH_meshOrderSaveMap() or SCOTCH_meshOrderSaveTree(). An ordering
**  of a mesh is an ordering of its nodes: the vertices that the saved
**  file names must be the nodes, by their labels.
**
**  usage: test_scotch_mesh_order_save_label save|save_map|save_tree
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define VELMNBR                     2
#define VNODNBR                     4
#define EDGENBR                     12

/* Two triangles that share an edge: elements 0 and 1,
** nodes 2 to 5. The labels of the elements and those of
** the nodes are in ranges that cannot be mistaken.
*/

static SCOTCH_Num           verttab[VELMNBR + VNODNBR + 1] = { 0, 3, 6, 7, 9, 11, 12 };
static SCOTCH_Num           edgetab[EDGENBR]               = { 2, 3, 4,  3, 4, 5,  0,  0, 1,  0, 1,  1 };
static SCOTCH_Num           vlbltab[VELMNBR + VNODNBR]     = { 100, 101,  200, 201, 202, 203 };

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
  SCOTCH_Mesh             meshdat;
  SCOTCH_Ordering         ordedat;
  SCOTCH_Strat            stradat;
  const SCOTCH_Num *      vnlbtab;                /* Labels of the nodes               */
  int                     flagtab[VNODNBR];       /* Nodes seen in the second column   */
  FILE *                  fileptr;
  long                    vnodnbr;
  int                     vnodnum;
  int                     o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 2) ||
      ((strcmp (argv[1], "save") != 0) && (strcmp (argv[1], "save_map") != 0) && (strcmp (argv[1], "save_tree") != 0))) {
    SCOTCH_errorPrint ("usage: %s save|save_map|save_tree", argv[0]);
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_meshInit  (&meshdat) != 0) ||
      (SCOTCH_stratInit (&stradat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize structures");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshBuild (&meshdat, 0, VELMNBR, VELMNBR, VNODNBR, verttab, NULL, NULL, NULL, vlbltab, EDGENBR, edgetab) != 0) {
    SCOTCH_errorPrint ("main: cannot build mesh");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshCheck (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: invalid mesh");
    exit (EXIT_FAILURE);
  }
  vnlbtab = vlbltab + VELMNBR;

  if (SCOTCH_meshOrderInit (&meshdat, &ordedat, NULL, NULL, NULL, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshOrderCompute (&meshdat, &ordedat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot order mesh");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = fopen ("ordering.txt", "w+")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (strcmp (argv[1], "save") == 0)
    o = SCOTCH_meshOrderSave (&meshdat, &ordedat, fileptr);
  else if (strcmp (argv[1], "save_map") == 0)
    o = SCOTCH_meshOrderSaveMap (&meshdat, &ordedat, fileptr);
  else
    o = SCOTCH_meshOrderSaveTree (&meshdat, &ordedat, fileptr);
  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot save ordering");
    exit (EXIT_FAILURE);
  }

  rewind (fileptr);
  if ((fscanf (fileptr, "%ld", &vnodnbr) != 1) ||
      (vnodnbr != VNODNBR)) {
    SCOTCH_errorPrint ("main: invalid ordering size");
    exit (EXIT_FAILURE);
  }
  memset (flagtab, 0, sizeof (flagtab));
  for (vnodnum = 0; vnodnum < VNODNBR; vnodnum ++) {
    long                vlblval;                  /* The vertex that the line is about */
    long                dataval;                  /* What the line says of it          */

    if (fscanf (fileptr, "%ld%ld", &vlblval, &dataval) != 2) {
      SCOTCH_errorPrint ("main: cannot read ordering");
      exit (EXIT_FAILURE);
    }
    if (vlblval != (long) vnlbtab[vnodnum]) {
      SCOTCH_errorPrint ("main: line %d of the saved ordering names vertex %ld, not node %ld (elements are labeled %ld and %ld)",
                         vnodnum + 1, vlblval, (long) vnlbtab[vnodnum], (long) vlbltab[0], (long) vlbltab[1]);
      exit (EXIT_FAILURE);
    }
    if (strcmp (argv[1], "save") == 0) {          /* The permutation names nodes, each of them once */
      int                 vnodtmp;

      for (vnodtmp = 0; vnodtmp < VNODNBR; vnodtmp ++) {
        if (dataval == (long) vnlbtab[vnodtmp])
          break;
      }
      if ((vnodtmp >= VNODNBR) || (flagtab[vnodtmp] != 0)) {
        SCOTCH_errorPrint ("main: line %d of the saved ordering maps node %ld to vertex %ld, which is not a node or was already used",
                           vnodnum + 1, vlblval, dataval);
        exit (EXIT_FAILURE);
      }
      flagtab[vnodtmp] = 1;
    }
  }
  fclose (fileptr);

  SCOTCH_meshOrderExit (&meshdat, &ordedat);
  SCOTCH_stratExit     (&stradat);
  SCOTCH_meshExit      (&meshdat);

  exit (EXIT_SUCCESS);
}
