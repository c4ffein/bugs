/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Lookups in core.c against a model:
**   - pin_get_from_name / pin_get_name round-trip for every registered pin
**     of a sparse pin space, with anonymous pins named "PIN<n>"; unknown
**     names give -EINVAL, unregistered numbers NULL;
**   - pinctrl_find_gpio_range_from_pin(pin) is the FIRST range, in
**     registration order, that covers pin (linear: pin_base .. +npins-1,
**     or listed in its pins array), else NULL; same after removing ranges;
**   - pinctrl_match_gpio_range(gc, offset) is the first range whose GPIO
**     window [base, base + npins) holds gc->base + offset, and then
**     gpio_to_pin maps it as the range says (pins[i] or pin_base + i);
**   - pinctrl_get_group_selector finds every group by name, and
**     pinctrl_get_group_pins returns its pins.
** Ranges may overlap (in pin space and in GPIO space). */
#include "pc_core_harness.h"

#define NR 5

static void test_ranges (hegel_testcase *tc)
{
  struct fk_ctl *c = hegel_alloc (tc, sizeof *c);
  struct pinctrl_gpio_range *r = hegel_alloc (tc, sizeof *r * NR);
  unsigned int *plist = hegel_alloc (tc, sizeof *plist * NR * 6);
  bool added[NR];
  struct gpio_chip gc;
  int nr, i, k, ret, pin;
  char buf[200];

  pc_world_reset ();
  fk_draw (tc, c);
  ret = fk_register (c);
  HEGEL_ASSERT (ret == 0, "register failed: %d", ret);

  /* names */
  for (i = 0; i < c->npins; i++) {
    unsigned int num = c->pins[i].number;
    const char *nm = pin_get_name (c->pctldev, num);
    HEGEL_ASSERT (nm && !strcmp (nm, c->pin_names[i]), "pin %u named '%s', expected '%s'", num,
                  nm ? nm : "NULL", c->pin_names[i]);
    HEGEL_ASSERT (pin_get_from_name (c->pctldev, c->pin_names[i]) == (int) num,
                  "pin_get_from_name(%s) = %d, expected %u", c->pin_names[i],
                  pin_get_from_name (c->pctldev, c->pin_names[i]), num);
  }
  HEGEL_ASSERT (pin_get_from_name (c->pctldev, "NOSUCHPIN") == -EINVAL, "unknown pin name found");
  for (pin = 0; pin < FK_PINSPACE; pin++)
    if (!c->pin_exists[pin])
      HEGEL_ASSERT (pin_get_name (c->pctldev, (unsigned int) pin) == NULL,
                    "unregistered pin %d has a name", pin);

  /* groups */
  for (i = 0; i < c->ngroups; i++) {
    const unsigned int *pins;
    unsigned int np;
    int s = pinctrl_get_group_selector (c->pctldev, c->groups[i].name);
    HEGEL_ASSERT (s == i, "group %s selector %d, expected %d", c->groups[i].name, s, i);
    ret = pinctrl_get_group_pins (c->pctldev, c->groups[i].name, &pins, &np);
    HEGEL_ASSERT (ret == 0 && (int) np == c->groups[i].npins && pins[0] == c->groups[i].pins[0],
                  "group %s pins: ret %d, %u pins", c->groups[i].name, ret, np);
  }

  /* ranges */
  nr = hegel_draw_int (tc, 1, NR);
  for (i = 0; i < nr; i++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    r[i].name = "r";
    r[i].id = (unsigned int) i;
    r[i].base = (unsigned int) hegel_draw_int (tc, 0, 40);
    r[i].npins = (unsigned int) hegel_draw_int (tc, 1, 6);
    if (hegel_draw_bool (tc)) {
      r[i].pins = &plist[i * 6];
      for (k = 0; k < (int) r[i].npins; k++)
        plist[i * 6 + k] = (unsigned int) hegel_draw_int (tc, 0, FK_PINSPACE - 1);
    } else {
      r[i].pin_base = (unsigned int) hegel_draw_int (tc, 0, FK_PINSPACE - 1);
    }
    pinctrl_add_gpio_range (c->pctldev, &r[i]);
    added[i] = true;
    hegel_stop_span (tc, 0);
  }
  if (hegel_draw_bool (tc)) {
    int victim = hegel_draw_int (tc, 0, nr - 1);
    pinctrl_remove_gpio_range (c->pctldev, &r[victim]);
    added[victim] = false;
  }

  for (pin = 0; pin < FK_PINSPACE + 4; pin++) {
    struct pinctrl_gpio_range *expect = NULL, *got;
    for (i = 0; i < nr && !expect; i++) {
      if (!added[i])
        continue;
      if (r[i].pins) {
        for (k = 0; k < (int) r[i].npins; k++)
          if (r[i].pins[k] == (unsigned int) pin)
            expect = &r[i];
      } else if ((unsigned int) pin >= r[i].pin_base && (unsigned int) pin < r[i].pin_base + r[i].npins) {
        expect = &r[i];
      }
    }
    got = pinctrl_find_gpio_range_from_pin (c->pctldev, (unsigned int) pin);
    snprintf (buf, sizeof buf, "pin %d: range %d, expected %d", pin,
              got ? (int) got->id : -1, expect ? (int) expect->id : -1);
    HEGEL_ASSERT (got == expect, "%s", buf);
  }

  gc.label = "gc";
  gc.base = hegel_draw_int (tc, 0, 30);
  gc.ngpio = (u16) hegel_draw_int (tc, 1, 20);
  for (k = 0; k < gc.ngpio; k++) {
    struct pinctrl_gpio_range *expect = NULL, *got;
    unsigned int g = (unsigned int) (gc.base + k);
    for (i = 0; i < nr && !expect; i++)
      if (added[i] && g >= r[i].base && g < r[i].base + r[i].npins)
        expect = &r[i];
    got = pinctrl_match_gpio_range (c->pctldev, &gc, (unsigned int) k);
    HEGEL_ASSERT (got == expect, "gpio %u: matched range %d, expected %d", g,
                  got ? (int) got->id : -1, expect ? (int) expect->id : -1);
    if (got) {
      unsigned int idx = g - got->base;
      int want = got->pins ? (int) got->pins[idx] : (int) (got->pin_base + idx);
      HEGEL_ASSERT (gpio_to_pin (got, &gc, (unsigned int) k) == want, "gpio %u -> pin %d, want %d",
                    g, gpio_to_pin (got, &gc, (unsigned int) k), want);
    }
  }
  HEGEL_ASSERT (pc_w.deadlocks == 0 && pc_w.bad_unlocks == 0, "mutex misuse");

  pinctrl_unregister (c->pctldev);
  pc_device_release (&c->dev);
  HEGEL_ASSERT (pc_w.live == 0, "%ld allocations alive after unregister", pc_w.live);
}

int main (void)
{
  hegel_run_test_n (test_ranges, 1000);
  return 0;
}
