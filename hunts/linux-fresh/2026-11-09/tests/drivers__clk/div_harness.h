/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for the test_div_* tests: pulls clk-divider.c,
** clk-fractional-divider.c and lib/math/rational.c straight from the kernel
** checkout (-I$(KERNEL), see div.mk) so their static helpers are reachable,
** and adds generators for divider configurations plus a plain-C model of
** "which register value means which divisor". */
#ifndef DIV_HARNESS_H
#define DIV_HARNESS_H

#include "div_kshim.h"
#include "drivers/clk/clk-divider.c"
#include "drivers/clk/clk-fractional-divider.c"
#include "lib/math/rational.c"

/* ---- divider modes ---- */
enum { DM_PLAIN, DM_ONE_BASED, DM_POW2, DM_MAX_AT_ZERO, DM_EVEN, DM_TABLE, DM_COUNT };
#define DM_BIT(m) (1u << (m))
#define DM_ALL_BUT_EVEN \
  (DM_BIT (DM_PLAIN) | DM_BIT (DM_ONE_BASED) | DM_BIT (DM_POW2) | DM_BIT (DM_MAX_AT_ZERO) \
   | DM_BIT (DM_TABLE))

static const char *const div_mode_names[DM_COUNT] = {
  "plain", "one_based", "power_of_two", "max_at_zero", "even_integers", "table"
};
static const unsigned long div_mode_flags[DM_COUNT] = {
  0, CLK_DIVIDER_ONE_BASED, CLK_DIVIDER_POWER_OF_TWO, CLK_DIVIDER_MAX_AT_ZERO,
  CLK_DIVIDER_EVEN_INTEGERS, 0
};

struct div_cfg {
  int mode;
  u8 width;
  unsigned long flags;           /* divider flags (mode flag + extras) */
  struct clk_div_table *table;   /* NULL unless DM_TABLE; {0,0}-terminated */
  int ntable;
};

static inline unsigned int div_fmask (unsigned int width)
{ return (unsigned int) ((1UL << width) - 1); }

static inline u64 div_ceil (u64 a, u64 b) { return a / b + (a % b != 0); }

static inline u64 div_absdiff (u64 a, u64 b) { return a > b ? a - b : b - a; }

static int div_draw_mode (hegel_testcase *tc, unsigned int allowed)
{
  int modes[DM_COUNT], k = 0;
  for (int m = 0; m < DM_COUNT; m++)
    if (allowed & DM_BIT (m))
      modes[k++] = m;
  return modes[hegel_draw_int (tc, 0, k - 1)];
}

/* A sparse table: 1..8 entries, distinct divisors (strictly increasing as
** drawn, then maybe reversed or rotated), distinct register values within
** the field mask. */
static void div_gen_table (hegel_testcase *tc, struct div_cfg *c)
{
  unsigned int mask = div_fmask (c->width);
  int maxn = mask + 1u < 8u ? (int) mask + 1 : 8;
  int n = hegel_draw_int (tc, 1, maxn);
  struct clk_div_table *t = hegel_alloc (tc, (size_t) (n + 1) * sizeof *t);
  unsigned char *used = hegel_alloc (tc, (size_t) mask + 1);
  unsigned int div = 0;

  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (int i = 0; i < n; i++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    div += (unsigned int) (i == 0 ? hegel_draw_int (tc, 1, 16) : hegel_draw_int (tc, 1, 1000));
    unsigned int v = (unsigned int) hegel_draw_int (tc, 0, (int) mask);
    while (used[v])
      v = (v + 1) & mask;
    used[v] = 1;
    t[i].div = div;
    t[i].val = v;
    hegel_stop_span (tc, 0);
  }
  hegel_stop_span (tc, 0);

  int order = hegel_draw_int (tc, 0, 2);   /* 0 ascending, 1 descending, 2 rotated */
  if (order == 1) {
    for (int i = 0; i < n / 2; i++) {
      struct clk_div_table tmp = t[i];
      t[i] = t[n - 1 - i];
      t[n - 1 - i] = tmp;
    }
  } else if (order == 2 && n > 1) {
    int r = hegel_draw_int (tc, 1, n - 1);
    struct clk_div_table *u = hegel_alloc (tc, (size_t) (n + 1) * sizeof *u);
    for (int i = 0; i < n; i++)
      u[i] = t[(i + r) % n];
    t = u;
  }
  /* t[n] is {0, 0}: hegel_alloc zeroes. */
  c->table = t;
  c->ntable = n;
}

