/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** <linux/mpi.h> for userspace: forwards to the kernel's own
** include/linux/mpi.h (nothing is copied from it), after providing the three
** things that header takes from its environment:
**
**   - BITS_PER_LONG, from tools/include/asm-generic/bitsperlong.h
**     (BITS_PER_MPI_LIMB and BYTES_PER_MPI_LIMB are defined from it);
**   - `ulong`, used by the prototype of mpi_cmp_ui().  glibc's <sys/types.h>
**     has it under _DEFAULT_SOURCE; the typedef below repeats it with the
**     same type (allowed in C11) so the build does not depend on that;
**   - <linux/scatterlist.h>, which shim/linux/scatterlist.h stands in for.
**
** The Makefile passes the header's path as KERNEL_LINUX_MPI_H, so that
** $(KERNEL)/include never has to be on the include path; the relative path
** is the same file, for a build that does not go through the Makefile.
*/
#ifndef HEGEL_SHIM_LINUX_MPI_H
#define HEGEL_SHIM_LINUX_MPI_H

#include <stdint.h>
#include <sys/types.h>
#include <linux/types.h>
#include <asm-generic/bitsperlong.h>

typedef unsigned long ulong;

#ifdef KERNEL_LINUX_MPI_H
#include KERNEL_LINUX_MPI_H
#else
#include "../../../../../inspiration/targets/linux-fresh@v7.4-rc2/include/linux/mpi.h"
#endif

#endif /* HEGEL_SHIM_LINUX_MPI_H */
