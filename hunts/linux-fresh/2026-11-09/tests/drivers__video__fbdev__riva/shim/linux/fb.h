/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rivafb.h includes <linux/fb.h>; nv_driver.c needs none of it, only
** struct mutex (a member of struct riva_par). */
#ifndef RIVA_SHIM_FB_H
#define RIVA_SHIM_FB_H
#include <linux/kernel.h>
struct mutex { int dummy; };
#endif
