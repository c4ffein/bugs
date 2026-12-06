/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for <linux/mm_types.h>.  block/partitions/amiga.c includes it but
** uses nothing from it directly: the one mm object it touches, struct folio,
** is only ever handled through check.h's Sector and put_dev_sector(), which
** shim/linux/pagemap.h covers.  Deliberately empty.
*/
#ifndef HUNT_SHIM_LINUX_MM_TYPES_H
#define HUNT_SHIM_LINUX_MM_TYPES_H
#endif
