/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rust/helpers/refcount.c (REFCOUNT_INIT, refcount_set / _inc / _dec /
** _dec_and_test, the Rust Refcount's whole C surface) together with the rest
** of include/linux/refcount.h and lib/refcount.c, against a model written
** from the kernel-doc:
**   - in 1..INT_MAX the counter moves exactly, with no WARN;
**   - an increment from 0 (use-after-free), an overflow past INT_MAX, a
**     decrement to 0 by refcount_dec, an underflow: WARN and saturate;
**   - once at REFCOUNT_SATURATED it "will not move";
**   - dec_and_test / sub_and_test are true exactly on the transition to 0;
**   - inc_not_zero / add_not_zero fail (false, no change) exactly on 0;
**   - dec_if_one, dec_not_one, dec_and_lock (+ _irqsave, _mutex_lock):
**     true-and-holding-the-lock exactly on 1 -> 0.
** WARNs are counted (WARN_ONCE counts every time here) and must match the
** model's count; the value is compared after every operation. */
#include "hegel_c.h"

#define __rust_helper
#include "rust/helpers/refcount.c"
#include "lib/refcount.c"

#define SAT REFCOUNT_SATURATED

typedef struct {
  refcount_t r;
  int        v;       /* model value: 0..INT_MAX or SAT */
  int        warns;   /* model WARN count */
} rc_state;

/* An interesting refcount value: 0, 1, 2, small, near INT_MAX, saturated. */
static int
draw_value (hegel_testcase * tc)
{
  switch (hegel_draw_int (tc, 0, 4)) {
  case 0: return hegel_draw_int (tc, 0, 2);
  case 1: return hegel_draw_int (tc, 0, 100);
  case 2: return INT_MAX - hegel_draw_int (tc, 0, 3);
  case 3: return SAT;
  default: return hegel_draw_int (tc, 0, INT_MAX);
  }
}

static int
draw_amount (hegel_testcase * tc)
{
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0: return hegel_draw_int (tc, 1, 3);
  case 1: return hegel_draw_int (tc, 1, INT_MAX);
  default: return INT_MAX - hegel_draw_int (tc, 0, 2);
  }
}

/* model helpers */
static void
m_add (rc_state * s, int i)            /* refcount_add / inc */
{
  if (s->v == 0 || s->v == SAT || (long long) s->v + i > INT_MAX) {
    s->v = SAT;
    s->warns++;
  } else {
    s->v += i;
  }
}

static bool
m_add_not_zero (rc_state * s, int i)
{
  if (s->v == 0)
    return false;
  m_add (s, i);
  return true;
}

static bool
m_sub_and_test (rc_state * s, int i)
{
  if (s->v > 0 && s->v == i) {
    s->v = 0;
    return true;
  }
  if (s->v <= 0 || s->v - i < 0) {
    s->v = SAT;
    s->warns++;
    return false;
  }
  s->v -= i;
  return false;
}

static void
m_dec (rc_state * s)
{
  if (s->v <= 1) {        /* 1 -> 0 is a leak report; 0 / SAT saturate */
    s->v = SAT;
    s->warns++;
  } else {
    s->v--;
  }
}

static bool
m_dec_not_one (rc_state * s)
{
  if (s->v == SAT)
    return true;
  if (s->v == 1)
    return false;
  if (s->v == 0) {        /* underflow: reported, value kept */
    s->warns++;
    return true;
  }
  s->v--;
  return true;
}

static bool
m_dec_and_lock (rc_state * s)
{
  if (m_dec_not_one (s))
    return false;
  s->v = 0;               /* it was 1 */
  return true;
}

enum {
  OP_SET, OP_INIT, OP_INC, OP_ADD, OP_DEC, OP_DEC_AND_TEST, OP_SUB_AND_TEST,
  OP_INC_NOT_ZERO, OP_ADD_NOT_ZERO, OP_DEC_IF_ONE, OP_DEC_NOT_ONE,
  OP_DEC_AND_LOCK, OP_DEC_AND_LOCK_IRQ, OP_DEC_AND_MUTEX, OP_OLDP, OP_N
};
static const char * const op_name[OP_N] = {
  "set", "REFCOUNT_INIT", "inc", "add", "dec", "dec_and_test", "sub_and_test",
  "inc_not_zero", "add_not_zero", "dec_if_one", "dec_not_one",
  "dec_and_lock", "dec_and_lock_irqsave", "dec_and_mutex_lock", "__refcount_add oldp",
};

