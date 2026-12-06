/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for <linux/scatterlist.h>.
**
** include/linux/mpi.h includes it only to name `struct scatterlist *` in the
** prototypes of mpi_read_raw_from_sgl() and mpi_write_to_sgl(), neither of
** which this module compiles or calls.  An incomplete type is all those
** prototypes need.
*/
#ifndef HEGEL_SHIM_LINUX_SCATTERLIST_H
#define HEGEL_SHIM_LINUX_SCATTERLIST_H

struct scatterlist;

#endif /* HEGEL_SHIM_LINUX_SCATTERLIST_H */
