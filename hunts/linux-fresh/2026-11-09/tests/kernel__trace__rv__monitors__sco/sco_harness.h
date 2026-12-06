/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared harness for the sco monitor tests.
**
** Compiles kernel/trace/rv/monitors/sco/sco.c (and through it
** include/rv/da_monitor.h, include/rv/automata.h, the generated sco.h)
** straight from the kernel checkout into this translation unit, with the
** shims in shim/.  Supplies the rv core entry points sco.c links
** against, and a reference model of the sco monitor written from
** tools/verification/models/sched/sco.dot and the semantics documented
** in include/rv/da_monitor.h (start events, reset on violation, per-CPU
** monitors, rv core enable/disable/reset/monitoring_on sequencing as in
** kernel/trace/rv/rv.c).
**
** NOTE: automata.h defines the macros `events` and `states`; test code
** below must not use those identifiers. */
#ifndef SCO_HARNESS_H
#define SCO_HARNESS_H

#include <stdlib.h>
#include "kshim.h"
#include KSCO_C

/* ---- rv core stand-ins (kernel/trace/rv/rv.c, rv_reactors.c) ---- */
struct rv_monitor rv_sched;
static bool shim_monitoring_on = true;
bool rv_monitoring_on (void) { return READ_ONCE (shim_monitoring_on); }
int rv_register_monitor (struct rv_monitor * m, struct rv_monitor * p)
{ (void) m; (void) p; return 0; }
int rv_unregister_monitor (struct rv_monitor * m) { (void) m; return 0; }
int rv_get_task_monitor_slot (void) { return 0; }
void rv_put_task_monitor_slot (int s) { (void) s; }

static int  shim_reactions;
static int  shim_reactions_cpu[SHIM_NR_CPUS];
static char shim_last_react[256];
void rv_react (struct rv_monitor * monitor, const char * msg, ...)
{
  va_list ap;
  (void) monitor;
  shim_reactions_cpu[shim_cur_cpu]++;
  va_start (ap, msg);
  vsnprintf (shim_last_react, sizeof shim_last_react, msg, ap);
  va_end (ap);
  shim_reactions++;
}

/* rv core: rv_enable_single / __rv_disable_monitor / reset_all_monitors /
** turn_monitoring_on_with_reset, the sequencing around sco's callbacks. */
static int core_enable (void)
{
  int r = 0;
  if (rv_this.enabled)
    return 0;
  r = rv_this.enable ();
  if (!r)
    rv_this.enabled = 1;
  return r;
}
static void core_disable (void)
{
  if (rv_this.enabled) {
    rv_this.enabled = 0;
    if (rv_this.disable)
      rv_this.disable ();
  }
}
static void core_reset (void)
{
  if (rv_this.enabled && rv_this.reset)
    rv_this.reset ();
}
static void core_monitoring_on (void)
{
  if (rv_monitoring_on ())
    return;
  core_reset ();
  WRITE_ONCE (shim_monitoring_on, true);
}
static void core_monitoring_off (void) { WRITE_ONCE (shim_monitoring_on, false); }

/* ---- reference model (from sco.dot) ---- */
enum { REF_THREAD = 0, REF_SCHED = 1, REF_NSTATES = 2 };
enum { REF_SET_STATE = 0, REF_ENTRY = 1, REF_EXIT = 2, REF_NEVENTS = 3 };
static const int  ref_next[REF_NSTATES][REF_NEVENTS] = {
  /* thread_context:      set_state -> thread, entry -> sched, exit -> invalid */
  { REF_THREAD, REF_SCHED, -1 },
  /* scheduling_context:  only exit -> thread */
  { -1, -1, REF_THREAD },
};
static const bool ref_is_start_event[REF_NEVENTS] = { true, false, true };
static const bool ref_is_final[REF_NSTATES] = { true, false };
static const char * const ref_state_name[REF_NSTATES] = {
  "thread_context", "scheduling_context" };
static const char * const ref_event_name[REF_NEVENTS] = {
  "sched_set_state", "schedule_entry", "schedule_exit" };

struct ref_model {
  bool mon[SHIM_NR_CPUS];
  int  st[SHIM_NR_CPUS];
  bool online[SHIM_NR_CPUS];
  bool enabled;      /* rv_this.enabled */
  bool attached;     /* probes registered */
  bool on;           /* rv monitoring_on */
  int  reactions;
  int  traced;       /* successful transitions traced */
  int  last_err_state, last_err_event;   /* last violation */
  int  last_ok_from, last_ok_event, last_ok_to;
};

static void ref_init (struct ref_model * m)
{
  memset (m, 0, sizeof *m);
  for (int c = 0; c < SHIM_NR_CPUS; c++)
    m->online[c] = true;
  m->on = true;
  m->last_err_state = m->last_err_event = -1;
  m->last_ok_from = m->last_ok_event = m->last_ok_to = -1;
}

static void ref_reset_online (struct ref_model * m)
{
  for (int c = 0; c < SHIM_NR_CPUS; c++)
    if (m->online[c]) { m->mon[c] = false; m->st[c] = REF_THREAD; }
}

static void ref_step (struct ref_model * m, int cpu, int ev)
{
  int n = ref_next[m->st[cpu]][ev];
  if (n < 0) {
    m->reactions++;
    m->last_err_state = m->st[cpu];
    m->last_err_event = ev;
    m->mon[cpu] = false;
    m->st[cpu] = REF_THREAD;
  } else {
    m->traced++;
    m->last_ok_from = m->st[cpu];
    m->last_ok_event = ev;
    m->last_ok_to = n;
    m->st[cpu] = n;
  }
}

