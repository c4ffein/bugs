/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for drivers/net/can/flexcan/flexcan-core.c (v7.4-rc2).
**
** Include strategy: the kernel file is compiled straight from the checkout
** with `#include "flexcan-core.c"` (found through -I$(KERNEL)/drivers/net/
** can/flexcan, which also resolves its own "flexcan.h"); every angle-bracket
** kernel header it includes resolves to a one-line stand-in in shim_core/
** that pulls flexcan_core_kshim.h.  Including the .c reaches its static
** functions without copying them.
**
** On top of it:
**   - a recording register accessor (priv->read / priv->write) wrapping the
**     driver's own flexcan_read_le / _be, with a tiny MCR device model so
**     the soft-reset / freeze / low-power polls terminate;
**   - a generator of *reachable* configurations: one of the driver's
**     devtype_data entries, optionally the ethtool "rx-rtr" private flag
**     applied the way flexcan-ethtool.c's set_priv_flags does (that is the
**     only runtime change to quirks), the endianness probe would choose, and
**     ctrlmode bits drawn from what probe declares supported (FD only on
**     SUPPORT_FD cores, never FD together with 3_SAMPLES, which open
**     rejects). */
#ifndef FLEXCAN_CORE_HARNESS_H
#define FLEXCAN_CORE_HARNESS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hegel_c.h"

#include <flexcan_core_kshim.h>
#include "flexcan-core.c"

/* flexcan.h declares it; flexcan-ethtool.c (not compiled here) defines it. */
const struct ethtool_ops flexcan_ethtool_ops = { 0 };

/* ---------------------------------------------------------------------- */
/* Recording register accessor + device model                             */
/* ---------------------------------------------------------------------- */

#define KH_LOG_MAX 8192
#define KH_REGS_SIZE ((unsigned int) sizeof (struct flexcan_regs))
#define KH_OFF(field) ((unsigned int) offsetof (struct flexcan_regs, field))
#define KH_MB_BASE KH_OFF (mb)

struct kh_access {
  bool write;
  unsigned int off;             /* byte offset into struct flexcan_regs */
  u32 val;                      /* CPU-order value read or written */
};

static struct {
  struct flexcan_regs *regs;
  u32 (*rd) (void __iomem *addr);
  void (*wr) (u32 val, void __iomem *addr);
  int n;
  bool overflow;
  bool outside;                 /* an access outside struct flexcan_regs */
  struct kh_access log[KH_LOG_MAX];
  unsigned int busy_off;        /* reads of this word report the BUSY code bit ... */
  int busy_left;                /* ... this many more times */
} kh_rec;

static unsigned int kh_addr_off (const void *addr)
{
  long d = (const char *) addr - (const char *) kh_rec.regs;

  if (d < 0 || d + 4 > (long) KH_REGS_SIZE) {
    kh_rec.outside = true;
    return 0xffffffffu;
  }
  return (unsigned int) d;
}

static void kh_log (bool write, unsigned int off, u32 val)
{
  if (kh_rec.n >= KH_LOG_MAX) {
    kh_rec.overflow = true;
    return;
  }
  kh_rec.log[kh_rec.n].write = write;
  kh_rec.log[kh_rec.n].off = off;
  kh_rec.log[kh_rec.n].val = val;
  kh_rec.n++;
}

static u32 kh_read (void __iomem *addr)
{
  unsigned int off = kh_addr_off (addr);
  u32 v;

  if (off == 0xffffffffu) {
    kh_log (false, off, 0);
    return 0;
  }
  v = kh_rec.rd (addr);
  if (kh_rec.busy_left > 0 && off == kh_rec.busy_off) {
    kh_rec.busy_left--;
    v |= FLEXCAN_MB_CODE_RX_BUSY_BIT;
  }
  kh_log (false, off, v);
  return v;
}

/* MCR as the hardware acknowledges it: soft reset completes at once,
** LPM_ACK follows MDIS, FRZ_ACK follows FRZ && HALT. */
static u32 kh_mcr_model (u32 v)
{
  v &= ~FLEXCAN_MCR_SOFTRST;
  if (v & FLEXCAN_MCR_MDIS)
    v |= FLEXCAN_MCR_LPM_ACK;
  else
    v &= ~FLEXCAN_MCR_LPM_ACK;
  if ((v & FLEXCAN_MCR_FRZ) && (v & FLEXCAN_MCR_HALT))
    v |= FLEXCAN_MCR_FRZ_ACK;
  else
    v &= ~FLEXCAN_MCR_FRZ_ACK;
  return v;
}

