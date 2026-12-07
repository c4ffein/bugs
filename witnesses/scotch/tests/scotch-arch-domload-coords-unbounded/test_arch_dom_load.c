/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks the domain loading routine of an architecture,
**  archDomLoad().  Every domain of the architecture, obtained by
**  recursive bipartitioning of its first domain, is saved, loaded back
**  and compared with the original.  Then the domain of the given file,
**  which does not lie within the architecture, is loaded: it must be
**  rejected.
*/

#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE               600
#endif /* _XOPEN_SOURCE */
#ifndef __USE_XOPEN2K
#define __USE_XOPEN2K                             /* For POSIX pthread_barrier_t */
#endif /* __USE_XOPEN2K */

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/graph.h"
#include "../libscotch/arch.h"

#include "scotch.h"

/* This routine saves the given domain, loads it
** back, and recurses on its two subdomains, if any.
** It returns the number of domains it has checked.
*/

static
Anum
testDomTree (
const Arch * const          archptr,
const ArchDom * const       domnptr)
{
  ArchDom             domndat;
  ArchDom             domnsubtab[2];
  FILE *              fileptr;

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  if (archDomSave (archptr, domnptr, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save domain");
    exit (EXIT_FAILURE);
  }
  rewind (fileptr);
  memset (&domndat, 0, sizeof (ArchDom));
  if (archDomLoad (archptr, &domndat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: domain of the architecture rejected");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  if ((archDomNum  (archptr, &domndat) != archDomNum  (archptr, domnptr)) ||
      (archDomSize (archptr, &domndat) != archDomSize (archptr, domnptr))) {
    SCOTCH_errorPrint ("main: loaded domain differs from saved domain");
    exit (EXIT_FAILURE);
  }

  if (archDomBipart (archptr, domnptr, &domnsubtab[0], &domnsubtab[1]) != 0) /* If terminal domain */
    return (1);

  return (1 + testDomTree (archptr, &domnsubtab[0]) + testDomTree (archptr, &domnsubtab[1]));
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
  SCOTCH_Arch         archdat;
  ArchDom             domndat;
  FILE *              fileptr;
  char                linetab[256];
  size_t              linesiz;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s target_file invalid_domain_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (1)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archLoad (&archdat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot load architecture");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  archDomFrst (((Arch *) &archdat), &domndat);    /* Check all the domains of the architecture */
  if (testDomTree ((Arch *) &archdat, &domndat) < (Anum) (2 * SCOTCH_archSize (&archdat) - 1)) {
    SCOTCH_errorPrint ("main: invalid domain tree");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (2)");
    exit (EXIT_FAILURE);
  }
  if (fgets (linetab, 256, fileptr) == NULL) {    /* Get text of domain, for the message */
    SCOTCH_errorPrint ("main: cannot read domain");
    exit (EXIT_FAILURE);
  }
  for (linesiz = strlen (linetab); (linesiz > 0) && (linetab[linesiz - 1] == '\n'); )
    linetab[-- linesiz] = '\0';
  rewind (fileptr);

  memset (&domndat, 0, sizeof (ArchDom));
  o = archDomLoad ((Arch *) &archdat, &domndat, fileptr);
  fclose (fileptr);

  if (o == 0) {
    SCOTCH_errorPrint ("main: domain \"%s\" accepted, which is not in the \"%s\" architecture of " SCOTCH_NUMSTRING " terminals",
                       linetab, SCOTCH_archName (&archdat), SCOTCH_archSize (&archdat));
    exit (EXIT_FAILURE);
  }

  SCOTCH_archExit (&archdat);

  exit (EXIT_SUCCESS);
}
