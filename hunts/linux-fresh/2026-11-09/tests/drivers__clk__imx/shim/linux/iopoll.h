/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: readl_poll_timeout as a bounded number of reads (no clock): the
** condition is re-checked after the last read, as the kernel's does. */
#ifndef SHIM_LINUX_IOPOLL_H
#define SHIM_LINUX_IOPOLL_H
#include <linux/io.h>
#include <linux/errno.h>
#define SHIM_POLL_READS 1000
#define readl_poll_timeout(addr, val, cond, sleep_us, timeout_us) ({ \
    int __pr = -ETIMEDOUT, __pi; \
    (void) (sleep_us); (void) (timeout_us); \
    for (__pi = 0; __pi < SHIM_POLL_READS; __pi++) { \
      (val) = readl (addr); \
      if (cond) { __pr = 0; break; } \
    } \
    __pr; })
#define readl_poll_timeout_atomic readl_poll_timeout
#endif
