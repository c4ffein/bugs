/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Test harness for drivers/comedi/drivers/ni_tio.c, included by each
** test_nitio_*.c AFTER the kernel file:
**   - a fake register bus (write log + per-register read values),
**   - device construction like ni_mio_common.c / ni_660x.c do it,
**   - the tables of valid generic clock / gate selections per variant,
**     written from include/uapi/linux/comedi.h's documentation,
**   - insn_config wrappers. */
#ifndef NITIO_FAKE_H
#define NITIO_FAKE_H

#define NITIO_FAKE_MAX_CHIPS 8
#define NITIO_FAKE_LOG 256

struct nitio_write { unsigned int chip, reg, value; };

static struct {
  unsigned int hw[NITIO_FAKE_MAX_CHIPS][NITIO_NUM_REGS];   /* last value written */
  unsigned int rd[NITIO_FAKE_MAX_CHIPS][NITIO_NUM_REGS];   /* what a read returns */
  struct nitio_write log[NITIO_FAKE_LOG];
  unsigned int nlog;
  unsigned int bad_access;                                 /* chip out of range */
} nf;

static struct device nf_class_dev;
static struct comedi_device nf_cdev;
static struct comedi_subdevice nf_subdev;

static void nf_write (struct ni_gpct *counter, unsigned int value,
                      enum ni_gpct_register reg)
{
  unsigned int chip = counter->chip_index;

  if (chip >= NITIO_FAKE_MAX_CHIPS || (unsigned int)reg >= NITIO_NUM_REGS) {
    nf.bad_access++;
    return;
  }
  nf.hw[chip][reg] = value;
  if (nf.nlog < NITIO_FAKE_LOG) {
    nf.log[nf.nlog].chip = chip;
    nf.log[nf.nlog].reg = reg;
    nf.log[nf.nlog].value = value;
    nf.nlog++;
  }
}

static unsigned int nf_read (struct ni_gpct *counter, enum ni_gpct_register reg)
{
  unsigned int chip = counter->chip_index;

  if (chip >= NITIO_FAKE_MAX_CHIPS || (unsigned int)reg >= NITIO_NUM_REGS) {
    nf.bad_access++;
    return 0;
  }
  return nf.rd[chip][reg];
}

static const char *nf_variant_name (enum ni_gpct_variant v)
{
  switch (v) {
  case ni_gpct_variant_e_series: return "e_series";
  case ni_gpct_variant_m_series: return "m_series";
  case ni_gpct_variant_660x:     return "660x";
  }
  return "?";
}

/* Construct and initialise a counter device like the real drivers do:
** e/m series: NUM_GPCT = 2 counters on one chip; 660x: 4 counters per chip,
** 1 or 2 chips. */
static struct ni_gpct_device *nf_make (enum ni_gpct_variant v, unsigned int n_counters,
                                       unsigned int per_chip)
{
  struct ni_gpct_device *d;
  unsigned int i;

  memset (&nf, 0, sizeof nf);
  memset (&nf_cdev, 0, sizeof nf_cdev);
  memset (&nf_subdev, 0, sizeof nf_subdev);
  nf_cdev.class_dev = &nf_class_dev;
  nf_subdev.device = &nf_cdev;
  d = ni_gpct_device_construct (&nf_cdev, nf_write, nf_read, v, n_counters, per_chip, NULL);
  if (!d)
    return NULL;
  for (i = 0; i < n_counters; i++)
    ni_tio_init_counter (&d->counters[i]);
  nf.nlog = 0;
  return d;
}

/* Draw a realistic device: variant in [vmin, vmax] (0 = e series,
** 1 = m series, 2 = 660x), then the counter layout of that variant. */
static struct ni_gpct_device *nf_draw_device (hegel_testcase *tc, int vmin, int vmax,
                                              enum ni_gpct_variant *vout)
{
  enum ni_gpct_variant v = (enum ni_gpct_variant)hegel_draw_int (tc, vmin, vmax);
  struct ni_gpct_device *d;
  char buf[96];

