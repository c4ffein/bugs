/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* stand-in for <linux/comedi.h>: the kernel's own uapi header, reached
** through the kernel root on the include path (-I$(KERNEL)). */
#ifndef SHIM_B_LINUX_COMEDI_H
#define SHIM_B_LINUX_COMEDI_H
#include <kshim_b.h>
#include <include/uapi/linux/comedi.h>
#endif
