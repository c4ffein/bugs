/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Model test: drivers/reset/reset-simple.c, probed through
** reset_simple_probe (each entry of reset_simple_dt_ids) and registered
** with the real core.c, on a register block that is a malloc of exactly
** the resource size (ASan sees any access outside it).
**
** Properties:
**   - nr_resets is devdata->nr_resets when set, else resource size * 8,
**     and the controller works at membase + reg_offset;
**   - .assert / .deassert of id change exactly bit id % 32 of 32-bit
**     word id / 32 (set to assert unless active_low) and nothing else;
**   - .status reports asserted iff the bit reads as set
**     (!status_active_low) or clear (status_active_low);
**   - .reset with reset_us == 0 (probe never sets it) is -ENOTSUPP;
**   - the consumer API reaches the same bits (exclusive get of a line,
**     deassert / assert), and lines >= nr_resets are refused (-EINVAL);
**   - devres release unregisters the controller.
** Run 1 draws resource sizes that are multiples of 4 (what DTs describe).
** Run 2 allows any size: nr_resets = size * 8 then covers bytes past
** the last whole 32-bit word, and readl / writel of the last bank read
** and write past the resource (expected red?, low severity: needs a DT
** "reg" size that is not a multiple of 4). */

#include "reset_harness.h"

static int n_dt_ids (void)
{
  int n = 0;
  while (reset_simple_dt_ids[n].compatible[0])
    n++;
  return n;
}

static bool g_any_size;

