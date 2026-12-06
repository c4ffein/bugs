/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Definitions for the globals the visl sources and the shims declare:
** visl's module parameters (at their module defaults: visl_dprintk_frame_start
** and bitstream_trace_frame_start -1 = off) and the shim's state.  Include
** once per test binary, after the visl .c file. */
#ifndef VISL_GLOBALS_H
#define VISL_GLOBALS_H

unsigned int visl_debug;
unsigned int visl_transtime_ms;
int visl_dprintk_frame_start = -1;
unsigned int visl_dprintk_nframes;
bool keep_bitstream_buffers;
int bitstream_trace_frame_start = -1;
unsigned int bitstream_trace_nframes;
bool tpg_verbose;

u64 kshim_jiffies;
char kshim_text[KSHIM_TEXT_LINES][KSHIM_TEXT_LEN];
int kshim_text_n;
int kshim_tpg_use_after_free;
int kshim_tpg_alloc_fail;
int kshim_font_missing;

/* Reset the shim's recorders at the start of a case (fork mode starts each
** case from the parent's state anyway; this keeps nofork runs honest). */
static void vh_reset_shim (void)
{
  kshim_text_n = 0;
  kshim_tpg_use_after_free = 0;
  kshim_tpg_alloc_fail = 0;
  kshim_font_missing = 0;
  kshim_jiffies = 0;
  tpg_verbose = false;
}

#endif
