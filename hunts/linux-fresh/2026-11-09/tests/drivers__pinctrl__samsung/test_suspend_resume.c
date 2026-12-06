/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* pinctrl-samsung.c samsung_pinctrl_suspend / samsung_pinctrl_resume:
** register state survives a power-down.
**
** Property (save_restore): banks with a power-down config (CON_PDN width
** != 0) get every configuration register back — CON (both registers when
** the CON array spans two), DAT, PUD, DRV, CON_PDN, PUD_PDN, whichever the
** bank has — after suspend, a power loss that scrambles all registers, and
** resume; banks without power-down config are left as resume found them
** (their registers "aren't lost"); both calls return 0 and balance clocks;
** a failing clk_enable makes them fail without touching registers. */

#include "hegel_c.h"
#include "kshim.h"
#include "pinctrl-samsung.c"
#include "samsung_fixture.h"

static void
save_restore (hegel_testcase *tc)
{
  struct fixture *fx = fixture_new (tc, hegel_draw_bool (tc));
  fx_randomize (tc, fx);
  u8 *before = hegel_alloc (tc, fx->mmio_size);
  memcpy (before, fx->mmio, fx->mmio_size);

  bool fail_suspend = hegel_draw_int (tc, 0, 15) == 0;
  kshim_clk_fail = fail_suspend;
  int r = samsung_pinctrl_suspend (&fx->dev);
  kshim_clk_fail = 0;
  if (fail_suspend) {
    HEGEL_ASSERT (r == -EIO, "suspend with failing clock returned %d", r);
    HEGEL_ASSERT (memcmp (before, fx->mmio, fx->mmio_size) == 0, "failed suspend wrote");
    return;
  }
  HEGEL_ASSERT (r == 0, "suspend returned %d", r);
  HEGEL_ASSERT (memcmp (before, fx->mmio, fx->mmio_size) == 0, "suspend changed registers");
  HEGEL_ASSERT (kshim_clk_balance == 0, "suspend: clocks unbalanced");

  fx_randomize (tc, fx);                     /* power lost */
  u8 *lost = hegel_alloc (tc, fx->mmio_size);
  memcpy (lost, fx->mmio, fx->mmio_size);

  r = samsung_pinctrl_resume (&fx->dev);
  HEGEL_ASSERT (r == 0, "resume returned %d", r);
  HEGEL_ASSERT (kshim_clk_balance == 0, "resume: clocks unbalanced");

  for (unsigned b = 0; b < fx->d.nr_banks; b++) {
    struct samsung_pin_bank *bk = &fx->banks[b];
    const struct samsung_pin_bank_type *ty = bk->type;
    bool pdn = ty->fld_width[PINCFG_TYPE_CON_PDN] != 0;
    /* which words of this bank are configuration registers */
    bool used[FX_BANK_STRIDE / 4] = { false };
    for (int t = 0; t < PINCFG_TYPE_NUM; t++)
      if (ty->fld_width[t])
        used[ty->reg_offset[t] / 4] = true;
    if (ty->fld_width[PINCFG_TYPE_FUNC] * bk->nr_pins > 32)
      used[ty->reg_offset[PINCFG_TYPE_FUNC] / 4 + 1] = true;
    for (unsigned w = 0; w < FX_BANK_STRIDE / 4; w++) {
      size_t at = bk->pctl_offset + 4 * w;
      u32 now = *(u32 *)(fx->mmio + at);
      u32 want = (pdn && used[w]) ? *(u32 *)(before + at) : *(u32 *)(lost + at);
      HEGEL_ASSERT (now == want,
                    "bank %s (%u pins, CON %u-bit, pdn %d): word +0x%02x = %08x, expected %08x "
                    "(before suspend %08x)", bk->name, bk->nr_pins,
                    ty->fld_width[PINCFG_TYPE_FUNC], pdn, 4 * w, now, want,
                    *(u32 *)(before + at));
    }
  }
}

int
main (void)
{
  return hegel_run_test_result_n (save_restore, 1000);
}
