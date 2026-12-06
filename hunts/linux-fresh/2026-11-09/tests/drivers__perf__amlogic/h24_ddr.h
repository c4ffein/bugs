/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for drivers/perf/amlogic (H24): both driver files are #included
** from the checkout (statics reachable), on top of shim/h24_kshim.h.
** The DMC bandwidth monitor is modelled as a 16-register file:
**  - CTRL0 bit 31 = enabled, bit 30 = QOS irq pending (write-1-to-clear);
**    a write with bit 31 set starts a new period: the counter registers
**    (ALL_REQ, ALL_GRANT, ONE..FOR_GRANT) restart from 0;
**  - traffic only counts while enabled;
**  - a timer expiry raises bit 30 and calls the registered irq handler.
** Every MMIO write is logged with its register index. */
#ifndef H24_DDR_H
#define H24_DDR_H

#include "hegel_c.h"
#include "drivers/perf/amlogic/meson_ddr_pmu_core.c"
#include "drivers/perf/amlogic/meson_g12_ddr_pmu.c"

#define H_NREG 16
#define R_CTRL0 0
#define R_ALL_REQ 9
#define R_ALL_GRANT 10
#define R_ONE_GRANT 11 /* channel c: 11 + c, c < 4 */
#define R_TIMER 15

static u32 h_regs[H_NREG];
static u32 h_pll;
struct h_wlog { int reg; u32 val; };
static struct h_wlog h_wlog[8192];
static int h_nwlog;

static int h_reg_index (const volatile void *a)
{
  ptrdiff_t off = (const char *) a - (const char *) h_regs;
  if ((const volatile void *) &h_pll == a)
    return -2;
  if (off >= 0 && off < (ptrdiff_t) sizeof h_regs && off % 4 == 0)
    return (int) (off / 4);
  hegel_fail ("MMIO access outside the mapped DMC registers");
  return -1;
}

static u32 h_readl (const volatile void *addr)
{
  int i = h_reg_index (addr);
  if (i == -2)
    return h_pll;
  return i >= 0 ? h_regs[i] : 0;
}

static void h_writel (u32 v, volatile void *addr)
{
  int i = h_reg_index (addr);
  if (i == -2) { h_pll = v; return; }
  if (i < 0) return;
  if (h_nwlog < (int) ARRAY_SIZE (h_wlog))
    h_wlog[h_nwlog++] = (struct h_wlog) { i, v };
  if (i == R_CTRL0) {
    if (v & BIT (31))
      for (int r = R_ALL_REQ; r < R_TIMER; r++)
        h_regs[r] = 0;
    h_regs[R_CTRL0] = v & ~(u32) BIT (30);
  } else {
    h_regs[i] = v;
  }
}

static int hw_enabled (void) { return (h_regs[R_CTRL0] & BIT (31)) != 0; }

/* Traffic seen by the monitor: all grants, all requests, per channel. */
static void hw_traffic (u32 all, u32 req, const u32 ch[4])
{
  if (!hw_enabled ())
    return;
  h_regs[R_ALL_GRANT] += all;
  h_regs[R_ALL_REQ] += req;
  for (int c = 0; c < 4; c++)
    h_regs[R_ONE_GRANT + c] += ch[c];
}

static void hw_timer_irq (void)
{
  if (!hw_enabled () || !h_irq_handler)
    return;
  h_regs[R_CTRL0] |= (u32) BIT (30);
  h_irq_handler (h_irq_num, h_irq_dev_id);
}

/* A PLL value with n != 0 (m = 100, n = 1, od = 0). */
#define H_PLL_OK ((0u << 16) | (1u << 10) | 100u)

static struct platform_device h_pdev;

/* Probe one PMU on the given hw description; returns create()'s result. */
static int h_create (const struct dmc_hw_info *hw)
{
  memset (&h_pdev, 0, sizeof h_pdev);
  memset (h_regs, 0, sizeof h_regs);
  h_pll = H_PLL_OK;
  h_match_data = hw;
  for (int i = 0; i < hw->dmc_nr && i < 4; i++)
    h_resources[i] = h_regs; /* every DMC maps to the same model */
  h_resources[hw->dmc_nr] = &h_pll;
  h_nresources = hw->dmc_nr + 1;
  return meson_ddr_pmu_create (&h_pdev);
}

static struct ddr_pmu *h_pmu (void) { return platform_get_drvdata (&h_pdev); }

static int h_event_init (struct perf_event *ev, u64 config, u64 c1, u64 c2)
{
  memset (ev, 0, sizeof *ev);
  ev->pmu = &h_pmu ()->pmu;
  ev->attr.type = (u32) h_pmu ()->pmu.type;
  ev->attr.config = config;
  ev->attr.config1 = c1;
  ev->attr.config2 = c2;
  ev->cpu = 0;
  return h_pmu ()->pmu.event_init (ev);
}

static const struct dmc_hw_info *const h_socs[] = { &g12a_dmc_info, &g12b_dmc_info, &sm1_dmc_info };

#endif /* H24_DDR_H */