  if (v == ni_gpct_variant_660x) {
    unsigned int chips = (unsigned int)hegel_draw_int (tc, 1, 2);

    d = nf_make (v, 4 * chips, 4);
  } else {
    d = nf_make (v, 2, 2);
  }
  if (!d) {
    hegel_health_fail ("ni_gpct_device_construct failed");
    return NULL;
  }
  snprintf (buf, sizeof buf, "variant=%s num_counters=%u num_chips=%u",
            nf_variant_name (v), d->num_counters, d->num_chips);
  hegel_note (tc, buf);
  *vout = v;
  return d;
}

static struct ni_gpct *nf_draw_counter (hegel_testcase *tc, struct ni_gpct_device *d)
{
  unsigned int i = (unsigned int)hegel_draw_int (tc, 0, (int)d->num_counters - 1);
  char buf[64];

  snprintf (buf, sizeof buf, "counter=%u (chip %u, index %u)", i,
            d->counters[i].chip_index, d->counters[i].counter_index);
  hegel_note (tc, buf);
  return &d->counters[i];
}

/* ---- valid generic clock sources (NI_GPCT_*_CLOCK_SRC_BITS) ---- */
/* m series (all of these), e series (all but the two sub-selected ones). */
static unsigned int nf_clock_list_m (unsigned int *out, bool e_series)
{
  unsigned int n = 0, i;

  out[n++] = NI_GPCT_TIMEBASE_1_CLOCK_SRC_BITS;
  out[n++] = NI_GPCT_TIMEBASE_2_CLOCK_SRC_BITS;
  out[n++] = NI_GPCT_TIMEBASE_3_CLOCK_SRC_BITS;
  out[n++] = NI_GPCT_LOGIC_LOW_CLOCK_SRC_BITS;
  out[n++] = NI_GPCT_NEXT_GATE_CLOCK_SRC_BITS;
  out[n++] = NI_GPCT_NEXT_TC_CLOCK_SRC_BITS;
  out[n++] = NI_GPCT_PXI10_CLOCK_SRC_BITS;
  if (!e_series) {
    out[n++] = NI_GPCT_PXI_STAR_TRIGGER_CLOCK_SRC_BITS;
    out[n++] = NI_GPCT_ANALOG_TRIGGER_OUT_CLOCK_SRC_BITS;
  }
  for (i = 0; i <= 7; i++)
    out[n++] = NI_GPCT_RTSI_CLOCK_SRC_BITS (i);
  for (i = 0; i <= 15; i++)
    out[n++] = NI_GPCT_PFI_CLOCK_SRC_BITS (i);
  return n;
}

static unsigned int nf_clock_list_660x (unsigned int *out)
{
  unsigned int n = 0, i;

  out[n++] = NI_GPCT_TIMEBASE_1_CLOCK_SRC_BITS;
  out[n++] = NI_GPCT_TIMEBASE_2_CLOCK_SRC_BITS;
  out[n++] = NI_GPCT_TIMEBASE_3_CLOCK_SRC_BITS;
  out[n++] = NI_GPCT_LOGIC_LOW_CLOCK_SRC_BITS;
  out[n++] = NI_GPCT_SOURCE_PIN_i_CLOCK_SRC_BITS;
  out[n++] = NI_GPCT_NEXT_GATE_CLOCK_SRC_BITS;
  out[n++] = NI_GPCT_NEXT_TC_CLOCK_SRC_BITS;
  for (i = 0; i <= 6; i++)
    out[n++] = NI_GPCT_RTSI_CLOCK_SRC_BITS (i);
  for (i = 0; i <= 7; i++)
    out[n++] = NI_GPCT_SOURCE_PIN_CLOCK_SRC_BITS (i);
  return n;
}

static unsigned int nf_clock_list (enum ni_gpct_variant v, unsigned int *out)
{
  if (v == ni_gpct_variant_660x)
    return nf_clock_list_660x (out);
  return nf_clock_list_m (out, v == ni_gpct_variant_e_series);
}

