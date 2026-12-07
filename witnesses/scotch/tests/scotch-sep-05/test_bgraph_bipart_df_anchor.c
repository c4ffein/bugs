/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test runs the diffusion bipartitioning method on a grid with two
**  anchors: anchor 0 is linked to the vertices of the first column and
**  anchor 1 to the vertices of the last column, as the anchors of a band
**  graph are linked to its two last layers.
**
**  At every pass each anchor is given the load that its part is to end
**  with, plus what the vertices with an external gain sent to it. The two
**  liquids are consumed by the vertices they reach, so that they meet
**  where each part has the load that was asked for. On this grid the
**  frontier is between two columns: the test checks that the load of
**  part 0 is the one asked for, to the nearest column.
**
**  Usage: test_bgraph_bipart_df_anchor width height weight0 weight1
**                                      anchor_load0 anchor_load1
**                                      external_gain pass_nbr thread_nbr
**    weight0, weight1 : the shares of the load asked for the two parts
**    anchor_load0,
**    anchor_load1     : the loads of the two anchors; the vertices of the
**                       grid have load 1
**    external_gain    : when not zero, the vertices of the first quarter
**                       of the columns have this external gain towards
**                       part 0, and the ones of the last quarter towards
**                       part 1, as in the bipartition graphs of a mapping
**                       onto a target that is not a complete graph
*/

