/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* stmmac_hwtstamp.c (the PTP system-time block), on a fake register file.
**
** Device model: writes to PTP_TCR that set TSINIT / TSUPDT / TSADDREG are
** "executed" and the bit self-clears (so the driver's polls succeed);
** reads of PTP_STSR / PTP_STNSR return a clock that advances by a drawn
** step on every register read (get_systime only).
**
** Properties:
**  1. sub_second_increment — SSIR receives ssinc (shifted by 16 on
**     GMAC4/XGMAC), ssinc is in 1..255 for any PTP clock up to 1 GHz, and
**     equals the documented formula (2e9 or 1e9 / clk, in binary-rollover
**     units when TSCTRLSSR is clear, clamped at 255).
**  2. adjust_systime — adding writes sec / nsec as given; subtracting sets
**     ADDSUB and, in digital rollover mode, keeps the nanoseconds field in
**     0..999999999 (the TSSS range in the databook).  See the wiki suspect:
**     for nsec == 0 the driver writes 10^9 - 0 = 0x3B9ACA00.
**  3. get_systime — on a free-running clock, the returned value is a
**     consistent (sec, ns) pair: it equals the clock at the moment STNSR
**     was read, and the loop terminates.
**  4. commands — config_hw_tstamping replaces exactly the timestamping
**     bits of PTP_TCR; init_systime / config_addend load their registers,
**     issue the command and return 0 once the device acknowledges it.
**  5. correct_latency — ingress correction is the negated MAC latency with
**     bit 31 set, egress is the latency itself; in digital rollover mode the
**     ingress nanoseconds field stays below 10^9 (same suspect as 2, for an
**     ingress latency register that reads 0).
**  6. snapshot_events — timestamp_interrupt reports exactly ATSNS external
**     timestamp events when the interrupt is pending and external snapshots
**     are enabled, none otherwise. */

#include "hegel_c.h"
#include "stmmac_shim.h"
#include "stmmac_hwtstamp.c"

/* stmmac_hwtstamp.c's dwmac1000_ptp table names these (dwmac1000_core.c). */
void
dwmac1000_get_ptptime (void __iomem *ptpaddr, u64 *ptp_time)
{
  (void)ptpaddr;
  *ptp_time = 0;
}
void
dwmac1000_timestamp_interrupt (struct stmmac_priv *priv)
{
  (void)priv;
}

#define MMIO_SIZE 0x2000

static u8 *ptp;                  /* PTP register block */
static unsigned cmd_inits, cmd_updates, cmd_addends;
/* free-running clock for get_systime */
static int clock_on;
static u64 clock_ns, clock_step;
static unsigned clock_reads;
static u64 ns_read_at;

static size_t
off_of (const volatile void *a)
{
  return (size_t)((const u8 *)(uintptr_t)a - ptp);
}

static void
dev_write (volatile void *addr, u32 val)
{
  if (off_of (addr) != PTP_TCR)
    return;
  u32 v = val;
  if (v & PTP_TCR_TSINIT)   { cmd_inits++;   v &= ~PTP_TCR_TSINIT; }
  if (v & PTP_TCR_TSUPDT)   { cmd_updates++; v &= ~PTP_TCR_TSUPDT; }
  if (v & PTP_TCR_TSADDREG) { cmd_addends++; v &= ~PTP_TCR_TSADDREG; }
  *(volatile u32 *)addr = v;
}

static u32
dev_read (const volatile void *addr, u32 val)
{
  if (!clock_on)
    return val;
  size_t off = off_of (addr);
  if (off != PTP_STSR && off != PTP_STNSR)
    return val;
  clock_reads++;
  if (clock_reads > 10000)
    hegel_fail ("get_systime: no consistent (sec, ns) read in 10000 register reads");
  u64 now = clock_ns;
  clock_ns += clock_step;
  if (off == PTP_STSR)
    return (u32)(now / 1000000000ULL);
  ns_read_at = now;
  return (u32)(now % 1000000000ULL);
}

static void
setup (hegel_testcase *tc)
{
  ptp = hegel_alloc (tc, MMIO_SIZE);
  cmd_inits = cmd_updates = cmd_addends = 0;
  clock_on = 0;
  kshim_write_hook = dev_write;
  kshim_read_hook = dev_read;
  kshim_poll_timeouts = 0;
}

#define REG(off) (*(volatile u32 *)(ptp + (off)))

static void
sub_second_increment (hegel_testcase *tc)
{
  setup (tc);
  u32 clk = (u32)HEGEL_DRAW_INT (1000000, 1000000000);
  int gmac4 = HEGEL_DRAW_BOOL ();
  bool fine = HEGEL_DRAW_BOOL ();
  bool digital = HEGEL_DRAW_BOOL ();
  REG (PTP_TCR) = (fine ? PTP_TCR_TSCFUPDT : 0) | (digital ? PTP_TCR_TSCTRLSSR : 0);
  char buf[96];
  snprintf (buf, sizeof buf, "clk=%u gmac4=%d fine=%d digital=%d", clk, gmac4, fine, digital);
  hegel_note (tc, buf);

  u32 ssinc = 0xffffffff;
  config_sub_second_increment (ptp, clk, gmac4, &ssinc);
  u64 want = (fine ? 2000000000ULL : 1000000000ULL) / clk;
  if (!digital)
    want = want * 1000 / 465;
  if (want > PTP_SSIR_SSINC_MAX)
    want = PTP_SSIR_SSINC_MAX;
  HEGEL_ASSERT (ssinc == want, "ssinc %u, expected %llu", ssinc, (unsigned long long)want);
  HEGEL_ASSERT (ssinc >= 1 && ssinc <= 255, "ssinc %u out of 1..255", ssinc);
  HEGEL_ASSERT (REG (PTP_SSIR) == (gmac4 ? ssinc << GMAC4_PTP_SSIR_SSINC_SHIFT : ssinc),
                "SSIR %08x for ssinc %u", REG (PTP_SSIR), ssinc);
}

static void
adjust (hegel_testcase *tc)
{
  setup (tc);
  u32 sec = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 nsec = (u32)HEGEL_DRAW_INT (0, 999999999);
  int add_sub = HEGEL_DRAW_BOOL ();
  int gmac4 = HEGEL_DRAW_BOOL ();
  bool digital = HEGEL_DRAW_BOOL ();
  REG (PTP_TCR) = PTP_TCR_TSENA | (digital ? PTP_TCR_TSCTRLSSR : 0);
  char buf[112];
  snprintf (buf, sizeof buf, "sec=%u nsec=%u add_sub=%d gmac4=%d digital=%d",
            sec, nsec, add_sub, gmac4, digital);
  hegel_note (tc, buf);

  int r = adjust_systime (ptp, sec, nsec, add_sub, gmac4);
  HEGEL_ASSERT (r == 0, "adjust_systime returned %d", r);
  HEGEL_ASSERT (cmd_updates == 1, "%u update commands", cmd_updates);
  u32 sur = REG (PTP_STSUR), nsur = REG (PTP_STNSUR);
  HEGEL_ASSERT ((nsur >> PTP_STNSUR_ADDSUB_SHIFT) == (u32)add_sub, "ADDSUB bit");
  u32 field = nsur & 0x7fffffffu;
  if (!add_sub) {
    HEGEL_ASSERT (sur == sec && field == nsec, "add: wrote %u.%u for %u.%u", sur, field,
                  sec, nsec);
    return;
  }
  if (gmac4)
    HEGEL_ASSERT (sur == (u32)-sec, "sub: seconds %u, expected 2^32 - %u", sur, sec);
  if (digital) {
    HEGEL_ASSERT (field <= 999999999u,
                  "subtract %u.%09u s: nanoseconds field 0x%08x exceeds 0x3B9AC9FF",
                  sec, nsec, field);
    HEGEL_ASSERT ((u64)field + nsec == 1000000000ULL || (nsec == 0 && field == 0),
                  "sub: nanoseconds field %u for nsec %u", field, nsec);
  }
}

static void
systime (hegel_testcase *tc)
{
  setup (tc);
  clock_ns = hegel_draw_u64 (tc, 0, (u64)UINT32_MAX * 1000000000ULL);
  clock_step = hegel_draw_u64 (tc, 0, 400000000ULL);
  clock_on = 1;
  clock_reads = 0;
  char buf[96];
  snprintf (buf, sizeof buf, "start=%llu step=%llu", (unsigned long long)clock_ns,
            (unsigned long long)clock_step);
  hegel_note (tc, buf);

  u64 t = 0;
  get_systime (ptp, &t, NULL);
  clock_on = 0;
  HEGEL_ASSERT (t == ns_read_at, "get_systime %llu, clock was %llu when STNSR was read",
                (unsigned long long)t, (unsigned long long)ns_read_at);
}

static void
commands (hegel_testcase *tc)
{
  setup (tc);
  u32 tcr = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX)
            & ~(PTP_TCR_TSINIT | PTP_TCR_TSUPDT | PTP_TCR_TSADDREG);
  /* Without the command bits: those are what init_systime / adjust issue. */
  u32 data = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX) & STMMAC_HWTS_CFG_MASK
             & ~(PTP_TCR_TSINIT | PTP_TCR_TSUPDT);
  u32 sec = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 nsec = (u32)HEGEL_DRAW_INT (0, 999999999);
  u32 addend = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  REG (PTP_TCR) = tcr;

  config_hw_tstamping (ptp, data);
  u32 now = REG (PTP_TCR);
  HEGEL_ASSERT ((now & ~STMMAC_HWTS_CFG_MASK) == (tcr & ~STMMAC_HWTS_CFG_MASK),
                "non-timestamping TCR bits changed: %08x -> %08x", tcr, now);
  HEGEL_ASSERT ((now & STMMAC_HWTS_CFG_MASK) == data, "TCR %08x for data %08x", now, data);

  int r = init_systime (ptp, sec, nsec);
  HEGEL_ASSERT (r == 0 && cmd_inits == 1, "init_systime %d (%u cmds)", r, cmd_inits);
  HEGEL_ASSERT (REG (PTP_STSUR) == sec && REG (PTP_STNSUR) == nsec, "init regs");
  r = config_addend (ptp, addend);
  HEGEL_ASSERT (r == 0 && cmd_addends == 1, "config_addend %d (%u cmds)", r, cmd_addends);
  HEGEL_ASSERT (REG (PTP_TAR) == addend, "TAR %08x, wrote %08x", REG (PTP_TAR), addend);
  HEGEL_ASSERT ((REG (PTP_TCR) & ~(PTP_TCR_TSINIT | PTP_TCR_TSADDREG)) == now,
                "commands changed other TCR bits");
  HEGEL_ASSERT (kshim_poll_timeouts == 0, "a poll timed out");
}

