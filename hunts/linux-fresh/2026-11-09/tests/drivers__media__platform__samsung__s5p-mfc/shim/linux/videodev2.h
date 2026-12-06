/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* shim for <linux/videodev2.h>: the kernel checkout's own uapi header (the
** system copy is older and lacks formats/controls the v7.4 driver uses).
** KUAPI_VIDEODEV2 is a string literal path set by the Makefile. */
#ifndef MFC_SHIM_VIDEODEV2_H
#define MFC_SHIM_VIDEODEV2_H
#include "../kshim.h"
#include KUAPI_VIDEODEV2
#endif
