/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Lifecycle of reset controls in drivers/reset/core.c: lookup
** (__reset_control_get / __fwnode_reset_control_get / devm), sharing
** rules in __reset_control_get_internal, reset_control_put, and
** reset_controller_unregister.
**
** The consumer's fwnode lists "resets" = lines 0..NL-1 (named "r0".."rN"),
** then one entry with a line >= nr_resets, one with 2 cells, and one
** pointing at a controller that is never registered.
**
** Run 1, a drawn sequence of gets and puts, then everything put and the
** controller unregistered:
**   - SHARED on a line with exclusive handles, EXCLUSIVE on a line with
**     any handle, EXCLUSIVE_RELEASED on a shared line: -EBUSY (WARN by
**     design); SHARED otherwise returns the line's existing shared handle
**     if any; EXCLUSIVE_RELEASED always gets a new released handle;
**   - an index past the list / an unknown name: NULL when optional, else
**     -ENOENT; the out-of-range line: -EINVAL; the 2-cell entry: -EINVAL
**     (with its WARN); the unregistered controller: -EPROBE_DEFER;
**   - *_DEASSERTED devm gets deassert the line; releasing the devres
**     asserts (exclusive) and puts;
**   - at the end: no live allocation, and fwnode / device / module
**     references back to zero.
** Run 2: the controller is unregistered while handles are still held
** (reset_controller_unregister: "Numb but don't free the remaining reset
** control handles that are still held by consumers").  Every operation on
** a numbed handle returns -ENODEV without reaching the ops, and putting
** the handles afterwards must free them.  reset_control_put_internal
** returns early when rcdev is NULL ("Already released") without dropping
** the kref, so the reset_control (and its srcu_struct) is never freed:
** expected red (live allocations > 0). */

#include "reset_harness.h"

#define NL 3
#define MAXH 24
#define IDX_BADLINE (NL)
#define IDX_BADCELLS (NL + 1)
#define IDX_NOPROV (NL + 2)
#define IDX_MISSING (NL + 3)

enum kind { K_SHARED, K_EXCL, K_RELEASED, K_NKINDS };

struct handle {
  struct reset_control * r;
  int line, kind;
  bool devm;
};

struct world {
  struct h_rc rc, ghost;
  struct h_consumer cons;
  struct handle h[MAXH];
  int n;
};

static const char * line_names[NL] = { "r0", "r1", "r2" };

static void world_init (struct world * w, hegel_testcase * tc)
{
  h_tc = tc;
  shim_live_allocs = 0;
  h_rc_init (&w->rc, "rc0", NL);
  h_rc_init (&w->ghost, "ghost", NL);       /* never registered */
  h_rc_register (&w->rc);
  h_consumer_init (&w->cons, "consumer");
  for (int l = 0; l < NL; l++)
    h_consumer_add (&w->cons, &w->rc, (unsigned) l, line_names[l]);
  h_consumer_add (&w->cons, &w->rc, NL + 5, NULL);                    /* IDX_BADLINE */
  int i = h_consumer_add (&w->cons, &w->rc, 0, NULL);                 /* IDX_BADCELLS */
  w->cons.fw.res[i].nargs = 2;
  h_consumer_add (&w->cons, &w->ghost, 0, NULL);                      /* IDX_NOPROV */
  w->n = 0;
}

static enum reset_control_flags kind_flags (int kind, bool optional)
{
  enum reset_control_flags f = kind == K_SHARED ? RESET_CONTROL_SHARED
                             : kind == K_EXCL ? RESET_CONTROL_EXCLUSIVE
                             : RESET_CONTROL_EXCLUSIVE_RELEASED;
  return (enum reset_control_flags) (f | (optional ? RESET_CONTROL_FLAGS_BIT_OPTIONAL : 0));
}

static int count_on_line (const struct world * w, int line, int kind)
{
  int n = 0;
  for (int i = 0; i < w->n; i++)
    if (w->h[i].line == line && (kind < 0 || w->h[i].kind == kind))
      n++;
  return n;
}

static void do_get (struct world * w, hegel_testcase * tc)
{
  int kind = hegel_draw_int (tc, 0, K_NKINDS - 1);
  bool optional = hegel_draw_bool (tc);
  bool by_name = hegel_draw_bool (tc);
  int idx = hegel_draw_int (tc, 0, IDX_MISSING);
  enum reset_control_flags fl = kind_flags (kind, optional);
  char msg[128];
  const char * name = NULL;
  if (by_name)
    name = idx < NL ? line_names[idx] : "nope";
  struct reset_control * r = __reset_control_get (&w->cons.dev, name, by_name ? 0 : idx, fl);
  long err = IS_ERR (r) ? PTR_ERR (r) : 0;
  snprintf (msg, sizeof msg, "get %s %s %d -> %s%ld", h_flags_name (fl),
            by_name ? "name" : "index", idx, r == NULL ? "NULL " : "", err);
  hegel_note (tc, msg);

  int warns = shim_warns;
  shim_warns = 0;
  bool missing = by_name ? idx >= NL : idx == IDX_MISSING;
  if (missing) {
    if (optional)
      HEGEL_ASSERT (r == NULL, "optional get of a missing reset is not NULL (%ld)", err);
    else
      HEGEL_ASSERT (err == -ENOENT, "get of a missing reset: %ld, not -ENOENT", err);
    HEGEL_ASSERT (warns == 0, "missing reset WARNed");
    return;
  }
  if (idx == IDX_BADLINE) {
    HEGEL_ASSERT (err == -EINVAL, "line >= nr_resets: %ld, not -EINVAL", err);
    return;
  }
  if (idx == IDX_BADCELLS) {
    HEGEL_ASSERT (err == -EINVAL, "2-cell specifier: %ld, not -EINVAL", err);
    return;
  }
  if (idx == IDX_NOPROV) {
    HEGEL_ASSERT (err == -EPROBE_DEFER, "unregistered provider: %ld, not -EPROBE_DEFER", err);
    return;
  }
  int line = idx;
  int nsh = count_on_line (w, line, K_SHARED), nall = count_on_line (w, line, -1);
  bool busy = (kind == K_SHARED && nall > nsh) || (kind == K_EXCL && nall > 0)
              || (kind == K_RELEASED && nsh > 0);
  if (busy) {
    HEGEL_ASSERT (err == -EBUSY, "conflicting %s get on line %d: %ld, not -EBUSY",
                  h_flags_name (fl), line, err);
    return;
  }
  HEGEL_ASSERT (!IS_ERR_OR_NULL (r), "%s get on line %d failed: %ld", h_flags_name (fl), line,
                err);
  HEGEL_ASSERT (warns == 0, "successful get WARNed");
  HEGEL_ASSERT (r->id == (unsigned) line, "handle for line %d has id %u", line, r->id);
  HEGEL_ASSERT (r->shared == (kind == K_SHARED), "shared flag wrong");
  HEGEL_ASSERT (r->acquired == (kind == K_EXCL), "acquired flag wrong for %s",
                h_flags_name (fl));
  for (int i = 0; i < w->n; i++) {
    if (w->h[i].line != line) continue;
    if (kind == K_SHARED)
      HEGEL_ASSERT (w->h[i].r == r, "second shared get on line %d returned a new handle", line);
    else
      HEGEL_ASSERT (w->h[i].r != r, "exclusive get returned an existing handle");
  }
  if (w->n < MAXH)
    w->h[w->n++] = (struct handle) { r, line, kind, false };
  else
    reset_control_put (r);
}

static void do_devm_get (struct world * w, hegel_testcase * tc)
{
  int line = hegel_draw_int (tc, 0, NL - 1);
  bool shared = hegel_draw_bool (tc);
  if (w->n >= MAXH) return;
  if (shared)
    { if (count_on_line (w, line, -1) != count_on_line (w, line, K_SHARED)) return; }
  else
    { if (count_on_line (w, line, -1) != 0) return; }
  enum reset_control_flags fl = shared ? RESET_CONTROL_SHARED_DEASSERTED
                                       : RESET_CONTROL_EXCLUSIVE_DEASSERTED;
  struct reset_control * r = __devm_reset_control_get (&w->cons.dev, NULL, line, fl);
  HEGEL_ASSERT (!IS_ERR_OR_NULL (r), "devm deasserted get of line %d failed", line);
  HEGEL_ASSERT (w->rc.line[line] == H_DEASSERTED, "devm *_DEASSERTED get left line %d asserted",
                line);
  w->h[w->n++] = (struct handle) { r, line, shared ? K_SHARED : K_EXCL, true };
}

static void do_put (struct world * w, hegel_testcase * tc)
{
  if (w->n == 0) return;
  int k = hegel_draw_int (tc, 0, w->n - 1);
  if (w->h[k].devm) return;
  reset_control_put (w->h[k].r);
  w->h[k] = w->h[--w->n];
}

static void check_balanced (struct world * w, const char * when)
{
  HEGEL_ASSERT (shim_live_allocs == 0, "%s: %d allocations still live (leak)", when,
                shim_live_allocs);
  HEGEL_ASSERT (w->rc.fw.refs == 0 && w->cons.fw.refs == 0 && w->ghost.fw.refs == 0,
                "%s: fwnode refs provider %d consumer %d ghost %d", when, w->rc.fw.refs,
                w->cons.fw.refs, w->ghost.fw.refs);
  HEGEL_ASSERT (w->rc.dev.refs == 0, "%s: provider device refs %d", when, w->rc.dev.refs);
  HEGEL_ASSERT (shim_module_refs == 0, "%s: module refs %d", when, shim_module_refs);
}

static void test_get_put (hegel_testcase * tc)
{
  struct world w;
  world_init (&w, tc);
  int ops = hegel_draw_int (tc, 1, 30);
  for (int i = 0; i < ops; i++) {
    switch (hegel_draw_int (tc, 0, 4)) {
    case 0: case 1: case 2: do_get (&w, tc); break;
    case 3:                 do_put (&w, tc); break;
    default:                do_devm_get (&w, tc); break;
    }
  }
  /* devres release (driver detach): exclusive deasserted handles get asserted */
  int excl_devm_line[MAXH], n_excl_devm = 0;
  for (int i = 0; i < w.n; i++)
    if (w.h[i].devm && w.h[i].kind == K_EXCL)
      excl_devm_line[n_excl_devm++] = w.h[i].line;
  shim_devres_release_all (&w.cons.dev);
  for (int i = 0; i < n_excl_devm; i++)
    HEGEL_ASSERT (w.rc.line[excl_devm_line[i]] == H_ASSERTED,
                  "devres release of an exclusive deasserted handle left line %d deasserted",
                  excl_devm_line[i]);
  for (int i = 0; i < w.n; i++)
    if (!w.h[i].devm)
      reset_control_put (w.h[i].r);
  w.n = 0;
  HEGEL_ASSERT (shim_list_len (&w.rc.rcdev.reset_control_head) == 0,
                "controller still lists %d reset controls after every put",
                shim_list_len (&w.rc.rcdev.reset_control_head));
  reset_controller_unregister (&w.rc.rcdev);
  check_balanced (&w, "after put + unregister");
}

static void test_unregister_first (hegel_testcase * tc)
{
  struct world w;
  world_init (&w, tc);
  int ops = hegel_draw_int (tc, 1, 12);
  for (int i = 0; i < ops; i++)
    do_get (&w, tc);
  hegel_assume (tc, w.n > 0);
  shim_warns = 0;
  reset_controller_unregister (&w.rc.rcdev);
  for (int i = 0; i < w.n; i++) {
    struct reset_control * r = w.h[i].r;
    int calls = w.rc.calls;
    HEGEL_ASSERT (reset_control_assert (r) == -ENODEV, "assert on a numbed handle");
    HEGEL_ASSERT (reset_control_deassert (r) == -ENODEV, "deassert on a numbed handle");
    HEGEL_ASSERT (reset_control_reset (r) == -ENODEV, "reset on a numbed handle");
    HEGEL_ASSERT (reset_control_status (r) == -ENODEV, "status on a numbed handle");
    if (!r->acquired)
      HEGEL_ASSERT (reset_control_acquire (r) == -ENODEV, "acquire on a numbed handle");
    HEGEL_ASSERT (w.rc.calls == calls, "a numbed handle reached the controller ops");
  }
  HEGEL_ASSERT (shim_warns == 0, "WARN on a numbed handle");
  HEGEL_ASSERT (w.rc.dev.refs == 0 && shim_module_refs == 0,
                "unregister left device refs %d / module refs %d", w.rc.dev.refs,
                shim_module_refs);
  char msg[96];
  snprintf (msg, sizeof msg, "%d handles held across unregister", w.n);
  hegel_note (tc, msg);
  for (int i = 0; i < w.n; i++)
    reset_control_put (w.h[i].r);
  w.n = 0;
  check_balanced (&w, "unregister, then put");
}

int main (void)
{
  int fail = 0;
  fail |= hegel_run_test_result_n (test_get_put, 1000);
  fail |= hegel_run_test_result_n (test_unregister_first, 300);
  return fail;
}
