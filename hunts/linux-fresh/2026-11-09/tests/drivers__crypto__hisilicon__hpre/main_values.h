/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Value / string generators shared by the hpre_main debugfs-write tests. */
#ifndef HPRE_MAIN_VALUES_H
#define HPRE_MAIN_VALUES_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "hegel_c.h"

/* A u64 that often has interesting low 32 bits and, as often, nonzero high bits:
** mode 0: tiny (0..3); 1: any u32; 2: high word nonzero, low word tiny; 3: any u64. */
static inline uint64_t
hmv_draw_u64 (hegel_testcase *tc)
{
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:
    return (uint64_t)hegel_draw_int (tc, 0, 3);
  case 1:
    return hegel_draw_u64 (tc, 0, UINT32_MAX);
  case 2: {
    uint64_t hi = hegel_draw_u64 (tc, 1, UINT32_MAX);
    uint64_t lo = (uint64_t)hegel_draw_int (tc, 0, 3);
    return (hi << 32) | lo;
  }
  default:
    return hegel_draw_u64 (tc, 0, UINT64_MAX);
  }
}

/* Format v the ways kstrtoul(.., 0, ..) accepts: decimal, 0x hex (either case), 0 octal;
** optional leading '+', optional single trailing '\n'.  Returns the length. */
static inline int
hmv_format (hegel_testcase *tc, uint64_t v, char *buf, size_t cap)
{
  int style = hegel_draw_int (tc, 0, 3);
  int plus = hegel_draw_int (tc, 0, 4) == 0;
  int nl = hegel_draw_bool (tc);
  const char *pre = plus ? "+" : "";
  const char *suf = nl ? "\n" : "";
  int n;

  switch (style) {
  case 0:  n = snprintf (buf, cap, "%s%llu%s", pre, (unsigned long long)v, suf); break;
  case 1:  n = snprintf (buf, cap, "%s0x%llx%s", pre, (unsigned long long)v, suf); break;
  case 2:  n = snprintf (buf, cap, "%s0X%llX%s", pre, (unsigned long long)v, suf); break;
  default: n = snprintf (buf, cap, "%s0%llo%s", pre, (unsigned long long)v, suf); break;
  }
  return n;
}

#endif /* HPRE_MAIN_VALUES_H */
