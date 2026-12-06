/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* usbip_event.c as a state machine against a model: three devices, rules
** usbip_event_add(dev, flags) and "the worker runs" (event_handler).
** Model: a device's event word accumulates flags unless it already has
** USBIP_EH_BYE; a device with a new event is queued once (FIFO); the worker
** takes each queued device and calls shutdown, reset, unusable — in that
** order, each only if its bit is set — clearing those bits.
** Invariants after every rule:
**   1. ud->event equals the model, usbip_event_happened agrees;
**   2. the event list holds exactly the model's queue, no device twice;
**   3. every device with a handler bit (SHUTDOWN/RESET/UNUSABLE) pending is
**      queued, so the worker will eventually see it (usbip_stop_eh waits for
**      those bits to clear);
**   4. the handler calls happened exactly as the model says;
**   5. once the worker has run, usbip_in_eh(current) is true.
** Run twice: plain, and with kmalloc failing at a drawn call (GFP_ATOMIC
** allocation of the queue entry). */
#include "hegel_c.h"
#include "usbip_common.c"
#include "usbip_event.c"
#include "common_gen.h"

#define NDEV 3
#define LOGMAX 512

typedef struct {
  struct usbip_device dev[NDEV];
  unsigned long m_event[NDEV];
  int m_queue[NDEV * 64];
  int m_nq;
  int log_dev[LOGMAX], log_op[LOGMAX];
  int nlog;
  int want_dev[LOGMAX], want_op[LOGMAX];
  int nwant;
  int worker_ran;
  int failable;
} state;

static state *g_state;

static int dev_index (struct usbip_device *ud) { return (int)(ud - &g_state->dev[0]); }
static void record (struct usbip_device *ud, int op)
{
  state *s = g_state;
  if (s->nlog < LOGMAX) {
    s->log_dev[s->nlog] = dev_index (ud);
    s->log_op[s->nlog] = op;
  }
  s->nlog++;
}
static void op_shutdown (struct usbip_device *ud) { record (ud, 0); }
static void op_reset (struct usbip_device *ud)    { record (ud, 1); }
static void op_unusable (struct usbip_device *ud) { record (ud, 2); }

static void *setup_common (int failable)
{
  state *s = calloc (1, sizeof *s);
  g_state = s;
  s->failable = failable;
  for (int i = 0; i < NDEV; i++) {
    s->dev[i].side = (enum usbip_side)(i % 3);
    s->dev[i].eh_ops.shutdown = op_shutdown;
    s->dev[i].eh_ops.reset = op_reset;
    s->dev[i].eh_ops.unusable = op_unusable;
    usbip_start_eh (&s->dev[i]);
  }
  return s;
}
static void *setup_plain (void)    { return setup_common (0); }
static void *setup_failable (void) { return setup_common (1); }
static void teardown (void *p)
{
  drain_events ();
  free (p);
}

static int model_queued (const state *s, int d)
{
  for (int i = 0; i < s->m_nq; i++)
    if (s->m_queue[i] == d)
      return 1;
  return 0;
}

static void rule_add (void *p, hegel_testcase *tc)
{
  state *s = p;
  int d = hegel_draw_int (tc, 0, NDEV - 1);
  unsigned long flags = (unsigned long)hegel_draw_int (tc, 1, 15);
  int fail = 0;
  if (s->failable && hegel_draw_int (tc, 0, 3) == 0) {
    kshim_alloc_fail_at = kshim_alloc_calls + 1;
    fail = 1;
  }
  char note[64];
  snprintf (note, sizeof note, "event_add(dev%d, 0x%lx)%s", d, flags, fail ? " [kmalloc fails]" : "");
  hegel_note (tc, note);
  int queued_before = model_queued (s, d);
  int had_bye = (s->m_event[d] & USBIP_EH_BYE) != 0;
  usbip_event_add (&s->dev[d], flags);
  kshim_alloc_fail_at = 0;
  if (had_bye)
    return;
  s->m_event[d] |= flags;
  if (!queued_before && !fail)
    s->m_queue[s->m_nq++] = d;
}

