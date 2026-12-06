/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model test: random sequences of scheduler events (on random online
** CPUs, through the attached probes or directly as in-flight events),
** rv core enable / disable / reset, monitoring_on toggles and CPU
** hotplug, applied to the real sco monitor (sco.c + da_monitor.h) and to
** a reference model written from sco.dot.  After every operation the
** per-CPU monitoring flag and state, the reaction count and text, the
** error / event trace counts and payloads and the probe registrations
** must agree with the model. */
#include "sco_harness.h"

enum { OP_EVENT, OP_EVENT_INFLIGHT, OP_ENABLE, OP_DISABLE, OP_RESET, OP_MON_ON,
       OP_MON_OFF, OP_CPU_TOGGLE, OP_COUNT };
static const char * const op_name[OP_COUNT] = {
  "event", "event(in-flight)", "enable", "disable", "reset", "monitoring_on",
  "monitoring_off", "cpu_toggle" };

static void test_sco_model (hegel_testcase * tc)
{
  struct ref_model m;
  char note[160];
  int nops;

  ref_init (&m);
  /* Start enabled most of the time: that is where events matter. */
  if (hegel_draw_int (tc, 0, 3) != 0) {
    HEGEL_ASSERT (core_enable () == 0, "initial enable failed");
    m.enabled = true;
    m.attached = true;
    ref_reset_online (&m);
  }
  check_against_model (&m, -1);

  nops = hegel_draw_int (tc, 1, 80);
  for (int i = 0; i < nops; i++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    /* Events are the interesting op: weight them. */
    int pick = hegel_draw_int (tc, 0, 15);
    int op = pick < 8 ? OP_EVENT : pick < 9 ? OP_EVENT_INFLIGHT : pick - 9 + OP_ENABLE;
    if (op >= OP_COUNT)
      op = OP_EVENT;

    switch (op) {
    case OP_EVENT:
    case OP_EVENT_INFLIGHT: {
      int cpu = draw_online_cpu (tc, m.online);
      int ev = hegel_draw_int (tc, 0, REF_NEVENTS - 1);
      int arg = hegel_draw_int (tc, 0, 3);
      bool via_probe = op == OP_EVENT;
      if (cpu < 0) break;
      snprintf (note, sizeof note, "op %d: %s %s on cpu %d", i, op_name[op],
                ref_event_name[ev], cpu);
      hegel_note (tc, note);
      bool ran = k_fire (cpu, ev, via_probe, arg);
      bool model_delivers = !via_probe || m.attached;
      HEGEL_ASSERT (ran == model_delivers, "op %d: delivered=%d, model %d", i,
                    (int) ran, (int) model_delivers);
      if (model_delivers)
        ref_event (&m, cpu, ev);
      break;
    }
    case OP_ENABLE:
      hegel_note (tc, "enable");
      HEGEL_ASSERT (core_enable () == 0, "op %d: enable failed", i);
      if (!m.enabled) { m.enabled = true; m.attached = true; ref_reset_online (&m); }
      break;
    case OP_DISABLE:
      hegel_note (tc, "disable");
      core_disable ();
      if (m.enabled) { m.enabled = false; m.attached = false; ref_reset_online (&m); }
      break;
    case OP_RESET:
      hegel_note (tc, "reset");
      core_reset ();
      if (m.enabled) ref_reset_online (&m);
      break;
    case OP_MON_ON:
      hegel_note (tc, "monitoring_on");
      if (!m.on) { if (m.enabled) ref_reset_online (&m); m.on = true; }
      core_monitoring_on ();
      break;
    case OP_MON_OFF:
      hegel_note (tc, "monitoring_off");
      core_monitoring_off ();
      m.on = false;
      break;
    case OP_CPU_TOGGLE: {
      int cpu = hegel_draw_int (tc, 0, SHIM_NR_CPUS - 1);
      snprintf (note, sizeof note, "cpu %d %s", cpu, m.online[cpu] ? "offline" : "online");
      hegel_note (tc, note);
      m.online[cpu] = !m.online[cpu];
      shim_cpu_online[cpu] = m.online[cpu];
      break;
    }
    }
    hegel_stop_span (tc, 0);
    check_against_model (&m, i);
  }
}

int main (void)
{
  hegel_run_test_n (test_sco_model, 1500);
  return 0;
}