static void kh_write (u32 val, void __iomem *addr)
{
  unsigned int off = kh_addr_off (addr);

  kh_log (true, off, val);
  if (off == 0xffffffffu)
    return;
  if (off == KH_OFF (mcr))
    val = kh_mcr_model (val);
  kh_rec.wr (val, addr);
}

static void kh_log_reset (void)
{
  kh_rec.n = 0;
  kh_rec.overflow = false;
  kh_rec.outside = false;
  kh_rec.busy_left = 0;
}

/* Device-side access (not logged): what the hardware itself stores. */
static u32 kh_hw_get (const void *addr) { return kh_rec.rd ((void *) addr); }
static void kh_hw_set (void *addr, u32 v) { kh_rec.wr (v, addr); }

/* ---------------------------------------------------------------------- */
/* Reachable configurations                                               */
/* ---------------------------------------------------------------------- */

static const struct flexcan_devtype_data *const kh_devtypes[] = {
  &fsl_mcf5441x_devtype_data, &fsl_p1010_devtype_data, &fsl_imx25_devtype_data,
  &fsl_imx28_devtype_data, &fsl_imx6q_devtype_data, &fsl_imx8qm_devtype_data,
  &fsl_imx8mp_devtype_data, &fsl_imx93_devtype_data, &fsl_imx95_devtype_data,
  &fsl_vf610_devtype_data, &fsl_ls1021a_r2_devtype_data, &fsl_lx2160a_r1_devtype_data,
  &nxp_s32g2_devtype_data,
};
static const char *const kh_devtype_names[] = {
  "mcf5441x", "p1010", "imx25", "imx28", "imx6q", "imx8qm", "imx8mp", "imx93", "imx95",
  "vf610", "ls1021a-r2", "lx2160a-r1", "s32g2",
};
#define KH_N_DEVTYPES ((int) ARRAY_SIZE (kh_devtypes))

/* flexcan-ethtool.c flexcan_set_priv_flags(), restated on the quirk bits. */
static u32 kh_ethtool_quirks (u32 q, bool rx_rtr)
{
  bool mb = q & FLEXCAN_QUIRK_SUPPORT_RX_MAILBOX;
  bool mb_rtr = mb && (q & FLEXCAN_QUIRK_SUPPORT_RX_MAILBOX_RTR);
  bool fifo = q & FLEXCAN_QUIRK_SUPPORT_RX_FIFO;

  if (rx_rtr) {
    if (mb_rtr)
      q |= FLEXCAN_QUIRK_USE_RX_MAILBOX;
    else if (fifo)
      q &= ~FLEXCAN_QUIRK_USE_RX_MAILBOX;
    else
      q |= FLEXCAN_QUIRK_USE_RX_MAILBOX;
  } else {
    if (mb)
      q |= FLEXCAN_QUIRK_USE_RX_MAILBOX;
    else
      q &= ~FLEXCAN_QUIRK_USE_RX_MAILBOX;
  }
  return q;
}

struct kh {
  hegel_testcase *tc;
  struct flexcan_regs *regs;
  struct flexcan_priv *priv;
  struct net_device *dev;
  int devtype;
  bool ethtool, rx_rtr, big_endian;
  u32 quirks;
  bool fd;                      /* ctrlmode has CAN_CTRLMODE_FD */
  bool fd_capable;              /* ctrlmode_supported has CAN_CTRLMODE_FD */
  bool use_mb;                  /* FLEXCAN_QUIRK_USE_RX_MAILBOX */
};

#define KH_WANT_FD 1            /* kh_init_ex: an FD-capable core with CAN_CTRLMODE_FD on */

static void kh_init_ex (hegel_testcase *tc, struct kh *k, int flags);
static void kh_init (hegel_testcase *tc, struct kh *k) { kh_init_ex (tc, k, 0); }