static void rule_worker (void *p, hegel_testcase *tc)
{
  state *s = p;
  hegel_note (tc, "worker runs");
  for (int i = 0; i < s->m_nq; i++) {
    int d = s->m_queue[i];
    unsigned long e = s->m_event[d];
    static const unsigned long bit[3] = { USBIP_EH_SHUTDOWN, USBIP_EH_RESET, USBIP_EH_UNUSABLE };
    for (int k = 0; k < 3; k++)
      if (e & bit[k]) {
        if (s->nwant < LOGMAX) { s->want_dev[s->nwant] = d; s->want_op[s->nwant] = k; }
        s->nwant++;
      }
    s->m_event[d] &= ~EH_ACT_MASK;
  }
  s->m_nq = 0;
  event_handler (&usbip_work);
  s->worker_ran = 1;
}

static void inv_events (const void *p, hegel_testcase *tc)
{
  const state *s = p;
  for (int d = 0; d < NDEV; d++) {
    HEGEL_ASSERT (s->dev[d].event == s->m_event[d], "dev%d event 0x%lx, model 0x%lx", d,
                  s->dev[d].event, s->m_event[d]);
    HEGEL_ASSERT (usbip_event_happened ((struct usbip_device *)&s->dev[d]) == (s->m_event[d] != 0),
                  "dev%d: event_happened disagrees with event 0x%lx", d, s->dev[d].event);
  }
}

static void inv_queue (const void *p, hegel_testcase *tc)
{
  const state *s = p;
  int seen[NDEV] = { 0 };
  int n = 0;
  struct usbip_event *ue;
  list_for_each_entry (ue, &event_list, node) {
    int d = (int)(ue->ud - &s->dev[0]);
    HEGEL_ASSERT (d >= 0 && d < NDEV, "foreign device on the event list");
    HEGEL_ASSERT (!seen[d], "dev%d queued twice", d);
    seen[d] = 1;
    HEGEL_ASSERT (n < s->m_nq && s->m_queue[n] == d, "queue position %d holds dev%d, model differs",
                  n, d);
    n++;
  }
  HEGEL_ASSERT (n == s->m_nq, "event list has %d entries, model %d", n, s->m_nq);
}

static void inv_pending_queued (const void *p, hegel_testcase *tc)
{
  const state *s = p;
  for (int d = 0; d < NDEV; d++)
    if (s->dev[d].event & EH_ACT_MASK)
      HEGEL_ASSERT (model_queued (s, d),
                    "dev%d has pending handler bits 0x%lx but is not queued: the worker never sees it",
                    d, s->dev[d].event & EH_ACT_MASK);
}

static void inv_calls (const void *p, hegel_testcase *tc)
{
  const state *s = p;
  HEGEL_ASSERT (s->nlog == s->nwant, "%d handler calls, model %d", s->nlog, s->nwant);
  for (int i = 0; i < s->nlog && i < LOGMAX; i++)
    HEGEL_ASSERT (s->log_dev[i] == s->want_dev[i] && s->log_op[i] == s->want_op[i],
                  "call %d: dev%d op%d, model dev%d op%d", i, s->log_dev[i], s->log_op[i],
                  s->want_dev[i], s->want_op[i]);
  if (s->worker_ran)
    HEGEL_ASSERT (usbip_in_eh (current) == 1, "usbip_in_eh(worker) false after the worker ran");
}

static void run (void *(*setup) (void), uint64_t n)
{
  hegel_state_machine *sm = hegel_state_machine_new (setup, teardown);
  hegel_state_machine_add_rule (sm, "event_add", rule_add);
  hegel_state_machine_add_rule (sm, "worker", rule_worker);
  hegel_state_machine_add_invariant (sm, "events", inv_events);
  hegel_state_machine_add_invariant (sm, "queue", inv_queue);
  hegel_state_machine_add_invariant (sm, "pending_queued", inv_pending_queued);
  hegel_state_machine_add_invariant (sm, "calls", inv_calls);
  hegel_state_machine_run_n (sm, n);
  hegel_state_machine_free (sm);
}

int main (void)
{
  /* hegel_state_machine_run_n exits on failure: plain first (expected
  ** green), then the kmalloc-failure variant. */
  run (setup_plain, 500);
  run (setup_failable, 500);
  return 0;
}
