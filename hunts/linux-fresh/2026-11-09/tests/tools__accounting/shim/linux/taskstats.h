/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The tools were written against the v7.4 uapi <linux/taskstats.h>
** (TASKSTATS_VERSION 17); the system copy is older.  Forward to the
** checkout's header (path from the Makefile), with the system's own
** <linux/types.h> / <linux/time_types.h> underneath it. */
#ifndef ACCT_SHIM_TASKSTATS_H
#define ACCT_SHIM_TASKSTATS_H
#include ACCT_KERNEL_TASKSTATS_H
#endif
