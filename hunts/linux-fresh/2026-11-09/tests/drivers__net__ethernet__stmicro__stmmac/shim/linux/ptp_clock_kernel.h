/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/ptp_clock_kernel.h>. */
#ifndef KSHIM_LINUX_PTP_CLOCK_KERNEL_H
#define KSHIM_LINUX_PTP_CLOCK_KERNEL_H
#include <kshim.h>

struct ptp_clock_info {
  int (*gettimex64) (struct ptp_clock_info *ptp, struct timespec64 *ts,
                     struct ptp_system_timestamp *sts);
};

enum ptp_clock_events { PTP_CLOCK_ALARM, PTP_CLOCK_EXTTS, PTP_CLOCK_PPS };

struct ptp_clock_event {
  int type;
  int index;
  u64 timestamp;
};

/* Counted so a test can see how many events were reported. */
static unsigned long kshim_ptp_events;
static inline void ptp_clock_event (struct ptp_clock *c, struct ptp_clock_event *e)
{
  (void)c; (void)e;
  kshim_ptp_events++;
}
#define ptp_read_system_prets(sts)  do { (void)(sts); } while (0)
#define ptp_read_system_postts(sts) do { (void)(sts); } while (0)
#endif
