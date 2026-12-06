/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* ip22_gio_init (arch/mips/sgi-ip22/ip22-gio.c): bus bring-up and slot scan.
**
** Model: each slot holds nothing (the bus faults) or a card that answers
** 32-bit reads with a non-zero id word and faults byte reads (the simplest
** "present" path of ip22_gio_id).  Machine type from sgioc->sysid bit 0.
** Properties:
**   - root_device_register failing: its error is returned, nothing else runs;
**   - bus_register failing: its error is returned and the root device is
**     unregistered once, no slot is probed;
**   - otherwise 0 is returned, the bus resource is requested once, and
**     exactly the present cards among the scanned slots are registered, each
**     with the slot's base address and IRQ:
**       Indigo2 (fullhouse): slot 0 GFX and slot 1 EXP0, both SGI_GIO_1_IRQ;
**       Indy: slot 0 GFX (SGI_GIO_0_IRQ) only when reading the second HPC3's
**       pbdma[1] faults, slot 1 EXP0 (SGI_GIOEXP0_IRQ), slot 2 EXP1
**       (SGI_GIOEXP1_IRQ).
**   - every registered device has the root device as parent. */
#include "gio_sim.h"

static void test_init (hegel_testcase *tc)
{
  int present[3], fullhouse, i, rc, want_n = 0, want_rc = 0;
  int want_slot[3], want_irq[3];
  char note[160];

  sim_reset ();
  sim_ioc.sysid = (u8) hegel_draw_int (tc, 0, 255);
  fullhouse = sim_ioc.sysid & SGIOC_SYSID_FULLHOUSE;
  sim_pbdma_dbe = hegel_draw_bool (tc);
  for (i = 0; i < 3; i++) {
    present[i] = hegel_draw_bool (tc);
    if (present[i]) {
      struct sim_reg *r = sim_add_reg (sim_slot_base[i]);
      r->v = (u32) hegel_draw_i64 (tc, 1, 0xffffffffLL);
      r->dbe8 = 1;
    }
  }
  if (hegel_draw_int (tc, 0, 7) == 0)
    kshim_root_err = -ENOMEM;
  else if (hegel_draw_int (tc, 0, 7) == 0)
    kshim_bus_register_rc = -EBUSY;
  snprintf (note, sizeof note, "fullhouse=%d pbdma_dbe=%d present=%d%d%d root_err=%d bus_rc=%d",
            fullhouse, sim_pbdma_dbe, present[0], present[1], present[2], kshim_root_err,
            kshim_bus_register_rc);
  hegel_note (tc, note);

  if (kshim_root_err)
    want_rc = kshim_root_err;
  else if (kshim_bus_register_rc)
    want_rc = kshim_bus_register_rc;
  else if (fullhouse) {
    for (i = 0; i < 2; i++)
      if (present[i]) {
        want_slot[want_n] = i;
        want_irq[want_n++] = SGI_GIO_1_IRQ;
      }
  } else {
    if (sim_pbdma_dbe && present[0]) {
      want_slot[want_n] = 0;
      want_irq[want_n++] = SGI_GIO_0_IRQ;
    }
    if (present[1]) {
      want_slot[want_n] = 1;
      want_irq[want_n++] = SGI_GIOEXP0_IRQ;
    }
    if (present[2]) {
      want_slot[want_n] = 2;
      want_irq[want_n++] = SGI_GIOEXP1_IRQ;
    }
  }

  rc = ip22_gio_init ();
  HEGEL_ASSERT (rc == want_rc, "ip22_gio_init returned %d, expected %d", rc, want_rc);
  HEGEL_ASSERT (kshim_ndevs == want_n, "%d devices registered, expected %d", kshim_ndevs,
                want_n);
  if (kshim_root_err) {
    HEGEL_ASSERT (kshim_root_unregistered == 0, "unregistered a root that never existed");
    HEGEL_ASSERT (kshim_bus == NULL, "bus registered after root failure");
  } else if (kshim_bus_register_rc) {
    HEGEL_ASSERT (kshim_root_unregistered == 1, "root unregistered %d times",
                  kshim_root_unregistered);
    HEGEL_ASSERT (kshim_request_resource_calls == 0, "resource requested after bus failure");
  } else {
    HEGEL_ASSERT (kshim_bus == &gio_bus_type, "gio bus not registered");
    HEGEL_ASSERT (kshim_request_resource_calls == 1, "resource requested %d times",
                  kshim_request_resource_calls);
    HEGEL_ASSERT (kshim_root_unregistered == 0, "root unregistered on success");
  }
  for (i = 0; i < kshim_ndevs && i < want_n; i++) {
    struct gio_device *g = to_gio_device (kshim_devs[i]);
    HEGEL_ASSERT ((int) g->slotno == want_slot[i], "device %d: slot %u, expected %d", i,
                  g->slotno, want_slot[i]);
    HEGEL_ASSERT ((int) g->irq == want_irq[i], "slot %u: irq %u, expected %d", g->slotno,
                  g->irq, want_irq[i]);
    HEGEL_ASSERT (g->resource.start == sim_slot_base[want_slot[i]], "slot %u: base %llx",
                  g->slotno, (unsigned long long) g->resource.start);
    HEGEL_ASSERT (g->dev.parent == &kshim_root_dev, "slot %u: parent is not the gio root",
                  g->slotno);
  }
}

int main (void)
{
  return hegel_run_test_result_n (test_init, 1000);
}
