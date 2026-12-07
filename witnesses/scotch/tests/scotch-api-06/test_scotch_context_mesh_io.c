/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test binds a mesh to a context and gives the bound handle to
**  one of the mesh input/output routines of the library. The routine
**  must act on the mesh itself, as it does when given the mesh: after a
**  load, the mesh has the sizes of the file; a save writes what saving
**  the mesh writes.
**
**  usage: test_scotch_context_mesh_io load|geom_load_scot|geom_load_habo|geom_save_scot file
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define MODELOAD                    0
#define MODEGEOMLOADSCOT            1
#define MODEGEOMLOADHABO            2
#define MODEGEOMSAVESCOT            3
#define MODENBR                     4

static const char *         modetab[MODENBR] = { "load", "geom_load_scot", "geom_load_habo", "geom_save_scot" };
static const char *         nametab[MODENBR] = { "SCOTCH_meshLoad", "SCOTCH_meshGeomLoadScot", "SCOTCH_meshGeomLoadHabo", "SCOTCH_meshGeomSaveScot" };

/* This routine loads the given file into
** the given mesh handle, with the routine
** of the given mode.
** It returns:
** - 0   : if the mesh has been loaded.
** - !0  : on error.
*/

static
int
meshFileLoad (
const int                   modeval,
SCOTCH_Mesh * const         meshptr,
SCOTCH_Geom * const         geomptr,
const char * const          nameptr)
{
  FILE *              fileptr;
  int                 o;

  if ((fileptr = fopen (nameptr, "r")) == NULL) {
    SCOTCH_errorPrint ("meshFileLoad: cannot open file");
    exit (EXIT_FAILURE);
  }
  switch (modeval) {
    case MODEGEOMLOADSCOT :
      o = SCOTCH_meshGeomLoadScot (meshptr, geomptr, fileptr, NULL, NULL);
      break;
    case MODEGEOMLOADHABO :
      o = SCOTCH_meshGeomLoadHabo (meshptr, geomptr, fileptr, NULL, "0");
      break;
    default :
      o = SCOTCH_meshLoad (meshptr, fileptr, -1);
  }
  fclose (fileptr);

  return (o);
}

/* This routine reads the whole of a small
** file into the given buffer.
** It returns:
** - >= 0  : number of bytes read.
*/

