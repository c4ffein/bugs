/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* stmmac_fpe.c (802.3br / 802.1Qbu frame preemption), on a fake register
** file, for both register layouts (GMAC5 and XGMAC3).
**
** Properties:
**  1. map_gmac5 — dwmac5_fpe_map_preemption_class against a model: with
**     an mqprio-valid TC:queue map (every TC has >= 1 queue, ranges
**     disjoint, inside the TX queues), it fails with -EINVAL exactly when a
**     TC with several queues meets strict priority or unequal queue
**     weights, leaving the register alone; otherwise the preemption-class
**     field is the union of the queues of the preemptible TCs and no other
**     bit of MTL_FPE_CTRL_STS changes.
**  2. map_xgmac — dwxgmac3_fpe_map_preemption_class: every queue of TC t
**     gets Q2TCMAP = t (or i, its own index, when no TCs are set up), the
**     preemption-class field is the union of the preemptible TCs' queues.
**  3. mmsv_ops — configure_tx programs FPRQ = rx_queues - 1 (other
**     RXQ_CTRL1 bits kept) and EFPE; send_mpacket adds SVER / SRSP to the
**     cached CSR; configure_pmac toggles only the FPE interrupt enable;
**     fpe_irq_status turns RVER / TVER / RRSP into the matching mmsv events
**     and nothing else; add_frag_size round-trips through MTL_FPE_CTRL_STS. */

#include "hegel_c.h"
#include "stmmac_shim.h"
#include "stmmac_fpe.c"

#define MMIO_SIZE 0x2000

struct fpe_ctx {
  struct stmmac_priv priv;
  struct plat_stmmacenet_data plat;
  struct mac_device_info hw;
  struct stmmac_ops mac;
  struct net_device dev;
  u8 *io;
};

static struct fpe_ctx *
setup (hegel_testcase *tc, bool xgmac)
{
  struct fpe_ctx *c = hegel_alloc (tc, sizeof *c);
  c->io = hegel_alloc (tc, MMIO_SIZE);
  kshim_write_hook = NULL;
  kshim_read_hook = NULL;
  c->priv.plat = &c->plat;
  c->priv.hw = &c->hw;
  c->priv.dev = &c->dev;
  c->priv.ioaddr = c->io;
  c->hw.mac = &c->mac;
  c->dev.priv = &c->priv;
  c->priv.fpe_cfg.reg = xgmac ? &dwxgmac3_fpe_reg : &dwmac5_fpe_reg;
  c->priv.dma_cap.fpesel = 1;
  return c;
}

/* An mqprio-valid map: num_tc TCs, consecutive disjoint ranges, count >= 1. */
static u32
draw_tc_map (hegel_testcase *tc, struct fpe_ctx *c, u32 *txq_out)
{
  u32 txq = (u32)HEGEL_DRAW_INT (1, MTL_MAX_TX_QUEUES);
  u32 num_tc = (u32)HEGEL_DRAW_INT (0, (int)txq);
  u32 next = 0;
  for (u32 t = 0; t < num_tc; t++) {
    u32 left = txq - next - (num_tc - 1 - t);       /* room for the rest */
    u32 count = (u32)HEGEL_DRAW_INT (1, (int)left);
    c->dev.tc_to_txq[t].count = (u16)count;
    c->dev.tc_to_txq[t].offset = (u16)next;
    next += count;
  }
  c->dev.num_tc = (int)num_tc;
  c->plat.tx_queues_to_use = (u8)txq;
  *txq_out = txq;
  char buf[160];
  int n = snprintf (buf, sizeof buf, "txq=%u num_tc=%u:", txq, num_tc);
  for (u32 t = 0; t < num_tc && n < (int)sizeof buf - 12; t++)
    n += snprintf (buf + n, sizeof buf - n, " [%u+%u]", c->dev.tc_to_txq[t].offset,
                   c->dev.tc_to_txq[t].count);
  hegel_note (tc, buf);
  return num_tc;
}

