/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* stmmac_est.c (802.1Qbv Enhanced Scheduled Traffic), on a fake register
** file.
**
** Device model: EST_GCL_CONTROL is an indirect-write port: a write with
** SRWO set commits EST_GCL_DATA to the GCL slot ADDR (GCRR clear) or to
** the control register ADDR (GCRR set: BTR low/high, CTR low/high, TER,
** LLR), then SRWO self-clears.
**
** Properties:
**  1. configure_writes — est_configure loads every control register and
**     every gate-control-list entry, in the device, exactly as in the
**     driver's stmmac_est, and returns 0; nothing is written past gcl_size.
**  2. configure_ptov   — EST_CONTROL's PTOV field holds the PTP clock
**     period in ns times 6 (GMAC5, 8 bits) or 9 (XGMAC, 9 bits) — the value
**     the code computes — or the call fails; EEST/SSWL/DFBS follow enable,
**     and the other EST_CONTROL bits are preserved.  See the wiki suspect:
**     below ~23.3 MHz (GMAC5) / ~17.6 MHz (XGMAC) the product no longer
**     fits and is truncated silently.
**  3. irq_status       — each status bit is counted once, per-queue counters
**     move only for queues below txqcnt that the error registers name, and
**     the clear-on-write registers get written back. */

#include "hegel_c.h"
#include "stmmac_shim.h"
#include "stmmac_est.c"

/* stmmac_est.c's __stmmac_setup_est calls this (stmmac_tc.c); not tested
** here, so a stand-in that must never run. */
struct timespec64
stmmac_calc_tas_basetime (ktime_t old_base_time, ktime_t current_time, u64 cycle_time)
{
  (void)old_base_time; (void)current_time; (void)cycle_time;
  abort ();
}

#define MMIO_SIZE 0x100

static u8 *est;
static u32 dev_ctrl[8];          /* BTR_LOW .. LLR */
static u32 dev_gcl[EST_GCL];
static int dev_gcl_writes_oob;

static void
dev_write (volatile void *addr, u32 val)
{
  size_t off = (size_t)((const u8 *)(uintptr_t)addr - est);
  if (off != EST_GCL_CONTROL || !(val & EST_SRWO))
    return;
  u32 a = val >> EST_ADDR_SHIFT;
  u32 data = *(volatile u32 *)(est + EST_GCL_DATA);
  if (val & EST_GCRR) {
    if (a < 8)
      dev_ctrl[a] = data;
  } else if (a < EST_GCL) {
    dev_gcl[a] = data;
  } else {
    dev_gcl_writes_oob++;
  }
  *(volatile u32 *)addr = val & ~EST_SRWO;
}

struct est_ctx {
  struct stmmac_priv priv;
  struct plat_stmmacenet_data plat;
  struct mac_device_info hw;
  struct net_device dev;
  struct stmmac_est cfg;
};

static struct est_ctx *
setup (hegel_testcase *tc)
{
  struct est_ctx *c = hegel_alloc (tc, sizeof *c);
  est = hegel_alloc (tc, MMIO_SIZE);
  memset (dev_ctrl, 0, sizeof dev_ctrl);
  memset (dev_gcl, 0, sizeof dev_gcl);
  dev_gcl_writes_oob = 0;
  kshim_write_hook = dev_write;
  kshim_read_hook = NULL;
  kshim_poll_timeouts = 0;
  c->priv.plat = &c->plat;
  c->priv.hw = &c->hw;
  c->priv.dev = &c->dev;
  c->priv.estaddr = est;
  c->plat.core_type = HEGEL_DRAW_BOOL () ? DWMAC_CORE_XGMAC : DWMAC_CORE_GMAC4;
  return c;
}

static void
configure_writes (hegel_testcase *tc)
{
  struct est_ctx *c = setup (tc);
  struct stmmac_est *cfg = &c->cfg;
  cfg->btr[0] = (u32)HEGEL_DRAW_INT (0, 999999999);
  cfg->btr[1] = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  cfg->ctr[0] = (u32)HEGEL_DRAW_INT (0, 999999999);
  cfg->ctr[1] = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  cfg->ter = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  cfg->gcl_size = (u32)HEGEL_DRAW_INT (0, 64);
  for (u32 i = 0; i < cfg->gcl_size; i++)
    cfg->gcl[i] = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  /* A stale list beyond gcl_size must not reach the device. */
  for (u32 i = cfg->gcl_size; i < cfg->gcl_size + 4; i++)
    cfg->gcl[i] = 0xa5a5a5a5u;
  bool enable = HEGEL_DRAW_BOOL ();
  unsigned rate = (unsigned)HEGEL_DRAW_INT (25000000, 500000000);

  int r = est_configure (&c->priv, cfg, rate, enable);
  HEGEL_ASSERT (r == 0, "est_configure returned %d", r);
  HEGEL_ASSERT (kshim_poll_timeouts == 0, "poll timed out");
  HEGEL_ASSERT (dev_ctrl[EST_BTR_LOW] == cfg->btr[0] && dev_ctrl[EST_BTR_HIGH] == cfg->btr[1],
                "BTR");
  HEGEL_ASSERT (dev_ctrl[EST_CTR_LOW] == cfg->ctr[0] && dev_ctrl[EST_CTR_HIGH] == cfg->ctr[1],
                "CTR");
  HEGEL_ASSERT (dev_ctrl[EST_TER] == cfg->ter, "TER");
  HEGEL_ASSERT (dev_ctrl[EST_LLR] == cfg->gcl_size, "LLR %u, gcl_size %u", dev_ctrl[EST_LLR],
                cfg->gcl_size);
  for (u32 i = 0; i < cfg->gcl_size + 4; i++)
    HEGEL_ASSERT (dev_gcl[i] == (i < cfg->gcl_size ? cfg->gcl[i] : 0),
                  "GCL[%u] = %08x", i, dev_gcl[i]);
  HEGEL_ASSERT (dev_gcl_writes_oob == 0, "GCL write past the list");
  u32 ie = *(volatile u32 *)(est + EST_INT_EN);
  HEGEL_ASSERT (ie == (enable ? (EST_IECGCE | EST_IEHS | EST_IEHF | EST_IEBE | EST_IECC) : 0),
                "EST_INT_EN %08x", ie);
}

