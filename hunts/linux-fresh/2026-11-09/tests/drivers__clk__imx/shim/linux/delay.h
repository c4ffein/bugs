/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef SHIM_LINUX_DELAY_H
#define SHIM_LINUX_DELAY_H
#define udelay(n) do { (void) (n); } while (0)
#define ndelay(n) do { (void) (n); } while (0)
#define mdelay(n) do { (void) (n); } while (0)
#endif
