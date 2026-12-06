/* SPDX-License-Identifier: GPL-2.0 */
/*
** Modified for hegel-c (2026-11-30): not the kernel's <linux/seq_buf.h>.  A
** userspace stand-in reduced to struct seq_buf and the calls
** block/partitions/check.h and amiga.c make (seq_buf_printf, seq_buf_puts),
** plus the two the harness needs to set a buffer up and read it back the way
** block/partitions/core.c does (seq_buf_init, seq_buf_str).  The definitions
** are the test harness's (common.h), written against lib/seq_buf.c's
** documented behaviour: append if it fits with its NUL, else mark overflow.
** SPDX-FileCopyrightText: Linux kernel authors (include/linux/seq_buf.h)
** SPDX-FileCopyrightText: 2026 c4ffein
*/
#ifndef HUNT_SHIM_LINUX_SEQ_BUF_H
#define HUNT_SHIM_LINUX_SEQ_BUF_H

#include <stddef.h>

struct seq_buf {
	char			*buffer;
	size_t			size;
	size_t			len;
};

void seq_buf_init(struct seq_buf *s, char *buf, unsigned int size);
int seq_buf_printf(struct seq_buf *s, const char *fmt, ...);
int seq_buf_puts(struct seq_buf *s, const char *str);
const char *seq_buf_str(struct seq_buf *s);

#endif
