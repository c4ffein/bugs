/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test runs kgraphMapDf(), the k-way diffusion method, for a
**  given number of passes on a small band graph, and checks the parts
**  that it yields.
**
**  The band graph is a path of four vertices, with the anchor of part 0
**  at one end and the anchor of part 1 at the other end:
**
**    anchor 0 -- 0 -- 1 -- 2 -- 3 -- anchor 1
**
**  Vertex 0 is in part 0 and vertices 1, 2 and 3 are in part 1. All
**  loads are 1, so that each anchor pours 2 units of liquid per pass
**  and each vertex leaks 1 unit per pass.
**
**  During a pass, a vertex takes the part of the liquid it receives
**  most of from its neighbors, as they were before the pass:
**  - pass 1 : vertex 0 receives liquid 0 from its anchor and vertex 3
**    liquid 1 from its anchor; vertices 1 and 2 receive nothing. No
**    vertex changes parts;
**  - pass 2 : vertex 1 receives liquid 0 from vertex 0 and nothing from
**    vertex 2: it goes to part 0. Vertex 2 receives liquid 1 from
**    vertex 3 and nothing from vertex 1: it stays in part 1;
**  - from pass 3 on, nothing changes: vertices 1 and 2 receive
**    liquid from one side only.
**  After two passes or more, the parts must therefore be 0, 0, 1, 1.
**
**  Usage: test_kgraph_map_df_pass passnbr
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/context.h"
#include "../libscotch/parser.h"
#include "../libscotch/graph.h"
#include "../libscotch/arch.h"
#include "../libscotch/mapping.h"
#include "../libscotch/kgraph.h"
#include "../libscotch/kgraph_map_df.h"

#include "scotch.h"

#define VERTNBR                     6             /* Four regular vertices and two anchors */
#define VANCNBR                     4
#define EDGENBR                     10

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  Context             contdat;
  Kgraph              actgrafdat;
  KgraphMapDfParam    paradat;
  ArchDom             domndat;
  Anum                parttab[VANCNBR];           /* Expected parts */
  INT                 passnbr;
  Gnum                vertnum;

  static const SCOTCH_Num verttab[VERTNBR + 1] = { 0, 2, 4, 6, 8, 9, 10 };
  static const SCOTCH_Num edgetab[EDGENBR]     = { 4, 1, 0, 2, 1, 3, 2, 5, 0, 3 };
  static const Anum       parotab[VERTNBR]     = { 0, 1, 1, 1, 0, 1 }; /* Initial parts; anchors are the last two vertices */

  SCOTCH_errorProg (argv[0]);

  if ((argc != 2) || ((passnbr = (INT) atol (argv[1])) < 1)) {
    SCOTCH_errorPrint ("usage: %s passnbr", argv[0]);
    exit (EXIT_FAILURE);
  }
  parttab[0] = 0;
  parttab[1] = (passnbr >= 2) ? 0 : 1;
  parttab[2] =
  parttab[3] = 1;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, NULL, NULL, EDGENBR, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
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
  actgrafdat.contptr    = &contdat;
  actgrafdat.s.flagval |= KGRAPHHASANCHORS;       /* A band graph: its last vertices are the anchors of the parts */
  if (mapAlloc (&actgrafdat.m) != 0) {
    SCOTCH_errorPrint ("main: cannot allocate mapping");
    exit (EXIT_FAILURE);
  }
  archDomFrst (actgrafdat.m.archptr, &domndat);
  if (archDomBipart (actgrafdat.m.archptr, &domndat, &actgrafdat.m.domntab[0], &actgrafdat.m.domntab[1]) != 0) {
    SCOTCH_errorPrint ("main: cannot bipartition domain");
    exit (EXIT_FAILURE);
  }
  actgrafdat.m.domnnbr = 2;
  for (vertnum = 0; vertnum < VERTNBR; vertnum ++)
    actgrafdat.m.parttax[actgrafdat.s.baseval + vertnum] = parotab[vertnum];
  kgraphFron (&actgrafdat);
  kgraphCost (&actgrafdat);

  paradat.passnbr = passnbr;
  paradat.cdifval = 1.0;
  paradat.cremval = 1.0;
  if (kgraphMapDf (&actgrafdat, &paradat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute mapping");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < VANCNBR; vertnum ++) {
    if (actgrafdat.m.parttax[actgrafdat.s.baseval + vertnum] != parttab[vertnum]) {
      SCOTCH_errorPrint ("main: after %ld passes, vertex %ld is in part %ld, not in part %ld",
                         (long) passnbr, (long) vertnum,
                         (long) actgrafdat.m.parttax[actgrafdat.s.baseval + vertnum], (long) parttab[vertnum]);
      exit (EXIT_FAILURE);
    }
  }

  kgraphExit  (&actgrafdat);
  contextExit (&contdat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