#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE               600
#endif /* _XOPEN_SOURCE */
#ifndef __USE_XOPEN2K
#define __USE_XOPEN2K                             /* For POSIX pthread_barrier_t */
#endif /* __USE_XOPEN2K */

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/context.h"
#include "../libscotch/parser.h"
#include "../libscotch/graph.h"
#include "../libscotch/arch.h"
#include "../libscotch/bgraph.h"
#include "../libscotch/bgraph_bipart_st.h"

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Context      contdat;
  SCOTCH_Graph        orggrafdat;                 /* Graph as built           */
  SCOTCH_Graph        libgrafdat;                 /* Graph bound to a context */
  SCOTCH_Graph *      libgrafptr = &libgrafdat;
  SCOTCH_Arch         archdat;
  CONTEXTDECL        (libgrafptr);
  Bgraph              actgrafdat;
  ArchDom             domndat;
  ArchDom             domnsubtab[2];
  Gnum                vflowgttab[2] = { 0, 0 };
  Strat *             straptr;
  char                stratab[64];
  SCOTCH_Num          wghttab[2];
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        velotab;
  SCOTCH_Num *        edgetab;
  SCOTCH_Num          widtval;                    /* Number of columns of the grid     */
  SCOTCH_Num          heigval;                    /* Number of vertices of a column    */
  SCOTCH_Num          vancnbr;                    /* Number of vertices of the grid    */
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  SCOTCH_Num          colunum;
  SCOTCH_Num          linenum;
  Gnum                veexval;
  Gnum                compload0dlt;
  int                 passnbr;
  int                 thrdnbr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 10) {
    SCOTCH_errorPrint ("usage: %s width height weight0 weight1 anchor_load0 anchor_load1 external_gain pass_nbr thread_nbr", argv[0]);
    exit (EXIT_FAILURE);
  }
  widtval    = (SCOTCH_Num) atoi (argv[1]);
  heigval    = (SCOTCH_Num) atoi (argv[2]);
  wghttab[0] = (SCOTCH_Num) atoi (argv[3]);
  wghttab[1] = (SCOTCH_Num) atoi (argv[4]);
  veexval    = (Gnum) atoi (argv[7]);
  passnbr    = atoi (argv[8]);
  thrdnbr    = atoi (argv[9]);
  if ((widtval < 4) || (heigval < 1) || (wghttab[0] < 1) || (wghttab[1] < 1) ||
      (atoi (argv[5]) < 1) || (atoi (argv[6]) < 1) || (veexval < 0) || (passnbr < 1) || (thrdnbr < 1)) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
  }

  vancnbr = widtval * heigval;
  vertnbr = vancnbr + 2;                          /* The two anchors are the last two vertices */
  if (((verttab = malloc ((vertnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((velotab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((edgetab = malloc ((4 * vancnbr + 4 * heigval) * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (linenum = 0, vertnum = edgenum = 0; linenum < heigval; linenum ++) {
    for (colunum = 0; colunum < widtval; colunum ++, vertnum ++) {
      verttab[vertnum] = edgenum;
      velotab[vertnum] = 1;
      if (linenum > 0)
        edgetab[edgenum ++] = vertnum - widtval;
      if (colunum > 0)
        edgetab[edgenum ++] = vertnum - 1;
      if (colunum < (widtval - 1))
        edgetab[edgenum ++] = vertnum + 1;
      if (linenum < (heigval - 1))
        edgetab[edgenum ++] = vertnum + widtval;
      if (colunum == 0)                           /* First column is linked to anchor 0 */
        edgetab[edgenum ++] = vancnbr;
      if (colunum == (widtval - 1))               /* Last column is linked to anchor 1 */
        edgetab[edgenum ++] = vancnbr + 1;
    }
  }
  verttab[vancnbr] = edgenum;
  velotab[vancnbr] = (SCOTCH_Num) atoi (argv[5]);
  for (linenum = 0; linenum < heigval; linenum ++)
    edgetab[edgenum ++] = linenum * widtval;
  verttab[vancnbr + 1] = edgenum;
  velotab[vancnbr + 1] = (SCOTCH_Num) atoi (argv[6]);
  for (linenum = 0; linenum < heigval; linenum ++)
    edgetab[edgenum ++] = linenum * widtval + widtval - 1;
  verttab[vertnbr] = edgenum;

  if (SCOTCH_graphInit (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_graphBuild (&orggrafdat, 0, vertnbr, verttab, NULL, velotab, NULL, edgenum, edgetab, NULL) != 0) ||
      (SCOTCH_graphCheck (&orggrafdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_contextInit        (&contdat)                != 0) ||
      (SCOTCH_contextThreadSpawn (&contdat, thrdnbr, NULL) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_graphInit        (&libgrafdat)                        != 0) ||
      (SCOTCH_contextBindGraph (&contdat, &orggrafdat, &libgrafdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot bind graph to context");
    exit (EXIT_FAILURE);
  }
  if (CONTEXTINIT (libgrafptr)) {
    SCOTCH_errorPrint ("main: cannot get context");
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_archInit   (&archdat)             != 0) || /* Two processors that are to get the given shares of the load */
      (SCOTCH_archCmpltw (&archdat, 2, wghttab) != 0)) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }
  archDomFrst (((Arch *) &archdat), &domndat);
  if (archDomBipart (((Arch *) &archdat), &domndat, &domnsubtab[0], &domnsubtab[1]) != 0) {
    SCOTCH_errorPrint ("main: cannot bipartition domain");
    exit (EXIT_FAILURE);
  }

  sprintf (stratab, "d{pass=%d}", passnbr);
  if ((straptr = stratInit (&bgraphbipartststratab, stratab)) == NULL) {
    SCOTCH_errorPrint ("main: invalid strategy");
    exit (EXIT_FAILURE);
  }

  if (bgraphInit (&actgrafdat, (Graph *) CONTEXTGETOBJECT (libgrafptr), (Arch *) &archdat, domnsubtab, vflowgttab) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize bipartition graph");
    exit (EXIT_FAILURE);
  }
  actgrafdat.contptr    = CONTEXTGETDATA (libgrafptr);
  actgrafdat.s.flagval |= BGRAPHHASANCHORS;       /* The last two vertices of the graph are anchors */

  if (veexval != 0) {                             /* Give external gains to the vertices that are close to the anchors */
    Gnum *              veextax;
    Gnum                commloadextn0;
    Gnum                commgainextn0;

    if ((veextax = memAlloc (actgrafdat.s.vertnbr * sizeof (Gnum))) == NULL) {
      SCOTCH_errorPrint ("main: out of memory");
      exit (EXIT_FAILURE);
    }
    veextax -= actgrafdat.s.baseval;
    commloadextn0 =
    commgainextn0 = 0;
    for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
      colunum = vertnum % widtval;
      veextax[vertnum] = 0;
      if (vertnum < vancnbr) {                    /* Anchors have no external gain */
        if (colunum < (widtval / 4))              /* Vertex is better off in part 0 */
          veextax[vertnum] = veexval;
        else if (colunum >= (widtval - (widtval / 4))) { /* Vertex is better off in part 1 */
          veextax[vertnum] = - veexval;
          commloadextn0   += veexval;
        }
      }
      commgainextn0 += veextax[vertnum];
    }
    actgrafdat.s.flagval    |= BGRAPHFREEVEEX;
    actgrafdat.veextax       = veextax;
    actgrafdat.commload      = commloadextn0;
    actgrafdat.commgainextn  = commgainextn0;
    actgrafdat.commloadextn0 = commloadextn0;
    actgrafdat.commgainextn0 = commgainextn0;
  }

  if (bgraphBipartSt (&actgrafdat, straptr) != 0) {
    SCOTCH_errorPrint ("main: cannot compute bipartition");
    exit (EXIT_FAILURE);
  }
  if (bgraphCheck (&actgrafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid bipartition graph");
    exit (EXIT_FAILURE);
  }

  if ((actgrafdat.parttax[vancnbr]     != 0) ||   /* Each anchor is the source of the liquid of its part */
      (actgrafdat.parttax[vancnbr + 1] != 1)) {
    SCOTCH_errorPrint ("main: anchor 0 is in part %d and anchor 1 is in part %d",
                       (int) actgrafdat.parttax[vancnbr], (int) actgrafdat.parttax[vancnbr + 1]);
    exit (EXIT_FAILURE);
  }

  compload0dlt = actgrafdat.compload0 - actgrafdat.compload0avg;
  if (compload0dlt < 0)
    compload0dlt = - compload0dlt;
  if ((2 * compload0dlt) > (Gnum) heigval) {      /* If frontier is not between the two columns that are closest to the load asked for */
    SCOTCH_errorPrint ("main: part 0 has load %ld of %ld, when load %ld was asked for (a column of the grid has load %ld)",
                       (long) actgrafdat.compload0, (long) actgrafdat.s.velosum,
                       (long) actgrafdat.compload0avg, (long) heigval);
    exit (EXIT_FAILURE);
  }

  bgraphExit (&actgrafdat);
  stratExit  (straptr);
  CONTEXTEXIT (libgrafptr);
  SCOTCH_archExit    (&archdat);
  SCOTCH_graphExit   (&libgrafdat);
  SCOTCH_graphExit   (&orggrafdat);
  SCOTCH_contextExit (&contdat);
  free (edgetab);
  free (velotab);
  free (verttab);

  exit (EXIT_SUCCESS);
}