static void kh_init_ex (hegel_testcase *tc, struct kh *k, int flags)
{
  struct flexcan_priv *priv;
  u32 q, sup, mode = 0;
  char note[256];

  memset (&kshim, 0, sizeof kshim);
  memset (&kh_rec, 0, sizeof kh_rec);
  memset (k, 0, sizeof *k);
  k->tc = tc;
  k->regs = hegel_alloc (tc, sizeof *k->regs);
  k->priv = priv = hegel_alloc (tc, sizeof *k->priv);
  k->dev = hegel_alloc (tc, sizeof *k->dev);
  k->dev->kshim_priv = priv;
  strcpy (k->dev->name, "can0");
  priv->offload.dev = k->dev;   /* can_rx_offload_init_queue sets it in the kernel */

  if (flags & KH_WANT_FD) {
    int fdidx[KH_N_DEVTYPES], nfd = 0;

    for (int i = 0; i < KH_N_DEVTYPES; i++)
      if (kh_devtypes[i]->quirks & FLEXCAN_QUIRK_SUPPORT_FD)
        fdidx[nfd++] = i;
    k->devtype = fdidx[hegel_draw_int (tc, 0, nfd - 1)];
  } else {
    k->devtype = hegel_draw_int (tc, 0, KH_N_DEVTYPES - 1);
  }
  q = kh_devtypes[k->devtype]->quirks;
  k->ethtool = hegel_draw_int (tc, 0, 1);
  if (k->ethtool) {
    k->rx_rtr = hegel_draw_int (tc, 0, 1);
    q = kh_ethtool_quirks (q, k->rx_rtr);
  }
  priv->devtype_data.quirks = k->quirks = q;
  k->use_mb = q & FLEXCAN_QUIRK_USE_RX_MAILBOX;

  /* probe: big-endian DT property or the DEFAULT_BIG_ENDIAN quirk */
  k->big_endian = (q & FLEXCAN_QUIRK_DEFAULT_BIG_ENDIAN) || hegel_draw_int (tc, 0, 1);
  kh_rec.regs = k->regs;
  kh_rec.rd = k->big_endian ? flexcan_read_be : flexcan_read_le;
  kh_rec.wr = k->big_endian ? flexcan_write_be : flexcan_write_le;
  priv->read = kh_read;
  priv->write = kh_write;
  priv->regs = k->regs;
  priv->dev = NULL;

  /* probe: supported ctrlmodes and bittiming constants */
  sup = CAN_CTRLMODE_LOOPBACK | CAN_CTRLMODE_LISTENONLY | CAN_CTRLMODE_3_SAMPLES |
        CAN_CTRLMODE_BERR_REPORTING;
  if (q & FLEXCAN_QUIRK_SUPPORT_FD) {
    sup |= CAN_CTRLMODE_FD | CAN_CTRLMODE_FD_NON_ISO;
    priv->can.bittiming_const = &flexcan_fd_bittiming_const;
    priv->can.fd.data_bittiming_const = &flexcan_fd_data_bittiming_const;
  } else {
    priv->can.bittiming_const = &flexcan_bittiming_const;
  }
  priv->can.ctrlmode_supported = sup;
  k->fd_capable = sup & CAN_CTRLMODE_FD;

  if (hegel_draw_int (tc, 0, 1))
    mode |= CAN_CTRLMODE_LOOPBACK;
  if (hegel_draw_int (tc, 0, 1))
    mode |= CAN_CTRLMODE_LISTENONLY;
  if (hegel_draw_int (tc, 0, 1))
    mode |= CAN_CTRLMODE_BERR_REPORTING;
  if (k->fd_capable && ((flags & KH_WANT_FD) || hegel_draw_int (tc, 0, 1))) {
    mode |= CAN_CTRLMODE_FD;
    if (hegel_draw_int (tc, 0, 1))
      mode |= CAN_CTRLMODE_FD_NON_ISO;
  } else if (hegel_draw_int (tc, 0, 1)) {
    mode |= CAN_CTRLMODE_3_SAMPLES;
  }
  priv->can.ctrlmode = mode;
  k->fd = mode & CAN_CTRLMODE_FD;
  priv->can.state = CAN_STATE_STOPPED;

  snprintf (note, sizeof note,
            "config: devtype=%s quirks=0x%05x ethtool=%d rx_rtr=%d %s ctrlmode=0x%02x "
            "(fd=%d use_rx_mailbox=%d)",
            kh_devtype_names[k->devtype], (unsigned) q, k->ethtool, k->rx_rtr,
            k->big_endian ? "BE" : "LE", (unsigned) mode, k->fd, k->use_mb);
  hegel_note (tc, note);
}

/* Index of the mailbox at byte offset `off` from regs->mb, as the hardware
** lays them out: each 512-byte RAM block holds 512 / mb_size mailboxes. */
static long kh_model_mb_off (unsigned int mb_size, unsigned int idx)
{
  unsigned int per = 512 / mb_size;

  return (long) (idx / per) * 512 + (long) (idx % per) * mb_size;
}

static long kh_mb_off (const struct kh *k, const void *mb)
{
  return (const char *) mb - (const char *) &k->regs->mb[0][0];
}

/* Independent DLC tables (ISO 11898-1), for the models. */
static const u8 kh_fd_dlc2len[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 16, 20, 24, 32, 48, 64 };

static u8 kh_fd_len_round (u8 len)
{
  for (int d = 0; d < 16; d++)
    if (kh_fd_dlc2len[d] >= len)
      return kh_fd_dlc2len[d];
  return 64;
}

#endif /* FLEXCAN_CORE_HARNESS_H */
