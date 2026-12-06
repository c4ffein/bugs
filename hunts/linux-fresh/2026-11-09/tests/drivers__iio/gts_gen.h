/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared generator + model for the industrialio-gts-helper tests.
**
** Include order matters: system headers, then hegel_c.h, then this file
** (it pulls the kernel's industrialio-gts-helper.c through kshim.h, which
** defines abs/min/max macros). */
#ifndef GTS_GEN_H
#define GTS_GEN_H

#include "hegel_c.h"
#include <kshim.h>
#include <drivers/iio/industrialio-gts-helper.c>

#define GTS_MAXG 8
#define GTS_MAXT 6

struct gts_cfg {
  int max_int, max_nano;
  int ng, nt;
  struct iio_gain_sel_pair g[GTS_MAXG];
  struct iio_itime_sel_mul t[GTS_MAXT];
};

static struct device gts_dummy_dev;

/* n distinct ints: lo + strictly increasing deltas in [1, maxdelta], then
** shuffled with drawn swaps (so the table order is arbitrary). */
static void gts_gen_unique (hegel_testcase * tc, int * out, int n, int lo, int maxdelta)
{
  int v = lo;
  for (int i = 0; i < n; i++) {
    v += (i == 0) ? 0 : hegel_draw_int (tc, 1, maxdelta);
    out[i] = v;
  }
  for (int i = n - 1; i > 0; i--) {
    int j = hegel_draw_int (tc, 0, i);
    int t = out[i]; out[i] = out[j]; out[j] = t;
  }
}

/* A valid configuration: unique positive gains, unique gain selectors,
** unique integration times (>= 0), unique time selectors, positive
** multipliers, every gain * mul well inside int. */
static void gts_gen_cfg (hegel_testcase * tc, struct gts_cfg * c,
                         int ng_min, int ng_max, int nt_min, int nt_max)
{
  int gv[GTS_MAXG], gs[GTS_MAXG], tv[GTS_MAXT], ts[GTS_MAXT];
  int regime, gdelta, mmax;

  hegel_start_span (tc, hegel_label ("gts.cfg"));
  regime = hegel_draw_int (tc, 0, 2);
  gdelta = regime == 0 ? 8 : regime == 1 ? 512 : 4096;
  mmax   = regime == 0 ? 8 : regime == 1 ? 64 : 4096;

  c->ng = hegel_draw_int (tc, ng_min, ng_max);
  c->nt = hegel_draw_int (tc, nt_min, nt_max);

  gts_gen_unique (tc, gv, c->ng, hegel_draw_int (tc, 1, gdelta), gdelta);
  gts_gen_unique (tc, gs, c->ng, hegel_draw_int (tc, 0, 4), 3);
  for (int i = 0; i < c->ng; i++) {
    c->g[i].gain = gv[i];
    c->g[i].sel = gs[i];
  }
  gts_gen_unique (tc, tv, c->nt, hegel_draw_int (tc, 0, 1000), 400000);
  gts_gen_unique (tc, ts, c->nt, hegel_draw_int (tc, 0, 4), 3);
  for (int i = 0; i < c->nt; i++) {
    c->t[i].time_us = tv[i];
    c->t[i].sel = ts[i];
    c->t[i].mul = hegel_draw_int (tc, 1, mmax);
  }

  if (hegel_draw_int (tc, 0, 3) == 0)
    c->max_int = hegel_draw_int (tc, 0, INT_MAX);
  else
    c->max_int = hegel_draw_int (tc, 0, 1000);
  c->max_nano = hegel_draw_int (tc, 0, 999999999);
  hegel_stop_span (tc, 0);
}

static void gts_note_cfg (hegel_testcase * tc, const struct gts_cfg * c)
{
  char buf[1024];
  int o = snprintf (buf, sizeof buf, "max=%d.%09d gains:", c->max_int, c->max_nano);
  for (int i = 0; i < c->ng && o < (int)sizeof buf; i++)
    o += snprintf (buf + o, sizeof buf - o, " %d/s%d", c->g[i].gain, c->g[i].sel);
  if (o < (int)sizeof buf) o += snprintf (buf + o, sizeof buf - o, " times:");
  for (int i = 0; i < c->nt && o < (int)sizeof buf; i++)
    o += snprintf (buf + o, sizeof buf - o, " %dus/s%d/x%d",
                   c->t[i].time_us, c->t[i].sel, c->t[i].mul);
  hegel_note (tc, buf);
}

static int gts_init (struct gts_cfg * c, struct iio_gts * gts)
{
  return devm_iio_init_iio_gts (&gts_dummy_dev, c->max_int, c->max_nano,
                                c->g, c->ng, c->t, c->nt, gts);
}

/* ---- the model: exact u64 arithmetic, no truncation to int ---- */
static u64 gts_model_max (const struct gts_cfg * c)
{
  return (u64)c->max_int * 1000000000ULL + (u64)c->max_nano;
}

/* scale for a total gain T: floor(max / T), split into int + nano */
static void gts_model_scale (u64 max, u64 total, int * si, int * sn)
{
  u64 lin = max / total;
  *si = (int)(lin / 1000000000ULL);
  *sn = (int)(lin % 1000000000ULL);
}

static int gts_model_gain_idx (const struct gts_cfg * c, long long gain)
{
  for (int i = 0; i < c->ng; i++)
    if (c->g[i].gain == gain) return i;
  return -1;
}

static int gts_model_time_idx_by_sel (const struct gts_cfg * c, int sel)
{
  for (int i = 0; i < c->nt; i++)
    if (c->t[i].sel == sel) return i;
  return -1;
}

static int gts_model_time_idx_by_time (const struct gts_cfg * c, int t)
{
  for (int i = 0; i < c->nt; i++)
    if (c->t[i].time_us == t) return i;
  return -1;
}

static int gts_cmp_scale_desc (const void * a, const void * b)
{
  const int * x = a, * y = b;
  if (x[0] != y[0]) return x[0] < y[0] ? 1 : -1;
  if (x[1] != y[1]) return x[1] < y[1] ? 1 : -1;
  return 0;
}

#endif /* GTS_GEN_H */
