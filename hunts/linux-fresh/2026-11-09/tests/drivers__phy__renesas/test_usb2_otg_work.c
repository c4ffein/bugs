/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** phy-rcar-gen3-usb2.c: the extcon work item on an OTG channel whose PHY
** node has no interrupt.
**
** Property (robustness): whatever the device tree (the binding makes
** `interrupts` optional; dr_mode comes from the controllers that use the
** PHY), initializing a PHY never queues a work item that was not set up.
** Probe calls INIT_WORK(&channel->work, ...) only when an IRQ exists, but
** rcar_gen3_init_for_host() / _for_peri() schedule_work(&ch->work) on
** every OTG bring-up and role change.  The shim's schedule_work() fails the
** test on a work_struct whose func is NULL (what the worker would call).
** Then: role changes through the sysfs attribute, which also schedule it.
*/
#include "hegel_c.h"
#include "phy-rcar-gen3-usb2.c"
#include "usb2_setup.h"

static void test_otg_work (hegel_testcase * tc)
{
  usb2_draw_env (tc, 1);                     /* OTG channel, irq drawn */
  int ret = usb2_probe (tc);
  HEGEL_ASSERT (ret == 0, "probe failed: %d", ret);
  struct rcar_gen3_chan * ch = env.ch;
  HEGEL_ASSERT (ch->is_otg_channel, "dr_mode set but not an OTG channel");

  int idx = hegel_draw_int (tc, PHY_INDEX_BOTH_HC, PHY_INDEX_EHCI);
  ret = ch->rphys[idx].phy->ops->init (ch->rphys[idx].phy);
  HEGEL_ASSERT (ret == 0, "init returned %d", ret);

  /* a role change, as user space would request it */
  const char * req = usb2_hw_is_host () ? "peripheral" : "host";
  ssize_t s = role_store (&env.pdev.dev, NULL, req, strlen (req));
  HEGEL_ASSERT (s == (ssize_t) strlen (req), "role_store(%s) returned %zd", req, s);
  if (ch->work.pending) sim_run_work (&ch->work);
}

int main (void)
{
  hegel_run_test_n (test_otg_work, 300);
  return 0;
}
