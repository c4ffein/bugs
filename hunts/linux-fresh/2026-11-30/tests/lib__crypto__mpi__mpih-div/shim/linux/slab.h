/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for <linux/slab.h>.
**
** lib/crypto/mpi/mpi-internal.h includes <linux/slab.h>, but none of the
** kernel files this module compiles (mpih-div.c, mpih-cmp.c,
** generic_mpih-add1.c, generic_mpih-sub1.c, generic_mpih-mul3.c) allocates
** or frees anything, so this header declares nothing.  It shadows
** tools/include/linux/slab.h on purpose: that one drags in the gfp and
** kmem_cache machinery, which these files have no use for.
**
** If a kernel file that calls kmalloc / kfree is ever added to common.h,
** this shim must grow exact-size malloc / free wrappers first.
*/
#ifndef HEGEL_SHIM_LINUX_SLAB_H
#define HEGEL_SHIM_LINUX_SLAB_H

#endif /* HEGEL_SHIM_LINUX_SLAB_H */
