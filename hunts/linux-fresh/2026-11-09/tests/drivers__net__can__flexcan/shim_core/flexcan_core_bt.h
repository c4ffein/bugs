/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared body of test_core_bittiming_{calc,manual}.c: draw bit timings the
** CAN core accepts for the configuration, run flexcan_set_bittiming(), and
** decode the registers it wrote.
**
** What the CAN core accepts (drivers/net/can/dev/bittiming.c,
** can_fixup_bittiming + can_sjw_check, restated): tseg1 = prop_seg +
** phase_seg1 within [tseg1_min, tseg1_max], phase_seg2 within [tseg2_min,
** tseg2_max], 1 <= sjw <= min(sjw_max, phase_seg1, phase_seg2), brp within
** [brp_min, brp_max].  The split of tseg1 is free when user space gives
** prop-seg / phase-seg1 itself (manual); can_calc_bittiming() always
** splits it prop_seg = tseg1 / 2, phase_seg1 = tseg1 - prop_seg (calc).
**
** Register encodings (FlexCAN reference manual, as the driver's masks
** state): CTRL PRESDIV/RJW/PSEG1/PSEG2/PROPSEG = value - 1; CBT EPRESDIV /
** ERJW / EPROPSEG / EPSEG1 / EPSEG2 = value - 1; FDCBT FPRESDIV / FRJW /
** FPSEG1 / FPSEG2 = value - 1 and FPROPSEG = prop_seg (no -1).
**
** Property: the written fields decode back to brp, sjw, phase_seg2 and to
** a split of the same tseg1 (the driver may rebalance prop_seg vs
** phase_seg1 but must not lose time quanta), with sjw <= the decoded
** phase_seg1; bits outside the timing / mode fields keep their previous
** value; the mode bits follow ctrlmode. */
#ifndef FLEXCAN_CORE_BT_H
#define FLEXCAN_CORE_BT_H

#include "flexcan_core_harness.h"

struct kh_bt {
  u32 brp, sjw, prop, ps1, ps2, tseg1;
};

static void kh_bt_draw (hegel_testcase *tc, const struct can_bittiming_const *c, bool manual,
                        struct kh_bt *o, struct can_bittiming *bt, const char *what)
{
  u32 sjw_max;
  char note[160];

  o->tseg1 = (u32) hegel_draw_int (tc, (int) c->tseg1_min, (int) c->tseg1_max);
  o->ps2 = (u32) hegel_draw_int (tc, (int) c->tseg2_min, (int) c->tseg2_max);
  if (manual) {
    o->ps1 = (u32) hegel_draw_int (tc, 1, (int) o->tseg1);
    o->prop = o->tseg1 - o->ps1;
  } else {
    o->prop = o->tseg1 / 2;
    o->ps1 = o->tseg1 - o->prop;
  }
  sjw_max = c->sjw_max;
  if (o->ps1 < sjw_max)
    sjw_max = o->ps1;
  if (o->ps2 < sjw_max)
    sjw_max = o->ps2;
  o->sjw = (u32) hegel_draw_int (tc, 1, (int) sjw_max);
  o->brp = (u32) hegel_draw_int (tc, (int) c->brp_min, (int) c->brp_max);

  memset (bt, 0, sizeof *bt);
  bt->bitrate = 500000;
  bt->prop_seg = o->prop;
  bt->phase_seg1 = o->ps1;
  bt->phase_seg2 = o->ps2;
  bt->sjw = o->sjw;
  bt->brp = o->brp;
  snprintf (note, sizeof note, "%s: brp=%u sjw=%u prop_seg=%u phase_seg1=%u phase_seg2=%u "
            "(tseg1=%u)", what, (unsigned) o->brp, (unsigned) o->sjw, (unsigned) o->prop,
            (unsigned) o->ps1, (unsigned) o->ps2, (unsigned) o->tseg1);
  hegel_note (tc, note);
}

