/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test changes the base value of a small mesh with meshBase(), or
**  of a small halo mesh with hmeshBase(), from 1 to 0 and back, and
**  checks after each change that every array of the mesh is read at its
**  new indices, holds its new values, and that the mesh is consistent.
**
**  The mesh has two triangles that share an edge: in base 1, elements 1
**  and 2, nodes 3 to 6. The halo mesh is the same mesh, without halo
**  nodes.
**
**  usage: test_mesh_base mesh|mesh_loads|hmesh_alias|hmesh_distinct
**    mesh           : meshBase(), mesh without vertex loads
**    mesh_loads     : meshBase(), mesh with element and node loads
**    hmesh_alias    : hmeshBase(), the end array of the non-halo arcs of
**                     the elements is the vertex end array of the mesh
**    hmesh_distinct : hmeshBase(), it is an array of its own
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/graph.h"
#include "../libscotch/mesh.h"
#include "../libscotch/hmesh.h"

#define BASEVAL                     1             /* Base value of the arrays below */
#define VELMNBR                     2
#define VNODNBR                     4
#define VERTNBR                     (VELMNBR + VNODNBR)
#define EDGENBR                     12
#define GUARDVAL                    (-12345)

static const Gnum           vertorgtab[VERTNBR + 1] = { 1, 4, 7, 8, 10, 12, 13 };
static const Gnum           edgeorgtab[EDGENBR]     = { 3, 4, 5,  4, 5, 6,  1,  1, 2,  1, 2,  2 };

static Gnum                 verttab[VERTNBR + 1];
static Gnum                 edgetab[EDGENBR];
static Gnum                 velotab[VELMNBR]        = { 2, 3 };
static Gnum                 vnlotab[VNODNBR]        = { 1, 2, 3, 4 };
static Gnum                 vehdtab[VELMNBR + 2];   /* With one guard value on each side */

/* This routine checks that the given mesh is the
** test mesh in the given base value.
** It returns:
** - void  : in all cases. It exits on error.
*/

static
void
meshVerify (
const Mesh * const          meshptr,
const Gnum                  baseval,
const int                   loadflag)
{
  Gnum                vertnum;
  Gnum                edgenum;

  if ((meshptr->baseval != baseval)                     ||
      (meshptr->velmbas != baseval)                     ||
      (meshptr->velmnnd != (baseval + VELMNBR))         ||
      (meshptr->vnodbas != (baseval + VELMNBR))         ||
      (meshptr->vnodnnd != (baseval + VERTNBR))) {
    errorPrint ("main: invalid vertex ranges in base %ld", (long) baseval);
    exit (EXIT_FAILURE);
  }
  if (((meshptr->verttax + baseval) != verttab) ||
      (meshptr->vendtax != (meshptr->verttax + 1)) ||
      ((meshptr->edgetax + baseval) != edgetab)) {
    errorPrint ("main: in base %ld, the vertex and edge arrays are not read from their first cell", (long) baseval);
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum <= VERTNBR; vertnum ++) {
    if (verttab[vertnum] != (vertorgtab[vertnum] - BASEVAL + baseval)) {
      errorPrint ("main: in base %ld, the arcs of the vertex of rank %ld start at %ld, not at %ld",
                  (long) baseval, (long) vertnum, (long) verttab[vertnum], (long) (vertorgtab[vertnum] - BASEVAL + baseval));
      exit (EXIT_FAILURE);
    }
  }
  for (edgenum = 0; edgenum < EDGENBR; edgenum ++) {
    if (edgetab[edgenum] != (edgeorgtab[edgenum] - BASEVAL + baseval)) {
      errorPrint ("main: in base %ld, the arc of rank %ld ends at %ld, not at %ld",
                  (long) baseval, (long) edgenum, (long) edgetab[edgenum], (long) (edgeorgtab[edgenum] - BASEVAL + baseval));
      exit (EXIT_FAILURE);
    }
  }
  if (loadflag != 0) {
    if ((meshptr->velotax == NULL) || (meshptr->vnlotax == NULL)) {
      errorPrint ("main: load arrays lost");
      exit (EXIT_FAILURE);
    }
    if ((meshptr->velotax + meshptr->velmbas) != velotab) {
      errorPrint ("main: in base %ld, the load of the first element is read from cell %ld of the element load array, not from cell 0",
                  (long) baseval, (long) ((meshptr->velotax + meshptr->velmbas) - velotab));
      exit (EXIT_FAILURE);
    }
    if ((meshptr->vnlotax + meshptr->vnodbas) != vnlotab) {
      errorPrint ("main: in base %ld, the load of the first node is read from cell %ld of the node load array, not from cell 0",
                  (long) baseval, (long) ((meshptr->vnlotax + meshptr->vnodbas) - vnlotab));
      exit (EXIT_FAILURE);
    }
  }
  if (meshCheck (meshptr) != 0) {
    errorPrint ("main: mesh is not consistent in base %ld", (long) baseval);
    exit (EXIT_FAILURE);
  }
}

/* This routine checks that the given halo mesh is
** the test halo mesh in the given base value.
** It returns:
** - void  : in all cases. It exits on error.
*/

