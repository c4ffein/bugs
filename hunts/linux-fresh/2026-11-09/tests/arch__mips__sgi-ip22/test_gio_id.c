/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* ip22_gio_id (arch/mips/sgi-ip22/ip22-gio.c) against the rule its comment
** states: with no bus error on the 32-bit read, a device is present when the
** 8-bit read faults, or when the 8-, 16- and 32-bit reads agree on their
** common low bytes; then *res is the 32-bit word.
**
** Property 1 (spec): ip22_gio_id(addr) == spec_gio_id(addr), and on success
**   both report the same 32-bit word.
** Property 2 (the concrete case behind it): a real card that answers every
**   width consistently (big-endian sub-words of its id word) is detected and
**   its whole id word comes back, whatever its revision byte (bits 8..15,
**   GIO_REV).
**
** Suspect from reading: the local that receives the 16-bit read is declared
** u8, so the halfword is truncated and `tmp16 == (tmp32 & 0xffff)` can only
** hold when bits 8..15 of the id word are zero. */
#include "gio_sim.h"

static void draw_reg (hegel_testcase *tc, struct sim_reg *r)
{
  r->v = sim_draw_id_word (tc);
  r->dbe32 = hegel_draw_bool (tc);
  r->dbe8  = hegel_draw_bool (tc);
  r->dbe16 = hegel_draw_bool (tc);
  r->has_p8 = hegel_draw_bool (tc);
  if (r->has_p8)
    r->p8 = (u8) hegel_draw_int (tc, 0, 255);
  r->has_p16 = hegel_draw_bool (tc);
  if (r->has_p16)
    r->p16 = (u16) hegel_draw_int (tc, 0, 0xffff);
}

static void test_spec (hegel_testcase *tc)
{
  int slot, got, want;
  u32 res = 0xa5a5a5a5u, want_res = 0;
  unsigned long addr;
  struct sim_reg *r;
  char note[160];

  sim_reset ();
  slot = hegel_draw_int (tc, 0, 2);
  addr = sim_slot_base[slot];
  r = sim_add_reg (addr);
  draw_reg (tc, r);
  snprintf (note, sizeof note,
            "slot %d v=%08x dbe32=%d dbe8=%d dbe16=%d p8=%s%02x p16=%s%04x",
            slot, r->v, r->dbe32, r->dbe8, r->dbe16, r->has_p8 ? "" : "-", r->p8,
            r->has_p16 ? "" : "-", r->p16);
  hegel_note (tc, note);

  want = spec_gio_id (addr, &want_res);
  got = ip22_gio_id (addr, &res);
  HEGEL_ASSERT (got == want, "ip22_gio_id returned %d, spec says %d (v=%08x)", got, want, r->v);
  if (got)
    HEGEL_ASSERT (res == want_res, "id word %08x, expected %08x", res, want_res);
}

static void test_consistent_card (hegel_testcase *tc)
{
  int slot, got;
  u32 res = 0;
  unsigned long addr;
  struct sim_reg *r;
  char note[96];

  sim_reset ();
  slot = hegel_draw_int (tc, 0, 2);
  addr = sim_slot_base[slot];
  r = sim_add_reg (addr);
  r->v = sim_draw_id_word (tc);
  /* Every width answers, with the real (BE) bytes of the id word. */
  snprintf (note, sizeof note, "slot %d card id word %08x (rev %02x)", slot, r->v,
            GIO_REV (r->v));
  hegel_note (tc, note);

  got = ip22_gio_id (addr, &res);
  HEGEL_ASSERT (got == 1, "card with id word %08x not detected (rev byte %02x)",
                r->v, GIO_REV (r->v));
  HEGEL_ASSERT (res == r->v, "card id word %08x read back as %08x", r->v, res);
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_consistent_card, 500);
  rc |= hegel_run_test_result_n (test_spec, 1000);
  return rc;
}
