/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  A wrapper of esmumpsv(), linked into the test program of libesmumps
**  with "--wrap=esmumpsv" (see check.sh): it says that the routine is
**  called, and calls it.
*/

#include <stdint.h>
#include <stdio.h>

#include "scotch.h"

int                         __real_esmumpsv     (const SCOTCH_Num, const SCOTCH_Num, SCOTCH_Num * const, const SCOTCH_Num, SCOTCH_Num * const, SCOTCH_Num * const, SCOTCH_Num * const, SCOTCH_Num * const, SCOTCH_Num * const);

int
__wrap_esmumpsv (
const SCOTCH_Num            n,
const SCOTCH_Num            iwlen,
SCOTCH_Num * const          pe,
const SCOTCH_Num            pfree,
SCOTCH_Num * const          len,
SCOTCH_Num * const          iw,
SCOTCH_Num * const          nv,
SCOTCH_Num * const          elen,
SCOTCH_Num * const          last)
{
  fprintf (stderr, "CALLED: esmumpsv\n");
  fflush  (stderr);

  return (__real_esmumpsv (n, iwlen, pe, pfree, len, iw, nv, elen, last));
}
