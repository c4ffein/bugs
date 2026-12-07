/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test runs the vertex separation refinement routine of meshes,
**  vmeshSeparateFm(), on meshes built so that the routine has much
**  more to record than the size it gave to its hash tables and to its
**  save array when it started: the routine must cope with it, return
**  without error and leave a valid separator.
**
**  The meshes are, for a size k:
**  - "chain" : k elements in a row, neighbors sharing one node.  The
**              separator starts at one end, and the routine walks it
**              to the middle: every move brings one more element and
**              one more node into the tables;
**  - "comb"  : the same, every element having also a node of its own:
**              every move brings two more nodes and one more element;
**  - "star"  : k elements that all share a hub node, each with a node
**              of its own.  The hub is the separator: all of its
**              elements are known from the start;
**  - "pairs" : one element of k+1 nodes, each of them shared with
**              one other element.  The first move, which balance
**              commands, records all of these nodes and elements;
**  - "wheel" : k triangles around a hub node.
**
**  With "separate", the routine is called on the starting separator
**  described above (none exists for the wheel), and the separator it
**  leaves is checked.  With "order", the routine is reached through
**  the library interface instead: the mesh is ordered by
**  SCOTCH_meshOrder() with the given strategy, or the default one,
**  and the ordering is checked.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/gain.h"
#include "../libscotch/graph.h"
#include "../libscotch/mesh.h"
#include "../libscotch/vmesh.h"
#include "../libscotch/vmesh_separate_fm.h"
#include "scotch.h"

/*
**  The static variables.
*/

static SCOTCH_Num *         C_verttab = NULL;     /* Vertex array of the mesh, elements first          */
static SCOTCH_Num *         C_edgetab = NULL;     /* Edge array of the mesh                            */
static Gnum                 C_velmnbr;            /* Number of elements                                */
static Gnum                 C_vnodnbr;            /* Number of nodes                                   */
static Gnum                 C_enodnbr;            /* Number of element-to-node edges recorded          */
static Gnum *               C_enodtab = NULL;     /* Element and node numbers of these edges, from 0   */
static GraphPart *          C_parttab = NULL;     /* Part of every element, then of every node         */

/* This routine sets the size of the mesh
** to build and allocates its arrays.
*/

