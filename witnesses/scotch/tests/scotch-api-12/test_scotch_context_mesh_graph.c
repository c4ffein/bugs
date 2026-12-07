/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test binds a graph to a context and gives the bound handle to a
**  routine of the library that takes a graph: as the graph that
**  SCOTCH_meshGraph() or SCOTCH_meshGraphDual() builds from a mesh, or
**  as the graph that SCOTCH_graphDump() writes. The routine must act on
**  the graph itself, as it does when given the graph.
**
**  usage: test_scotch_context_mesh_graph mesh_graph|mesh_graph_dual|graph_dump mesh_file
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define MODEMESHGRAPH               0
#define MODEMESHGRAPHDUAL           1
#define MODEGRAPHDUMP               2
#define MODENBR                     3

static const char *         modetab[MODENBR] = { "mesh_graph", "mesh_graph_dual", "graph_dump" };
static const char *         nametab[MODENBR] = { "SCOTCH_meshGraph", "SCOTCH_meshGraphDual", "SCOTCH_graphDump" };

/* This routine dumps the graph of the given
** handle to the file of the given name, and
** reads the file back into the given buffer.
** It returns:
** - >= 0  : number of bytes read.
*/

static
size_t
graphDumpRead (
const SCOTCH_Graph * const  grafptr,
const char * const          nameptr,
char * const                bufftab,
const size_t                buffsiz)
{
  FILE *              fileptr;
  size_t              buffnbr;
  int                 o;

  if ((fileptr = fopen (nameptr, "w+")) == NULL) {
    SCOTCH_errorPrint ("graphDumpRead: cannot open file");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_graphDump (grafptr, "", "", fileptr);
  if (o != 0) {
    SCOTCH_errorPrint ("graphDumpRead: cannot dump graph");
    exit (EXIT_FAILURE);
  }
  rewind (fileptr);
  buffnbr = fread (bufftab, 1, buffsiz, fileptr);
  fclose (fileptr);

  return (buffnbr);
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
  SCOTCH_Context      contdat;
  SCOTCH_Mesh         meshdat;
  SCOTCH_Graph        grafdat;                    /* The graph                             */
  SCOTCH_Graph        bgrfdat;                    /* The handle that binds it to a context */
  SCOTCH_Graph        rgrfdat;                    /* Reference graph, never bound          */
  SCOTCH_Num          sizetab[2];
  SCOTCH_Num          rsiztab[2];
  FILE *              fileptr;
  int                 modeval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  modeval = MODENBR;
  if (argc == 3) {
    for (modeval = 0; modeval < MODENBR; modeval ++) {
      if (strcmp (argv[1], modetab[modeval]) == 0)
        break;
    }
  }
  if (modeval >= MODENBR) {
    SCOTCH_errorPrint ("usage: %s mesh_graph|mesh_graph_dual|graph_dump mesh_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_contextInit (&contdat) != 0) ||
      (SCOTCH_meshInit    (&meshdat) != 0) ||
      (SCOTCH_graphInit   (&grafdat) != 0) ||
      (SCOTCH_graphInit   (&rgrfdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize structures");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshLoad (&meshdat, fileptr, -1) != 0) {
    SCOTCH_errorPrint ("main: cannot load mesh");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  o = (modeval == MODEMESHGRAPHDUAL)              /* What the routine builds, given a graph */
      ? SCOTCH_meshGraphDual (&meshdat, &rgrfdat, 1)
      : SCOTCH_meshGraph     (&meshdat, &rgrfdat);
  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot build reference graph");
    exit (EXIT_FAILURE);
  }
  SCOTCH_graphSize (&rgrfdat, &rsiztab[0], &rsiztab[1]);
  if ((rsiztab[0] <= 0) || (rsiztab[1] <= 0)) {
    SCOTCH_errorPrint ("main: reference graph is empty");
    exit (EXIT_FAILURE);
  }

  if (modeval != MODEGRAPHDUMP) {                 /* Build through the bound handle */
    if (SCOTCH_contextBindGraph (&contdat, &grafdat, &bgrfdat) != 0) {
      SCOTCH_errorPrint ("main: cannot bind graph to context");
      exit (EXIT_FAILURE);
    }
    o = (modeval == MODEMESHGRAPHDUAL)
        ? SCOTCH_meshGraphDual (&meshdat, &bgrfdat, 1)
        : SCOTCH_meshGraph     (&meshdat, &bgrfdat);
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot build graph through its bound handle");
      exit (EXIT_FAILURE);
    }

    SCOTCH_graphSize (&grafdat, &sizetab[0], &sizetab[1]);
    if ((sizetab[0] != rsiztab[0]) || (sizetab[1] != rsiztab[1])) {
      SCOTCH_errorPrint ("main: after %s() on its bound handle, the graph has %ld vertices and %ld arcs, not %ld and %ld",
                         nametab[modeval], (long) sizetab[0], (long) sizetab[1], (long) rsiztab[0], (long) rsiztab[1]);
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_graphCheck (&grafdat) != 0) {
      SCOTCH_errorPrint ("main: invalid graph");
      exit (EXIT_FAILURE);
    }
  }
  else {                                          /* Dump through the bound handle */
    static char         bufftab[2][8192];
    size_t              buffnbr[2];

    if (SCOTCH_meshGraph (&meshdat, &grafdat) != 0) {
      SCOTCH_errorPrint ("main: cannot build graph");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_contextBindGraph (&contdat, &grafdat, &bgrfdat) != 0) {
      SCOTCH_errorPrint ("main: cannot bind graph to context");
      exit (EXIT_FAILURE);
    }

    buffnbr[0] = graphDumpRead (&grafdat, "graph.c", bufftab[0], sizeof (bufftab[0]));
    buffnbr[1] = graphDumpRead (&bgrfdat, "bound.c", bufftab[1], sizeof (bufftab[1]));
    if ((buffnbr[0] == 0) || (buffnbr[0] >= sizeof (bufftab[0]))) {
      SCOTCH_errorPrint ("main: invalid graph dump");
      exit (EXIT_FAILURE);
    }
    if ((buffnbr[1] != buffnbr[0]) ||
        (memcmp (bufftab[1], bufftab[0], buffnbr[0]) != 0)) {
      SCOTCH_errorPrint ("main: SCOTCH_graphDump() on the bound handle of a graph of %ld vertices and %ld arcs wrote %ld bytes that are not the %ld bytes of the dump of the graph",
                         (long) rsiztab[0], (long) rsiztab[1], (long) buffnbr[1], (long) buffnbr[0]);
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_graphExit   (&rgrfdat);
  SCOTCH_graphExit   (&grafdat);
  SCOTCH_meshExit    (&meshdat);
  SCOTCH_contextExit (&contdat);

  exit (EXIT_SUCCESS);
}
