/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** <linux/bug.h> for lib/string.c: BUG_ON() and WARN_ON_ONCE() fail the test
** case instead of printing.  Both still evaluate their condition, and
** WARN_ON_ONCE() still yields it, so no check the code relies on is lost.
** The tests only pass arguments the kernel-doc allows, so either one firing
** is a finding.  (tools/include/linux/bug.h has neither macro; its
** BUILD_BUG_ON_ZERO comes from <linux/build_bug.h> here.)
**
** Needs hegel_c.h first: common.h includes it before any kernel header.
*/
#ifndef HUNT_SHIM_LINUX_BUG_H
#define HUNT_SHIM_LINUX_BUG_H

#include <linux/kernel.h>       /* its assert()-based BUG_ON, replaced below */

#undef BUG_ON
#define BUG_ON(cond) \
  do { \
    if (cond) \
      hegel_fail ("lib/string.c: BUG_ON(" #cond ") fired on valid arguments"); \
  } while (0)

#undef WARN_ON_ONCE
#define WARN_ON_ONCE(cond) \
  ({ \
    int hunt__warned = !!(cond); \
    if (hunt__warned) \
      hegel_fail ("lib/string.c: WARN_ON_ONCE(" #cond ") fired on valid arguments"); \
    hunt__warned; \
  })

#endif /* HUNT_SHIM_LINUX_BUG_H */
