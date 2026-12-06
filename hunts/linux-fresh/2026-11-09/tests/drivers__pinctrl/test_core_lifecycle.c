/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The pinctrl core end to end, against invariants computed from its own
** state.  A drawn controller (pc_core_harness.h) with drawn mapping tables
** (mux groups, pin and group configs, dummy states, hogs, the odd invalid
** entry or missing controller), then a drawn sequence of consumer
** operations: pinctrl_get / pinctrl_put / pinctrl_lookup_state +
** pinctrl_select_state for three devices, gpio request / free through a
** gpio range, pinctrl_force_sleep / force_default on the hogs; driver
** callbacks and allocations fail on drawn calls.  After every operation:
**   - each pin's mux_usecount equals the number of mux settings, over every
**     handle's CURRENT state, whose group contains the pin; mux_owner is set
**     exactly when that count is non-zero, mux_setting is NULL when it is 0
**     (a stale pointer to a freed setting is a use after free waiting);
**   - the driver saw exactly one request per owned pin (request / free
**     balanced), gpio enable / disable balanced with gpio_owner;
**   - the controller module holds one reference per owned pin and gpio;
**   - no WARN, no self-deadlock / bad unlock, no kref misuse;
**   - after a successful select: the handle is in that state, each of its
**     groups was muxed to the setting's function and each config written.
** At the end (all handles put, gpios freed, controller and maps
** unregistered, devres released) nothing is allocated and nothing owned. */
#include "pc_core_harness.h"

#define NDEV 3
static const char * const devnames[NDEV] = { "dev0", "dev1", "dev2" };
static const char * const statenames[] = { PINCTRL_STATE_DEFAULT, PINCTRL_STATE_SLEEP,
                                           PINCTRL_STATE_IDLE };

struct world {
  struct fk_ctl *c;
  struct device devs[NDEV];
  struct pinctrl *h[NDEV];
  int refs[NDEV];
  struct gpio_chip gc;
  struct pinctrl_gpio_range *range;
  bool gpio_held[FK_MAXPINS];
  int ngpio;
};

static void check (hegel_testcase *tc, struct world *w, int op)
{
  struct fk_ctl *c = w->c;
  int count[FK_PINSPACE];
  struct pinctrl *ps[NDEV + 1];
  int np = 0, i, expect_refs = 0;

  memset (count, 0, sizeof count);
  for (i = 0; i < NDEV; i++)
    if (w->h[i])
      ps[np++] = w->h[i];
  if (!IS_ERR_OR_NULL (c->pctldev->p))
    ps[np++] = c->pctldev->p;
  for (i = 0; i < np; i++) {
    struct pinctrl_setting *s;
    if (!ps[i]->state)
      continue;
    list_for_each_entry (s, &ps[i]->state->settings, node) {
      const unsigned int *pins;
      unsigned int n, k;
      if (s->type != PIN_MAP_TYPE_MUX_GROUP || s->pctldev != c->pctldev)
        continue;
      if (fk_group_pins (c, s->data.mux.group, &pins, &n))
        continue;
      for (k = 0; k < n; k++)
        if (pins[k] < FK_PINSPACE)
          count[pins[k]]++;
    }
  }

  for (i = 0; i < c->npins; i++) {
    unsigned int pin = c->pins[i].number;
    struct pin_desc *d = pin_desc_get (c->pctldev, pin);
    HEGEL_ASSERT (d != NULL, "after op %d: pin %u has no descriptor", op, pin);
    HEGEL_ASSERT ((int) d->mux_usecount == count[pin],
                  "after op %d: pin %u (%s) mux_usecount %u, but %d mux settings of current "
                  "states use it (owner %s)", op, pin, c->pin_name_of[pin], d->mux_usecount,
                  count[pin], d->mux_owner ? d->mux_owner : "none");
    HEGEL_ASSERT ((d->mux_owner != NULL) == (d->mux_usecount != 0),
                  "after op %d: pin %u owner %s with usecount %u", op, pin,
                  d->mux_owner ? d->mux_owner : "NULL", d->mux_usecount);
    if (d->mux_usecount == 0)
      HEGEL_ASSERT (d->mux_setting == NULL, "after op %d: free pin %u keeps a mux_setting", op, pin);
    HEGEL_ASSERT (c->req[pin] == (d->mux_usecount > 0),
                  "after op %d: driver thinks pin %u is %s, usecount %u", op, pin,
                  c->req[pin] ? "requested" : "free", d->mux_usecount);
    HEGEL_ASSERT (c->gpio_req[pin] == (d->gpio_owner != NULL),
                  "after op %d: driver gpio state %d for pin %u, gpio_owner %s", op,
                  c->gpio_req[pin], pin, d->gpio_owner ? d->gpio_owner : "NULL");
    expect_refs += (d->mux_usecount > 0) + (d->gpio_owner != NULL);
  }
  HEGEL_ASSERT (c->mod.refs == expect_refs, "after op %d: module refs %d, owned pins + gpios %d",
                op, c->mod.refs, expect_refs);
  HEGEL_ASSERT (c->drv_errors == 0, "after op %d: driver: %s", op, c->drv_error);
  HEGEL_ASSERT (pc_w.warns == 0, "after op %d: WARN %s", op, pc_w.warn_site);
  HEGEL_ASSERT (pc_w.deadlocks == 0 && pc_w.bad_unlocks == 0,
                "after op %d: mutex misuse (%d self-deadlocks, %d bad unlocks)", op,
                pc_w.deadlocks, pc_w.bad_unlocks);
  HEGEL_ASSERT (pc_w.kref_bad == 0 && pc_w.module_underflow == 0,
                "after op %d: refcount misuse (kref %d, module %d)", op, pc_w.kref_bad,
                pc_w.module_underflow);
  (void) tc;
}

