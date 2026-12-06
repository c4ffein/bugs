/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Shared generator for the phy-rcar-gen3-usb2.c tests: draws a SoC data
** variant and a device tree, probes the driver for real, and offers the
** model of rcar_gen3_check_id() the tests compare against.  Include after
** "phy-rcar-gen3-usb2.c".
*/
#ifndef USB2_SETUP_H
#define USB2_SETUP_H

#define USB2_MMIO_SIZE 0x700

static const struct rcar_gen3_phy_drv_data * const usb2_variants[] = {
  &rcar_gen3_phy_usb2_data,
  &rz_g1c_phy_usb2_data,
  &rz_g2l_phy_usb2_data,
  &rz_g3s_phy_usb2_data,
  &rz_t2h_phy_usb2_data,
  &rz_v2h_phy_usb2_data,
};
static const char * const usb2_variant_names[] = {
  "rcar_gen3", "rz_g1c", "rz_g2l", "rz_g3s", "rz_t2h", "rz_v2h",
};

struct usb2_env {
  struct platform_device pdev;
  struct device_node     np;
  struct device_node     vbus_node;
  struct regulator       vbus;
  struct reset_control   rstc;
  int                    variant;
  int                    has_vbus;
  int                    has_vbus_node;
  struct rcar_gen3_chan * ch;
};

static struct usb2_env env;

/* 1: the PHY node always has an interrupt.  Tests about other properties
** set it, so they are not stopped by the missing-INIT_WORK finding that
** test_usb2_otg_work.c is about. */
static int usb2_force_irq;

/* Draw a configuration.  otg: 1 forces an OTG channel (some dr_mode set),
** 0 lets it vary.  The hardware status registers get drawn values. */
static void usb2_draw_env (hegel_testcase * tc, int otg)
{
  memset (&env, 0, sizeof env);
  sim_mmio_setup (USB2_MMIO_SIZE, 0);
  env.variant = hegel_draw_int (tc, 0, (int) ARRAY_SIZE (usb2_variants) - 1);

  env.np.name = "usb-phy";
  env.np.available = true;
  if (otg) {
    int m = hegel_draw_int (tc, USB_DR_MODE_HOST, USB_DR_MODE_OTG);
    int idx = hegel_draw_int (tc, 0, 3);
    env.np.dr_mode_by_phy[idx] = m;
  } else {
    for (int i = 0; i < 4; i++)
      env.np.dr_mode_by_phy[i] = hegel_draw_int (tc, 0, 4) <= 1
                                 ? hegel_draw_int (tc, USB_DR_MODE_HOST, USB_DR_MODE_OTG)
                                 : USB_DR_MODE_UNKNOWN;
  }
  if (HEGEL_DRAW_BOOL ()) sim_of_add_prop (&env.np, "renesas,no-otg-pins", false, 0);

  env.has_vbus = HEGEL_DRAW_BOOL ();
  env.has_vbus_node = env.has_vbus && HEGEL_DRAW_BOOL ();
  if (env.has_vbus_node) {
    env.vbus_node.name = "vbus-regulator";
    env.vbus_node.available = true;
    env.np.children[env.np.nchildren++] = &env.vbus_node;
  }

  /* hardware state at probe: status bits drawn, control registers at 0 */
  sim_set32 (USB2_ADPCTRL, (u32) hegel_draw_int (tc, 0, 3) << 18);   /* VBUSVALID, IDDIG */
  sim_set32 (USB2_LINECTRL1, (u32) hegel_draw_int (tc, 0, 1));         /* IDMON */
  sim_set32 (USB2_VBCTRL, (u32) hegel_draw_int (tc, 0, 15) << 28);     /* VBSTA */

  sim_pdev_init (&env.pdev, &env.np);
  env.pdev.dev.match_data = usb2_variants[env.variant];
  env.pdev.dev.rstc = &env.rstc;
  if (env.has_vbus) env.pdev.dev.vbus = &env.vbus;
  env.pdev.dev.irq = (usb2_force_irq || HEGEL_DRAW_BOOL ()) ? 42 : -ENXIO;

  char note[160];
  snprintf (note, sizeof note,
            "variant=%s dr_mode=%d,%d,%d,%d no_otg_pins=%d vbus=%d vbus_node=%d irq=%d",
            usb2_variant_names[env.variant], env.np.dr_mode_by_phy[0], env.np.dr_mode_by_phy[1],
            env.np.dr_mode_by_phy[2], env.np.dr_mode_by_phy[3],
            of_property_read_bool (&env.np, "renesas,no-otg-pins"), env.has_vbus,
            env.has_vbus_node, env.pdev.dev.irq);
  hegel_note (tc, note);
}

static int usb2_probe (hegel_testcase * tc)
{
  int ret = rcar_gen3_phy_usb2_probe (&env.pdev);
  env.ch = env.pdev.dev.drvdata;
  char note[64];
  snprintf (note, sizeof note, "probe returned %d", ret);
  hegel_note (tc, note);
  return ret;
}

/* The ID-pin decision rcar_gen3_check_id() should take, from the
** documented register meaning: true = B-device (peripheral). */
static bool usb2_model_check_id (const struct rcar_gen3_chan * ch)
{
  u32 adp = sim_reg32 (USB2_ADPCTRL), line = sim_reg32 (USB2_LINECTRL1);
  if (ch->phy_data->vblvl_ctrl)
    return !!(adp & USB2_ADPCTRL_IDDIG) == !!(adp & USB2_ADPCTRL_VBUSVALID);
  if (!ch->uses_otg_pins) return ch->dr_mode != USB_DR_MODE_HOST;
  if (ch->phy_data->no_adp_ctrl) return !!(line & USB2_LINECTRL1_USB2_IDMON);
  return !!(adp & USB2_ADPCTRL_IDDIG);
}

static bool usb2_hw_is_host (void)
{ return !(sim_reg32 (USB2_COMMCTRL) & USB2_COMMCTRL_OTG_PERI); }

/* A PHY-core-style call: returns the op's result, or 1 if the op is absent. */
static int usb2_call (struct phy * p, int op)
{
  const struct phy_ops * o = p->ops;
  int (*fn) (struct phy *) = op == 0 ? o->init : op == 1 ? o->exit
                           : op == 2 ? o->power_on : o->power_off;
  if (!fn) return 1;
  return fn (p);
}

#endif