static void
configure_ptov (hegel_testcase *tc)
{
  struct est_ctx *c = setup (tc);
  bool xgmac = c->plat.core_type == DWMAC_CORE_XGMAC;
  /* PTP reference clocks seen on stmmac integrations range roughly from
  ** 10 MHz to 250 MHz; draw a bit wider. */
  unsigned rate = (unsigned)HEGEL_DRAW_INT (5000000, 1000000000);
  u32 ctrl0 = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  bool enable = HEGEL_DRAW_BOOL ();
  c->cfg.gcl_size = 0;
  *(volatile u32 *)(est + EST_CONTROL) = ctrl0;
  char buf[80];
  snprintf (buf, sizeof buf, "%s ptp_rate=%u", xgmac ? "XGMAC" : "GMAC5", rate);
  hegel_note (tc, buf);

  int r = est_configure (&c->priv, &c->cfg, rate, enable);
  if (r != 0)
    return;                                  /* refusing is fine */
  u32 ctrl = *(volatile u32 *)(est + EST_CONTROL);
  u32 mask = xgmac ? EST_XGMAC_PTOV : EST_GMAC5_PTOV;
  u32 ptov = (ctrl & mask) >> (xgmac ? EST_XGMAC_PTOV_SHIFT : EST_GMAC5_PTOV_SHIFT);
  u64 want = (1000000000ULL / rate) * (xgmac ? EST_XGMAC_PTOV_MUL : EST_GMAC5_PTOV_MUL);
  HEGEL_ASSERT (ptov == want,
                "PTOV field %u, but the period x %d is %llu (clock period %llu ns)",
                ptov, xgmac ? 9 : 6, (unsigned long long)want,
                (unsigned long long)(1000000000ULL / rate));
  u32 en_bits = EST_EEST | EST_SSWL | EST_DFBS;
  if (enable)
    HEGEL_ASSERT ((ctrl & en_bits) == en_bits, "enable bits");
  else
    HEGEL_ASSERT (!(ctrl & EST_EEST), "EEST still set");
  u32 other = ~(mask | en_bits);
  HEGEL_ASSERT ((ctrl & other) == (ctrl0 & other), "unrelated EST_CONTROL bits changed");
}

static void
irq_status (hegel_testcase *tc)
{
  struct est_ctx *c = setup (tc);
  kshim_write_hook = NULL;
  bool xgmac = c->plat.core_type == DWMAC_CORE_XGMAC;
  u32 txqcnt = (u32)HEGEL_DRAW_INT (1, MTL_MAX_TX_QUEUES);
  u32 status = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 sch = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 fsz = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 cap = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  *(u32 *)(est + EST_STATUS) = status;
  *(u32 *)(est + EST_SCH_ERR) = sch;
  *(u32 *)(est + EST_FRM_SZ_ERR) = fsz;
  *(u32 *)(est + EST_FRM_SZ_CAP) = cap;
  struct stmmac_extra_stats *x = &c->priv.xstats;
  char buf[112];
  snprintf (buf, sizeof buf, "%s txqcnt=%u status=%08x sch=%08x fsz=%08x",
            xgmac ? "XGMAC" : "GMAC5", txqcnt, status, sch, fsz);
  hegel_note (tc, buf);

  est_irq_status (&c->priv, c->priv.dev, x, txqcnt);
  u32 qmask = (u32)(BIT (txqcnt) - 1);
  HEGEL_ASSERT (x->mtl_est_cgce == !!(status & EST_CGCE), "cgce");
  HEGEL_ASSERT (x->mtl_est_hlbs == !!(status & EST_HLBS), "hlbs");
  HEGEL_ASSERT (x->mtl_est_hlbf == !!(status & EST_HLBF), "hlbf");
  HEGEL_ASSERT (x->mtl_est_btre + x->mtl_est_btrlm == !!(status & EST_BTRE), "btr");
  for (u32 q = 0; q < MTL_MAX_TX_QUEUES; q++) {
    unsigned long hs = (status & EST_HLBS) && (sch & qmask & BIT (q));
    unsigned long hf = (status & EST_HLBF) && (fsz & qmask & BIT (q));
    HEGEL_ASSERT (x->mtl_est_txq_hlbs[q] == hs, "queue %u hlbs %lu", q, x->mtl_est_txq_hlbs[q]);
    HEGEL_ASSERT (x->mtl_est_txq_hlbf[q] == hf, "queue %u hlbf %lu", q, x->mtl_est_txq_hlbf[q]);
  }
  if (status & EST_HLBS)
    HEGEL_ASSERT (*(u32 *)(est + EST_SCH_ERR) == (sch & qmask), "SCH_ERR not cleared");
  if (status & EST_HLBF)
    HEGEL_ASSERT (*(u32 *)(est + EST_FRM_SZ_ERR) == (fsz & qmask), "FRM_SZ_ERR not cleared");
}

int
main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (configure_writes, 500);
  rc |= hegel_run_test_result_n (configure_ptov, 1000);
  rc |= hegel_run_test_result_n (irq_status, 1000);
  return rc;
}
