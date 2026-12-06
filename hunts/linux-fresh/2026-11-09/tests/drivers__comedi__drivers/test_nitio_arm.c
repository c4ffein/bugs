/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (ni_tio.c, ni_tio_arm through INSN_CONFIG_ARM / INSN_CONFIG_DISARM),
** against the start-trigger encoding documented in include/uapi/linux/comedi.h:
**   - NI_GPCT_ARM_IMMEDIATE arms (command register written with GI_ARM),
**     NI_GPCT_ARM_PAIRED_IMMEDIATE arms both (GI_ARM | GI_ARM_COPY);
**   - NI_GPCT_HW_ARM | sel is accepted on the m series / 660x, enables the
**     hardware arm with the low bits of sel (5 bits m series, 3 bits 660x),
**     and is rejected on the e series;
**   - any other value is rejected with -EINVAL;
**   - DISARM writes GI_DISARM;
**   - arming never disturbs the clock source (prescaler bits share the
**     counting-mode register with the hardware-arm select), and the command
**     register's soft copy never keeps the one-shot arm/disarm bits. */
#include "drivers/comedi/drivers/ni_tio.c"
#include "nitio_fake.h"

static int nf_last_write (unsigned int chip, unsigned int reg, unsigned int *value)
{
  int i;

  for (i = (int)nf.nlog - 1; i >= 0; i--)
    if (nf.log[i].chip == chip && nf.log[i].reg == reg) {
      *value = nf.log[i].value;
      return 1;
    }
  return 0;
}

static void test_arm (hegel_testcase *tc)
{
  enum ni_gpct_variant v;
  struct ni_gpct_device *d = nf_draw_device (tc, 0, 2, &v);
  struct ni_gpct *c = nf_draw_counter (tc, d);
  unsigned int cidx = c->counter_index, chip = c->chip_index;
  unsigned int clk = nf_draw_clock (tc, v);
  unsigned int period = (unsigned int)hegel_draw_int (tc, 0, 1000000);
  unsigned int trig, data[2], clk_a, per_a, clk_b, per_b, w = 0, cm, hwmask;
  int kind = hegel_draw_int (tc, 0, 4), ret, expect;
  bool arm = kind != 4;
  char buf[160];

  switch (kind) {
  case 0:  trig = NI_GPCT_ARM_IMMEDIATE; break;
  case 1:  trig = NI_GPCT_ARM_PAIRED_IMMEDIATE; break;
  case 2:  trig = NI_GPCT_HW_ARM | (unsigned int)hegel_draw_int (tc, 0, 0xfff); break;
  case 3:  trig = (unsigned int)hegel_draw_int (tc, 2, 0xfff); break;   /* no HW_ARM bit */
  default: trig = 0; break;
  }
  snprintf (buf, sizeof buf, "clock 0x%08x, %s trigger 0x%x", clk, arm ? "arm" : "disarm", trig);
  hegel_note (tc, buf);

  HEGEL_ASSERT (nf_set_clock (c, clk, period) == 0, "SET_CLOCK_SRC failed");
  HEGEL_ASSERT (nf_get_clock (c, &clk_b, &per_b) == 0, "GET_CLOCK_SRC failed");
  nf.nlog = 0;
  data[0] = arm ? INSN_CONFIG_ARM : INSN_CONFIG_DISARM;
  data[1] = trig;
  ret = nf_config (c, data, 2);

  if (kind == 3 || (kind == 2 && v == ni_gpct_variant_e_series))
    expect = -EINVAL;
  else
    expect = 0;
  HEGEL_ASSERT (ret == expect, "%s trigger 0x%x returned %d, expected %d",
                arm ? "ARM" : "DISARM", trig, ret, expect);

  if (ret == 0) {
    unsigned int soft = nf_soft (c, NITIO_CMD_REG (cidx));
    unsigned int want = kind == 0 ? GI_ARM : kind == 1 ? (GI_ARM | GI_ARM_COPY)
                      : kind == 4 ? GI_DISARM : 0u;

    HEGEL_ASSERT (nf_last_write (chip, NITIO_CMD_REG (cidx), &w),
                  "no command register write for %s 0x%x", arm ? "ARM" : "DISARM", trig);
    HEGEL_ASSERT (w == (soft | want), "command register written 0x%04x, expected 0x%04x", w,
                  soft | want);
    HEGEL_ASSERT ((soft & (GI_ARM | GI_ARM_COPY | GI_DISARM)) == 0,
                  "one-shot bits kept in the command soft copy: 0x%04x", soft);
    if (kind == 2) {
      hwmask = v == ni_gpct_variant_m_series ? GI_M_HW_ARM_SEL_MASK : GI_660X_HW_ARM_SEL_MASK;
      cm = nf_soft (c, NITIO_CNT_MODE_REG (cidx));
      HEGEL_ASSERT ((cm & (GI_HW_ARM_ENA | hwmask)) == (GI_HW_ARM_ENA | (GI_HW_ARM_SEL (trig) & hwmask)),
                    "hardware arm bits 0x%04x for trigger 0x%x", cm & (GI_HW_ARM_ENA | hwmask), trig);
    }
  }
  HEGEL_ASSERT (nf_get_clock (c, &clk_a, &per_a) == 0, "GET_CLOCK_SRC failed after arm");
  HEGEL_ASSERT (clk_a == clk_b && per_a == per_b,
                "arming with 0x%x changed the clock: 0x%08x/%u -> 0x%08x/%u", trig, clk_b,
                per_b, clk_a, per_a);
  ni_gpct_device_destroy (d);
}

int main (void)
{
  hegel_run_test_n (test_arm, 1000);
  return 0;
}