/* after a successful select: the hardware matches the state */
static void check_applied (hegel_testcase *tc, struct world *w, struct pinctrl_state *st)
{
  struct fk_ctl *c = w->c;
  int gfunc[FK_MAXGROUPS];
  long pcfg[FK_PINSPACE], gcfg[FK_MAXGROUPS];
  struct pinctrl_setting *s;
  int i;
  for (i = 0; i < FK_MAXGROUPS; i++) {
    gfunc[i] = -1;
    gcfg[i] = -1;
  }
  for (i = 0; i < FK_PINSPACE; i++)
    pcfg[i] = -1;
  list_for_each_entry (s, &st->settings, node) {
    if (s->pctldev != c->pctldev)
      continue;
    if (s->type == PIN_MAP_TYPE_MUX_GROUP && s->data.mux.group < FK_MAXGROUPS)
      gfunc[s->data.mux.group] = (int) s->data.mux.func;
    if (s->type == PIN_MAP_TYPE_CONFIGS_PIN && s->data.configs.group_or_pin < FK_PINSPACE)
      pcfg[s->data.configs.group_or_pin] =
        (long) s->data.configs.configs[s->data.configs.num_configs - 1];
    if (s->type == PIN_MAP_TYPE_CONFIGS_GROUP && s->data.configs.group_or_pin < FK_MAXGROUPS)
      gcfg[s->data.configs.group_or_pin] =
        (long) s->data.configs.configs[s->data.configs.num_configs - 1];
  }
  for (i = 0; i < FK_MAXGROUPS; i++) {
    if (gfunc[i] >= 0)
      HEGEL_ASSERT (c->group_func[i] == gfunc[i], "state '%s': group %d muxed to %d, setting says %d",
                    st->name, i, c->group_func[i], gfunc[i]);
    if (gcfg[i] >= 0)
      HEGEL_ASSERT ((long) c->group_cfg[i] == gcfg[i], "state '%s': group %d config %#lx, setting %#lx",
                    st->name, i, c->group_cfg[i], gcfg[i]);
  }
  for (i = 0; i < FK_PINSPACE; i++)
    if (pcfg[i] >= 0)
      HEGEL_ASSERT ((long) c->pin_cfg[i] == pcfg[i], "state '%s': pin %d config %#lx, setting %#lx",
                    st->name, i, c->pin_cfg[i], pcfg[i]);
  (void) tc;
}

