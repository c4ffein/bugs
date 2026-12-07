/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  Forced overflow for bgraph_bipart_df.c, which
**  bgraph_bipart_df_overflow.sh compiles with "-include" of this file:
**  the overflow test of bgraphBipartDfLoop(), "if (isnan (diffval))",
**  is made true for the first vertex of thread 0 in the first pass, as
**  if the diffusion values had overflowed there. No input is known to
**  make them overflow.
**
**  The macro reads the local variables of bgraphBipartDfLoop() by their
**  names: a version of the routine that has other names does not
**  compile, and the script then says that it cannot run.
*/

#include <math.h>                                 /* Before the routine does, so that isnan() is no longer redefined */

#undef isnan
#define isnan(x)                    (((thrdnum == 0) && (passnum == loopptr->passnbr) && (vertnum == vertbas)) || __builtin_isnan (x))
