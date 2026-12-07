/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a graph and a mapping file onto a complete graph of
**  two vertices, which may leave vertices unmapped, and checks the
**  statistics that SCOTCH_graphMapView() prints: for each string given
**  on the command line, the view must have a line that begins with it
**  (after the "M" and the tabulation that begin every line, and with
**  the other tabulations of the line read as spaces). The vertices that
**  the mapping file does not mention belong to no part: the parts, their
**  loads, their neighbors and their diameters are those of the mapped
**  vertices.
**
**  Usage: test_scotch_graph_map_view_unmapped graph_file mapping_file line_start ...
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define LINESIZ                     256

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Mapping      mappdat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        parttab;
  FILE *              fileptr;
  int                 argnum;

  SCOTCH_errorProg (argv[0]);

  if (argc < 4) {
    SCOTCH_errorPrint ("usage: %s graph_file mapping_file line_start ...", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  SCOTCH_graphSize (&grafdat, &vertnbr, NULL);
  if ((parttab = malloc ((vertnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open mapping file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphTabLoad (&grafdat, parttab, fileptr) != 0) { /* Vertices not in file are left unmapped */
    SCOTCH_errorPrint ("main: cannot load mapping");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archCmplt (&archdat, 2) != 0) {
    SCOTCH_errorPrint ("main: cannot create architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphMapInit (&grafdat, &mappdat, &archdat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mapping");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphMapView (&grafdat, &mappdat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot view mapping");
    exit (EXIT_FAILURE);
  }

  for (argnum = 3; argnum < argc; argnum ++) {
    char                linetab[LINESIZ];
    char                nametab[LINESIZ];         /* Line of the view for the same statistics */
    size_t              namesiz;                  /* Size of the first word of expected line  */
    int                 lineflag;

    namesiz    = strcspn (argv[argnum], " =");
    nametab[0] = '\0';
    lineflag   = 0;
    rewind (fileptr);
    while (fgets (linetab, LINESIZ, fileptr) != NULL) {
      char *              charptr;

      linetab[strcspn (linetab, "\n")] = '\0';
      for (charptr = linetab; *charptr != '\0'; charptr ++) {
        if (*charptr == '\t')
          *charptr = ' ';
      }
      if (strncmp (linetab, "M ", 2) != 0)
        continue;
      if (strncmp (linetab + 2, argv[argnum], strlen (argv[argnum])) == 0) {
        lineflag = 1;
        break;
      }
      if (strncmp (linetab + 2, argv[argnum], namesiz) == 0)
        strcpy (nametab, linetab + 2);
    }
    if (lineflag == 0) {
      SCOTCH_errorPrint ("main: invalid statistics \"%s\", should be \"%s\"", nametab, argv[argnum]);
      exit (EXIT_FAILURE);
    }
  }
  fclose (fileptr);

  SCOTCH_graphMapExit (&grafdat, &mappdat);
  SCOTCH_archExit     (&archdat);
  SCOTCH_graphExit    (&grafdat);
  free (parttab);

  exit (EXIT_SUCCESS);
}
