/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* stmmac_vlan.c — the RX VLAN filter table (dwmac_vlan_ops' add / del /
** restore) against a set model, on a fake register file.
**
** Device model (fake MMIO): with more than one filter, MAC_VLAN_Tag is the
** indirect-access control register: a write with OB set commits
** MAC_VLAN_Tag_Data into filter slot OFS and clears OB (unless the test made
** the device "stuck", in which case OB stays set and the driver's poll
** times out).  With a single filter, MAC_VLAN_Tag simply holds the VID.
**
** Property (one random sequence of add / del / ifdown / ifup+restore per
** case, num_vlan read through stmmac_get_num_vlan from a drawn HW_FEATURE3):
**  - return codes: vid > 4095 -> -EINVAL; single filter: vid 0 or a second
**    vid -> -EPERM; extended: duplicate -> 0, full -> -EPERM, stuck device
**    while running -> -EBUSY;
**  - hw->vlan_filter holds exactly the model's set, one (ETV|VEN|vid) entry
**    per vid (extended) or the vid itself (single), unchanged by a failure;
**  - whenever the interface is running, the device's filter slots (or its
**    single VID) mirror hw->vlan_filter. */

#include "hegel_c.h"
#include "stmmac_shim.h"
#include "stmmac_vlan.c"

#define MMIO_SIZE 0x400

static u8 *mmio;
static int dev_extended;
static int dev_stuck;
static u32 dev_filter[32];

static void
dev_write (volatile void *addr, u32 val)
{
  size_t off = (size_t)((const u8 *)(uintptr_t)addr - mmio);
  if (!dev_extended || off != VLAN_TAG || !(val & VLAN_TAG_CTRL_OB))
    return;
  if (dev_stuck)
    return;                               /* OB never clears: poll times out */
  u32 idx = (val & VLAN_TAG_CTRL_OFS_MASK) >> VLAN_TAG_CTRL_OFS_SHIFT;
  if (!(val & VLAN_TAG_CTRL_CT))
    dev_filter[idx] = *(volatile u32 *)(mmio + VLAN_TAG_DATA);
  *(volatile u32 *)addr = val & ~VLAN_TAG_CTRL_OB;
}

/* The model: which vids are filtered. */
static bool model[4096];
static unsigned model_n;

static void
check_state (hegel_testcase *tc, struct mac_device_info *hw, struct net_device *dev,
             int step)
{
  if (hw->num_vlan == 1) {
    u32 v = hw->vlan_filter[0];
    HEGEL_ASSERT (model_n <= 1, "step %d: single filter model holds %u vids", step, model_n);
    if (model_n == 0)
      HEGEL_ASSERT ((v & VLAN_TAG_VID) == 0, "step %d: filter holds %u, model empty", step, v);
    else
      HEGEL_ASSERT (model[v & VLAN_TAG_VID] && (v & VLAN_TAG_VID) != 0,
                    "step %d: filter holds %u, not the model's vid", step, v);
    if (dev->running) {
      u32 reg = *(volatile u32 *)(mmio + VLAN_TAG);
      HEGEL_ASSERT ((reg & VLAN_TAG_VID) == (v & VLAN_TAG_VID),
                    "step %d: device VID %u, driver %u", step, reg & VLAN_TAG_VID, v);
    }
    return;
  }
  unsigned used = 0;
  for (unsigned i = 0; i < hw->num_vlan; i++) {
    u32 v = hw->vlan_filter[i];
    if (v & VLAN_TAG_DATA_VEN) {
      used++;
      HEGEL_ASSERT (v == (VLAN_TAG_DATA_ETV | VLAN_TAG_DATA_VEN | (v & VLAN_TAG_DATA_VID)),
                    "step %d: slot %u = %08x has stray bits", step, i, v);
      HEGEL_ASSERT ((v & VLAN_TAG_DATA_VID) < 4096 && model[v & VLAN_TAG_DATA_VID],
                    "step %d: slot %u holds vid %u not in the model", step, i,
                    v & VLAN_TAG_DATA_VID);
      for (unsigned j = 0; j < i; j++)
        HEGEL_ASSERT (hw->vlan_filter[j] != v, "step %d: vid %u in slots %u and %u",
                      step, v & VLAN_TAG_DATA_VID, j, i);
    } else {
      HEGEL_ASSERT (v == 0, "step %d: disabled slot %u = %08x", step, i, v);
    }
    if (dev->running)
      HEGEL_ASSERT (dev_filter[i] == v, "step %d: device slot %u = %08x, driver %08x",
                    step, i, dev_filter[i], v);
  }
  HEGEL_ASSERT (used == model_n, "step %d: %u slots in use, model has %u", step, used, model_n);
  for (unsigned i = hw->num_vlan; i < 32; i++)
    HEGEL_ASSERT (hw->vlan_filter[i] == 0, "step %d: slot %u beyond num_vlan used", step, i);
}

