/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contract test: the generated automaton (sco.h, consumed through
** include/rv/automata.h) matches its source model
** tools/verification/models/sched/sco.dot, read from the kernel tree at
** run time, and automata.h's accessors are total.
**
** For drawn (state, event) pairs, in range and out of range (negative,
** = max, large):
**   - model_get_next_state(s, e) is the dot edge s --e--> t when one
**     exists, INVALID_STATE otherwise (and for any out-of-range input);
**   - model_get_state_name / model_get_event_name return the dot names in
**     range and "INVALID" out of range;
**   - model_is_final_state follows the rvgen rule (ellipse/doublecircle,
**     else the initial state), false out of range;
**   - model_get_initial_state is the __init_ target. */
#include "sco_harness.h"

#define MAXN 16
static char dot_states[MAXN][64];
static int  n_dot_states;
static char dot_events[MAXN][64];
static int  n_dot_events;
static struct { int src, ev, dst; } dot_edges[MAXN * MAXN];
static int  n_dot_edges;
static int  dot_initial = -1;
static bool dot_final[MAXN];
static bool dot_any_final;

static int intern (char (*tab)[64], int * n, const char * s)
{
  for (int i = 0; i < *n; i++)
    if (strcmp (tab[i], s) == 0) return i;
  if (*n >= MAXN) { fprintf (stderr, "dot: too many names\n"); exit (2); }
  snprintf (tab[*n], 64, "%s", s);
  return (*n)++;
}

static void parse_dot (const char * path)
{
  FILE * f = fopen (path, "r");
  char line[512];
  if (!f) { perror (path); exit (2); }
  while (fgets (line, sizeof line, f)) {
    char a[64], b[64], e[64];
    const char * p = line;
    while (*p == ' ' || *p == '\t') p++;
    if (sscanf (p, "\"%63[^\"]\" -> \"%63[^\"]\" [ label = \"%63[^\"]\" ]", a, b, e) == 3) {
      int s = intern (dot_states, &n_dot_states, a);
      int t = intern (dot_states, &n_dot_states, b);
      int ev = intern (dot_events, &n_dot_events, e);
      dot_edges[n_dot_edges].src = s;
      dot_edges[n_dot_edges].ev = ev;
      dot_edges[n_dot_edges].dst = t;
      n_dot_edges++;
    } else if (sscanf (p, "\"__init_%63[^\"]\" -> \"%63[^\"]\"", a, b) == 2) {
      dot_initial = intern (dot_states, &n_dot_states, b);
    } else if ((strstr (p, "shape = ellipse") || strstr (p, "shape = doublecircle"))
               && sscanf (strchr (p, ']') ? strchr (p, ']') + 1 : p, " \"%63[^\"]\"", a) == 1) {
      int s = intern (dot_states, &n_dot_states, a);
      dot_final[s] = true;
      dot_any_final = true;
    }
  }
  fclose (f);
  if (dot_initial < 0 || n_dot_edges == 0) {
    fprintf (stderr, "dot: could not parse %s\n", path);
    exit (2);
  }
  if (!dot_any_final)
    dot_final[dot_initial] = true;
}

static int kernel_state_index (const char * name)
{
  for (int i = 0; i < n_dot_states; i++)
    if (strcmp (dot_states[i], name) == 0) return i;
  return -1;
}

static void test_sco_dot_conformance (hegel_testcase * tc)
{
  /* Draw in a band around the valid range: -3 .. max+3, plus extremes. */
  int ks, ke;
  int which = hegel_draw_int (tc, 0, 9);
  if (which == 0)       { ks = hegel_draw_int (tc, INT_MIN, INT_MAX); ke = hegel_draw_int (tc, INT_MIN, INT_MAX); }
  else                  { ks = hegel_draw_int (tc, -3, STATE_MAX + 3);
                          ke = hegel_draw_int (tc, -3, EVENT_MAX + 3); }
  char note[128];
  snprintf (note, sizeof note, "state=%d event=%d", ks, ke);
  hegel_note (tc, note);

  HEGEL_ASSERT ((int) STATE_MAX == n_dot_states, "STATE_MAX=%d, dot has %d states",
                (int) STATE_MAX, n_dot_states);
  HEGEL_ASSERT ((int) EVENT_MAX == n_dot_events, "EVENT_MAX=%d, dot has %d events",
                (int) EVENT_MAX, n_dot_events);
  HEGEL_ASSERT (kernel_state_index (model_get_state_name (model_get_initial_state ()))
                == dot_initial, "initial state %s, dot says %s",
                model_get_state_name (model_get_initial_state ()), dot_states[dot_initial]);

  bool s_ok = ks >= 0 && ks < (int) STATE_MAX;
  bool e_ok = ke >= 0 && ke < (int) EVENT_MAX;
  const char * sn = model_get_state_name (ks);
  const char * en = model_get_event_name (ke);
  unsigned int next = model_get_next_state (ks, ke);
  bool fin = model_is_final_state (ks);

  if (!s_ok) {
    HEGEL_ASSERT (strcmp (sn, "INVALID") == 0, "name of state %d is '%s'", ks, sn);
    HEGEL_ASSERT (!fin, "out-of-range state %d reported final", ks);
  }
  if (!e_ok)
    HEGEL_ASSERT (strcmp (en, "INVALID") == 0, "name of event %d is '%s'", ke, en);
  if (!s_ok || !e_ok) {
    HEGEL_ASSERT (next == INVALID_STATE, "next(%d,%d) = %u, expected INVALID_STATE", ks, ke,
                  next);
    return;
  }

  int ds = kernel_state_index (sn);
  int de = -1;
  for (int i = 0; i < n_dot_events; i++)
    if (strcmp (dot_events[i], en) == 0) de = i;
  HEGEL_ASSERT (ds >= 0, "kernel state name '%s' not in the dot model", sn);
  HEGEL_ASSERT (de >= 0, "kernel event name '%s' not in the dot model", en);
  HEGEL_ASSERT (fin == dot_final[ds], "final(%s)=%d, dot says %d", sn, (int) fin,
                (int) dot_final[ds]);

  int want = -1;
  for (int i = 0; i < n_dot_edges; i++)
    if (dot_edges[i].src == ds && dot_edges[i].ev == de) {
      HEGEL_ASSERT (want < 0 || want == dot_edges[i].dst, "dot model nondeterministic");
      want = dot_edges[i].dst;
    }
  if (want < 0) {
    HEGEL_ASSERT (next == INVALID_STATE, "next(%s,%s) = %s, dot has no such edge", sn, en,
                  model_get_state_name (next));
  } else {
    HEGEL_ASSERT (next != INVALID_STATE && strcmp (model_get_state_name (next),
                                                   dot_states[want]) == 0,
                  "next(%s,%s) = %s, dot says %s", sn, en,
                  next == INVALID_STATE ? "INVALID_STATE" : model_get_state_name (next),
                  dot_states[want]);
  }
}

int main (void)
{
  parse_dot (KSCO_DOT);
  hegel_run_test_n (test_sco_dot_conformance, 500);
  return 0;
}