static void
map_gmac5 (hegel_testcase *tc)
{
  struct fpe_ctx *c = setup (tc, false);
  u32 txq;
  u32 num_tc = draw_tc_map (tc, c, &txq);
  c->priv.xmit_qdisc.algo = HEGEL_DRAW_BOOL () ? MTL_TX_ALGORITHM_SP : MTL_TX_ALGORITHM_WRR;
  bool same_w = HEGEL_DRAW_BOOL ();
  for (u32 q = 0; q < MTL_MAX_TX_QUEUES; q++)
    c->plat.tx_queues_cfg[q].weight = same_w ? 0x10 : (u32)HEGEL_DRAW_INT (1, 3);
  u32 pclass = (u32)HEGEL_DRAW_INT (0, 255);
  u32 reg0 = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  *(u32 *)(c->io + GMAC5_MTL_FPE_CTRL_STS) = reg0;

  int want = 0;
  u32 qmask = 0;
  if (pclass) {
    for (u32 t = 0; t < num_tc && !want; t++) {
      u32 off = c->dev.tc_to_txq[t].offset, cnt = c->dev.tc_to_txq[t].count;
      if (pclass & BIT (t))
        qmask |= ((1u << cnt) - 1) << off;
      if (cnt == 1)
        continue;
      if (c->priv.xmit_qdisc.algo == MTL_TX_ALGORITHM_SP) {
        want = -EINVAL;
        break;
      }
      for (u32 i = 1; i < cnt; i++)
        if (c->plat.tx_queues_cfg[off + i].weight != c->plat.tx_queues_cfg[off].weight)
          want = -EINVAL;
    }
  }
  int r = dwmac5_fpe_map_preemption_class (&c->dev, NULL, pclass);
  u32 reg = *(u32 *)(c->io + GMAC5_MTL_FPE_CTRL_STS);
  HEGEL_ASSERT (r == want, "pclass %02x: returned %d, expected %d", pclass, r, want);
  if (r) {
    HEGEL_ASSERT (reg == reg0, "failed call changed the register %08x -> %08x", reg0, reg);
    return;
  }
  HEGEL_ASSERT ((u32)FIELD_GET (FPE_MTL_PREEMPTION_CLASS, reg) == (qmask & 0xff),
                "pclass %02x: preemptible queues %02lx, expected %02x", pclass,
                (unsigned long)FIELD_GET (FPE_MTL_PREEMPTION_CLASS, reg), qmask & 0xff);
  HEGEL_ASSERT ((reg & ~FPE_MTL_PREEMPTION_CLASS) == (reg0 & ~FPE_MTL_PREEMPTION_CLASS),
                "other bits changed: %08x -> %08x", reg0, reg);
}

static void
map_xgmac (hegel_testcase *tc)
{
  struct fpe_ctx *c = setup (tc, true);
  u32 txq;
  u32 num_tc = draw_tc_map (tc, c, &txq);
  u32 pclass = (u32)HEGEL_DRAW_INT (0, 255);
  u32 opmode0[MTL_MAX_TX_QUEUES];
  for (u32 q = 0; q < MTL_MAX_TX_QUEUES; q++) {
    opmode0[q] = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
    *(u32 *)(c->io + XGMAC_MTL_TXQ_OPMODE (q)) = opmode0[q];
  }

  int r = dwxgmac3_fpe_map_preemption_class (&c->dev, NULL, pclass);
  HEGEL_ASSERT (r == 0, "returned %d", r);
  u32 qmask = 0;
  int tc_of[MTL_MAX_TX_QUEUES];
  for (u32 q = 0; q < MTL_MAX_TX_QUEUES; q++)
    tc_of[q] = (num_tc == 0 && q < txq) ? (int)q : -1;
  for (u32 t = 0; t < num_tc; t++) {
    u32 off = c->dev.tc_to_txq[t].offset, cnt = c->dev.tc_to_txq[t].count;
    if (pclass & BIT (t))
      qmask |= ((1u << cnt) - 1) << off;
    for (u32 i = 0; i < cnt; i++)
      tc_of[off + i] = (int)t;
  }
  for (u32 q = 0; q < MTL_MAX_TX_QUEUES; q++) {
    u32 v = *(u32 *)(c->io + XGMAC_MTL_TXQ_OPMODE (q));
    HEGEL_ASSERT ((v & ~XGMAC_Q2TCMAP) == (opmode0[q] & ~XGMAC_Q2TCMAP),
                  "queue %u: OPMODE bits outside Q2TCMAP changed", q);
    if (tc_of[q] >= 0)
      HEGEL_ASSERT ((u32)FIELD_GET (XGMAC_Q2TCMAP, v) == (u32)tc_of[q],
                    "queue %u mapped to TC %lu, expected %d", q,
                    (unsigned long)FIELD_GET (XGMAC_Q2TCMAP, v), tc_of[q]);
    else
      HEGEL_ASSERT (v == opmode0[q], "unmapped queue %u touched", q);
  }
  u32 reg = *(u32 *)(c->io + XGMAC_MTL_FPE_CTRL_STS);
  HEGEL_ASSERT ((u32)FIELD_GET (FPE_MTL_PREEMPTION_CLASS, reg) == (qmask & 0xff),
                "preemptible queues %02lx, expected %02x",
                (unsigned long)FIELD_GET (FPE_MTL_PREEMPTION_CLASS, reg), qmask & 0xff);
}

