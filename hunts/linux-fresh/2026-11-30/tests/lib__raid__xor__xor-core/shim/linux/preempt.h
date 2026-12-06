/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/preempt.h> (preempt_disable / _enable, in_task,
** softirq_count; irqs_disabled comes along): everything is in xor_shim.h. */
#include <xor_shim.h>