static void
correct_latency (hegel_testcase *tc)
{
  setup (tc);
  struct stmmac_priv priv;
  memset (&priv, 0, sizeof priv);
  priv.ptpaddr = ptp;
  bool digital = HEGEL_DRAW_BOOL ();
  u32 ing = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 egr = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  REG (PTP_TCR) = digital ? PTP_TCR_TSCTRLSSR : 0;
  REG (PTP_TS_INGR_LAT) = ing;
  REG (PTP_TS_EGR_LAT) = egr;
  char buf[96];
  snprintf (buf, sizeof buf, "digital=%d ingress_lat=0x%08x egress_lat=0x%08x", digital,
            ing, egr);
  hegel_note (tc, buf);

  hwtstamp_correct_latency (&priv);
  u32 tsic = REG (PTP_TS_INGR_CORR_NS);
  HEGEL_ASSERT (tsic & BIT (31), "ingress correction not negative: %08x", tsic);
  HEGEL_ASSERT (REG (PTP_TS_EGR_CORR_NS) == egr >> 16, "egress ns");
  HEGEL_ASSERT (REG (PTP_TS_EGR_CORR_SNS) == (egr & 0xff00), "egress sub-ns");
  if (digital) {
    u64 scaled = (1000000000ULL << 16) - ing;
    HEGEL_ASSERT ((tsic & 0x7fffffffu) == (u32)(scaled >> 16), "ingress ns");
    HEGEL_ASSERT ((tsic & 0x7fffffffu) <= 999999999u,
                  "ingress latency 0x%08x: correction nanoseconds 0x%08x exceeds 0x3B9AC9FF",
                  ing, tsic & 0x7fffffffu);
  }
}

