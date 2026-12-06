/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for <linux/mm.h>.  crypto/tea.c includes it and uses nothing
** from it.  The tools/include version cannot be used: it includes
** <linux/mmzone.h>, which tools/include does not have.
*/
#ifndef HEGEL_SHIM_LINUX_MM_H
#define HEGEL_SHIM_LINUX_MM_H

#endif /* HEGEL_SHIM_LINUX_MM_H */
