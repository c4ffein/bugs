/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* atmel_isi_parse_dt + probe + isi_camera_set_bus_param
** (drivers/media/platform/atmel/atmel-isi.c): the parallel-bus endpoint
** from the device tree, as v4l2_fwnode_endpoint_parse reports it, mapped
** to platform data, width_flags and ISI_CFG1.
**
** Properties:
**  - probe fails with -EINVAL for a bus width other than 8 or 10, and with
**    the parser's error when parsing fails; otherwise succeeds;
**  - data_width_flags: 8 -> DATAWIDTH_8, 10 -> DATAWIDTH_8 | DATAWIDTH_10;
**    width_flags gets bit 7 for 8-bit, bit 9 for 10-bit;
**  - HSYNC/VSYNC active-low and PCLK falling flags map one to one, BT656
**    means embedded sync; full_mode and FRATE_CAPTURE_ALL are the defaults;
**  - after the subdev binds, CFG1 carries exactly those polarity bits,
**    EMB_SYNC iff BT656, FULL_MODE and THMASK_BEATS_16. */
#include "isi_harness.h"

static void test_dt (hegel_testcase *tc)
{
  h_reset (tc);
  static const int widths[] = { 8, 10, 0, 1, 9, 12, 16 };
  h_bus_width = widths[hegel_draw_int (tc, 0, ARRAY_SIZE (widths) - 1)];
  h_bus_flags = (unsigned int) hegel_draw_int (tc, 0, 0xff);
  h_bus_type = hegel_draw_bool (tc) ? V4L2_MBUS_BT656 : V4L2_MBUS_PARALLEL;
  h_parse_ret = hegel_draw_int (tc, 0, 4) == 0 ? -EINVAL : 0;
  h_draw_sensor (tc, false, 2048);

  char note[96];
  snprintf (note, sizeof note, "width=%d flags=0x%x bt656=%d parse=%d", h_bus_width,
            h_bus_flags, h_bus_type == V4L2_MBUS_BT656, h_parse_ret);
  hegel_note (tc, note);

  memset (&h_pdev, 0, sizeof h_pdev);
  int ret = atmel_isi_probe (&h_pdev);
  if (h_parse_ret) {
    HEGEL_ASSERT (ret == h_parse_ret, "parse error %d, probe returned %d", h_parse_ret, ret);
    return;
  }
  if (h_bus_width != 8 && h_bus_width != 10) {
    HEGEL_ASSERT (ret == -EINVAL, "bus width %d accepted (%d)", h_bus_width, ret);
    return;
  }
  HEGEL_ASSERT (ret == 0, "probe failed: %d", ret);
  struct atmel_isi *isi = platform_get_drvdata (&h_pdev);
  struct isi_platform_data *pd = &isi->pdata;
  u32 wf = h_bus_width == 8 ? ISI_DATAWIDTH_8 : ISI_DATAWIDTH_8 | ISI_DATAWIDTH_10;
  HEGEL_ASSERT (pd->data_width_flags == wf, "data_width_flags 0x%x", pd->data_width_flags);
  HEGEL_ASSERT (isi->width_flags == (h_bus_width == 8 ? (1 << 7) : (1 << 7) | (1 << 9)),
                "width_flags 0x%x", isi->width_flags);
  HEGEL_ASSERT (!!pd->hsync_act_low == !!(h_bus_flags & V4L2_MBUS_HSYNC_ACTIVE_LOW), "hsync");
  HEGEL_ASSERT (!!pd->vsync_act_low == !!(h_bus_flags & V4L2_MBUS_VSYNC_ACTIVE_LOW), "vsync");
  HEGEL_ASSERT (!!pd->pclk_act_falling == !!(h_bus_flags & V4L2_MBUS_PCLK_SAMPLE_FALLING),
                "pclk");
  HEGEL_ASSERT (!!pd->has_emb_sync == (h_bus_type == V4L2_MBUS_BT656), "emb sync");
  HEGEL_ASSERT (pd->full_mode == 1 && pd->frate == ISI_CFG1_FRATE_CAPTURE_ALL, "defaults");

  HEGEL_ASSERT (isi_graph_notify_bound (&isi->notifier, &h_sd, NULL) == 0, "bound");
  HEGEL_ASSERT (isi_graph_notify_complete (&isi->notifier) == 0, "complete");
  u32 cfg1 = h_regs[ISI_CFG1 / 4];
  u32 want = ISI_CFG1_THMASK_BEATS_16 | ISI_CFG1_FULL_MODE;
  if (pd->hsync_act_low) want |= ISI_CFG1_HSYNC_POL_ACTIVE_LOW;
  if (pd->vsync_act_low) want |= ISI_CFG1_VSYNC_POL_ACTIVE_LOW;
  if (pd->pclk_act_falling) want |= ISI_CFG1_PIXCLK_POL_ACTIVE_FALLING;
  if (pd->has_emb_sync) want |= ISI_CFG1_EMB_SYNC;
  HEGEL_ASSERT (cfg1 == want, "CFG1 0x%x, expected 0x%x", cfg1, want);
  HEGEL_ASSERT (h_pm_usage == 0, "runtime PM usage %d after set_bus_param", h_pm_usage);
}

int main (void)
{
  hegel_run_test_n (test_dt, 500);
  return 0;
}
