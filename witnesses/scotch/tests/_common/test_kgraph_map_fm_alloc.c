/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes every memory allocation of kgraphMapFm(), the k-way
**  Fiduccia-Mattheyses method, fail in turn, on a mapping of a square
**  grid onto the complete graph with two vertices, and checks that the
**  method reports each failure. Run with LeakSanitizer, it also checks
**  that a failed kgraphMapFm() leaves nothing allocated.
**
**  The allocations that the method performs depend on the mapping that
**  it is given, and on the number of moves without gain that it may
**  perform, which sizes its arrays:
**    corner  : the second part is one corner vertex. The frontier has
**              three vertices and the mapping is not balanced: the
**              method moves half of the grid, one vertex after the
**              other, and its arrays have to grow.
**    halves  : the two parts are the left and right halves of the grid.
**    stripes : the parts are stripes, two vertices wide. All vertices
**              belong to the frontier: the hash table of the method has
**              to grow before the first move.
**
**  Usage: test_kgraph_map_fm_alloc width corner|halves|stripes movenbr [unchecked]
**    With "unchecked", the value that the method returns after a failed
**    allocation is not checked: what is then tested is only that the
**    method does not misuse memory, which is for a memory checker to
**    tell.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/context.h"
#include "../libscotch/gain.h"
#include "../libscotch/fibo.h"
#include "../libscotch/parser.h"
#include "../libscotch/graph.h"
#include "../libscotch/arch.h"
#include "../libscotch/mapping.h"
#include "../libscotch/kgraph.h"
#include "../libscotch/kgraph_map_fm.h"

#include "scotch.h"
#include "../_common/fishim.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  Context             contdat;
  Kgraph              actgrafdat;
  KgraphMapFmParam    paradat;
  ArchDom             domndat;
  ArchDom             domntab[2];
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        edgetab;
  SCOTCH_Num          widtnbr;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenbr;
  long                failnum;
  int                 typeval;
  int                 chekval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  typeval = -1;
  if ((argc == 4) || ((argc == 5) && (strcmp (argv[4], "unchecked") == 0))) {
    if (strcmp (argv[2], "corner") == 0)
      typeval = 0;
    else if (strcmp (argv[2], "halves") == 0)
      typeval = 1;
    else if (strcmp (argv[2], "stripes") == 0)
      typeval = 2;
  }
  if (typeval < 0) {
    SCOTCH_errorPrint ("usage: %s width corner|halves|stripes movenbr [unchecked]", argv[0]);
    exit (EXIT_FAILURE);
  }
  chekval = (argc == 4);
  widtnbr = (SCOTCH_Num) atol (argv[1]);
  if (widtnbr < 4) {
    SCOTCH_errorPrint ("main: invalid width");
    exit (EXIT_FAILURE);
  }
  vertnbr = widtnbr * widtnbr;

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }

  if (((verttab = malloc ((vertnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((edgetab = malloc (vertnbr * 4   * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0, edgenbr = 0; vertnum < vertnbr; vertnum ++) { /* Build grid */
    SCOTCH_Num          posxval;
    SCOTCH_Num          posyval;

    posxval = vertnum % widtnbr;
    posyval = vertnum / widtnbr;
    verttab[vertnum] = edgenbr;
    if (posxval > 0)
      edgetab[edgenbr ++] = vertnum - 1;
    if (posxval < (widtnbr - 1))
      edgetab[edgenbr ++] = vertnum + 1;
    if (posyval > 0)
      edgetab[edgenbr ++] = vertnum - widtnbr;
    if (posyval < (widtnbr - 1))
      edgetab[edgenbr ++] = vertnum + widtnbr;
  }
  verttab[vertnbr] = edgenbr;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, vertnbr, verttab, NULL, NULL, NULL, edgenbr, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archCmplt (&archdat, 2) != 0) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }

  contextInit        (&contdat);
  contextOptionsInit (&contdat);
  if (contextCommit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot commit context");
    exit (EXIT_FAILURE);
  }

  if (kgraphInit (&actgrafdat, (Graph *) &grafdat, (Arch *) &archdat, NULL, 0, NULL, 1, 0, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mapping graph");
    exit (EXIT_FAILURE);
  }
  actgrafdat.contptr = &contdat;
  if (mapAlloc (&actgrafdat.m) != 0) {
    SCOTCH_errorPrint ("main: cannot allocate mapping");
    exit (EXIT_FAILURE);
  }
  archDomFrst (actgrafdat.m.archptr, &domndat);
  if (archDomBipart (actgrafdat.m.archptr, &domndat, &domntab[0], &domntab[1]) != 0) {
    SCOTCH_errorPrint ("main: cannot bipartition domain");
    exit (EXIT_FAILURE);
  }

  paradat.movenbr = (INT) atol (argv[3]);
  paradat.passnbr = ~0;
  paradat.deltval = 0.05;

  for (failnum = 0; ; failnum ++) {
    actgrafdat.m.domnnbr    = 2;                  /* Set initial mapping anew */
    actgrafdat.m.domntab[0] = domntab[0];
    actgrafdat.m.domntab[1] = domntab[1];
    for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
      SCOTCH_Num          posxval;
      Anum                partval;

      posxval = vertnum % widtnbr;
      switch (typeval) {
        case 0 :
          partval = (vertnum == 0) ? 1 : 0;
          break;
        case 1 :
          partval = (posxval < (widtnbr / 2)) ? 0 : 1;
          break;
        default :
          partval = (posxval / 2) % 2;
          break;
      }
      actgrafdat.m.parttax[actgrafdat.s.baseval + vertnum] = partval;
    }
    kgraphFron (&actgrafdat);
    kgraphCost (&actgrafdat);
    if (actgrafdat.fronnbr == 0) {
      SCOTCH_errorPrint ("main: initial mapping has no frontier");
      exit (EXIT_FAILURE);
    }

    fiArm (failnum);
    o = kgraphMapFm (&actgrafdat, &paradat);
    if (fiDisarm () == 0) {                       /* No allocation left to fail */
      if (o != 0) {
        SCOTCH_errorPrint ("main: cannot compute mapping");
        exit (EXIT_FAILURE);
      }
      if (kgraphCheck (&actgrafdat) != 0) {
        SCOTCH_errorPrint ("main: inconsistent mapping");
        exit (EXIT_FAILURE);
      }
      break;
    }
    if ((o == 0) && (chekval != 0)) {
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    }
  }
  if (failnum < 4) {                              /* The load arrays, the hash table, the save array and the edge array, at least */
    SCOTCH_errorPrint ("main: only %ld allocations were made to fail", failnum);
    exit (EXIT_FAILURE);
  }

  kgraphExit  (&actgrafdat);
  contextExit (&contdat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);
  free (edgetab);
  free (verttab);

  exit (EXIT_SUCCESS);
}
