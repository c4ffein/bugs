/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared harness for drivers/gpu/drm/amd/display/modules/freesync/freesync.c:
** the module is #included (static helpers reachable) over the shims in
** shim/; this header draws display timings and FreeSync configurations and
** holds the exact (128-bit) reference arithmetic the tests compare with. */
#ifndef FS_HARNESS_H
#define FS_HARNESS_H

#include <stdio.h>
#include <inttypes.h>
#include "freesync.c"
#include "hegel_c.h"

typedef unsigned __int128 u128;

struct fs_env {
  struct dc dc;
  struct dc_context ctx;
  struct dc_stream_state stream;
  struct dc_plane_state plane;
  struct mod_freesync *mod;
};

static void fs_reset (void)
{
  fs_assert_count = 0;
  fs_assert_last = NULL;
  fs_clock_ns = 0;
}

/* A display timing: h_total, nominal v_total, and a pixel clock (100 Hz
** units) chosen so the nominal refresh is 20..500 Hz.  mult10: the pixel
** clock is a multiple of 10 (kHz granularity, the common case). */
static void fs_draw_timing (hegel_testcase *tc, struct dc_crtc_timing *t, bool *mult10)
{
  t->h_total = (uint32_t) hegel_draw_int (tc, 100, 8000);
  t->v_total = (uint32_t) hegel_draw_int (tc, 100, 5000);
  t->v_front_porch = (uint32_t) hegel_draw_int (tc, 1, 60);
  uint64_t hz = (uint64_t) hegel_draw_int (tc, 20, 500);
  uint64_t pix = hz * t->h_total * t->v_total / 100;
  pix += (uint64_t) hegel_draw_int (tc, 0, 999);
  bool m10 = HEGEL_DRAW_BOOL ();
  if (m10) pix -= pix % 10;
  if (pix < 10) pix = 10;
  t->pix_clk_100hz = (uint32_t) pix;
  if (mult10) *mult10 = m10 || pix % 10 == 0;
}

static void fs_env_init (hegel_testcase *tc, struct fs_env *e, bool *mult10)
{
  memset (e, 0, sizeof *e);
  e->ctx.dc = &e->dc;
  e->dc.ctx = &e->ctx;
  e->stream.ctx = &e->ctx;
  fs_draw_timing (tc, &e->stream.timing, mult10);
  static const enum signal_type sig[] = {
    SIGNAL_TYPE_HDMI_TYPE_A, SIGNAL_TYPE_HDMI_FRL, SIGNAL_TYPE_DISPLAY_PORT, SIGNAL_TYPE_EDP,
    SIGNAL_TYPE_DISPLAY_PORT_MST, SIGNAL_TYPE_DVI_SINGLE_LINK, SIGNAL_TYPE_VIRTUAL,
  };
  e->stream.signal = sig[hegel_draw_int (tc, 0, 6)];
  e->stream.freesync_on_desktop = HEGEL_DRAW_BOOL ();
  if (HEGEL_DRAW_BOOL ()) {
    /* usually roomy (>= 2x nominal, as real OTGs: 0x7fff and up); a quarter
    ** of the time tight (between 1x and 2x the nominal v_total) */
    int vt = (int) e->stream.timing.v_total;
    bool tight = hegel_draw_int (tc, 0, 3) == 0;
    e->dc.caps.max_v_total = (uint32_t) hegel_draw_int (tc, tight ? vt + 64 : 2 * vt + 64,
                                                        tight ? 2 * vt + 64 : 8 * vt + 64);
    e->dc.caps.vtotal_limited_by_fp2 = HEGEL_DRAW_BOOL ();
  }
  e->mod = mod_freesync_create (&e->dc);
}

/* Nominal refresh, exact: pix * 1e8 / (h * v) uHz (floor). */
static uint64_t fs_nominal_uhz (const struct dc_crtc_timing *t)
{
  return (uint64_t) ((u128) t->pix_clk_100hz * 100000000u / ((u128) t->h_total * t->v_total));
}

