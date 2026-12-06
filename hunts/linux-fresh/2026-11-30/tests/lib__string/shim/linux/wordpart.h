/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** <linux/wordpart.h> (REPEAT_BYTE, for the word-at-a-time constants) is not
** in tools/include.  The kernel's header is macros only and has its own
** include guard: forward to it by path (KSRC_WORDPART_H, from the Makefile).
*/
#include KSRC_WORDPART_H
