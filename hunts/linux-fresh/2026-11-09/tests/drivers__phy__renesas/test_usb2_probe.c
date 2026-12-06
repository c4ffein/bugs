/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** phy-rcar-gen3-usb2.c: rcar_gen3_phy_usb2_probe() resource handling.
**
** Drawn: SoC variant, OTG or not, VBUS supply absent / present / failing
** with -EPROBE_DEFER or another error, supply already on at boot, an
** internal "vbus-regulator" node, its registration failing, a PHY create
** failing, the IRQ lookup result (none, deferred, a line).
**
** Properties:
**   - a successful probe leaves channel->vbus NULL or a valid supply
**     (never an ERR_PTR, which every later "if (channel->vbus)" would
**     dereference), sets drvdata, registers the provider, and creates the
**     role attribute iff the channel is OTG;
**   - -EPROBE_DEFER from the supply or the IRQ lookup is propagated;
**   - after the driver core releases the device's devres (probe failure,
**     or unbind after success), the shared reset is asserted as often as
**     probe deasserted it and the VBUS supply holds no enable of this
**     device (no leak, no extra disable).
*/
#include "hegel_c.h"
#include "phy-rcar-gen3-usb2.c"
#include "usb2_setup.h"

static void test_probe (hegel_testcase * tc)
{
  usb2_draw_env (tc, HEGEL_DRAW_BOOL ());
  struct device * dev = &env.pdev.dev;
  int vbus_err = 0;
  if (env.has_vbus) {
    int e = hegel_draw_int (tc, 0, 5);
    vbus_err = e == 0 ? -EPROBE_DEFER : e == 1 ? -ENODEV : 0;
    env.vbus.get_err = vbus_err;
    env.vbus.hw_on_at_boot = HEGEL_DRAW_BOOL ();
  }
  dev->regulator_register_fail = hegel_draw_int (tc, 0, 5) == 0;
  dev->phy_create_fail_at = hegel_draw_int (tc, 0, 5) == 0 ? hegel_draw_int (tc, 0, 3) : -1;
  int irqsel = hegel_draw_int (tc, 0, 3);
  dev->irq = irqsel == 0 ? -ENXIO : irqsel == 1 ? -EPROBE_DEFER : 42;
  bool boot_on = env.vbus.hw_on_at_boot;

  char note[128];
  snprintf (note, sizeof note, "vbus_err=%d boot_on=%d reg_fail=%d phy_fail_at=%d irq=%d",
            vbus_err, boot_on, dev->regulator_register_fail, dev->phy_create_fail_at, dev->irq);
  hegel_note (tc, note);

  int ret = usb2_probe (tc);
  struct rcar_gen3_chan * ch = env.ch;

  if (ret == 0) {
    HEGEL_ASSERT (ch != NULL, "probe succeeded without drvdata");
    HEGEL_ASSERT (!IS_ERR (ch->vbus), "probe succeeded with channel->vbus = ERR_PTR(%ld)",
                  PTR_ERR (ch->vbus));
    HEGEL_ASSERT (dev->provider_registered, "probe succeeded without a provider");
    HEGEL_ASSERT (dev->attr_created == (ch->is_otg_channel ? 1 : 0),
                  "role attribute created %d times (otg=%d)", dev->attr_created,
                  ch->is_otg_channel);
  } else {
    HEGEL_ASSERT (ret < 0, "probe returned %d", ret);
  }
  if (vbus_err == -EPROBE_DEFER && ch && ch->phy_data &&
      ch->phy_data->no_adp_ctrl == false && dev->phy_create_fail_at < 0)
    HEGEL_ASSERT (ret == -EPROBE_DEFER, "deferred VBUS supply not propagated: %d", ret);
  if (dev->irq == -EPROBE_DEFER && ret == 0)
    hegel_fail ("probe succeeded although the IRQ lookup deferred");

  /* the driver core: probe failure or unbind releases devres */
  if (ret == 0 && ch && ch->is_otg_channel) {
    struct platform_driver * d = &rcar_gen3_phy_usb2_driver;
    d->remove (&env.pdev);
    HEGEL_ASSERT (dev->attr_created == 0, "remove left the role attribute");
  }
  sim_devres_release (dev);
  HEGEL_ASSERT (env.rstc.underflow == 0, "reset asserted more often than deasserted");
  HEGEL_ASSERT (env.rstc.deasserted == 0, "reset left deasserted %d times after release",
                env.rstc.deasserted);
  if (env.has_vbus) {
    HEGEL_ASSERT (env.vbus.underflow == 0, "VBUS supply disabled more often than enabled");
    int left = env.vbus.enable_count;
    HEGEL_ASSERT (left == 0, "VBUS supply still holds %d enable(s) after release "
                  "(boot_on=%d internal=%d)", left, boot_on, ch ? ch->otg_internal_reg : -1);
  }
}

int main (void)
{
  hegel_run_test_n (test_probe, 1500);
  return 0;
}
