/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  A stand-in for the ESMUMPSF() routine of libesmumps, linked into
**  the test_esmumps program of a Scotch tree in place of the real one
**  (see check.sh). It computes nothing: it returns in ncmpa the status
**  that the ESMUMPSF_STATUS environment variable holds, the way the
**  real routine returns the status of esmumps(), and says so.
*/

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

void
ESMUMPSF (
const SCOTCH_Num * const    n,
const SCOTCH_Num * const    iwlen,
SCOTCH_Num * const          petab,
const SCOTCH_Num * const    pfree,
SCOTCH_Num * const          lentab,
SCOTCH_Num * const          iwtab,
SCOTCH_Num * const          nvtab,
SCOTCH_Num * const          elentab,
SCOTCH_Num * const          lasttab,
SCOTCH_Num * const          ncmpa)
{
  const char *        statptr;

  statptr = getenv ("ESMUMPSF_STATUS");
  *ncmpa  = (SCOTCH_Num) ((statptr != NULL) ? atoll (statptr) : 0);

  fprintf (stderr, "STATUS: ESMUMPSF returns %lld in an integer of %d bits\n",
           (long long) *ncmpa, (int) (sizeof (SCOTCH_Num) * 8));
}
