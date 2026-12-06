/* SPDX-License-Identifier: GPL-2.0 */
/*
** Modified for hegel-c (2026-11-30): not the kernel's <linux/pagemap.h>.  A
** userspace stand-in holding the one declaration block/partitions/check.h
** needs from it, folio_put() (include/linux/mm.h in the kernel), so that
** put_dev_sector() compiles unchanged.  The definition is the test harness's
** (common.h): it counts references instead of managing pages.
** SPDX-FileCopyrightText: Linux kernel authors (include/linux/mm.h)
** SPDX-FileCopyrightText: 2026 c4ffein
*/
#ifndef HUNT_SHIM_LINUX_PAGEMAP_H
#define HUNT_SHIM_LINUX_PAGEMAP_H

struct folio;

void folio_put(struct folio *folio);

#endif