/* Exact lines for a refresh: v* = pix * 1e8 / (h * r); floor and ceil. */
static uint64_t fs_lines_floor (const struct dc_crtc_timing *t, uint64_t r_uhz)
{
  return (uint64_t) ((u128) t->pix_clk_100hz * 100000000u / ((u128) t->h_total * r_uhz));
}
static uint64_t fs_lines_ceil (const struct dc_crtc_timing *t, uint64_t r_uhz)
{
  u128 num = (u128) t->pix_clk_100hz * 100000000u, den = (u128) t->h_total * r_uhz;
  return (uint64_t) ((num + den - 1) / den);
}
/* Refresh of v lines compared with r: <0, 0, >0 for refresh(v) <, ==, > r. */
static int fs_cmp_refresh (const struct dc_crtc_timing *t, uint64_t v, uint64_t r_uhz)
{
  u128 lhs = (u128) t->pix_clk_100hz * 100000000u, rhs = (u128) r_uhz * t->h_total * v;
  return lhs < rhs ? -1 : lhs > rhs;
}

static void fs_note_timing (hegel_testcase *tc, const struct fs_env *e)
{
  char msg[200];
  const struct dc_crtc_timing *t = &e->stream.timing;
  snprintf (msg, sizeof msg,
            "timing h_total %u v_total %u fp %u pix_clk_100hz %u (nominal %llu uHz) signal 0x%x "
            "max_v_total %u fp2 %d",
            t->h_total, t->v_total, t->v_front_porch, t->pix_clk_100hz,
            (unsigned long long) fs_nominal_uhz (t), e->stream.signal, e->dc.caps.max_v_total,
            e->dc.caps.vtotal_limited_by_fp2);
  hegel_note (tc, msg);
}

/* A FreeSync config for this timing: min/max in uHz, 1..nominal-ish. */
static void fs_draw_config (hegel_testcase *tc, const struct fs_env *e,
                            struct mod_freesync_config *c, int state)
{
  memset (c, 0, sizeof *c);
  uint64_t nom = fs_nominal_uhz (&e->stream.timing);
  c->state = (enum mod_vrr_state) state;
  c->vsif_supported = HEGEL_DRAW_BOOL ();
  c->ramping = HEGEL_DRAW_BOOL ();
  c->btr = HEGEL_DRAW_BOOL ();
  uint64_t hi = nom + nom / 4 + 1000000;
  if (hi > 600000000) hi = 600000000;
  c->max_refresh_in_uhz = (unsigned) hegel_draw_u64 (tc, 1000000, hi);
  c->min_refresh_in_uhz = (unsigned) hegel_draw_u64 (tc, 1000000, c->max_refresh_in_uhz);
  if (hegel_draw_int (tc, 0, 3) == 0) {       /* the "max == 2 * min == nominal" case */
    c->max_refresh_in_uhz = (unsigned) ((nom + 50000) / 100000 * 100000);
    c->min_refresh_in_uhz = c->max_refresh_in_uhz / 2;
    if (c->max_refresh_in_uhz % 2) c->max_refresh_in_uhz--;
    c->min_refresh_in_uhz = c->max_refresh_in_uhz / 2;
  }
  c->fixed_refresh_in_uhz = (unsigned) hegel_draw_u64 (tc, c->min_refresh_in_uhz,
                                                       c->max_refresh_in_uhz);
}

static void fs_note_config (hegel_testcase *tc, const struct mod_freesync_config *c)
{
  char msg[160];
  snprintf (msg, sizeof msg, "config state %d vsif %d ramping %d btr %d min %u max %u fixed %u uHz",
            c->state, c->vsif_supported, c->ramping, c->btr, c->min_refresh_in_uhz,
            c->max_refresh_in_uhz, c->fixed_refresh_in_uhz);
  hegel_note (tc, msg);
}

static void fs_note_vrr (hegel_testcase *tc, const char *when, const struct mod_vrr_params *v)
{
  char msg[240];
  snprintf (msg, sizeof msg,
            "%s: state %d sup %d min %u max %u uHz dur [%u, %u] us btr en %d act %d mid %u ins %u "
            "fti %u fc %u margin %u fixed act %d vtot [%u, %u]",
            when, v->state, v->supported, v->min_refresh_in_uhz, v->max_refresh_in_uhz,
            v->min_duration_in_us, v->max_duration_in_us, v->btr.btr_enabled, v->btr.btr_active,
            v->btr.mid_point_in_us, v->btr.inserted_duration_in_us, v->btr.frames_to_insert,
            v->btr.frame_counter, v->btr.margin_in_us, v->fixed.fixed_active,
            v->adjust.v_total_min, v->adjust.v_total_max);
  hegel_note (tc, msg);
}

#endif
