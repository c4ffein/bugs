/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls a routine of the library that first initializes a
**  structure of its own (a mapping or an ordering that has to allocate
**  the array the caller did not provide, a default strategy, an
**  execution context) and then computes with it. It makes the
**  allocation of that initialization fail, and checks that the routine
**  returns the error code it documents instead of going on with what
**  could not be initialized.
**
**  Usage: test_api_init_alloc routine graph_or_mesh_file
**    routine : map, mapfixed, remap, remapfixed, orderlist, archbuild0,
**              coarsen, coarsenmatch (on a graph file);
**              meshorder, meshorderlist (on a mesh file)
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"
#include "../_common/fishim.h"

#define ARCHSIZ                     4

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Graph        coargrafdat;
  SCOTCH_Mesh         meshdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          baseval;
  SCOTCH_Num          coarvertnbr;
  SCOTCH_Num *        parotab;
  SCOTCH_Num *        permtab;
  SCOTCH_Num *        listtab;
  SCOTCH_Num *        multtab;
  FILE *              fileptr;
  void * volatile     shimptr;
  long                failnum;                    /* Rank of the allocation that fails, after the routine is called */
  int                 meshval;
  int                 errval;                     /* Value the routine must return                                  */
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s routine graph_or_mesh_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  meshval = (strncmp (argv[1], "mesh", 4) == 0);

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }
  shimptr = malloc (1);                           /* The shim starts counting at the first reallocation of the process: make it */
  shimptr = realloc (shimptr, 2);
  free (shimptr);

  if ((SCOTCH_graphInit (&grafdat)     != 0) ||
      (SCOTCH_graphInit (&coargrafdat) != 0) ||
      (SCOTCH_meshInit  (&meshdat)     != 0) ||
      (SCOTCH_archInit  (&archdat)     != 0) ||
      (SCOTCH_stratInit (&stradat)     != 0)) {   /* Empty strategy: the routine builds its default one */
    SCOTCH_errorPrint ("main: cannot initialize structures");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (meshval != 0) {
    if (SCOTCH_meshLoad (&meshdat, fileptr, -1) != 0) {
      SCOTCH_errorPrint ("main: cannot load mesh");
      exit (EXIT_FAILURE);
    }
    SCOTCH_meshSize (&meshdat, NULL, &vertnbr, NULL);
    SCOTCH_meshData (&meshdat, NULL, &baseval, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
  }
  else {
    if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
      SCOTCH_errorPrint ("main: cannot load graph");
      exit (EXIT_FAILURE);
    }
    SCOTCH_graphSize (&grafdat, &vertnbr, NULL);
    SCOTCH_graphData (&grafdat, &baseval, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
  }
  fclose (fileptr);

  if (SCOTCH_archCmplt (&archdat, ARCHSIZ) != 0) {
    SCOTCH_errorPrint ("main: cannot create architecture");
    exit (EXIT_FAILURE);
  }

  parotab = malloc (vertnbr * sizeof (SCOTCH_Num));
  permtab = malloc (vertnbr * sizeof (SCOTCH_Num));
  listtab = malloc (vertnbr * sizeof (SCOTCH_Num));
  multtab = malloc (vertnbr * sizeof (SCOTCH_Num) * 2);
  if ((parotab == NULL) || (permtab == NULL) || (listtab == NULL) || (multtab == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    parotab[vertnum] = vertnum % ARCHSIZ;         /* Old mapping, for remapping          */
    listtab[vertnum] = vertnum + baseval;         /* All vertices, for the list routines */
  }
  coarvertnbr = 1;

  failnum = 0;                                    /* The first thing the routine allocates is what it initializes */
  errval  = 1;
  if ((strcmp (argv[1], "coarsen") == 0) || (strcmp (argv[1], "coarsenmatch") == 0)) {
    failnum = 1;                                  /* The execution context is allocated after its table of values     */
    errval  = 2;                                  /* 1 means that the graph could not be coarsened: it is not an error */
  }

  fiArm (failnum);
  if (strcmp (argv[1], "map") == 0)               /* No part array given: the mapping allocates its own */
    o = SCOTCH_graphMap (&grafdat, &archdat, &stradat, NULL);
  else if (strcmp (argv[1], "mapfixed") == 0)
    o = SCOTCH_graphMapFixed (&grafdat, &archdat, &stradat, NULL);
  else if (strcmp (argv[1], "remap") == 0)
    o = SCOTCH_graphRemap (&grafdat, &archdat, parotab, 0.2, NULL, &stradat, NULL);
  else if (strcmp (argv[1], "remapfixed") == 0)
    o = SCOTCH_graphRemapFixed (&grafdat, &archdat, parotab, 0.2, NULL, &stradat, NULL);
  else if (strcmp (argv[1], "orderlist") == 0)    /* No inverse permutation given: the ordering allocates its own */
    o = SCOTCH_graphOrderList (&grafdat, vertnbr, listtab, &stradat, permtab, NULL, NULL, NULL, NULL);
  else if (strcmp (argv[1], "meshorder") == 0)
    o = SCOTCH_meshOrder (&meshdat, &stradat, permtab, NULL, NULL, NULL, NULL);
  else if (strcmp (argv[1], "meshorderlist") == 0)
    o = SCOTCH_meshOrderList (&meshdat, vertnbr, listtab, &stradat, permtab, NULL, NULL, NULL, NULL);
  else if (strcmp (argv[1], "archbuild0") == 0) { /* Empty strategy: the default one is allocated first */
    SCOTCH_archExit (&archdat);
    SCOTCH_archInit (&archdat);
    o = SCOTCH_archBuild0 (&archdat, &grafdat, 0, NULL, &stradat);
  }
  else if (strcmp (argv[1], "coarsen") == 0)
    o = SCOTCH_graphCoarsen (&grafdat, 1, 1.0, SCOTCH_COARSENNONE, &coargrafdat, multtab);
  else if (strcmp (argv[1], "coarsenmatch") == 0)
    o = SCOTCH_graphCoarsenMatch (&grafdat, &coarvertnbr, 1.0, SCOTCH_COARSENNONE, listtab);
  else {
    fiDisarm ();
    SCOTCH_errorPrint ("main: unknown routine \"%s\"", argv[1]);
    exit (EXIT_FAILURE);
  }
  if (fiDisarm () == 0) {
    SCOTCH_errorPrint ("main: no allocation was made to fail");
    exit (EXIT_FAILURE);
  }

  if (o != errval) {
    SCOTCH_errorPrint ("main: routine returned %d after its initialization failed, instead of %d", o, errval);
    exit (EXIT_FAILURE);
  }

  free (multtab);
  free (listtab);
  free (permtab);
  free (parotab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_meshExit  (&meshdat);
  SCOTCH_graphExit (&coargrafdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