static
void
hmeshVerify (
const Hmesh * const         hmshptr,
const Gnum                  baseval,
const int                   aliaflag)
{
  Gnum                velmnum;

  if (aliaflag == 0) {                            /* Before the mesh, which may hold what a stray write damaged */
    if ((vehdtab[0] != GUARDVAL) || (vehdtab[VELMNBR + 1] != GUARDVAL)) {
      errorPrint ("main: in base %ld, hmeshBase() wrote %s the end array of the non-halo arcs of the elements",
                  (long) baseval, (vehdtab[0] != GUARDVAL) ? "before" : "after");
      exit (EXIT_FAILURE);
    }
    if ((hmshptr->vehdtax + hmshptr->m.velmbas) != (vehdtab + 1)) {
      errorPrint ("main: in base %ld, the end of the non-halo arcs of the first element is read from cell %ld of its array, not from cell 0",
                  (long) baseval, (long) ((hmshptr->vehdtax + hmshptr->m.velmbas) - (vehdtab + 1)));
      exit (EXIT_FAILURE);
    }
    for (velmnum = 0; velmnum < VELMNBR; velmnum ++) {
      if (vehdtab[velmnum + 1] != (vertorgtab[velmnum + 1] - BASEVAL + baseval)) {
        errorPrint ("main: in base %ld, the non-halo arcs of the element of rank %ld end at %ld, not at %ld",
                    (long) baseval, (long) velmnum, (long) vehdtab[velmnum + 1], (long) (vertorgtab[velmnum + 1] - BASEVAL + baseval));
        exit (EXIT_FAILURE);
      }
    }
  }

  meshVerify (&hmshptr->m, baseval, 0);

  if ((aliaflag != 0) && (hmshptr->vehdtax != hmshptr->m.vendtax)) {
    errorPrint ("main: in base %ld, the end array of the non-halo arcs is no longer the vertex end array", (long) baseval);
    exit (EXIT_FAILURE);
  }
  if (hmshptr->vnohnnd != hmshptr->m.vnodnnd) {
    errorPrint ("main: in base %ld, the non-halo nodes end at %ld, not at %ld",
                (long) baseval, (long) hmshptr->vnohnnd, (long) hmshptr->m.vnodnnd);
    exit (EXIT_FAILURE);
  }
  if (hmeshCheck (hmshptr) != 0) {
    errorPrint ("main: halo mesh is not consistent in base %ld", (long) baseval);
    exit (EXIT_FAILURE);
  }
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
  Hmesh               hmshdat;
  Mesh * const        meshptr = &hmshdat.m;
  int                 loadflag;
  int                 hmshflag;
  int                 aliaflag;
  int                 passnum;

  errorProg (argv[0]);

  if (argc != 2) {
    errorPrint ("usage: %s mesh|mesh_loads|hmesh_alias|hmesh_distinct", argv[0]);
    exit (EXIT_FAILURE);
  }
  loadflag = (strcmp (argv[1], "mesh_loads")     == 0);
  aliaflag = (strcmp (argv[1], "hmesh_alias")    == 0);
  hmshflag = (strcmp (argv[1], "hmesh_distinct") == 0) || aliaflag;
  if ((loadflag == 0) && (hmshflag == 0) && (strcmp (argv[1], "mesh") != 0)) {
    errorPrint ("main: unknown test");
    exit (EXIT_FAILURE);
  }

  memCpy (verttab, vertorgtab, sizeof (verttab));
  memCpy (edgetab, edgeorgtab, sizeof (edgetab));
  vehdtab[0]           =
  vehdtab[VELMNBR + 1] = GUARDVAL;
  memCpy (vehdtab + 1, vertorgtab + 1, VELMNBR * sizeof (Gnum)); /* No halo: all the arcs of the elements */

  memSet (&hmshdat, 0, sizeof (Hmesh));
  meshptr->flagval = MESHNONE;
  meshptr->baseval = BASEVAL;
  meshptr->velmnbr = VELMNBR;
  meshptr->velmbas = BASEVAL;
  meshptr->velmnnd = BASEVAL + VELMNBR;
  meshptr->veisnbr = 0;
  meshptr->vnodnbr = VNODNBR;
  meshptr->vnodbas = BASEVAL + VELMNBR;
  meshptr->vnodnnd = BASEVAL + VERTNBR;
  meshptr->verttax = verttab - BASEVAL;
  meshptr->vendtax = meshptr->verttax + 1;
  meshptr->velotax = (loadflag != 0) ? (velotab - meshptr->velmbas) : NULL;
  meshptr->vnlotax = (loadflag != 0) ? (vnlotab - meshptr->vnodbas) : NULL;
  meshptr->velosum = (loadflag != 0) ? 5  : VELMNBR;
  meshptr->vnlosum = (loadflag != 0) ? 10 : VNODNBR;
  meshptr->edgenbr = EDGENBR;
  meshptr->edgetax = edgetab - BASEVAL;
  meshptr->degrmax = 3;
  hmshdat.vehdtax  = (aliaflag != 0) ? meshptr->vendtax : (vehdtab + 1 - meshptr->velmbas);
  hmshdat.veihnbr  = 0;
  hmshdat.vnohnbr  = VNODNBR;
  hmshdat.vnohnnd  = meshptr->vnodnnd;
  hmshdat.vnhlsum  = meshptr->vnlosum;
  hmshdat.enohnbr  = EDGENBR;

  if (hmshflag != 0)                              /* The test mesh itself must be right */
    hmeshVerify (&hmshdat, BASEVAL, aliaflag);
  else
    meshVerify (meshptr, BASEVAL, loadflag);

  for (passnum = 0; passnum < 2; passnum ++) {    /* To the other base value, and back */
    Gnum                baseval;
    Gnum                baseold;

    baseval = (passnum == 0) ? (1 - BASEVAL) : BASEVAL;
    if (hmshflag != 0) {
      baseold = hmeshBase (&hmshdat, baseval);
      hmeshVerify (&hmshdat, baseval, aliaflag);
    }
    else {
      baseold = meshBase (meshptr, baseval);
      meshVerify (meshptr, baseval, loadflag);
    }
    if (baseold != (1 - baseval)) {
      errorPrint ("main: invalid old base value");
      exit (EXIT_FAILURE);
    }
  }

  exit (EXIT_SUCCESS);
}