/* Period (ps) of the on-board timebases, 0 for "user supplied". */
static u64 nf_builtin_period_ps (unsigned int sel)
{
  switch (sel) {
  case NI_GPCT_TIMEBASE_1_CLOCK_SRC_BITS: return 50000;
  case NI_GPCT_TIMEBASE_2_CLOCK_SRC_BITS: return 10000000;
  case NI_GPCT_TIMEBASE_3_CLOCK_SRC_BITS: return 12500;
  case NI_GPCT_PXI10_CLOCK_SRC_BITS:      return 100000;
  default: return 0;
  }
}

static u64 nf_prescale_factor (unsigned int clk)
{
  switch (clk & NI_GPCT_PRESCALE_MODE_CLOCK_SRC_MASK) {
  case NI_GPCT_PRESCALE_X2_CLOCK_SRC_BITS: return 2;
  case NI_GPCT_PRESCALE_X8_CLOCK_SRC_BITS: return 8;
  default: return 1;
  }
}

/* Draw a valid clock source word: selection | prescale | invert.  The e
** series has no counting-mode register, so no prescaler. */
static unsigned int nf_draw_clock (hegel_testcase *tc, enum ni_gpct_variant v)
{
  unsigned int list[48];
  unsigned int n = nf_clock_list (v, list);
  unsigned int clk = list[hegel_draw_int (tc, 0, (int)n - 1)];

  if (v != ni_gpct_variant_e_series) {
    switch (hegel_draw_int (tc, 0, 2)) {
    case 1: clk |= NI_GPCT_PRESCALE_X2_CLOCK_SRC_BITS; break;
    case 2: clk |= NI_GPCT_PRESCALE_X8_CLOCK_SRC_BITS; break;
    default: break;
    }
  }
  if (hegel_draw_bool (tc))
    clk |= NI_GPCT_INVERT_CLOCK_SRC_BIT;
  return clk;
}

/* ---- valid generic gate selections (NI_GPCT_*_GATE_SELECT) ---- */
static unsigned int nf_gate0_list (enum ni_gpct_variant v, unsigned int *out)
{
  unsigned int n = 0, i;

  if (v == ni_gpct_variant_660x) {
    out[n++] = NI_GPCT_NEXT_SOURCE_GATE_SELECT;
    out[n++] = NI_GPCT_NEXT_OUT_GATE_SELECT;
    out[n++] = NI_GPCT_LOGIC_LOW_GATE_SELECT;
    out[n++] = NI_GPCT_SOURCE_PIN_i_GATE_SELECT;
    out[n++] = NI_GPCT_GATE_PIN_i_GATE_SELECT;
    for (i = 0; i <= 6; i++)
      out[n++] = NI_GPCT_RTSI_GATE_SELECT (i);
    for (i = 0; i <= 7; i++)
      out[n++] = NI_GPCT_GATE_PIN_GATE_SELECT (i);
  } else {
    out[n++] = NI_GPCT_TIMESTAMP_MUX_GATE_SELECT;
    out[n++] = NI_GPCT_AI_START2_GATE_SELECT;
    out[n++] = NI_GPCT_PXI_STAR_TRIGGER_GATE_SELECT;
    out[n++] = NI_GPCT_NEXT_OUT_GATE_SELECT;
    out[n++] = NI_GPCT_AI_START1_GATE_SELECT;
    out[n++] = NI_GPCT_NEXT_SOURCE_GATE_SELECT;
    out[n++] = NI_GPCT_ANALOG_TRIGGER_OUT_GATE_SELECT;
    out[n++] = NI_GPCT_LOGIC_LOW_GATE_SELECT;
    for (i = 0; i <= 7; i++)
      out[n++] = NI_GPCT_RTSI_GATE_SELECT (i);
    for (i = 0; i <= 15; i++)
      out[n++] = NI_GPCT_PFI_GATE_SELECT (i);
  }
  return n;
}

