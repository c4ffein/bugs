/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/string.h>, ahead of tools/include's on the path:
** crypto/cmac.c only needs memset, and the tools version also redeclares
** strlcpy and defines strscpy as strcpy, neither of which is wanted here. */
#ifndef HEGEL_CMAC_STRING_H
#define HEGEL_CMAC_STRING_H

#include <string.h>
#include <linux/types.h>        /* tools/include: size_t, u8 */

#endif /* HEGEL_CMAC_STRING_H */
