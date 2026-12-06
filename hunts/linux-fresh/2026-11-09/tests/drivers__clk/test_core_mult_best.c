/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* drivers/clk/clk-multiplier.c, determine_rate with CLK_SET_RATE_PARENT:
** the multiplier field is `width` bits, so the legal multipliers are
** 1..(2^width - 1) (the path without SET_RATE_PARENT clamps to that same
** maximum).  For each multiplier i the parent is asked for rate / i
** (clk_hw_round_rate), giving parent_rate * i; the best one is the first
** exact match, else the smallest result >= rate (default) or the closest
** (CLK_MULTIPLIER_ROUND_CLOSEST).
** Differential against a brute-force search over every legal multiplier,
** with a model parent that rounds down to a multiple of a drawn step
** inside a drawn [min, max] range:
**  - determine_rate's rate equals the best rate the search finds, and its
**    best_parent_rate is the parent rate that gives it (rate 0 iff the
**    search finds no candidate either);
**  - whatever it returns, rate == best_parent_rate * (a legal multiplier).
** Suspect (from reading, __bestmult): the loop runs i = 1 .. maxmult - 1,
** never trying the largest legal multiplier; with width 1 (maxmult 1) no
** candidate is tried at all and the rate comes back 0.  Expected red. */
#include "clk-multiplier.c"

struct parent_model { struct clk_hw hw; unsigned long min, max, step; };

static unsigned long parent_round (struct clk_hw * self, unsigned long rate)
{
  struct parent_model * p = (struct parent_model *) self;
  unsigned long r = rate < p->min ? p->min : rate > p->max ? p->max : rate;
  r -= (r - p->min) % p->step;
  return r;
}

static bool better (unsigned long rate, unsigned long new, unsigned long best, bool closest)
{
  if (closest)
    return labs ((long) (rate - new)) < labs ((long) (rate - best));
  return new >= rate && new < best;
}

static void test_mult_best (hegel_testcase * tc)
{
  struct parent_model parent;
  struct clk_multiplier m;
  struct clk_rate_request req;
  unsigned width = hegel_draw_int (tc, 1, 8), maxmult = (1u << width) - 1, i;
  bool closest = HEGEL_DRAW_BOOL ();
  unsigned long rate, orig_parent, best_rate = ~0UL, best_parent = 0, model_rate;
  unsigned best_i = 0;
  char note[200];

  memset (&parent, 0, sizeof parent);
  parent.min = hegel_draw_u64 (tc, 1, 1000000000);
  parent.max = parent.min + hegel_draw_u64 (tc, 0, 4000000000UL);
  parent.step = hegel_draw_u64 (tc, 1, 1000000);
  parent.hw.kc_round = parent_round;
  orig_parent = parent_round (&parent.hw, hegel_draw_u64 (tc, 0, parent.max));
  rate = hegel_draw_u64 (tc, 1, 1ULL << 40);

  memset (&m, 0, sizeof m);
  m.width = width;
  m.flags = closest ? CLK_MULTIPLIER_ROUND_CLOSEST : 0;
  m.hw.kc_flags = CLK_SET_RATE_PARENT;
  m.hw.kc_num_parents = 1;
  m.hw.kc_parent = &parent.hw;

  /* The model: every legal multiplier, the same preference order. */
  for (i = 1; i <= maxmult; i++) {
    unsigned long pr, cur;
    if (rate == orig_parent * i) {
      best_i = i;
      best_parent = orig_parent;
      best_rate = rate;
      break;
    }
    pr = parent_round (&parent.hw, rate / i);
    cur = pr * i;
    if (better (rate, cur, best_rate, closest)) {
      best_i = i;
      best_rate = cur;
      best_parent = pr;
    }
  }
  model_rate = best_i ? best_rate : 0;

  snprintf (note, sizeof note, "width %u closest %d rate %lu parent %lu [%lu..%lu step %lu]"
            " -> model mult %u rate %lu", width, closest, rate, orig_parent, parent.min,
            parent.max, parent.step, best_i, model_rate);
  hegel_note (tc, note);

  memset (&req, 0, sizeof req);
  req.rate = rate;
  req.best_parent_rate = orig_parent;
  HEGEL_ASSERT (clk_multiplier_ops.determine_rate (&m.hw, &req) == 0, "determine_rate failed");

  if (req.rate != 0) {
    HEGEL_ASSERT (req.best_parent_rate != 0 && req.rate % req.best_parent_rate == 0
                  && req.rate / req.best_parent_rate >= 1
                  && req.rate / req.best_parent_rate <= maxmult,
                  "rate %lu is not parent %lu times a legal multiplier (max %u)", req.rate,
                  req.best_parent_rate, maxmult);
  }
  HEGEL_ASSERT (req.rate == model_rate,
                "determine_rate gave %lu (parent %lu), best legal is %lu (mult %u, parent %lu)",
                req.rate, req.best_parent_rate, model_rate, best_i, best_parent);
}

int main (void)
{
  hegel_run_test_n (test_mult_best, 1000);
  return 0;
}