static void
test_refcount_model (hegel_testcase * tc)
{
  rc_state s = { .r = REFCOUNT_INIT (1), .v = 1, .warns = 0 };
  spinlock_t lock = { 0 };
  struct mutex mtx = { 0 };
  kshim_warn_fatal = 0;
  kshim_warn_count = 0;

  int n_ops = hegel_draw_int (tc, 1, 60);
  for (int step = 0; step < n_ops; step++) {
    int op = hegel_draw_int (tc, 0, OP_N - 1);
    int before = s.v;
    char note[120];
    bool got = false, want = false, has_ret = false;
    int amount = 0;

    switch (op) {
    case OP_SET:
      s.v = draw_value (tc);
      rust_helper_refcount_set (&s.r, s.v);
      break;
    case OP_INIT:
      s.v = draw_value (tc);
      s.r = rust_helper_REFCOUNT_INIT (s.v);
      break;
    case OP_INC:
      rust_helper_refcount_inc (&s.r);
      m_add (&s, 1);
      break;
    case OP_ADD:
      amount = draw_amount (tc);
      refcount_add (amount, &s.r);
      m_add (&s, amount);
      break;
    case OP_DEC:
      rust_helper_refcount_dec (&s.r);
      m_dec (&s);
      break;
    case OP_DEC_AND_TEST:
      has_ret = true;
      got = rust_helper_refcount_dec_and_test (&s.r);
      want = m_sub_and_test (&s, 1);
      break;
    case OP_SUB_AND_TEST:
      has_ret = true;
      amount = hegel_draw_bool (tc) && before > 0 && before != SAT ? before : draw_amount (tc);
      got = refcount_sub_and_test (amount, &s.r);
      want = m_sub_and_test (&s, amount);
      break;
    case OP_INC_NOT_ZERO:
      has_ret = true;
      got = refcount_inc_not_zero (&s.r);
      want = m_add_not_zero (&s, 1);
      break;
    case OP_ADD_NOT_ZERO:
      has_ret = true;
      amount = draw_amount (tc);
      got = refcount_add_not_zero (amount, &s.r);
      want = m_add_not_zero (&s, amount);
      break;
    case OP_DEC_IF_ONE:
      has_ret = true;
      got = refcount_dec_if_one (&s.r);
      want = s.v == 1;
      if (want)
        s.v = 0;
      break;
    case OP_DEC_NOT_ONE:
      has_ret = true;
      got = refcount_dec_not_one (&s.r);
      want = m_dec_not_one (&s);
      break;
    case OP_DEC_AND_LOCK:
    case OP_DEC_AND_LOCK_IRQ:
    case OP_DEC_AND_MUTEX: {
      has_ret = true;
      unsigned long flags = 0;
      if (op == OP_DEC_AND_LOCK)
        got = refcount_dec_and_lock (&s.r, &lock);
      else if (op == OP_DEC_AND_LOCK_IRQ)
        got = refcount_dec_and_lock_irqsave (&s.r, &lock, &flags);
      else
        got = refcount_dec_and_mutex_lock (&s.r, &mtx);
      want = m_dec_and_lock (&s);
      int held = op == OP_DEC_AND_MUTEX ? mtx.held : lock.held;
      HEGEL_ASSERT (held == (int) got, "%s returned %d but the lock is %s",
                    op_name[op], got, held ? "held" : "free");
      lock.held = 0;
      mtx.held = 0;
      break;
    }
    case OP_OLDP: {
      /* the __ forms report the value they started from */
      int old = 12345;
      amount = draw_amount (tc);
      __refcount_add (amount, &s.r, &old);
      HEGEL_ASSERT (old == before, "__refcount_add reported old %d, was %d", old, before);
      m_add (&s, amount);
      break;
    }
    }

    snprintf (note, sizeof note, "step %d: %s(%d) on %d -> model %d", step, op_name[op],
              amount, before, s.v);
    hegel_note (tc, note);
    if (has_ret)
      HEGEL_ASSERT (got == want, "%s on %d (amount %d) returned %d, want %d",
                    op_name[op], before, amount, got, want);
    HEGEL_ASSERT (refcount_read (&s.r) == (unsigned int) s.v,
                  "%s on %d (amount %d): value %d, want %d", op_name[op], before, amount,
                  (int) refcount_read (&s.r), s.v);
    HEGEL_ASSERT (kshim_warn_count == s.warns, "%s on %d (amount %d): %d WARNs, want %d",
                  op_name[op], before, amount, kshim_warn_count, s.warns);
  }
}

int
main (void)
{
  hegel_run_test_n (test_refcount_model, 2000);
  return 0;
}
