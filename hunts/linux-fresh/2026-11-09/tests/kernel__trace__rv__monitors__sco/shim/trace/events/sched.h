/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* shim: the three scheduler tracepoints sco attaches to.  register_*
** stores the probe so the test can fire it; a second registration of a
** probe already attached returns -EEXIST like the tracepoint core. */
#ifndef SCO_SHIM_TRACE_EVENTS_SCHED_H
#define SCO_SHIM_TRACE_EVENTS_SCHED_H
#include "kshim.h"

typedef void (*shim_set_state_probe) (void * data, struct task_struct * tsk, int state);
typedef void (*shim_entry_probe)     (void * data, bool preempt);
typedef void (*shim_exit_probe)      (void * data, bool is_switch);

static shim_set_state_probe shim_tp_set_state;
static shim_entry_probe     shim_tp_entry;
static shim_exit_probe      shim_tp_exit;
static int shim_tp_registrations;   /* currently attached probes */

#define SHIM_TP(tp, var, type) \
  static inline void check_trace_callback_type_##tp (type cb) { (void) cb; } \
  static inline int register_trace_##tp (type cb, void * data) \
  { \
    (void) data; \
    if (var == cb) return -17; /* -EEXIST */ \
    var = cb; shim_tp_registrations++; return 0; \
  } \
  static inline int unregister_trace_##tp (type cb, void * data) \
  { \
    (void) data; \
    if (var != cb) return -2; /* -ENOENT */ \
    var = NULL; shim_tp_registrations--; return 0; \
  }

SHIM_TP (sched_set_state_tp, shim_tp_set_state, shim_set_state_probe)
SHIM_TP (sched_entry_tp,     shim_tp_entry,     shim_entry_probe)
SHIM_TP (sched_exit_tp,      shim_tp_exit,      shim_exit_probe)

#endif
