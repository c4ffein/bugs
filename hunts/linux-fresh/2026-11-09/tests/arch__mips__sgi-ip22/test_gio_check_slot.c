/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* ip22_check_gio (arch/mips/sgi-ip22/ip22-gio.c): probing one GIO slot.
**
** Slot model: optionally a GR2/GR3 "mystery" register at +0x6A07C, a card id
** register at the slot base, a Newport user-status register at +0xF133C; the
** rest of the bus faults.  Expected outcome, from the code's comments:
**   GR2 mystery reads 0xdeadbeef     -> id word 0x7f
**   else an id at the slot base      -> that word
**   else Newport ustatus is readable -> id word 0x7e
**   else                             -> empty slot, nothing registered
** Properties:
**   - a device is registered iff the slot is non-empty, with id GIO_ID(word),
**     the first name in gio_name_table with that id (else "Unknown"), slotno,
**     irq, resource [base, base + 0x3fffff] IORESOURCE_MEM, device name "%d";
**   - giopar gains the slot's 64-bit bit iff the word has GIO_32BIT_ID and
**     GIO_64BIT_IFACE, and no other giopar bit changes;
**   - when device_register fails, the gio_device is released exactly once
**     (put_device -> gio_release_dev) and nothing stays registered.
** Card words whose byte reads succeed get a zero revision byte here: the
** sub-word comparison itself is test_gio_id.c's job. */
#include "gio_sim.h"

static const u32 slot64_bit[3] = {
  SGIMC_GIOPAR_GFX64, SGIMC_GIOPAR_EXP064, SGIMC_GIOPAR_EXP164
};

static void draw_card (hegel_testcase *tc, struct sim_reg *r)
{
  r->v = sim_draw_id_word (tc);
  r->dbe32 = hegel_draw_bool (tc);
  r->dbe8  = hegel_draw_bool (tc);
  r->dbe16 = r->dbe8 ? 0 : hegel_draw_bool (tc);
  if (!r->dbe8)
    r->v &= ~0xff00u;                  /* see header comment */
}

static void test_check_slot (hegel_testcase *tc)
{
  int slot, irq, i, has_gr2, has_card, has_np, want_present;
  unsigned long base;
  u32 giopar0, word = 0, tmpw;
  struct sim_reg *gr2 = NULL, *np = NULL;
  const char *want_name = "Unknown";
  char note[200];

  sim_reset ();
  slot = hegel_draw_int (tc, 0, 2);
  base = sim_slot_base[slot];
  irq = hegel_draw_int (tc, 0, 63);
  giopar0 = (u32) hegel_draw_i64 (tc, 0, 0xffffffffLL);
  sim_mc.giopar = giopar0;

  has_gr2 = hegel_draw_bool (tc);
  if (has_gr2) {
    gr2 = sim_add_reg (base + HQ2_MYSTERY_OFFS);
    gr2->v = hegel_draw_bool (tc) ? 0xdeadbeefu : (u32) hegel_draw_i64 (tc, 0, 0xffffffffLL);
    gr2->dbe32 = hegel_draw_bool (tc);
  }
  has_card = hegel_draw_bool (tc);
  if (has_card)
    draw_card (tc, sim_add_reg (base));
  has_np = hegel_draw_bool (tc);
  if (has_np) {
    np = sim_add_reg (base + NEWPORT_USTATUS_OFFS);
    draw_card (tc, np);
  }
  kshim_device_register_rc = hegel_draw_bool (tc) ? -ENOMEM : 0;

  /* Expected id word. */
  if (gr2 && !gr2->dbe32 && gr2->v == 0xdeadbeefu)
    word = 0x7f;
  else if (spec_gio_id (base, &tmpw))
    word = tmpw;
  else if (spec_gio_id (base + NEWPORT_USTATUS_OFFS, &tmpw))
    word = 0x7e;
  want_present = word != 0;
  if (want_present)
    for (i = 0; i < (int) ARRAY_SIZE (gio_name_table); i++)
      if (gio_name_table[i].id == GIO_ID (word)) {
        want_name = gio_name_table[i].name;
        break;
      }
  snprintf (note, sizeof note, "slot %d gr2=%d card=%d newport=%d regfail=%d -> word %08x",
            slot, has_gr2, has_card, has_np, kshim_device_register_rc != 0, word);
  hegel_note (tc, note);

  ip22_check_gio (slot, base, irq);

  if (!want_present || kshim_device_register_rc) {
    HEGEL_ASSERT (kshim_ndevs == 0, "%d devices registered for an empty/failed slot",
                  kshim_ndevs);
  }
  if (want_present && kshim_device_register_rc)
    HEGEL_ASSERT (kshim_released == 1, "failed registration released %d times",
                  kshim_released);
  if (!want_present)
    HEGEL_ASSERT (kshim_released == 0, "release ran for an empty slot");

  if (want_present && !kshim_device_register_rc) {
    struct gio_device *g;
    HEGEL_ASSERT (kshim_ndevs == 1, "%d devices registered, expected 1", kshim_ndevs);
    g = to_gio_device (kshim_devs[0]);
    HEGEL_ASSERT (g->id.id == GIO_ID (word), "id %x, expected %x", g->id.id, GIO_ID (word));
    HEGEL_ASSERT (strcmp (g->name, want_name) == 0, "name '%s', expected '%s'", g->name,
                  want_name);
    HEGEL_ASSERT (g->slotno == (unsigned) slot, "slotno %u", g->slotno);
    HEGEL_ASSERT (g->irq == (unsigned) irq, "irq %u, expected %d", g->irq, irq);
    HEGEL_ASSERT (g->resource.start == base && g->resource.end == base + 0x3fffff,
                  "resource [%llx, %llx]", (unsigned long long) g->resource.start,
                  (unsigned long long) g->resource.end);
    HEGEL_ASSERT (g->resource.flags == IORESOURCE_MEM, "resource flags %lx",
                  g->resource.flags);
    {
      char want_dev[16];
      snprintf (want_dev, sizeof want_dev, "%d", slot);
      HEGEL_ASSERT (strcmp (g->dev.name, want_dev) == 0, "device name '%s'", g->dev.name);
    }
    HEGEL_ASSERT (g->dev.bus == &gio_bus_type, "device not on the gio bus");
    HEGEL_ASSERT (g->dev.release == gio_release_dev, "release callback not set");
    HEGEL_ASSERT (g->dev.kref == 1, "refcount %d after registration", g->dev.kref);
    device_unregister (&g->dev);       /* frees it through gio_release_dev */
    HEGEL_ASSERT (kshim_released == 1, "unregister released %d times", kshim_released);
  }

  {
    u32 want_giopar = giopar0;
    if (want_present && (word & GIO_32BIT_ID) && (word & GIO_64BIT_IFACE))
      want_giopar |= slot64_bit[slot];
    HEGEL_ASSERT (sim_mc.giopar == want_giopar, "giopar %08x, expected %08x (word %08x)",
                  sim_mc.giopar, want_giopar, word);
  }
}

int main (void)
{
  return hegel_run_test_result_n (test_check_slot, 1000);
}
