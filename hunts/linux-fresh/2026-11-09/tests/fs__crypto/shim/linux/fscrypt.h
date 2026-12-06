/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* the real kernel header, from the checkout, with CONFIG_FS_ENCRYPTION on */
#ifndef CONFIG_FS_ENCRYPTION
#define CONFIG_FS_ENCRYPTION 1
#endif
#include <kshim.h>
#include <include/linux/fscrypt.h>
