/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* test_video_s_fmt_tpg.c with tpg_alloc failures injected: a successful
** S_FMT must leave the TPG allocated.  See that file. */
#define VV_FAULTS 1
#include "test_video_s_fmt_tpg.c"
