/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Shared by the tests of lib/math/cordic.c (Linux v7.4-rc2).
**
** Including this header compiles the kernel file into the test's
** translation unit: cordic_calc_iq () and, through <linux/cordic.h>,
** struct cordic_iq and the CORDIC_FIXED / CORDIC_FLOAT macros.  The libc
** headers and hegel_c.h come first, so the helper macros tools/include's
** <linux/types.h> defines (__force, __cold, ...) never reach them.
**
** What the tests take as the contract (include/linux/cordic.h:41-54):
** theta is an angle in whole degrees; the result is (i, q) =
** 2^16 * (cos theta, sin theta); theta outside -180..180 is "converted
** before doing the actual calculation".
*/
#ifndef CORDIC_T_COMMON_H
#define CORDIC_T_COMMON_H

#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#include "hegel_c.h"

#if !defined (KERNEL_CORDIC_C) || !defined (KERNEL_CORDIC_H)
#error "KERNEL_CORDIC_C / KERNEL_CORDIC_H are not set: build with this module's Makefile"
#endif

/* The code under test.  Its two includes resolve to shim/linux/module.h
** and shim/linux/cordic.h (which forwards to the kernel's header). */
#include KERNEL_CORDIC_C

#define CORDIC_T_PI 3.14159265358979323846

/* Largest |theta|, in degrees, for which the range conversion at
** cordic.c:58-61 stays inside s32: theta << 16 needs |theta| <= 32767, and
** the sum with 180 << 16 needs theta + 180 <= 32767.  (The negative side
** reaches one further, -32588; the tests use the symmetric range.)  Every
** in-tree caller stays below half of it: the largest angle one passes is
** 15042 (brcmsmac phy_n.c:23057-23064 with f_kHz 21000 and phy_bw 164:
** rot 46, 328 samples; with phy_bw 160 it is 319 * 47 = 14993). */
#define CORDIC_T_SAFE_MAX 32587

/* The angles in-tree callers pass, with room: they start at 0 and add a
** per-sample rotation without ever wrapping (see above). */
#define CORDIC_T_CALLER_MAX 16000

/* How far a component may be from 2^16 * cos / sin, in units of the result.
** Derived, not measured (nothing was run when this was written):
**   - each of iterations 1..17 drops less than one unit from each
**     component (the two `>> iter`), a vector of length < sqrt (2); the
**     iterations after it stretch it by at most
**     prod (j = 2..17) sqrt (1 + 4^-j) = 1.0415; 17 of them: < 25.04;
**   - the start value 39797 times the 18-iteration gain 1.6467602581 is
**     65536.12 instead of 65536: 0.12;
**   - the angle reached differs from theta by at most the last table
**     entry (29, the table satisfies arctan[k] <= sum of the later entries
**     + 29 for every k) plus the table's rounding (18 * 0.5), 38 / 65536
**     of a degree: 0.67 on a radius of 65536.
** Sum: under 26.  32 leaves room for a slip in the above while still
** catching anything a caller would see (a wrong quadrant or sign, a table
** entry off, an iteration lost: thousands of units to tens). */
#define CORDIC_T_TOL 32

/* 2^16 * cos (deg) and 2^16 * sin (deg) from libm.  The angle is reduced
** in integers first, so the double holds the reduced angle exactly. */
static inline double cordic_t_ref_i (int64_t deg)
{
  return 65536.0 * cos ((double) (deg % 360) * CORDIC_T_PI / 180.0);
}

static inline double cordic_t_ref_q (int64_t deg)
{
  return 65536.0 * sin ((double) (deg % 360) * CORDIC_T_PI / 180.0);
}

/* ceil (x / 90) and floor (x / 90) for any int but INT_MIN. */
static inline int cordic_t_ceil_div90 (int x)
{
  return (x >= 0) ? (x / 90) + ((x % 90) != 0) : -((-x) / 90);
}

static inline int cordic_t_floor_div90 (int x)
{
  return (x >= 0) ? x / 90 : -(((-x) / 90) + (((-x) % 90) != 0));
}

/* An angle in [lo, hi] (needs hi - lo >= 182), from one of three classes:
** anywhere; a quarter turn (where the code changes quadrant, cordic.c:63-69)
** or one degree either side of it; within 3 degrees of an end of the range. */
static inline s32 cordic_t_draw_theta (hegel_testcase *tc, s32 lo, s32 hi)
{
  int cls = hegel_draw_int (tc, 0, 2);

  if (cls == 1) {
    int kmin = cordic_t_ceil_div90 (lo + 1);
    int kmax = cordic_t_floor_div90 (hi - 1);
    int k    = hegel_draw_int (tc, kmin, kmax);
    int d    = hegel_draw_int (tc, -1, 1);
    return 90 * k + d;
  }
  if (cls == 2) {
    bool top = hegel_draw_bool (tc);
    int  e   = hegel_draw_int (tc, 0, 3);
    return top ? hi - e : lo + e;
  }
  return hegel_draw_int (tc, lo, hi);
}

#endif /* CORDIC_T_COMMON_H */
