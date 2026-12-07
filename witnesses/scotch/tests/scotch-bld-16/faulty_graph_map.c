/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  Wrappers for test_scotch_graph_map, linked with "--wrap" (see
**  ../_common/check_test_program_fault.sh): mapping routines that
**  return 0 and a mapping which is not valid. The fault is put once,
**  in the result of the first call that it fits. A program which then
**  calls another mapping routine has not seen it.
**
**  FAULT=unmapped          : SCOTCH_graphMapCompute() leaves every
**                            vertex unmapped (-1)
**  FAULT=fixed-moved       : SCOTCH_graphMapFixedCompute() moves a
**                            fixed vertex to the part of another one
**  FAULT=terminal-variable : SCOTCH_graphMapCompute(), on a
**                            variable-sized architecture, maps a
**                            vertex onto a number which is not that
**                            of a terminal domain
**  FAULT=terminal-fixed    : SCOTCH_graphMapCompute(), on an
**                            architecture of fixed size, maps a
**                            vertex onto the number that follows
**                            that of the last terminal domain
**  FAULT=none              : nothing is changed
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define FAULTMAPPNBR                8

int                         __real_SCOTCH_graphMapInit (const SCOTCH_Graph * const, SCOTCH_Mapping * const, const SCOTCH_Arch * const, SCOTCH_Num * const);
int                         __real_SCOTCH_graphMapCompute (SCOTCH_Graph * const, SCOTCH_Mapping * const, SCOTCH_Strat * const);
int                         __real_SCOTCH_graphMapFixedCompute (SCOTCH_Graph * const, SCOTCH_Mapping * const, SCOTCH_Strat * const);
int                         __real_SCOTCH_graphRemapCompute (SCOTCH_Graph * const, SCOTCH_Mapping * const, SCOTCH_Mapping * const, const double, const SCOTCH_Num *, SCOTCH_Strat * const);
int                         __real_SCOTCH_graphRemapFixedCompute (SCOTCH_Graph * const, SCOTCH_Mapping * const, SCOTCH_Mapping * const, const double, const SCOTCH_Num *, SCOTCH_Strat * const);
int                         __real_SCOTCH_graphMapSave (const SCOTCH_Graph * const, const SCOTCH_Mapping * const, FILE * const);

static struct FaultMapp_ {                        /* What SCOTCH_graphMapInit() was given */
  const SCOTCH_Mapping *    mappptr;
  SCOTCH_Arch *             archptr;
  SCOTCH_Num *              parttab;
} faultmapptab[FAULTMAPPNBR];
static int                  faultmappnbr = 0;
static int                  faultflag = 0;        /* Set once the fault is in */

static
struct FaultMapp_ *
faultMapp (
const SCOTCH_Mapping * const  mappptr)
{
  int                 mappnum;

  for (mappnum = 0; mappnum < faultmappnbr; mappnum ++) {
    if (faultmapptab[mappnum].mappptr == mappptr)
      return (&faultmapptab[mappnum]);
  }
  return (NULL);
}

static
int
faultIs (
const char * const          namestr)
{
  const char *        faultstr;

  faultstr = getenv ("FAULT");
  return ((faultflag == 0) && (faultstr != NULL) && (strcmp (faultstr, namestr) == 0));
}

/* Called at the start of every wrapper: once
** the fault is in, the program is past its
** check of the mapping.
*/

static
void
faultPassed (
const char * const          namestr)
{
  if (faultflag == 1) {
    fprintf (stderr, "PASSED: %s() is called next\n", namestr);
    faultflag = 2;
  }
}

int
__wrap_SCOTCH_graphMapInit (
const SCOTCH_Graph * const  grafptr,
SCOTCH_Mapping * const      mappptr,
const SCOTCH_Arch * const   archptr,
SCOTCH_Num * const          parttab)
{
  struct FaultMapp_ * faulptr;

  faultPassed ("SCOTCH_graphMapInit");
  if (((faulptr = faultMapp (mappptr)) == NULL) && (faultmappnbr < FAULTMAPPNBR))
    faulptr = &faultmapptab[faultmappnbr ++];
  if (faulptr != NULL) {
    faulptr->mappptr = mappptr;
    faulptr->archptr = (SCOTCH_Arch *) archptr;
    faulptr->parttab = parttab;
  }

  return (__real_SCOTCH_graphMapInit (grafptr, mappptr, archptr, parttab));
}