static void
vlan_model (hegel_testcase *tc)
{
  static const unsigned nrvf[8] = { 1, 4, 8, 16, 24, 32, 1, 1 };
  struct mac_device_info hw;
  struct net_device dev;
  char buf[160];

  mmio = hegel_alloc (tc, MMIO_SIZE);
  memset (&hw, 0, sizeof hw);
  memset (&dev, 0, sizeof dev);
  memset (dev_filter, 0, sizeof dev_filter);
  memset (model, 0, sizeof model);
  model_n = 0;
  dev_stuck = 0;
  kshim_write_hook = dev_write;
  kshim_read_hook = NULL;

  u32 feat = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  *(u32 *)(mmio + HW_FEATURE3) = feat;
  hw.num_vlan = stmmac_get_num_vlan (mmio);
  HEGEL_ASSERT (hw.num_vlan == nrvf[feat & 7], "NRVF %u gave %u filters", feat & 7,
                hw.num_vlan);
  hw.pcsr = mmio;
  dev.base_addr = (unsigned long)(uintptr_t)mmio;
  dev_extended = hw.num_vlan > 1;
  dev.running = HEGEL_DRAW_BOOL ();
  /* Small vid space so adds, dups and deletes collide. */
  int vmax = HEGEL_DRAW_BOOL () ? 4095 : 2 * (int)hw.num_vlan + 2;

  snprintf (buf, sizeof buf, "num_vlan=%u running=%d", hw.num_vlan, dev.running);
  hegel_note (tc, buf);

  int steps = HEGEL_DRAW_INT (1, 60);
  for (int s = 0; s < steps; s++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int op = HEGEL_DRAW_INT (0, 9);
    int vid = HEGEL_DRAW_INT (0, vmax);
    if (HEGEL_DRAW_INT (0, 15) == 0)
      vid = HEGEL_DRAW_INT (4096, 65535);         /* out of range */
    dev_stuck = dev.running && HEGEL_DRAW_INT (0, 15) == 0;
    hegel_stop_span (tc, 0);

    if (op <= 4) {
      snprintf (buf, sizeof buf, "step %d: add %d%s", s, vid, dev_stuck ? " (stuck)" : "");
      hegel_note (tc, buf);
      int r = vlan_add_hw_rx_fltr (&dev, &hw, htons (ETH_P_8021Q), (u16)vid);
      int want;
      if ((u16)vid > 4095)
        want = -EINVAL;
      else if (hw.num_vlan == 1)
        want = (vid == 0 || model_n > 0) ? -EPERM : 0;
      else if (model[(u16)vid])
        want = 0;
      else if (model_n == hw.num_vlan)
        want = -EPERM;
      else
        want = dev_stuck ? -EBUSY : 0;
      HEGEL_ASSERT (r == want, "step %d: add %d returned %d, expected %d", s, vid, r, want);
      if (r == 0 && !model[(u16)vid]) {
        model[(u16)vid] = true;
        model_n++;
      }
    } else if (op <= 7) {
      snprintf (buf, sizeof buf, "step %d: del %d%s", s, vid, dev_stuck ? " (stuck)" : "");
      hegel_note (tc, buf);
      int r = vlan_del_hw_rx_fltr (&dev, &hw, htons (ETH_P_8021Q), (u16)vid);
      int present = (u16)vid <= 4095 && model[(u16)vid];
      int want = (hw.num_vlan > 1 && present && dev_stuck) ? -EBUSY : 0;
      HEGEL_ASSERT (r == want, "step %d: del %d returned %d, expected %d", s, vid, r, want);
      if (r == 0 && present) {
        model[(u16)vid] = false;
        model_n--;
      }
    } else if (op == 8) {
      hegel_note (tc, "ifdown");
      dev.running = 0;
    } else {
      /* ifup: stmmac_hw_setup -> stmmac_vlan_restore -> restore_hw_vlan_rx_fltr */
      hegel_note (tc, "ifup + restore");
      dev_stuck = 0;
      dev.running = 1;
      vlan_restore_hw_rx_fltr (&dev, &hw);
    }
    dev_stuck = 0;
    check_state (tc, &hw, &dev, s);
  }
  kshim_write_hook = NULL;
}

int
main (void)
{
  return hegel_run_test_result_n (vlan_model, 1500);
}
