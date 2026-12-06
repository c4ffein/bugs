/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef RIVA_SHIM_DELAY_H
#define RIVA_SHIM_DELAY_H
#define mdelay(n) ((void) (n))
#define udelay(n) ((void) (n))
#define msleep(n) ((void) (n))
#endif