int
__wrap_SCOTCH_graphMapCompute (
SCOTCH_Graph * const        grafptr,
SCOTCH_Mapping * const      mappptr,
SCOTCH_Strat * const        straptr)
{
  struct FaultMapp_ * faulptr;
  SCOTCH_ArchDom      domndat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          archsiz;
  int                 o;

  faultPassed ("SCOTCH_graphMapCompute");
  o = __real_SCOTCH_graphMapCompute (grafptr, mappptr, straptr);

  SCOTCH_graphSize (grafptr, &vertnbr, NULL);
  if ((o != 0) || ((faulptr = faultMapp (mappptr)) == NULL) || (faulptr->parttab == NULL) || (vertnbr < 6))
    return (o);

  if (faultIs ("unmapped")) {
    memset (faulptr->parttab, ~0, vertnbr * sizeof (SCOTCH_Num));
    fprintf (stderr, "FAULT: SCOTCH_graphMapCompute() leaves every vertex unmapped\n");
    faultflag = 1;
  }
  else if (faultIs ("terminal-variable") &&
           (SCOTCH_archVar (faulptr->archptr) != 0) &&
           (SCOTCH_archDomTerm (faulptr->archptr, &domndat, 0) != 0)) { /* If architecture has no terminal domain 0 */
    faulptr->parttab[5] = 0;
    fprintf (stderr, "FAULT: SCOTCH_graphMapCompute() maps a vertex onto 0, not a terminal domain of the variable-sized architecture\n");
    faultflag = 1;
  }
  else if (faultIs ("terminal-fixed") &&
           (SCOTCH_archVar (faulptr->archptr) == 0)) {
    archsiz = SCOTCH_archSize (faulptr->archptr);
    faulptr->parttab[5] = archsiz;                /* Terminal domains are numbered from 0 to (archsiz - 1) */
    fprintf (stderr, "FAULT: SCOTCH_graphMapCompute() maps a vertex onto %ld, in an architecture of %ld terminal domains\n", (long) archsiz, (long) archsiz);
    faultflag = 1;
  }

  return (o);
}

int
__wrap_SCOTCH_graphMapFixedCompute (
SCOTCH_Graph * const        grafptr,
SCOTCH_Mapping * const      mappptr,
SCOTCH_Strat * const        straptr)
{
  struct FaultMapp_ * faulptr;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          fixvnum;                    /* A fixed vertex                      */
  SCOTCH_Num          fixpval;                    /* Its part                            */
  SCOTCH_Num          othpval;                    /* The part of some other fixed vertex */
  int                 o;

  faultPassed ("SCOTCH_graphMapFixedCompute");
  fixvnum =
  fixpval =
  othpval = -1;
  SCOTCH_graphSize (grafptr, &vertnbr, NULL);
  if (((faulptr = faultMapp (mappptr)) != NULL) && (faulptr->parttab != NULL)) {
    for (vertnum = 0; vertnum < vertnbr; vertnum ++) { /* Before the call, the part array holds the fixed vertices */
      SCOTCH_Num          partval;

      partval = faulptr->parttab[vertnum];
      if (partval < 0)
        continue;
      if (fixvnum < 0) {
        fixvnum = vertnum;
        fixpval = partval;
      }
      else if (partval != fixpval) {
        othpval = partval;
        break;
      }
    }
  }

  o = __real_SCOTCH_graphMapFixedCompute (grafptr, mappptr, straptr);

  if ((o == 0) && (othpval >= 0) && faultIs ("fixed-moved")) {
    faulptr->parttab[fixvnum] = othpval;
    fprintf (stderr, "FAULT: SCOTCH_graphMapFixedCompute() moves a vertex fixed to part %ld to part %ld\n", (long) fixpval, (long) othpval);
    faultflag = 1;
  }

  return (o);
}

int
__wrap_SCOTCH_graphRemapCompute (
SCOTCH_Graph * const        grafptr,
SCOTCH_Mapping * const      mappptr,
SCOTCH_Mapping * const      mapoptr,
const double                emraval,
const SCOTCH_Num *          vmlotab,
SCOTCH_Strat * const        straptr)
{
  faultPassed ("SCOTCH_graphRemapCompute");
  return (__real_SCOTCH_graphRemapCompute (grafptr, mappptr, mapoptr, emraval, vmlotab, straptr));
}

int
__wrap_SCOTCH_graphRemapFixedCompute (
SCOTCH_Graph * const        grafptr,
SCOTCH_Mapping * const      mappptr,
SCOTCH_Mapping * const      mapoptr,
const double                emraval,
const SCOTCH_Num *          vmlotab,
SCOTCH_Strat * const        straptr)
{
  faultPassed ("SCOTCH_graphRemapFixedCompute");
  return (__real_SCOTCH_graphRemapFixedCompute (grafptr, mappptr, mapoptr, emraval, vmlotab, straptr));
}

int
__wrap_SCOTCH_graphMapSave (
const SCOTCH_Graph * const    grafptr,
const SCOTCH_Mapping * const  mappptr,
FILE * const                  fileptr)
{
  faultPassed ("SCOTCH_graphMapSave");
  return (__real_SCOTCH_graphMapSave (grafptr, mappptr, fileptr));
}
