/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* pinconf_generic_parse_dt_pinmux, per its kernel-doc ("mux value [0,7]
** bits and pin identity [8,31] bits"):
**   - no "pinmux" property, or one whose length is not a multiple of 4:
**     a negative error; an empty one: -ENODATA;
**   - NULL out-parameters: -EINVAL;
**   - otherwise *npins = number of cells, pid[i] = cell >> 8,
**     pmux[i] = cell & 0xff;
**   - with a failing allocation: -ENOMEM, outputs untouched;
**   - everything it allocates is device-managed: releasing the device
**     frees all of it. */
#include "pc_dt_harness.h"

static void test_pinmux (hegel_testcase *tc)
{
  struct device_node *np;
  struct device dev;
  u32 cells[48];
  int shape, n = 0, i, ret, expect;
  unsigned int *pid = (unsigned int *) 0x10, *pmux = (unsigned int *) 0x20, npins = 777;
  bool null_args;
  char buf[160];

  pc_world_reset ();
  memset (&dev, 0, sizeof dev);
  dev.init_name = "pinctrl-fake";
  np = pc_node_new (tc, "pins");

  shape = hegel_draw_int (tc, 0, 9);       /* 0 absent, 1 empty, 2 odd length, else cells */
  if (shape == 1) {
    pc_prop_add (tc, np, "pinmux", "", 0);
  } else if (shape == 2) {
    u8 b[7] = { 1, 2, 3, 4, 5, 6, 7 };
    int len = hegel_draw_int (tc, 1, 6);
    if (len >= 4)
      len++;                               /* 1..3, 5..7: never whole cells */
    pc_prop_add (tc, np, "pinmux", b, len);
  } else if (shape >= 3) {
    n = hegel_draw_int (tc, 1, 48);
    for (i = 0; i < n; i++)
      cells[i] = (u32) hegel_draw_i64 (tc, 0, UINT32_MAX);
    pc_prop_u32s (tc, np, "pinmux", cells, n);
  }
  null_args = hegel_draw_int (tc, 0, 9) == 0;
  pc_w.fail_at = hegel_draw_int (tc, 0, 2);   /* the two devm arrays */

  if (shape == 0)
    expect = -EINVAL;
  else if (shape == 1)
    expect = -ENODATA;
  else if (shape == 2)
    expect = -EINVAL;
  else if (null_args)
    expect = -EINVAL;
  else if (pc_w.fail_at)
    expect = -ENOMEM;
  else
    expect = 0;

  ret = pinconf_generic_parse_dt_pinmux (np, &dev, null_args ? NULL : &pid,
                                         null_args ? NULL : &pmux, null_args ? NULL : &npins);
  snprintf (buf, sizeof buf, "shape %d, %d cells, null args %d, fail_at %d: ret %d (expect %d)",
            shape, n, null_args, pc_w.fail_at, ret, expect);
  hegel_note (tc, buf);

  HEGEL_ASSERT (ret == expect, "returned %d, expected %d", ret, expect);
  if (ret == 0) {
    HEGEL_ASSERT ((int) npins == n, "npins %u, %d cells", npins, n);
    for (i = 0; i < n; i++) {
      HEGEL_ASSERT (pid[i] == cells[i] >> 8, "pid[%d] = %#x for cell %#x", i, pid[i], cells[i]);
      HEGEL_ASSERT (pmux[i] == (cells[i] & 0xff), "pmux[%d] = %#x for cell %#x", i, pmux[i],
                    cells[i]);
    }
  } else if (!null_args) {
    HEGEL_ASSERT (npins == 777 && pid == (unsigned int *) 0x10 && pmux == (unsigned int *) 0x20,
                  "failed parse (%d) changed its outputs", ret);
  }
  pc_device_release (&dev);
  HEGEL_ASSERT (pc_w.live == 0, "%ld allocations alive after the device is released", pc_w.live);
  HEGEL_ASSERT (pc_w.devm_bad_free == 0, "devm_kfree of a pointer the device does not own");
}

int main (void)
{
  hegel_run_test_n (test_pinmux, 1000);
  return 0;
}