static void
mmsv_ops (hegel_testcase *tc)
{
  bool xgmac = HEGEL_DRAW_BOOL ();
  struct fpe_ctx *c = setup (tc, xgmac);
  const struct stmmac_fpe_reg *reg = c->priv.fpe_cfg.reg;
  struct ethtool_mmsv *mmsv = &c->priv.fpe_cfg.mmsv;
  u8 *io = c->io;
  c->plat.rx_queues_to_use = (u8)HEGEL_DRAW_INT (1, MTL_MAX_RX_QUEUES);
  u32 rxq1 = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 inten = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 mtl = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  *(u32 *)(io + reg->rxq_ctrl1_reg) = rxq1;
  *(u32 *)(io + reg->int_en_reg) = inten;
  *(u32 *)(io + reg->mtl_fpe_reg) = mtl;
  stmmac_fpe_init (&c->priv);

  bool tx_en = HEGEL_DRAW_BOOL ();
  stmmac_fpe_configure_tx (mmsv, tx_en);
  u32 csr = *(u32 *)(io + reg->mac_fpe_reg);
  HEGEL_ASSERT (csr == (tx_en ? STMMAC_MAC_FPE_CTRL_STS_EFPE : 0), "MAC_FPE_CTRL %08x", csr);
  u32 r1 = *(u32 *)(io + reg->rxq_ctrl1_reg);
  if (tx_en) {
    u32 fprq = (r1 & reg->fprq_mask) >> __builtin_ctz (reg->fprq_mask);
    HEGEL_ASSERT (fprq == c->plat.rx_queues_to_use - 1u, "FPRQ %u for %u rx queues", fprq,
                  c->plat.rx_queues_to_use);
    HEGEL_ASSERT ((r1 & ~reg->fprq_mask) == (rxq1 & ~reg->fprq_mask),
                  "RXQ_CTRL1 bits outside FPRQ changed: %08x -> %08x", rxq1, r1);
  } else {
    HEGEL_ASSERT (r1 == rxq1, "RXQ_CTRL1 touched when disabling");
  }

  int mp = HEGEL_DRAW_INT (0, 1);
  stmmac_fpe_send_mpacket (mmsv, mp ? ETHTOOL_MPACKET_RESPONSE : ETHTOOL_MPACKET_VERIFY);
  csr = *(u32 *)(io + reg->mac_fpe_reg);
  u32 want = (tx_en ? STMMAC_MAC_FPE_CTRL_STS_EFPE : 0)
             | (mp ? STMMAC_MAC_FPE_CTRL_STS_SRSP : STMMAC_MAC_FPE_CTRL_STS_SVER);
  HEGEL_ASSERT (csr == want, "send_mpacket wrote %08x, expected %08x", csr, want);

  bool pmac = HEGEL_DRAW_BOOL ();
  stmmac_fpe_configure_pmac (mmsv, pmac);
  u32 ie = *(u32 *)(io + reg->int_en_reg);
  HEGEL_ASSERT (!!(ie & reg->int_en_bit) == pmac, "FPE interrupt enable");
  HEGEL_ASSERT ((ie & ~reg->int_en_bit) == (inten & ~reg->int_en_bit),
                "other interrupt enables changed: %08x -> %08x", inten, ie);

  u32 st = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  *(u32 *)(io + reg->mac_fpe_reg) = st;
  kshim_mmsv_events = 0;
  stmmac_fpe_irq_status (&c->priv);
  unsigned long ev = 0;
  if (st & STMMAC_MAC_FPE_CTRL_STS_RVER) ev |= 1UL << ETHTOOL_MMSV_LP_SENT_VERIFY_MPACKET;
  if (st & STMMAC_MAC_FPE_CTRL_STS_TVER) ev |= 1UL << ETHTOOL_MMSV_LD_SENT_VERIFY_MPACKET;
  if (st & STMMAC_MAC_FPE_CTRL_STS_RRSP) ev |= 1UL << ETHTOOL_MMSV_LP_SENT_RESPONSE_MPACKET;
  HEGEL_ASSERT (kshim_mmsv_events == ev, "status %08x: events %lx, expected %lx", st,
                kshim_mmsv_events, ev);

  u32 frag = (u32)HEGEL_DRAW_INT (0, 3);
  stmmac_fpe_set_add_frag_size (&c->priv, frag);
  HEGEL_ASSERT ((u32)stmmac_fpe_get_add_frag_size (&c->priv) == frag, "add_frag_size");
  u32 m = *(u32 *)(io + reg->mtl_fpe_reg);
  HEGEL_ASSERT ((m & ~FPE_MTL_ADD_FRAG_SZ) == (mtl & ~FPE_MTL_ADD_FRAG_SZ),
                "MTL_FPE_CTRL bits outside ADD_FRAG_SZ changed");
}

int
main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (map_gmac5, 1500);
  rc |= hegel_run_test_result_n (map_xgmac, 1000);
  rc |= hegel_run_test_result_n (mmsv_ops, 1000);
  return rc;
}
