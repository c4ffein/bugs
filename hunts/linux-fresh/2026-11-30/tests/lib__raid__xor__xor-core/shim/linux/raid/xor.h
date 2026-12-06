/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/raid/xor.h>.  The real header only declares
** xor_gen (); xor-core.c defines it in the translation unit every test
** builds, before any call, so nothing is declared here (no kernel text is
** reproduced).  The other stand-ins are in xor_shim.h. */
#include <xor_shim.h>