/* An event delivered to the handlers on `cpu`. */
static void ref_event (struct ref_model * m, int cpu, int ev)
{
  if (!(m->on && m->enabled))
    return;
  if (ref_is_start_event[ev]) {
    if (!m->mon[cpu]) { m->mon[cpu] = true; m->st[cpu] = REF_THREAD; return; }
    ref_step (m, cpu, ev);
  } else {
    if (!m->mon[cpu])
      return;
    ref_step (m, cpu, ev);
  }
}

/* ---- driving the kernel side ---- */
static struct task_struct shim_task = { .pid = 42 };

/* Fire `ev` on `cpu`.  via_probe: through the registered tracepoint
** probe (nothing happens when none is attached); otherwise call sco's
** handler directly (an event already in flight while the monitor is
** being disabled).  Returns whether the handler ran. */
static bool k_fire (int cpu, int ev, bool via_probe, int arg)
{
  shim_cur_cpu = cpu;
  switch (ev) {
  case REF_SET_STATE:
    if (via_probe) { if (!shim_tp_set_state) return false;
                     shim_tp_set_state (NULL, &shim_task, arg); }
    else handle_sched_set_state (NULL, &shim_task, arg);
    return true;
  case REF_ENTRY:
    if (via_probe) { if (!shim_tp_entry) return false; shim_tp_entry (NULL, arg & 1); }
    else handle_schedule_entry (NULL, arg & 1);
    return true;
  default:
    if (via_probe) { if (!shim_tp_exit) return false; shim_tp_exit (NULL, arg & 1); }
    else handle_schedule_exit (NULL, arg & 1);
    return true;
  }
}

static const char * k_state_name (int cpu)
{
  return model_get_state_name (da_mon_sco[cpu].curr_state);
}

/* Compare every observable of the kernel monitor with the model. */
static void check_against_model (const struct ref_model * m, int step)
{
  for (int c = 0; c < SHIM_NR_CPUS; c++) {
    HEGEL_ASSERT (da_mon_sco[c].monitoring == m->mon[c],
                  "step %d cpu %d: monitoring=%d, model says %d",
                  step, c, (int) da_mon_sco[c].monitoring, (int) m->mon[c]);
    HEGEL_ASSERT (strcmp (k_state_name (c), ref_state_name[m->st[c]]) == 0,
                  "step %d cpu %d: state %s (raw %u), model says %s",
                  step, c, k_state_name (c), da_mon_sco[c].curr_state,
                  ref_state_name[m->st[c]]);
  }
  HEGEL_ASSERT ((bool) rv_this.enabled == m->enabled,
                "step %d: rv_this.enabled=%d, model %d", step, (int) rv_this.enabled,
                (int) m->enabled);
  HEGEL_ASSERT (shim_reactions == m->reactions,
                "step %d: %d reactions, model expects %d", step, shim_reactions,
                m->reactions);
  HEGEL_ASSERT (shim_err_count == m->reactions,
                "step %d: %d error traces for %d reactions", step, shim_err_count,
                m->reactions);
  HEGEL_ASSERT (shim_ev_count == m->traced,
                "step %d: %d event traces, model expects %d", step, shim_ev_count,
                m->traced);
  HEGEL_ASSERT (shim_tp_registrations == (m->attached ? 3 : 0),
                "step %d: %d probes attached, model attached=%d", step,
                shim_tp_registrations, (int) m->attached);
  if (m->reactions > 0) {
    char want[256];
    snprintf (want, sizeof want, "rv: monitor sco does not allow event %s on state %s\n",
              ref_event_name[m->last_err_event], ref_state_name[m->last_err_state]);
    HEGEL_ASSERT (strcmp (shim_last_react, want) == 0,
                  "step %d: reaction text '%s', expected '%s'", step, shim_last_react,
                  want);
    HEGEL_ASSERT (shim_last_err_state && shim_last_err_event &&
                  strcmp (shim_last_err_state, ref_state_name[m->last_err_state]) == 0 &&
                  strcmp (shim_last_err_event, ref_event_name[m->last_err_event]) == 0,
                  "step %d: error trace (%s, %s), expected (%s, %s)", step,
                  shim_last_err_state ? shim_last_err_state : "(null)",
                  shim_last_err_event ? shim_last_err_event : "(null)",
                  ref_state_name[m->last_err_state], ref_event_name[m->last_err_event]);
  }
  if (m->traced > 0) {
    HEGEL_ASSERT (shim_last_ev_state && shim_last_ev_event && shim_last_ev_next &&
                  strcmp (shim_last_ev_state, ref_state_name[m->last_ok_from]) == 0 &&
                  strcmp (shim_last_ev_event, ref_event_name[m->last_ok_event]) == 0 &&
                  strcmp (shim_last_ev_next, ref_state_name[m->last_ok_to]) == 0 &&
                  shim_last_ev_final == ref_is_final[m->last_ok_to],
                  "step %d: event trace (%s -%s-> %s final=%d), expected (%s -%s-> %s "
                  "final=%d)", step,
                  shim_last_ev_state ? shim_last_ev_state : "(null)",
                  shim_last_ev_event ? shim_last_ev_event : "(null)",
                  shim_last_ev_next ? shim_last_ev_next : "(null)",
                  (int) shim_last_ev_final, ref_state_name[m->last_ok_from],
                  ref_event_name[m->last_ok_event], ref_state_name[m->last_ok_to],
                  (int) ref_is_final[m->last_ok_to]);
  }
}

/* Draw an online CPU, or -1 if none is online. */
static int draw_online_cpu (hegel_testcase * tc, const bool * online)
{
  int ids[SHIM_NR_CPUS], n = 0;
  for (int c = 0; c < SHIM_NR_CPUS; c++)
    if (online[c]) ids[n++] = c;
  if (n == 0)
    return -1;
  return ids[hegel_draw_int (tc, 0, n - 1)];
}

#endif /* SCO_HARNESS_H */
