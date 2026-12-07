/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders meshes built in memory with SCOTCH_meshBuild(),
**  which, unlike meshes loaded from files, have separate load arrays
**  for elements and nodes and may have their nodes numbered before
**  their elements.
**
**  Usage: test_scotch_mesh_order_built mesh size baseval loads check [strategy]
**    mesh  : quad      : size x size quadrangle elements, elements
**                        numbered first
**            quadnode  : the same, nodes numbered first
**            quaddup   : the same, nodes numbered first and every node
**                        present twice (the mesh can be compressed)
**            tria      : size triangles without a common node,
**                        elements numbered first
**    loads : none, elem, node or both. Element loads are all 1: they
**            must not change anything. The element load array sits
**            between two arrays of other values, so that element
**            loads read at wrong indices show. Under AddressSanitizer
**            these two arrays cannot be read at all. Node loads are
**            from 1 to 5.
**    check : order : the mesh is ordered, the ordering is valid
**            same  : and it is the same ordering as that of the same
**                    mesh without element loads
**            alloc : with the allocation-failure shim, every memory
**                    allocation of the ordering fails in turn: the
**                    ordering then fails or is valid. Memory errors
**                    and leaks are for the sanitizers to catch.
**    strategy : the mesh ordering strategy; the default one if absent
**
**  Orderings are computed by one thread, for them to be reproducible.
*/

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"
#include "../_common/fishim.h"

#ifdef __SANITIZE_ADDRESS__
#include <sanitizer/asan_interface.h>
#else /* __SANITIZE_ADDRESS__ */
#define ASAN_POISON_MEMORY_REGION(a,s)
#define ASAN_UNPOISON_MEMORY_REGION(a,s)
#endif /* __SANITIZE_ADDRESS__ */

/*
**  The type and structure definitions.
*/

typedef struct TestMesh_ {
  SCOTCH_Mesh               meshdat;              /*+ Mesh                               +*/
  SCOTCH_Num                baseval;
  SCOTCH_Num                velmnbr;
  SCOTCH_Num                vnodnbr;
  SCOTCH_Num *              verttab;              /*+ Vertex array, elements and nodes   +*/
  SCOTCH_Num *              edgetab;
  SCOTCH_Num *              vnlotab;              /*+ Node load array                    +*/
  SCOTCH_Num *              guartab;              /*+ Element load array and its guards  +*/
  SCOTCH_Num                guarnbr;              /*+ Size of each of the two guards     +*/
} TestMesh;

/******************************/
/*                            */
/* The mesh handling routines. */
/*                            */
/******************************/

/* This routine yields the nodes of an
** element, numbered from 0.
** It returns:
** - void  : in all cases.
*/

static
void
testMeshElem (
const int                   typeval,              /*+ 0: quad; 1: quad, nodes twice; 2: triangle +*/
const SCOTCH_Num            sizeval,
const SCOTCH_Num            velmnum,              /*+ Element number, from 0                     +*/
SCOTCH_Num * const          vnodtab)              /*+ Nodes of element                           +*/
{
  SCOTCH_Num          vnodnum;
  int                 i;

  if (typeval == 2) {
    for (i = 0; i < 3; i ++)
      vnodtab[i] = 3 * velmnum + i;
    return;
  }

  vnodnum = velmnum + (velmnum / sizeval);        /* Number of lower-left node of element */
  vnodtab[0] = vnodnum;
  vnodtab[1] = vnodnum + 1;
  vnodtab[2] = vnodnum + sizeval + 1;
  vnodtab[3] = vnodnum + sizeval + 2;
  if (typeval == 1) {
    for (i = 3; i >= 0; i --) {
      vnodtab[2 * i + 1] = 2 * vnodtab[i] + 1;
      vnodtab[2 * i]     = 2 * vnodtab[i];
    }
  }
}

/* This routine builds a mesh.
** It exits on error.
*/