static
void
testMeshInit (
const Gnum                  velmnbr,
const Gnum                  vnodnbr,
const Gnum                  enodmax)              /*+ Maximum number of element-to-node edges +*/
{
  C_velmnbr = velmnbr;
  C_vnodnbr = vnodnbr;
  C_enodnbr = 0;
  if (((C_verttab = malloc ((velmnbr + vnodnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((C_edgetab = malloc ((2 * enodmax + 1)       * sizeof (SCOTCH_Num))) == NULL) ||
      ((C_enodtab = malloc ((2 * enodmax + 1)       * sizeof (Gnum)))       == NULL) ||
      ((C_parttab = malloc ((velmnbr + vnodnbr)     * sizeof (GraphPart)))  == NULL)) {
    errorPrint ("testMeshInit: out of memory");
    exit       (EXIT_FAILURE);
  }
}

/* This routine records that the given
** node belongs to the given element.
*/

static
void
testMeshEdge (
const Gnum                  velmnum,
const Gnum                  vnodnum)
{
  C_enodtab[2 * C_enodnbr]     = velmnum;
  C_enodtab[2 * C_enodnbr + 1] = vnodnum;
  C_enodnbr ++;
}

/* This routine builds the mesh
** from the recorded edges.
*/

static
void
testMeshBuild (
SCOTCH_Mesh * const         meshptr)
{
  Gnum                vertnum;
  Gnum                enodnum;
  Gnum                edgenum;

  memset (C_verttab, 0, (C_velmnbr + C_vnodnbr + 1) * sizeof (SCOTCH_Num));
  for (enodnum = 0; enodnum < C_enodnbr; enodnum ++) { /* Count degrees */
    C_verttab[C_enodtab[2 * enodnum]] ++;
    C_verttab[C_velmnbr + C_enodtab[2 * enodnum + 1]] ++;
  }
  for (vertnum = 0, edgenum = 0; vertnum < (C_velmnbr + C_vnodnbr); vertnum ++) { /* Set end indices of edge sub-arrays */
    edgenum += C_verttab[vertnum];
    C_verttab[vertnum] = edgenum;
  }
  C_verttab[C_velmnbr + C_vnodnbr] = edgenum;
  for (enodnum = C_enodnbr - 1; enodnum >= 0; enodnum --) { /* Fill edge sub-arrays backwards, to keep the order of recording */
    C_edgetab[-- C_verttab[C_enodtab[2 * enodnum]]]                 = C_velmnbr + C_enodtab[2 * enodnum + 1];
    C_edgetab[-- C_verttab[C_velmnbr + C_enodtab[2 * enodnum + 1]]] = C_enodtab[2 * enodnum];
  }

  if (SCOTCH_meshInit (meshptr) != 0) {
    errorPrint ("testMeshBuild: cannot initialize mesh");
    exit       (EXIT_FAILURE);
  }
  if (SCOTCH_meshBuild (meshptr, 0, C_velmnbr, C_velmnbr, C_vnodnbr, C_verttab, NULL, NULL, NULL, NULL, edgenum, C_edgetab) != 0) {
    errorPrint ("testMeshBuild: cannot build mesh");
    exit       (EXIT_FAILURE);
  }
  if (SCOTCH_meshCheck (meshptr) != 0) {
    errorPrint ("testMeshBuild: invalid mesh");
    exit       (EXIT_FAILURE);
  }
}

/* These routines build the meshes and
** their starting separators.
*/

static
void
testMeshChain (                                   /* Element i has nodes i and (i+1), and node (k+1+i) if comb */
const Gnum                  sizeval,
const int                   combflag)
{
  Gnum                velmnum;

  testMeshInit (sizeval, (combflag != 0) ? (2 * sizeval + 1) : (sizeval + 1), 3 * sizeval);
  for (velmnum = 0; velmnum < sizeval; velmnum ++) {
    testMeshEdge (velmnum, velmnum);
    testMeshEdge (velmnum, velmnum + 1);
    if (combflag != 0)
      testMeshEdge (velmnum, sizeval + 1 + velmnum);
  }

  memset (C_parttab, 0, (C_velmnbr + C_vnodnbr) * sizeof (GraphPart)); /* All in part 0                 */
  C_parttab[0]             = 1;                   /* Save for the first element and its nodes           */
  C_parttab[C_velmnbr]     = 1;
  C_parttab[C_velmnbr + 1] = 2;                   /* Which the second node separates from the others    */
  if (combflag != 0)
    C_parttab[C_velmnbr + sizeval + 1] = 1;
}

static
void
testMeshStar (                                    /* Element i has hub node 0 and node (i+1) */
const Gnum                  sizeval)
{
  Gnum                velmnum;

  testMeshInit (sizeval, sizeval + 1, 2 * sizeval);
  for (velmnum = 0; velmnum < sizeval; velmnum ++) {
    testMeshEdge (velmnum, 0);
    testMeshEdge (velmnum, velmnum + 1);
  }

  for (velmnum = 0; velmnum < sizeval; velmnum ++) { /* Elements alternate between the parts, with their own nodes */
    C_parttab[velmnum]                 =
    C_parttab[C_velmnbr + 1 + velmnum] = (GraphPart) (velmnum & 1);
  }
  C_parttab[C_velmnbr] = 2;                       /* The hub is the separator */
}

static
void
testMeshPairs (                                   /* Element 0 has nodes 0 to k; element (i+1) has node i */
const Gnum                  sizeval)
{
  Gnum                vnodnum;

  testMeshInit (sizeval + 2, sizeval + 1, 2 * sizeval + 2);
  for (vnodnum = 0; vnodnum <= sizeval; vnodnum ++) {
    testMeshEdge (0, vnodnum);
    testMeshEdge (vnodnum + 1, vnodnum);
  }

  memset (C_parttab, 0, (C_velmnbr + C_vnodnbr) * sizeof (GraphPart)); /* All in part 0                        */
  C_parttab[1]         = 1;                       /* Save for the element that only has node 0                 */
  C_parttab[C_velmnbr] = 2;                       /* Which separates it from the large element                 */
}

static
void
testMeshWheel (                                   /* Element i has hub node 0 and rim nodes (i+1) and ((i+1)%k+1) */
const Gnum                  sizeval)
{
  Gnum                velmnum;

  testMeshInit (sizeval, sizeval + 1, 3 * sizeval);
  for (velmnum = 0; velmnum < sizeval; velmnum ++) {
    testMeshEdge (velmnum, 0);
    testMeshEdge (velmnum, velmnum + 1);
    testMeshEdge (velmnum, ((velmnum + 1) % sizeval) + 1);
  }
}

/* This routine orders the mesh with the
** given strategy and checks the ordering.
*/

static
void
testOrder (
SCOTCH_Mesh * const         meshptr,
const char * const          straptr)              /*+ Strategy string, or NULL for the default strategy +*/
{
  SCOTCH_Strat        stradat;
  SCOTCH_Ordering     ordedat;
  SCOTCH_Num          cblknbr;
  SCOTCH_Num *        permtab;

  if ((permtab = malloc (C_vnodnbr * sizeof (SCOTCH_Num))) == NULL) {
    errorPrint ("testOrder: out of memory");
    exit       (EXIT_FAILURE);
  }
  if ((SCOTCH_stratInit (&stradat) != 0) ||
      (SCOTCH_meshOrderInit (meshptr, &ordedat, permtab, NULL, &cblknbr, NULL, NULL) != 0)) {
    errorPrint ("testOrder: cannot initialize ordering");
    exit       (EXIT_FAILURE);
  }
  if ((straptr != NULL) &&
      (SCOTCH_stratMeshOrder (&stradat, straptr) != 0)) {
    errorPrint ("testOrder: invalid ordering strategy");
    exit       (EXIT_FAILURE);
  }
  if (SCOTCH_meshOrderCompute (meshptr, &ordedat, &stradat) != 0) {
    errorPrint ("testOrder: cannot order mesh");
    exit       (EXIT_FAILURE);
  }
  if (SCOTCH_meshOrderCheck (meshptr, &ordedat) != 0) {
    errorPrint ("testOrder: invalid ordering");
    exit       (EXIT_FAILURE);
  }

  SCOTCH_meshOrderExit (meshptr, &ordedat);
  SCOTCH_stratExit     (&stradat);
  free (permtab);
}

/* This routine refines the starting separator
** and checks the separator that results.
*/

static
void
testSeparate (
SCOTCH_Mesh * const         meshptr,
const INT                   movenbr)
{
  Vmesh                 vmshdat;
  VmeshSeparateFmParam  paradat;
  Gnum                  vertnum;

  vmshdat.m         = *((Mesh *) meshptr);        /* Clone mesh; its arrays are ours */
  vmshdat.m.flagval = MESHNONE;
  vmshdat.parttax   = C_parttab - vmshdat.m.baseval;
  vmshdat.levlnum   = 0;
  vmshdat.contptr   = NULL;
  if ((vmshdat.frontab = malloc (C_vnodnbr * sizeof (Gnum))) == NULL) {
    errorPrint ("testSeparate: out of memory");
    exit       (EXIT_FAILURE);
  }

  vmshdat.ecmpsize[0] =
  vmshdat.ecmpsize[1] = 0;
  for (vertnum = vmshdat.m.velmbas; vertnum < vmshdat.m.velmnnd; vertnum ++)
    vmshdat.ecmpsize[vmshdat.parttax[vertnum]] ++;
  vmshdat.ncmpload[0] =
  vmshdat.ncmpload[1] =
  vmshdat.ncmpload[2] = 0;
  vmshdat.fronnbr     = 0;
  for (vertnum = vmshdat.m.vnodbas; vertnum < vmshdat.m.vnodnnd; vertnum ++) {
    vmshdat.ncmpload[vmshdat.parttax[vertnum]] ++;
    if (vmshdat.parttax[vertnum] == 2)
      vmshdat.frontab[vmshdat.fronnbr ++] = vertnum;
  }
  vmshdat.ncmpsize[0] = vmshdat.ncmpload[0];      /* Nodes have no loads */
  vmshdat.ncmpsize[1] = vmshdat.ncmpload[1];
  vmshdat.ncmploaddlt = vmshdat.ncmpload[0] - vmshdat.ncmpload[1];

  if (vmeshCheck (&vmshdat) != 0) {
    errorPrint ("testSeparate: invalid starting separator");
    exit       (EXIT_FAILURE);
  }

  paradat.movenbr = movenbr;
  paradat.passnbr = -1;
  paradat.deltrat = 0.1L;
  if (vmeshSeparateFm (&vmshdat, &paradat) != 0) {
    errorPrint ("testSeparate: cannot refine separator");
    exit       (EXIT_FAILURE);
  }
  if (vmeshCheck (&vmshdat) != 0) {
    errorPrint ("testSeparate: invalid separator after refinement");
    exit       (EXIT_FAILURE);
  }

  free (vmshdat.frontab);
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
  Gnum                sizeval;

  errorProg (argv[0]);

  if ((argc < 4) || (argc > 5) || ((sizeval = (Gnum) atol (argv[2])) < 4)) {
    errorPrint ("usage: %s chain|comb|star|pairs|wheel size separate [max_number_of_useless_moves] | order [strategy]", argv[0]);
    exit       (EXIT_FAILURE);
  }

  if (strcmp (argv[1], "chain") == 0)
    testMeshChain (sizeval, 0);
  else if (strcmp (argv[1], "comb") == 0)
    testMeshChain (sizeval, 1);
  else if (strcmp (argv[1], "star") == 0)
    testMeshStar (sizeval);
  else if (strcmp (argv[1], "pairs") == 0)
    testMeshPairs (sizeval);
  else if ((strcmp (argv[1], "wheel") == 0) && (strcmp (argv[3], "order") == 0))
    testMeshWheel (sizeval);
  else {
    errorPrint ("main: invalid kind of mesh");
    exit       (EXIT_FAILURE);
  }
  testMeshBuild (&meshdat);

  if (strcmp (argv[3], "order") == 0)             /* Through the library interface */
    testOrder (&meshdat, (argc > 4) ? argv[4] : NULL);
  else if (strcmp (argv[3], "separate") == 0)     /* Through the internal routine */
    testSeparate (&meshdat, (argc > 4) ? (INT) atol (argv[4]) : 10);
  else {
    errorPrint ("main: invalid action");
    exit       (EXIT_FAILURE);
  }

  SCOTCH_meshExit (&meshdat);
  free (C_parttab);
  free (C_enodtab);
  free (C_edgetab);
  free (C_verttab);

  exit (EXIT_SUCCESS);
}