/* Second gate: 660x has a documented list; the m series passes the raw
** 5-bit value through (ni_tio.c FIXME), the e series has no second gate. */
static unsigned int nf_gate1_list (enum ni_gpct_variant v, unsigned int *out)
{
  unsigned int n = 0, i;

  if (v == ni_gpct_variant_660x) {
    out[n++] = NI_GPCT_SOURCE_PIN_i_GATE_SELECT;
    out[n++] = NI_GPCT_UP_DOWN_PIN_i_GATE_SELECT;
    out[n++] = NI_GPCT_SELECTED_GATE_GATE_SELECT;
    out[n++] = NI_GPCT_NEXT_OUT_GATE_SELECT;
    out[n++] = NI_GPCT_LOGIC_LOW_GATE_SELECT;
    out[n++] = NI_GPCT_NEXT_SOURCE_GATE_SELECT;
    for (i = 0; i <= 6; i++)
      out[n++] = NI_GPCT_RTSI_GATE_SELECT (i);
    for (i = 0; i <= 7; i++)
      out[n++] = NI_GPCT_UP_DOWN_PIN_GATE_SELECT (i);
  } else if (v == ni_gpct_variant_m_series) {
    for (i = 0; i <= 0x1f; i++)
      out[n++] = i;
  }
  return n;
}

static bool nf_in_list (const unsigned int *list, unsigned int n, unsigned int x)
{
  unsigned int i;

  for (i = 0; i < n; i++)
    if (list[i] == x)
      return true;
  return false;
}

/* ---- the public insn_config entry point ----
** ni_tio_insn_config returns insn->n on success; normalised to 0 here. */
static int nf_config (struct ni_gpct *counter, unsigned int *data, unsigned int n)
{
  struct comedi_insn insn;
  int ret;

  memset (&insn, 0, sizeof insn);
  insn.insn = INSN_CONFIG;
  insn.n = n;
  insn.data = data;
  nf_subdev.private = counter;
  ret = ni_tio_insn_config (&nf_cdev, &nf_subdev, &insn, data);
  return ret == (int)n ? 0 : ret;
}

static int nf_set_clock (struct ni_gpct *c, unsigned int clk, unsigned int period_ns)
{
  unsigned int data[3] = { INSN_CONFIG_SET_CLOCK_SRC, clk, period_ns };

  return nf_config (c, data, 3);
}

static int nf_get_clock (struct ni_gpct *c, unsigned int *clk, unsigned int *period_ns)
{
  unsigned int data[3] = { INSN_CONFIG_GET_CLOCK_SRC, 0, 0 };
  int ret = nf_config (c, data, 3);

  *clk = data[1];
  *period_ns = data[2];
  return ret;
}

static int nf_set_gate (struct ni_gpct *c, unsigned int gate, unsigned int src)
{
  unsigned int data[3] = { INSN_CONFIG_SET_GATE_SRC, gate, src };

  return nf_config (c, data, 3);
}

static int nf_get_gate (struct ni_gpct *c, unsigned int gate, unsigned int *src)
{
  unsigned int data[3] = { INSN_CONFIG_GET_GATE_SRC, gate, 0 };
  int ret = nf_config (c, data, 3);

  *src = data[2];
  return ret;
}

static int nf_set_mode (struct ni_gpct *c, unsigned int mode)
{
  unsigned int data[2] = { INSN_CONFIG_SET_COUNTER_MODE, mode };

  return nf_config (c, data, 2);
}

static unsigned int nf_soft (struct ni_gpct *c, enum ni_gpct_register reg)
{
  return ni_tio_get_soft_copy (c, reg);
}

static unsigned int nf_alt_sync_mask (enum ni_gpct_variant v)
{
  switch (v) {
  case ni_gpct_variant_m_series: return GI_M_ALT_SYNC;
  case ni_gpct_variant_660x:     return GI_660X_ALT_SYNC;
  default: return 0;
  }
}

#endif /* NITIO_FAKE_H */