static void
snapshot_events (hegel_testcase *tc)
{
  setup (tc);
  u8 *mac = hegel_alloc (tc, MMIO_SIZE);
  struct stmmac_priv priv;
  struct plat_stmmacenet_data plat;
  memset (&priv, 0, sizeof priv);
  memset (&plat, 0, sizeof plat);
  priv.plat = &plat;
  priv.ioaddr = mac;
  priv.ptpaddr = ptp;
  bool ext = HEGEL_DRAW_BOOL ();
  bool intsnap = HEGEL_DRAW_INT (0, 3) == 0;
  bool tsie = HEGEL_DRAW_BOOL ();
  u32 n = (u32)HEGEL_DRAW_INT (0, 31);
  u32 acr_ch = (u32)HEGEL_DRAW_INT (1, 15);
  plat.flags = (ext ? STMMAC_FLAG_EXT_SNAPSHOT_EN : 0)
               | (intsnap ? STMMAC_FLAG_INT_SNAPSHOT_EN : 0);
  *(u32 *)(mac + GMAC_INT_STATUS) = tsie ? GMAC_INT_TSIE : 0;
  *(u32 *)(mac + GMAC_TIMESTAMP_STATUS) = n << GMAC_TIMESTAMP_ATSNS_SHIFT;
  REG (PTP_ACR) = acr_ch << 4;
  kshim_ptp_events = 0;

  timestamp_interrupt (&priv);
  unsigned long want = (!intsnap && tsie && ext) ? n : 0;
  HEGEL_ASSERT (kshim_ptp_events == want, "%lu events, expected %lu", kshim_ptp_events, want);
}

int
main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (sub_second_increment, 1000);
  rc |= hegel_run_test_result_n (adjust, 1000);
  rc |= hegel_run_test_result_n (systime, 1000);
  rc |= hegel_run_test_result_n (commands, 500);
  rc |= hegel_run_test_result_n (correct_latency, 500);
  rc |= hegel_run_test_result_n (snapshot_events, 500);
  return rc;
}
