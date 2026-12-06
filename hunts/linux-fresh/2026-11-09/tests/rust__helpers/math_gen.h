/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared u64 generators and the __int128 oracle for the math tests. */
#ifndef RH_MATH_GEN_H
#define RH_MATH_GEN_H

#include "hegel_c.h"

typedef unsigned __int128 rh_u128;

/* A u64 with the shapes 64-bit division code cares about: anything, small,
** a power of two give or take a few, near the top. */
static uint64_t
rh_draw_u64 (hegel_testcase * tc)
{
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:
    return hegel_draw_u64 (tc, 0, UINT64_MAX);
  case 1:
    return hegel_draw_u64 (tc, 0, 1000);
  case 2: {
    int k = hegel_draw_int (tc, 0, 63);
    int delta = hegel_draw_int (tc, -3, 3);
    return ((uint64_t) 1 << k) + (uint64_t) (int64_t) delta;
  }
  default:
    return UINT64_MAX - hegel_draw_u64 (tc, 0, 1000);
  }
}

static uint64_t
rh_draw_nonzero_u64 (hegel_testcase * tc)
{
  uint64_t d = rh_draw_u64 (tc);
  return d ? d : 1;
}

#define RH_HI(x) ((unsigned long long) ((rh_u128) (x) >> 64))
#define RH_LO(x) ((unsigned long long) (uint64_t) (x))

#endif
