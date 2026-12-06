/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* at73c213 mixer against a model of the DAC: the driver keeps an image of
** the DAC's write-only registers (reg_image) and computes every put from
** it, so the image must equal what the DAC actually holds after any
** sequence of puts, including puts whose SPI transfers fail (drawn per
** transfer).  A failed put must return a negative errno; a successful one
** 0 or 1.  Every SPI message is one 2-byte transfer to a register < 0x12. */
#include "at73_harness.h"

static void test_spi_model (hegel_testcase *tc)
{
  struct snd_kcontrol k[AT73_NCTL];
  struct snd_at73c213 *chip;
  int nops, op, j;

  at73_world_reset ();
  chip = at73_mixer_chip (tc, k, -1);
  /* each SPI transfer fails with a drawn pattern: none, sparse, dense */
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  at73w.spi_fail_mask = 0; break;
  case 1:  at73w.spi_fail_mask = 1ULL << hegel_draw_int (tc, 0, 63); break;
  default: at73w.spi_fail_mask = hegel_draw_u64 (tc, 0, UINT64_MAX); break;
  }

  nops = hegel_draw_int (tc, 1, 25);
  for (op = 0; op < nops; op++) {
    int i = hegel_draw_int (tc, 0, AT73_NCTL - 1);
    const struct snd_kcontrol_new *n = &snd_at73c213_controls[i];
    struct snd_ctl_elem_value v;
    int calls_before = at73w.spi_calls, r;
    char buf[200];

    memset (&v, 0, sizeof v);
    v.value.integer.value[0] = (long) hegel_draw_i64 (tc, 0, 31);
    v.value.integer.value[1] = (long) hegel_draw_i64 (tc, 0, 31);
    r = n->put (&k[i], &v);
    snprintf (buf, sizeof buf, "op %d: put '%s' = {%ld, %ld} -> %d (spi calls %d..%d)", op,
              n->name, v.value.integer.value[0], v.value.integer.value[1], r,
              calls_before, at73w.spi_calls - 1);
    hegel_note (tc, buf);

    HEGEL_ASSERT (r == 0 || r == 1 || r == -EIO, "%s: put returned %d", n->name, r);
    if (r == -EIO) {
      int failed = 0, c;
      for (c = calls_before; c < at73w.spi_calls && c < 64; c++)
        if ((at73w.spi_fail_mask >> c) & 1)
          failed = 1;
      HEGEL_ASSERT (failed, "%s: put failed but no SPI transfer failed", n->name);
    }
    for (j = 0; j < AT73_NREGS; j++)
      HEGEL_ASSERT (chip->reg_image[j] == at73w.dac_regs[j],
                    "after op %d: image of reg %#x is %#x, the DAC holds %#x", op, j,
                    chip->reg_image[j], at73w.dac_regs[j]);
  }
  HEGEL_ASSERT (at73w.spi_bad_reg == 0, "SPI write to a register >= 0x12 (%d)", at73w.spi_bad_reg);
  HEGEL_ASSERT (at73w.spi_bad_len == 0, "SPI transfer not 2 bytes (%d)", at73w.spi_bad_len);
}

int main (void)
{
  hegel_run_test_n (test_spi_model, 1000);
  return 0;
}
