/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* WARN_ON / BUG_ON reached from a test input is a finding: fail the case. */
#ifndef UR_SHIM_BUG_H
#define UR_SHIM_BUG_H
#include <stdlib.h>
void hegel_fail (const char * msg);
#define WARN_ON(cond) \
  ({ int __ur_w = !!(cond); \
     if (__ur_w) hegel_fail ("WARN_ON(" #cond ") reached at " __FILE__); \
     __ur_w; })
#define WARN_ON_ONCE(cond) WARN_ON (cond)
#define BUG_ON(cond) do { if (cond) abort (); } while (0)
#endif
