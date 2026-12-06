/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* shim: the RV trace events sco emits, recorded for the test. */
#ifndef SCO_SHIM_RV_TRACE_H
#define SCO_SHIM_RV_TRACE_H
#include "kshim.h"

static int shim_ev_count, shim_err_count, shim_retry_err_count;
static const char * shim_last_ev_state, * shim_last_ev_event, * shim_last_ev_next;
static bool shim_last_ev_final;
static const char * shim_last_err_state, * shim_last_err_event;

static inline void trace_event_sco (char * state, char * event, char * next_state,
                                    bool final_state)
{
  shim_ev_count++;
  shim_last_ev_state = state;
  shim_last_ev_event = event;
  shim_last_ev_next = next_state;
  shim_last_ev_final = final_state;
}

static inline void trace_error_sco (char * state, char * event)
{
  shim_err_count++;
  shim_last_err_state = state;
  shim_last_err_event = event;
}

static inline void trace_rv_retries_error (const char * name, const char * event)
{
  (void) name; (void) event;
  shim_retry_err_count++;
}

#endif