/* Draw a divider configuration.  max_width caps the field width (<= 16);
** power-of-two fields are capped at 5 bits (divisor up to 2^31). */
static void div_gen_cfg (hegel_testcase *tc, struct div_cfg *c, unsigned int allowed,
                         int max_width)
{
  memset (c, 0, sizeof *c);
  c->mode = div_draw_mode (tc, allowed);
  int wmax = c->mode == DM_POW2 ? (max_width < 5 ? max_width : 5) : max_width;
  c->width = (u8) hegel_draw_int (tc, 1, wmax);
  c->flags = div_mode_flags[c->mode];
  if (c->mode == DM_TABLE)
    div_gen_table (tc, c);
}

/* Model: divisor for register value val; 0 = not a valid setting. */
static u64 div_model_div (const struct div_cfg *c, unsigned int val)
{
  unsigned int mask = div_fmask (c->width);
  if (val > mask)
    return 0;
  switch (c->mode) {
  case DM_PLAIN:       return (u64) val + 1;
  case DM_ONE_BASED:   return val;
  case DM_POW2:        return (u64) 1 << val;
  case DM_MAX_AT_ZERO: return val ? val : (u64) mask + 1;
  case DM_EVEN:        return 2 * ((u64) val + 1);
  case DM_TABLE:
    for (int i = 0; i < c->ntable; i++)
      if (c->table[i].val == val)
        return c->table[i].div;
    return 0;
  }
  return 0;
}

/* Number of register values to scan, and the i-th one. */
static unsigned int div_nvals (const struct div_cfg *c)
{ return c->mode == DM_TABLE ? (unsigned int) c->ntable : div_fmask (c->width) + 1; }
static unsigned int div_val_at (const struct div_cfg *c, unsigned int i)
{ return c->mode == DM_TABLE ? c->table[i].val : i; }

/* Is d a divisor some valid register value produces? */
static bool div_model_valid_div (const struct div_cfg *c, u64 d)
{
  for (unsigned int i = 0; i < div_nvals (c); i++)
    if (div_model_div (c, div_val_at (c, i)) == d)
      return true;
  return false;
}

static u64 div_model_maxdiv (const struct div_cfg *c)
{
  u64 m = 0;
  for (unsigned int i = 0; i < div_nvals (c); i++) {
    u64 d = div_model_div (c, div_val_at (c, i));
    if (d > m)
      m = d;
  }
  return m;
}

static unsigned int div_draw_valid_val (hegel_testcase *tc, const struct div_cfg *c)
{
  unsigned int mask = div_fmask (c->width);
  switch (c->mode) {
  case DM_TABLE:     return c->table[hegel_draw_int (tc, 0, c->ntable - 1)].val;
  case DM_ONE_BASED: return (unsigned int) hegel_draw_int (tc, 1, (int) mask);
  default:           return (unsigned int) hegel_draw_int (tc, 0, (int) mask);
  }
}

/* A parent rate: mostly realistic (<= 4 GHz), sometimes tiny. */
static unsigned long div_draw_parent (hegel_testcase *tc)
{
  return (unsigned long) hegel_draw_u64 (tc, 1, 0xFFFFFFFFull);
}

static void div_note_cfg (hegel_testcase *tc, const struct div_cfg *c)
{
  char buf[512];
  int k = snprintf (buf, sizeof buf, "mode=%s width=%u flags=0x%lx", div_mode_names[c->mode],
                    c->width, c->flags);
  if (c->table) {
    k += snprintf (buf + k, sizeof buf - k, " table={");
    for (int i = 0; i < c->ntable && k < (int) sizeof buf - 32; i++)
      k += snprintf (buf + k, sizeof buf - k, "{val=%u,div=%u}", c->table[i].val,
                     c->table[i].div);
    snprintf (buf + k, sizeof buf - k, "}");
  }
  hegel_note (tc, buf);
}

/* ---- a parent clock model for CLK_SET_RATE_PARENT ----
** It can produce min + k*step for k >= 0 up to max; round_rate(r) clamps r
** to [min, max] then rounds down to the grid (a typical PLL). */
struct div_parent_model { unsigned long min, max, step; };
static struct div_parent_model div_pm;

static unsigned long div_pm_round (unsigned long r)
{
  if (r <= div_pm.min)
    return div_pm.min;
  if (r > div_pm.max)
    r = div_pm.max;
  return div_pm.min + ((r - div_pm.min) / div_pm.step) * div_pm.step;
}

static unsigned long div_pm_round_cb (const struct clk_hw *hw, unsigned long rate)
{ (void) hw; return div_pm_round (rate); }

static void div_gen_parent_model (hegel_testcase *tc, unsigned long max_rate)
{
  div_pm.min = (unsigned long) hegel_draw_u64 (tc, 1, max_rate);
  div_pm.max = (unsigned long) hegel_draw_u64 (tc, div_pm.min, max_rate);
  div_pm.step = (unsigned long) hegel_draw_u64 (tc, 1, 1u << 20);
}

static void div_reset (hegel_testcase *tc)
{
  div_tc = tc;
  div_warn_count = 0;
}

#endif /* DIV_HARNESS_H */
