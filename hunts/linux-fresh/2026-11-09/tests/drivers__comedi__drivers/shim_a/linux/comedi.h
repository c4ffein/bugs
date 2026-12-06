/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* H10.a shim: the kernel's uapi comedi.h, found through -I$(KERNEL). */
#ifndef NIR_SHIM_LINUX_COMEDI_H
#define NIR_SHIM_LINUX_COMEDI_H
#ifndef __user
#define __user
#endif
#include "include/uapi/linux/comedi.h"
#endif