static void test_simple (hegel_testcase * tc)
{
  h_tc = tc;
  int k = hegel_draw_int (tc, 0, n_dt_ids () - 1);
  const struct reset_simple_devdata * dd = reset_simple_dt_ids[k].data;
  u32 reg_offset = dd ? dd->reg_offset : 0;
  unsigned long min = reg_offset + (dd && dd->nr_resets ? dd->nr_resets / 8 : 4);
  unsigned long size;
  if (g_any_size)
    size = (unsigned long) hegel_draw_int (tc, 1, 64);
  else
    size = 4UL * (unsigned long) hegel_draw_int (tc, 1, 16);
  if (size < min)
    size = min;
  char msg[160];
  snprintf (msg, sizeof msg, "compatible %s, resource %lu bytes", reset_simple_dt_ids[k].compatible,
            size);
  hegel_note (tc, msg);

  u8 * regs = malloc (size);
  u8 * model = malloc (size);
  HEGEL_ASSERT (regs && model, "malloc");
  for (unsigned long i = 0; i < size; i++)
    regs[i] = model[i] = (u8) hegel_draw_int (tc, 0, 255);

  static struct device_node np;
  struct platform_device pdev;
  memset (&pdev, 0, sizeof pdev);
  memset (&np, 0, sizeof np);
  np.fwnode.name = "simple-reset";
  pdev.dev.name = "simple-reset";
  pdev.dev.of_node = &np;
  shim_match_data = dd;
  shim_membase = regs;
  shim_res.start = 0x1000;
  shim_res.end = 0x1000 + size - 1;

  int r = reset_simple_probe (&pdev);
  HEGEL_ASSERT (r == 0, "reset_simple_probe returned %d", r);
  struct reset_controller_dev * rcdev =
    list_first_entry (&reset_controller_list, struct reset_controller_dev, list);
  struct reset_simple_data * data = to_reset_simple_data (rcdev);
  unsigned int want_nr = dd && dd->nr_resets ? dd->nr_resets : (unsigned int) (size * 8);
  HEGEL_ASSERT (rcdev->nr_resets == want_nr, "nr_resets %u, expected %u", rcdev->nr_resets,
                want_nr);
  HEGEL_ASSERT ((u8 *) data->membase == regs + reg_offset, "membase not at reg_offset");
  bool al = data->active_low, sal = data->status_active_low;

  int ops = hegel_draw_int (tc, 1, 20);
  for (int i = 0; i < ops; i++) {
    unsigned long id;
    switch (hegel_draw_int (tc, 0, 2)) {
    case 0:  id = rcdev->nr_resets - 1; break;
    case 1:  id = (unsigned long) hegel_draw_int (tc, 0, 31); break;
    default: id = (unsigned long) hegel_draw_int (tc, 0, (int) rcdev->nr_resets - 1); break;
    }
    if (id >= rcdev->nr_resets) id = rcdev->nr_resets - 1;
    int op = hegel_draw_int (tc, 0, 3);
    unsigned long byte = reg_offset + (id / 32) * 4 + (id % 32) / 8;  /* little-endian word */
    u8 bit = (u8) (1u << (id % 8));
    snprintf (msg, sizeof msg, "op %d on id %lu (byte %lu)", op, id, byte);
    hegel_note (tc, msg);
    switch (op) {
    case 0:
    case 1: {
      bool do_assert = op == 0;
      r = do_assert ? rcdev->ops->assert (rcdev, id) : rcdev->ops->deassert (rcdev, id);
      HEGEL_ASSERT (r == 0, "%s returned %d", do_assert ? "assert" : "deassert", r);
      if (byte < size) {
        if (do_assert ^ al) model[byte] |= bit;
        else model[byte] &= (u8) ~bit;
      }
      HEGEL_ASSERT (memcmp (regs, model, size) == 0, "%s of id %lu changed other bits",
                    do_assert ? "assert" : "deassert", id);
      break;
    }
    case 2: {
      r = rcdev->ops->status (rcdev, id);
      bool set = byte < size && (regs[byte] & bit);
      int want = sal ? !set : set;
      HEGEL_ASSERT (r == want, "status of id %lu = %d, bit is %d (status_active_low %d)", id, r,
                    set, sal);
      break;
    }
    default:
      r = rcdev->ops->reset (rcdev, id);
      HEGEL_ASSERT (r == -ENOTSUPP, "reset with reset_us == 0 returned %d", r);
      HEGEL_ASSERT (memcmp (regs, model, size) == 0, "unsupported reset changed registers");
      break;
    }
  }

  /* through the consumer API */
  struct h_consumer c;
  h_consumer_init (&c, "consumer");
  unsigned long id = (unsigned long) hegel_draw_int (tc, 0, (int) rcdev->nr_resets - 1);
  c.fw.nres = 2;
  c.fw.res[0].prov = &np.fwnode;
  c.fw.res[0].nargs = 1;
  c.fw.res[0].args[0] = id;
  c.fw.res[1].prov = &np.fwnode;
  c.fw.res[1].nargs = 1;
  c.fw.res[1].args[0] = rcdev->nr_resets + (u64) hegel_draw_int (tc, 0, 100);
  struct reset_control * rc = h_get (&c, 0, RESET_CONTROL_EXCLUSIVE);
  HEGEL_ASSERT (!IS_ERR_OR_NULL (rc), "consumer get of id %lu failed", id);
  HEGEL_ASSERT (reset_control_deassert (rc) == 0, "consumer deassert failed");
  if (sal == al)
    HEGEL_ASSERT (reset_control_status (rc) == 0, "status after deassert reports asserted");
  HEGEL_ASSERT (reset_control_assert (rc) == 0, "consumer assert failed");
  if (sal == al)
    HEGEL_ASSERT (reset_control_status (rc) == 1, "status after assert reports deasserted");
  reset_control_put (rc);
  struct reset_control * bad = h_get (&c, 1, RESET_CONTROL_EXCLUSIVE);
  HEGEL_ASSERT (PTR_ERR (bad) == -EINVAL, "line >= nr_resets gave %ld", (long) PTR_ERR (bad));

  shim_devres_release_all (&pdev.dev);
  HEGEL_ASSERT (shim_list_len (&reset_controller_list) == 0,
                "devres release left the controller registered");
  free (regs);
  free (model);
}

int main (void)
{
  int fail = 0;
  g_any_size = false;
  fail |= hegel_run_test_result_n (test_simple, 1000);
  g_any_size = true;
  fail |= hegel_run_test_result_n (test_simple, 500);
  return fail;
}
