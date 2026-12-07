/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This module stands for METIS_PartMeshDual() as a Fortran program
**  calls it. Linked into a test program, it is called in place of the
**  routine of the library: it calls the library, then spoils the one
**  result that the environment variable SPOIL names, so as to see
**  whether the test program looks at that result.
**
**    SPOIL=objval : the objective value is negative, as after an error
**    SPOIL=epart  : the first element belongs to part baseval + nparts
**    SPOIL=npart  : the last node belongs to part baseval - 1
**    not set      : nothing is changed
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"
#include "metis.h"

void
metis_partmeshdual_ (
const SCOTCH_Num * const    ne,
const SCOTCH_Num * const    nn,
const SCOTCH_Num * const    eptr,
const SCOTCH_Num * const    eind,
const SCOTCH_Num * const    vwgt,
const SCOTCH_Num * const    vsize,
const SCOTCH_Num * const    ncommon,
const SCOTCH_Num * const    nparts,
const double * const        tpwgts,
const SCOTCH_Num * const    options,
SCOTCH_Num * const          objval,
SCOTCH_Num * const          epart,
SCOTCH_Num * const          npart)
{
  const char *        spoilptr;
  SCOTCH_Num          baseval;

  SCOTCH_METIS_PartMeshDual (ne, nn, eptr, eind, vwgt, vsize, ncommon, nparts, tpwgts, options, objval, epart, npart);

  if ((spoilptr = getenv ("SPOIL")) == NULL)
    return;

  baseval = options[METIS_OPTION_NUMBERING];
  if (strcmp (spoilptr, "objval") == 0)
    *objval = -1;
  else if (strcmp (spoilptr, "epart") == 0)
    epart[0] = baseval + *nparts;
  else if (strcmp (spoilptr, "npart") == 0)
    npart[*nn - 1] = baseval - 1;
  else {
    fprintf (stderr, "spoil_part_mesh_dual: SPOIL is objval, epart or npart\n");
    exit (2);
  }
}