static
size_t
fileRead (
const char * const          nameptr,
char * const                bufftab,
const size_t                buffsiz)
{
  FILE *              fileptr;
  size_t              buffnbr;

  if ((fileptr = fopen (nameptr, "r")) == NULL) {
    SCOTCH_errorPrint ("fileRead: cannot open file");
    exit (EXIT_FAILURE);
  }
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
  SCOTCH_Mesh         meshdat;                    /* The mesh                             */
  SCOTCH_Mesh         bmshdat;                    /* The handle that binds it to a context */
  SCOTCH_Mesh         rmshdat;                    /* Reference mesh, never bound          */
  SCOTCH_Geom         geomdat;
  SCOTCH_Geom         rgeodat;
  SCOTCH_Num          sizetab[3];
  SCOTCH_Num          rsiztab[3];
  int                 modeval;

  SCOTCH_errorProg (argv[0]);

  modeval = MODENBR;
  if (argc == 3) {
    for (modeval = 0; modeval < MODENBR; modeval ++) {
      if (strcmp (argv[1], modetab[modeval]) == 0)
        break;
    }
  }
  if (modeval >= MODENBR) {
    SCOTCH_errorPrint ("usage: %s load|geom_load_scot|geom_load_habo|geom_save_scot file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_contextInit (&contdat) != 0) ||
      (SCOTCH_meshInit    (&meshdat) != 0) ||
      (SCOTCH_meshInit    (&rmshdat) != 0) ||
      (SCOTCH_geomInit    (&geomdat) != 0) ||
      (SCOTCH_geomInit    (&rgeodat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize structures");
    exit (EXIT_FAILURE);
  }

  if (meshFileLoad ((modeval != MODEGEOMSAVESCOT) ? modeval : MODELOAD, &rmshdat, &rgeodat, argv[2]) != 0) { /* What the file holds */
    SCOTCH_errorPrint ("main: cannot load reference mesh");
    exit (EXIT_FAILURE);
  }
  SCOTCH_meshSize (&rmshdat, &rsiztab[0], &rsiztab[1], &rsiztab[2]);
  if ((rsiztab[0] <= 0) || (rsiztab[1] <= 0) || (rsiztab[2] <= 0)) {
    SCOTCH_errorPrint ("main: reference mesh is empty");
    exit (EXIT_FAILURE);
  }

  if (modeval != MODEGEOMSAVESCOT) {              /* Load through the bound handle */
    if (SCOTCH_contextBindMesh (&contdat, &meshdat, &bmshdat) != 0) {
      SCOTCH_errorPrint ("main: cannot bind mesh to context");
      exit (EXIT_FAILURE);
    }
    if (meshFileLoad (modeval, &bmshdat, &geomdat, argv[2]) != 0) {
      SCOTCH_errorPrint ("main: cannot load mesh through its bound handle");
      exit (EXIT_FAILURE);
    }

    SCOTCH_meshSize (&meshdat, &sizetab[0], &sizetab[1], &sizetab[2]);
    if (memcmp (sizetab, rsiztab, sizeof (sizetab)) != 0) {
      SCOTCH_errorPrint ("main: after %s() on its bound handle, the mesh has %ld elements, %ld nodes and %ld arcs, not %ld, %ld and %ld",
                         nametab[modeval], (long) sizetab[0], (long) sizetab[1], (long) sizetab[2],
                         (long) rsiztab[0], (long) rsiztab[1], (long) rsiztab[2]);
      exit (EXIT_FAILURE);
    }
  }
  else {                                          /* Save through the bound handle */
    static char         bufftab[2][4096];
    size_t              buffnbr[2];
    FILE *              fileptr;
    int                 o;

    if (meshFileLoad (MODELOAD, &meshdat, &geomdat, argv[2]) != 0) {
      SCOTCH_errorPrint ("main: cannot load mesh");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_contextBindMesh (&contdat, &meshdat, &bmshdat) != 0) {
      SCOTCH_errorPrint ("main: cannot bind mesh to context");
      exit (EXIT_FAILURE);
    }

    if ((fileptr = fopen ("mesh.msh", "w")) == NULL) { /* What saving the mesh writes */
      SCOTCH_errorPrint ("main: cannot open file (1)");
      exit (EXIT_FAILURE);
    }
    o = SCOTCH_meshGeomSaveScot (&meshdat, &geomdat, fileptr, NULL, NULL);
    fclose (fileptr);
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot save mesh");
      exit (EXIT_FAILURE);
    }

    if ((fileptr = fopen ("bound.msh", "w")) == NULL) {
      SCOTCH_errorPrint ("main: cannot open file (2)");
      exit (EXIT_FAILURE);
    }
    o = SCOTCH_meshGeomSaveScot (&bmshdat, &geomdat, fileptr, NULL, NULL);
    fclose (fileptr);
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot save mesh through its bound handle");
      exit (EXIT_FAILURE);
    }

    buffnbr[0] = fileRead ("mesh.msh",  bufftab[0], sizeof (bufftab[0]));
    buffnbr[1] = fileRead ("bound.msh", bufftab[1], sizeof (bufftab[1]));
    if ((buffnbr[0] == 0) || (buffnbr[0] >= sizeof (bufftab[0]))) {
      SCOTCH_errorPrint ("main: invalid saved mesh file");
      exit (EXIT_FAILURE);
    }
    if ((buffnbr[1] != buffnbr[0]) ||
        (memcmp (bufftab[1], bufftab[0], buffnbr[0]) != 0)) {
      SCOTCH_errorPrint ("main: SCOTCH_meshGeomSaveScot() on the bound handle of a mesh of %ld elements and %ld nodes wrote %ld bytes that are not the %ld bytes of the mesh",
                         (long) rsiztab[0], (long) rsiztab[1], (long) buffnbr[1], (long) buffnbr[0]);
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_geomExit    (&rgeodat);
  SCOTCH_geomExit    (&geomdat);
  SCOTCH_meshExit    (&rmshdat);
  SCOTCH_meshExit    (&meshdat);
  SCOTCH_contextExit (&contdat);

  exit (EXIT_SUCCESS);
}