static struct pinctrl_map *draw_maps (hegel_testcase *tc, struct fk_ctl *c, int *nmaps)
{
  int n = hegel_draw_int (tc, 1, 12), i;
  struct pinctrl_map *maps = hegel_alloc (tc, sizeof *maps * (size_t) n);
  for (i = 0; i < n; i++) {
    struct pinctrl_map *m = &maps[i];
    int who = hegel_draw_int (tc, 0, NDEV), type = hegel_draw_int (tc, 0, 5);
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    m->dev_name = who < NDEV ? devnames[who] : "pinctrl0";      /* NDEV: a hog */
    m->name = statenames[hegel_draw_int (tc, 0, 2)];
    m->ctrl_dev_name = hegel_draw_int (tc, 0, 15) == 0 ? "pinctrl9" : "pinctrl0";
    if (type <= 2) {
      int f = hegel_draw_int (tc, 0, c->nfuncs);                 /* nfuncs: unknown */
      int g = hegel_draw_int (tc, 0, 3);
      m->type = PIN_MAP_TYPE_MUX_GROUP;
      m->data.mux.function = f < c->nfuncs ? c->funcs[f].name : "nofunc";
      if (g == 0 || f >= c->nfuncs)
        m->data.mux.group = NULL;                                /* the function's first */
      else if (g <= 2)
        m->data.mux.group = c->funcs[f].groups[hegel_draw_int (tc, 0, c->funcs[f].ngroups - 1)];
      else
        m->data.mux.group = c->groups[hegel_draw_int (tc, 0, c->ngroups - 1)].name;
    } else if (type <= 4) {
      int nc = hegel_draw_int (tc, 1, 3), k;
      unsigned long *cfg = hegel_alloc (tc, sizeof *cfg * (size_t) nc);
      for (k = 0; k < nc; k++)
        cfg[k] = (unsigned long) hegel_draw_u64 (tc, 1, UINT32_MAX);
      m->type = type == 3 ? PIN_MAP_TYPE_CONFIGS_PIN : PIN_MAP_TYPE_CONFIGS_GROUP;
      if (type == 3) {
        int p = hegel_draw_int (tc, 0, c->npins);
        m->data.configs.group_or_pin = p < c->npins ? c->pin_names[p] : "NOPIN";
      } else {
        int g = hegel_draw_int (tc, 0, c->ngroups);
        m->data.configs.group_or_pin = g < c->ngroups ? c->groups[g].name : "nogrp";
      }
      m->data.configs.configs = cfg;
      m->data.configs.num_configs = (unsigned int) nc;
    } else {
      m->type = PIN_MAP_TYPE_DUMMY_STATE;
    }
    hegel_stop_span (tc, 0);
  }
  *nmaps = n;
  return maps;
}