static
void
testMeshBuild (
TestMesh * const            meshptr,
const char * const          typeptr,              /*+ Type of mesh                +*/
const SCOTCH_Num            sizeval,
const SCOTCH_Num            baseval,
const int                   flagval)              /*+ 1: element loads; 2: node loads +*/
{
  SCOTCH_Num          vnodtab[8];                 /* Nodes of an element                 */
  SCOTCH_Num          degrval;                    /* Number of nodes per element         */
  SCOTCH_Num          velmbas;                    /* Un-based number of first element    */
  SCOTCH_Num          vnodbas;                    /* Un-based number of first node       */
  SCOTCH_Num          velmnbr;
  SCOTCH_Num          vnodnbr;
  SCOTCH_Num          velmnum;
  SCOTCH_Num          vnodnum;
  SCOTCH_Num          edgenbr;
  SCOTCH_Num          edgenum;
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        edgetab;
  SCOTCH_Num *        enodtab;                    /* Current indices in node edge sub-arrays */
  SCOTCH_Num *        velotab;
  int                 typeval;
  int                 i;

  if (strcmp (typeptr, "tria") == 0) {
    typeval = 2;
    degrval = 3;
    velmnbr = sizeval;
    vnodnbr = 3 * sizeval;
  }
  else if ((strcmp (typeptr, "quad") == 0) || (strcmp (typeptr, "quadnode") == 0) || (strcmp (typeptr, "quaddup") == 0)) {
    typeval = (strcmp (typeptr, "quaddup") == 0) ? 1 : 0;
    degrval = 4 * (typeval + 1);
    velmnbr = sizeval * sizeval;
    vnodnbr = (sizeval + 1) * (sizeval + 1) * (typeval + 1);
  }
  else {
    SCOTCH_errorPrint ("testMeshBuild: invalid mesh type");
    exit (EXIT_FAILURE);
  }
  if ((strcmp (typeptr, "quadnode") == 0) || (strcmp (typeptr, "quaddup") == 0)) { /* If nodes numbered first */
    vnodbas = 0;
    velmbas = vnodnbr;
  }
  else {
    velmbas = 0;
    vnodbas = velmnbr;
  }
  edgenbr = 2 * degrval * velmnbr;

  meshptr->baseval = baseval;
  meshptr->velmnbr = velmnbr;
  meshptr->vnodnbr = vnodnbr;
  meshptr->guarnbr = velmnbr + vnodnbr + 64;      /* More than any vertex number */
  if (((meshptr->verttab = malloc ((velmnbr + vnodnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((meshptr->edgetab = malloc (edgenbr * sizeof (SCOTCH_Num)))                 == NULL) ||
      ((meshptr->vnlotab = malloc (vnodnbr * sizeof (SCOTCH_Num)))                 == NULL) ||
      ((meshptr->guartab = malloc ((2 * meshptr->guarnbr + velmnbr) * sizeof (SCOTCH_Num))) == NULL) ||
      ((enodtab          = malloc (vnodnbr * sizeof (SCOTCH_Num)))                 == NULL)) {
    SCOTCH_errorPrint ("testMeshBuild: out of memory");
    exit (EXIT_FAILURE);
  }
  verttab = meshptr->verttab;
  edgetab = meshptr->edgetab;

  memset (enodtab, 0, vnodnbr * sizeof (SCOTCH_Num)); /* Compute node degrees */
  for (velmnum = 0; velmnum < velmnbr; velmnum ++) {
    testMeshElem (typeval, sizeval, velmnum, vnodtab);
    for (i = 0; i < degrval; i ++)
      enodtab[vnodtab[i]] ++;
  }

  edgenum = baseval;                              /* Set edge sub-arrays in order of vertex numbers */
  if (vnodbas == 0) {
    for (vnodnum = 0; vnodnum < vnodnbr; vnodnum ++) {
      verttab[vnodnum] = edgenum;
      edgenum += enodtab[vnodnum];
      enodtab[vnodnum] = verttab[vnodnum];        /* Node sub-arrays will be filled from their start */
    }
  }
  for (velmnum = 0; velmnum < velmnbr; velmnum ++, edgenum += degrval)
    verttab[velmbas + velmnum] = edgenum;
  if (vnodbas != 0) {
    for (vnodnum = 0; vnodnum < vnodnbr; vnodnum ++) {
      verttab[vnodbas + vnodnum] = edgenum;
      edgenum += enodtab[vnodnum];
      enodtab[vnodnum] = verttab[vnodbas + vnodnum];
    }
  }
  verttab[velmnbr + vnodnbr] = edgenum;           /* Set end of compact vertex array */

  for (velmnum = 0; velmnum < velmnbr; velmnum ++) { /* Fill edge array */
    testMeshElem (typeval, sizeval, velmnum, vnodtab);
    for (i = 0; i < degrval; i ++) {
      edgetab[verttab[velmbas + velmnum] - baseval + i] = vnodtab[i] + vnodbas + baseval;
      edgetab[enodtab[vnodtab[i]] ++ - baseval]         = velmnum + velmbas + baseval;
    }
  }
  free (enodtab);

  for (vnodnum = 0; vnodnum < vnodnbr; vnodnum ++)
    meshptr->vnlotab[vnodnum] = 1 + (vnodnum % 5);

  velotab = meshptr->guartab + meshptr->guarnbr;  /* Element load array is between its guards */
  for (velmnum = 0; velmnum < meshptr->guarnbr; velmnum ++) {
    meshptr->guartab[velmnum] =
    velotab[velmnbr + velmnum] = 2 + (velmnum % 7); /* Guards do not hold unit loads */
  }
  for (velmnum = 0; velmnum < velmnbr; velmnum ++)
    velotab[velmnum] = 1;
  ASAN_POISON_MEMORY_REGION (meshptr->guartab,  meshptr->guarnbr * sizeof (SCOTCH_Num));
  ASAN_POISON_MEMORY_REGION (velotab + velmnbr, meshptr->guarnbr * sizeof (SCOTCH_Num));

  if (SCOTCH_meshInit (&meshptr->meshdat) != 0) {
    SCOTCH_errorPrint ("testMeshBuild: cannot initialize mesh");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshBuild (&meshptr->meshdat, velmbas + baseval, vnodbas + baseval, velmnbr, vnodnbr, verttab, verttab + 1,
                        ((flagval & 1) != 0) ? velotab : NULL, ((flagval & 2) != 0) ? meshptr->vnlotab : NULL, NULL,
                        edgenbr, edgetab) != 0) {
    SCOTCH_errorPrint ("testMeshBuild: cannot build mesh");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshCheck (&meshptr->meshdat) != 0) {
    SCOTCH_errorPrint ("testMeshBuild: invalid mesh");
    exit (EXIT_FAILURE);
  }
}

/* This routine frees a mesh.
** It returns:
** - void  : in all cases.
*/

static
void
testMeshExit (
TestMesh * const            meshptr)
{
  SCOTCH_meshExit (&meshptr->meshdat);

  ASAN_UNPOISON_MEMORY_REGION (meshptr->guartab, (2 * meshptr->guarnbr + meshptr->velmnbr) * sizeof (SCOTCH_Num));
  free (meshptr->guartab);
  free (meshptr->vnlotab);
  free (meshptr->edgetab);
  free (meshptr->verttab);
}

/* This routine orders the given mesh with one
** thread and checks the ordering. When failval
** is not negative, the allocation of that
** number is made to fail.
** It returns:
** - 0  : if the ordering has been computed and is valid.
** - 1  : if the ordering could not be computed.
** - 2  : if no allocation was made to fail.
** It exits when the ordering is not valid.
*/

static
int
testMeshOrder (
TestMesh * const            meshptr,
SCOTCH_Strat * const        straptr,
const long                  failval,
SCOTCH_Num * const          peritab)              /*+ Inverse permutation, of size vnodnbr +*/
{
  SCOTCH_Context      contdat;
  SCOTCH_Mesh         cmshdat;                    /* Mesh bound to context */
  SCOTCH_Ordering     ordedat;
  SCOTCH_Num *        permtab;
  SCOTCH_Num          vnodnum;
  int                 o;

  const SCOTCH_Num    baseval = meshptr->baseval;
  const SCOTCH_Num    vnodnbr = meshptr->vnodnbr;

  if ((permtab = malloc (vnodnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("testMeshOrder: out of memory");
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_contextInit        (&contdat)          != 0) || /* Context is set before allocations fail */
      (SCOTCH_contextThreadSpawn (&contdat, 1, NULL) != 0) ||
      (SCOTCH_meshInit           (&cmshdat)          != 0) ||
      (SCOTCH_contextBindMesh    (&contdat, &meshptr->meshdat, &cmshdat) != 0)) {
    SCOTCH_errorPrint ("testMeshOrder: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  SCOTCH_contextRandomReset (&contdat);

  if (SCOTCH_meshOrderInit (&cmshdat, &ordedat, permtab, peritab, NULL, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("testMeshOrder: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }

  if (failval >= 0)
    fiArm (failval);
  o = SCOTCH_meshOrderCompute (&cmshdat, &ordedat, straptr);
  if ((failval >= 0) && (fiDisarm () == 0)) {     /* If no allocation left to fail */
    if (o != 0) {
      SCOTCH_errorPrint ("testMeshOrder: cannot order mesh");
      exit (EXIT_FAILURE);
    }
    o = 2;
  }

  if (o != 1) {
    if (SCOTCH_meshOrderCheck (&cmshdat, &ordedat) != 0) {
      SCOTCH_errorPrint ("testMeshOrder: invalid ordering");
      exit (EXIT_FAILURE);
    }
    for (vnodnum = 0; vnodnum < vnodnbr; vnodnum ++) { /* Permutations must be inverse of each other */
      SCOTCH_Num          permval;

      permval = permtab[vnodnum];
      if ((permval < baseval) || (permval >= (vnodnbr + baseval)) ||
          (peritab[permval - baseval] != (vnodnum + baseval))) {
        SCOTCH_errorPrint ("testMeshOrder: invalid permutation");
        exit (EXIT_FAILURE);
      }
    }
  }

  SCOTCH_meshOrderExit (&cmshdat, &ordedat);
  SCOTCH_meshExit      (&cmshdat);
  SCOTCH_contextExit   (&contdat);
  free (permtab);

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
  TestMesh            meshdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          sizeval;
  SCOTCH_Num          baseval;
  SCOTCH_Num *        peritab;
  int                 flagval;                    /* 1: element loads; 2: node loads */

  SCOTCH_errorProg (argv[0]);

  if ((argc < 6) || (argc > 7)) {
    SCOTCH_errorPrint ("usage: %s quad|quadnode|quaddup|tria size baseval none|elem|node|both order|same|alloc [strategy]", argv[0]);
    exit (EXIT_FAILURE);
  }
  sizeval = (SCOTCH_Num) atoi (argv[2]);
  baseval = (SCOTCH_Num) atoi (argv[3]);
  flagval = (strcmp (argv[4], "none") == 0) ? 0 : (strcmp (argv[4], "elem") == 0) ? 1 :
            (strcmp (argv[4], "node") == 0) ? 2 : (strcmp (argv[4], "both") == 0) ? 3 : -1;
  if ((sizeval < 1) || (flagval < 0)) {
    SCOTCH_errorPrint ("main: invalid arguments");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (argc == 7) {
    if (SCOTCH_stratMeshOrder (&stradat, argv[6]) != 0) {
      SCOTCH_errorPrint ("main: invalid ordering strategy");
      exit (EXIT_FAILURE);
    }
  }
  else {
    if (SCOTCH_stratMeshOrderBuild (&stradat, SCOTCH_STRATQUALITY, 0.1) != 0) { /* Build default strategy before allocations fail */
      SCOTCH_errorPrint ("main: cannot build ordering strategy");
      exit (EXIT_FAILURE);
    }
  }

  testMeshBuild (&meshdat, argv[1], sizeval, baseval, flagval);

  if ((peritab = malloc (2 * meshdat.vnodnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if (strcmp (argv[5], "alloc") == 0) {
    long                failnum;

    if (fiLoaded () == 0) {
      SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
      exit (77);
    }
    for (failnum = 0; testMeshOrder (&meshdat, &stradat, failnum, peritab) != 2; failnum ++) ;
    if (failnum < 3) {
      SCOTCH_errorPrint ("main: only %ld allocations were made to fail", failnum);
      exit (EXIT_FAILURE);
    }
  }
  else if (testMeshOrder (&meshdat, &stradat, -1, peritab) != 0) {
    SCOTCH_errorPrint ("main: cannot order mesh");
    exit (EXIT_FAILURE);
  }

  if (strcmp (argv[5], "same") == 0) {
    TestMesh            meshtmp;                  /* Same mesh without element loads */

    testMeshBuild (&meshtmp, argv[1], sizeval, baseval, flagval & ~1);
    if (testMeshOrder (&meshtmp, &stradat, -1, peritab + meshdat.vnodnbr) != 0) {
      SCOTCH_errorPrint ("main: cannot order mesh without element loads");
      exit (EXIT_FAILURE);
    }
    testMeshExit (&meshtmp);

    if (memcmp (peritab, peritab + meshdat.vnodnbr, meshdat.vnodnbr * sizeof (SCOTCH_Num)) != 0) {
      SCOTCH_errorPrint ("main: an array of element loads all equal to 1 changes the ordering");
      exit (EXIT_FAILURE);
    }
  }
  else if ((strcmp (argv[5], "order") != 0) && (strcmp (argv[5], "alloc") != 0)) {
    SCOTCH_errorPrint ("main: invalid check");
    exit (EXIT_FAILURE);
  }

  free (peritab);
  testMeshExit    (&meshdat);
  SCOTCH_stratExit (&stradat);

  exit (EXIT_SUCCESS);
}
