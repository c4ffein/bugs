/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* <linux/hisi_acc_qm.h>: the shims first, then the REAL header from the kernel checkout
** (resolved through -I$(KERNEL) as include/linux/hisi_acc_qm.h), so the struct layouts and
** the static inline module-param setters (vfs_num_set, mode_set) are the kernel's own. */
#ifndef KSHIM_HISI_ACC_QM_WRAPPER_H
#define KSHIM_HISI_ACC_QM_WRAPPER_H
#include <hpre_main_kshim.h>
#include "include/linux/hisi_acc_qm.h"
#endif