static void test_lifecycle (hegel_testcase *tc)
{
  struct world *w = hegel_alloc (tc, sizeof *w);
  struct fk_ctl *c = hegel_alloc (tc, sizeof *c);
  struct pinctrl_map *maps;
  int nmaps, ret, i, nops, op;
  bool enabled = false;
  char buf[200];

  pc_world_reset ();
  fk_draw (tc, c);
  w->c = c;
  for (i = 0; i < NDEV; i++)
    w->devs[i].init_name = devnames[i];
  maps = draw_maps (tc, c, &nmaps);
  if (hegel_draw_bool (tc))
    pc_w.fail_at = hegel_draw_int (tc, 1, 150);
  if (hegel_draw_bool (tc)) {
    c->fail_set_mux_at = hegel_draw_int (tc, 1, 12);
    c->fail_cfg_at = hegel_draw_int (tc, 0, 12);
    c->fail_req_at = hegel_draw_int (tc, 0, 20);
  }
  snprintf (buf, sizeof buf, "%d pins, %d groups, %d functions, %s ops, strict %d, is_gpio %d, "
            "%d maps, alloc fail at %d", c->npins, c->ngroups, c->nfuncs,
            c->generic ? "generic" : "table", c->pmxops.strict, c->has_is_gpio, nmaps, pc_w.fail_at);
  hegel_note (tc, buf);

  ret = pinctrl_register_mappings (maps, (unsigned int) nmaps);
  HEGEL_ASSERT (ret == 0 || ret == -ENOMEM, "register_mappings returned %d", ret);
  if (ret) {
    HEGEL_ASSERT (pc_w.live == 0, "failed register_mappings leaked");
    return;
  }

  ret = fk_register (c);
  if (ret == 0) {
    w->ngpio = hegel_draw_int (tc, 0, c->npins < 4 ? c->npins : 4);
    if (w->ngpio) {
      unsigned int *gp = hegel_alloc (tc, sizeof *gp * (size_t) w->ngpio);
      for (i = 0; i < w->ngpio; i++)
        gp[i] = c->pins[i].number;
      w->gc.label = "gpio0";
      w->gc.base = 100;
      w->gc.ngpio = (u16) w->ngpio;
      w->range = hegel_alloc (tc, sizeof *w->range);
      w->range->name = "range0";
      w->range->base = 100;
      w->range->npins = (unsigned int) w->ngpio;
      w->range->pins = gp;
      w->range->gc = &w->gc;
      pinctrl_add_gpio_range (c->pctldev, w->range);
    }
    ret = pinctrl_enable (c->pctldev);
    enabled = ret == 0;
  }
  snprintf (buf, sizeof buf, "register + enable: %d", ret);
  hegel_note (tc, buf);

  if (enabled) {
    check (tc, w, -1);
    nops = hegel_draw_int (tc, 1, 30);
    for (op = 0; op < nops; op++) {
      int kind = hegel_draw_int (tc, 0, 5), d = hegel_draw_int (tc, 0, NDEV - 1);
      if (kind == 0) {
        struct pinctrl *p = pinctrl_get (&w->devs[d]);
        snprintf (buf, sizeof buf, "op %d: get %s -> %s", op, devnames[d],
                  IS_ERR (p) ? "error" : "ok");
        hegel_note (tc, buf);
        if (!IS_ERR (p)) {
          HEGEL_ASSERT (!w->h[d] || w->h[d] == p, "second get of %s gave another handle",
                        devnames[d]);
          w->h[d] = p;
          w->refs[d]++;
        }
      } else if (kind == 1) {
        snprintf (buf, sizeof buf, "op %d: put %s (refs %d)", op, devnames[d], w->refs[d]);
        hegel_note (tc, buf);
        if (w->refs[d] > 0) {
          pinctrl_put (w->h[d]);
          if (--w->refs[d] == 0)
            w->h[d] = NULL;
        }
      } else if (kind <= 3) {
        const char *sn = statenames[hegel_draw_int (tc, 0, 2)];
        if (w->h[d]) {
          struct pinctrl_state *st = pinctrl_lookup_state (w->h[d], sn);
          struct pinctrl_state *old = w->h[d]->state;
          if (!IS_ERR (st)) {
            ret = pinctrl_select_state (w->h[d], st);
            snprintf (buf, sizeof buf, "op %d: select %s '%s' -> %d", op, devnames[d], sn, ret);
            hegel_note (tc, buf);
            if (ret == 0) {
              HEGEL_ASSERT (w->h[d]->state == st, "select returned 0, state not current");
              if (old != st)            /* selecting the current state is a no-op */
                check_applied (tc, w, st);
            } else {
              HEGEL_ASSERT (w->h[d]->state == old || w->h[d]->state == NULL,
                            "failed select left the handle in a third state");
            }
          }
        }
      } else if (kind == 4) {
        if (w->ngpio) {
          int off = hegel_draw_int (tc, 0, w->ngpio - 1);
          if (w->gpio_held[off]) {
            pinctrl_gpio_free (&w->gc, (unsigned int) off);
            w->gpio_held[off] = false;
          } else {
            ret = pinctrl_gpio_request (&w->gc, (unsigned int) off);
            w->gpio_held[off] = ret == 0;
          }
          snprintf (buf, sizeof buf, "op %d: gpio %d now %s", op, off,
                    w->gpio_held[off] ? "held" : "free");
          hegel_note (tc, buf);
        }
      } else {
        ret = hegel_draw_bool (tc) ? pinctrl_force_sleep (c->pctldev)
                                   : pinctrl_force_default (c->pctldev);
        snprintf (buf, sizeof buf, "op %d: force hog state -> %d", op, ret);
        hegel_note (tc, buf);
      }
      check (tc, w, op);
    }
  }

  /* teardown */
  for (i = 0; i < NDEV; i++)
    while (w->refs[i] > 0) {
      pinctrl_put (w->h[i]);
      w->refs[i]--;
    }
  for (i = 0; i < w->ngpio; i++)
    if (w->gpio_held[i])
      pinctrl_gpio_free (&w->gc, (unsigned int) i);
  if (c->pctldev)
    pinctrl_unregister (c->pctldev);
  pinctrl_unregister_mappings (maps);
  pc_device_release (&c->dev);

  for (i = 0; i < c->npins; i++) {
    unsigned int pin = c->pins[i].number;
    HEGEL_ASSERT (!c->req[pin] && !c->gpio_req[pin], "after teardown pin %u still requested "
                  "from the driver (mux %d, gpio %d)", pin, c->req[pin], c->gpio_req[pin]);
  }
  HEGEL_ASSERT (c->mod.refs == 0, "after teardown the module holds %d references", c->mod.refs);
  HEGEL_ASSERT (pc_w.live == 0, "after teardown %ld allocations are alive", pc_w.live);
  HEGEL_ASSERT (pc_w.warns == 0, "WARN %s", pc_w.warn_site);
  HEGEL_ASSERT (c->drv_errors == 0, "driver: %s", c->drv_error);
}

int main (void)
{
  hegel_run_test_n (test_lifecycle, 2000);
  return 0;
}