static void kh_bt_run (hegel_testcase *tc, bool manual)
{
  struct kh K;
  struct flexcan_priv *priv;
  struct kh_bt nb = { 0 }, db = { 0 };
  u32 ctrl0, cbt0, fdcbt0, fdctrl0, ctrl20, ctrl, mode_bits;
  u32 lpb, lom, smp;

  kh_init (tc, &K);
  priv = K.priv;
  kh_bt_draw (tc, priv->can.bittiming_const, manual, &nb, &priv->can.bittiming, "nominal");
  if (K.fd)
    kh_bt_draw (tc, priv->can.fd.data_bittiming_const, manual, &db, &priv->can.fd.data_bittiming,
                "data");

  /* whatever the registers held before */
  ctrl0 = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  cbt0 = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  fdcbt0 = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  fdctrl0 = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  ctrl20 = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  kh_hw_set (&K.regs->ctrl, ctrl0);
  kh_hw_set (&K.regs->cbt, cbt0);
  kh_hw_set (&K.regs->fdcbt, fdcbt0);
  kh_hw_set (&K.regs->fdctrl, fdctrl0);
  kh_hw_set (&K.regs->ctrl2, ctrl20);

  kh_log_reset ();
  flexcan_set_bittiming (K.dev);
  HEGEL_ASSERT (!kh_rec.outside, "register access outside struct flexcan_regs");
  HEGEL_ASSERT (kshim.warns == 0, "WARN_ON reached (%d)", kshim.warns);

  ctrl = kh_hw_get (&K.regs->ctrl);
  lpb = !!(ctrl & FLEXCAN_CTRL_LPB);
  lom = !!(ctrl & FLEXCAN_CTRL_LOM);
  smp = !!(ctrl & FLEXCAN_CTRL_SMP);
  HEGEL_ASSERT (lpb == !!(priv->can.ctrlmode & CAN_CTRLMODE_LOOPBACK), "CTRL[LPB]=%u", lpb);
  HEGEL_ASSERT (lom == !!(priv->can.ctrlmode & CAN_CTRLMODE_LISTENONLY), "CTRL[LOM]=%u", lom);
  HEGEL_ASSERT (smp == !!(priv->can.ctrlmode & CAN_CTRLMODE_3_SAMPLES), "CTRL[SMP]=%u", smp);
  mode_bits = FLEXCAN_CTRL_LPB | FLEXCAN_CTRL_LOM | FLEXCAN_CTRL_SMP;

  if (!K.fd_capable) {
    u32 fields = FLEXCAN_CTRL_PRESDIV (0xff) | FLEXCAN_CTRL_RJW (0x3) | FLEXCAN_CTRL_PSEG1 (0x7) |
                 FLEXCAN_CTRL_PSEG2 (0x7) | FLEXCAN_CTRL_PROPSEG (0x7);
    u32 brp = ((ctrl >> 24) & 0xff) + 1, sjw = ((ctrl >> 22) & 0x3) + 1;
    u32 ps1 = ((ctrl >> 19) & 0x7) + 1, ps2 = ((ctrl >> 16) & 0x7) + 1;
    u32 prop = (ctrl & 0x7) + 1;

    HEGEL_ASSERT (brp == nb.brp, "CTRL: brp %u written as %u", (unsigned) nb.brp, (unsigned) brp);
    HEGEL_ASSERT (sjw == nb.sjw, "CTRL: sjw %u written as %u", (unsigned) nb.sjw, (unsigned) sjw);
    HEGEL_ASSERT (ps2 == nb.ps2, "CTRL: phase_seg2 %u written as %u", (unsigned) nb.ps2,
                  (unsigned) ps2);
    HEGEL_ASSERT (prop + ps1 == nb.tseg1,
                  "CTRL: prop_seg %u + phase_seg1 %u (tseg1 %u) written as %u + %u = %u",
                  (unsigned) nb.prop, (unsigned) nb.ps1, (unsigned) nb.tseg1, (unsigned) prop,
                  (unsigned) ps1, (unsigned) (prop + ps1));
    HEGEL_ASSERT (nb.sjw <= ps1, "CTRL: sjw %u > written phase_seg1 %u", (unsigned) nb.sjw,
                  (unsigned) ps1);
    HEGEL_ASSERT ((ctrl & ~(fields | mode_bits)) == (ctrl0 & ~(fields | mode_bits)),
                  "CTRL: unrelated bits changed 0x%08x -> 0x%08x", (unsigned) ctrl0,
                  (unsigned) ctrl);
    return;
  }

  /* FD-capable core: CBT (+ FDCBT, CTRL2, FDCTRL) */
  HEGEL_ASSERT ((ctrl & ~mode_bits) == (ctrl0 & ~mode_bits),
                "CTRL: bits other than LPB/LOM/SMP changed 0x%08x -> 0x%08x", (unsigned) ctrl0,
                (unsigned) ctrl);
  {
    u32 cbt = kh_hw_get (&K.regs->cbt);
    u32 brp = FIELD_GET (FLEXCAN_CBT_EPRESDIV_MASK, cbt) + 1;
    u32 sjw = FIELD_GET (FLEXCAN_CBT_ERJW_MASK, cbt) + 1;
    u32 prop = FIELD_GET (FLEXCAN_CBT_EPROPSEG_MASK, cbt) + 1;
    u32 ps1 = FIELD_GET (FLEXCAN_CBT_EPSEG1_MASK, cbt) + 1;
    u32 ps2 = FIELD_GET (FLEXCAN_CBT_EPSEG2_MASK, cbt) + 1;

    HEGEL_ASSERT (cbt & FLEXCAN_CBT_BTF, "CBT[BTF] not set (0x%08x)", (unsigned) cbt);
    HEGEL_ASSERT (brp == nb.brp, "CBT: brp %u written as %u", (unsigned) nb.brp, (unsigned) brp);
    HEGEL_ASSERT (sjw == nb.sjw, "CBT: sjw %u written as %u", (unsigned) nb.sjw, (unsigned) sjw);
    HEGEL_ASSERT (ps2 == nb.ps2, "CBT: phase_seg2 %u written as %u", (unsigned) nb.ps2,
                  (unsigned) ps2);
    HEGEL_ASSERT (prop + ps1 == nb.tseg1,
                  "CBT: prop_seg %u + phase_seg1 %u (tseg1 %u) written as %u + %u = %u",
                  (unsigned) nb.prop, (unsigned) nb.ps1, (unsigned) nb.tseg1, (unsigned) prop,
                  (unsigned) ps1, (unsigned) (prop + ps1));
    HEGEL_ASSERT (nb.sjw <= ps1, "CBT: sjw %u > written phase_seg1 %u", (unsigned) nb.sjw,
                  (unsigned) ps1);
    HEGEL_ASSERT (priv->can.bittiming.prop_seg + priv->can.bittiming.phase_seg1 == nb.tseg1,
                  "bittiming bookkeeping lost tseg1: %u + %u",
                  (unsigned) priv->can.bittiming.prop_seg,
                  (unsigned) priv->can.bittiming.phase_seg1);
  }

  {
    u32 fdcbt = kh_hw_get (&K.regs->fdcbt);
    u32 ctrl2 = kh_hw_get (&K.regs->ctrl2);
    u32 fdctrl = kh_hw_get (&K.regs->fdctrl);
    u32 fdcbt_fields = FLEXCAN_FDCBT_FPRESDIV_MASK | FLEXCAN_FDCBT_FRJW_MASK |
                       FLEXCAN_FDCBT_FPROPSEG_MASK | FLEXCAN_FDCBT_FPSEG1_MASK |
                       FLEXCAN_FDCBT_FPSEG2_MASK;
    u32 fdctrl_fields = FLEXCAN_FDCTRL_FDRATE | FLEXCAN_FDCTRL_TDCOFF | FLEXCAN_FDCTRL_TDCEN;

    if (!K.fd) {
      HEGEL_ASSERT (fdcbt == fdcbt0, "FDCBT changed with FD off");
      HEGEL_ASSERT (ctrl2 == ctrl20, "CTRL2 changed with FD off");
      HEGEL_ASSERT (!(fdctrl & FLEXCAN_FDCTRL_FDRATE), "FDCTRL[FDRATE] set with FD off");
      HEGEL_ASSERT ((fdctrl & ~fdctrl_fields) == (fdctrl0 & ~fdctrl_fields),
                    "FDCTRL: unrelated bits changed 0x%08x -> 0x%08x", (unsigned) fdctrl0,
                    (unsigned) fdctrl);
      return;
    }
    {
      u32 brp = FIELD_GET (FLEXCAN_FDCBT_FPRESDIV_MASK, fdcbt) + 1;
      u32 sjw = FIELD_GET (FLEXCAN_FDCBT_FRJW_MASK, fdcbt) + 1;
      u32 prop = FIELD_GET (FLEXCAN_FDCBT_FPROPSEG_MASK, fdcbt);
      u32 ps1 = FIELD_GET (FLEXCAN_FDCBT_FPSEG1_MASK, fdcbt) + 1;
      u32 ps2 = FIELD_GET (FLEXCAN_FDCBT_FPSEG2_MASK, fdcbt) + 1;
      bool iso = !(priv->can.ctrlmode & CAN_CTRLMODE_FD_NON_ISO);
      bool loop = priv->can.ctrlmode & CAN_CTRLMODE_LOOPBACK;

      HEGEL_ASSERT (brp == db.brp, "FDCBT: brp %u written as %u", (unsigned) db.brp,
                    (unsigned) brp);
      HEGEL_ASSERT (sjw == db.sjw, "FDCBT: sjw %u written as %u", (unsigned) db.sjw,
                    (unsigned) sjw);
      HEGEL_ASSERT (ps2 == db.ps2, "FDCBT: phase_seg2 %u written as %u", (unsigned) db.ps2,
                    (unsigned) ps2);
      HEGEL_ASSERT (prop + ps1 == db.tseg1,
                    "FDCBT: prop_seg %u + phase_seg1 %u (tseg1 %u) written as %u + %u = %u",
                    (unsigned) db.prop, (unsigned) db.ps1, (unsigned) db.tseg1, (unsigned) prop,
                    (unsigned) ps1, (unsigned) (prop + ps1));
      HEGEL_ASSERT (db.sjw <= ps1, "FDCBT: sjw %u > written phase_seg1 %u", (unsigned) db.sjw,
                    (unsigned) ps1);
      HEGEL_ASSERT ((fdcbt & ~fdcbt_fields) == (fdcbt0 & ~fdcbt_fields),
                    "FDCBT: unrelated bits changed 0x%08x -> 0x%08x", (unsigned) fdcbt0,
                    (unsigned) fdcbt);
      HEGEL_ASSERT (!!(ctrl2 & FLEXCAN_CTRL2_ISOCANFDEN) == iso, "CTRL2[ISOCANFDEN]=%d, iso=%d",
                    !!(ctrl2 & FLEXCAN_CTRL2_ISOCANFDEN), iso);
      HEGEL_ASSERT ((ctrl2 & ~FLEXCAN_CTRL2_ISOCANFDEN) == (ctrl20 & ~FLEXCAN_CTRL2_ISOCANFDEN),
                    "CTRL2: unrelated bits changed 0x%08x -> 0x%08x", (unsigned) ctrl20,
                    (unsigned) ctrl2);
      HEGEL_ASSERT (fdctrl & FLEXCAN_FDCTRL_FDRATE, "FDCTRL[FDRATE] clear with FD on");
      HEGEL_ASSERT (!!(fdctrl & FLEXCAN_FDCTRL_TDCEN) == !loop, "FDCTRL[TDCEN]=%d, loopback=%d",
                    !!(fdctrl & FLEXCAN_FDCTRL_TDCEN), loop);
      HEGEL_ASSERT ((fdctrl & ~fdctrl_fields) == (fdctrl0 & ~fdctrl_fields),
                    "FDCTRL: unrelated bits changed 0x%08x -> 0x%08x", (unsigned) fdctrl0,
                    (unsigned) fdctrl);
      HEGEL_ASSERT (priv->can.fd.data_bittiming.prop_seg +
                    priv->can.fd.data_bittiming.phase_seg1 == db.tseg1,
                    "data bittiming bookkeeping lost tseg1: %u + %u",
                    (unsigned) priv->can.fd.data_bittiming.prop_seg,
                    (unsigned) priv->can.fd.data_bittiming.phase_seg1);
    }
  }
}

#endif /* FLEXCAN_CORE_BT_H */
