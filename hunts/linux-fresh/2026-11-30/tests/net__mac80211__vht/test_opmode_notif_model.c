/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/mac80211/vht.c  __ieee80211_vht_handle_opmode(),
**            ieee80211_vht_handle_opmode()
** Property:  a newly set up station fed a sequence of Operating Mode
**            Notification bytes tracks this model after every one:
**              - Rx NSS Type 1 (beamforming, bit 7): nothing changes
**              - otherwise Rx NSS = bits 4-6 + 1; if within the station's
**                capability it becomes the station's rx_nss, else rx_nss
**                stays; rx_nss never exceeds capa_nss
**              - op_mode_bw follows the Channel Width (bits 0-1) and
**                160/80+80 (bit 2) fields: 20, 40, 80 (160 with bit 2),
**                160; the station's bandwidth is recomputed AFTER that,
**                for the TX direction, on the link's operating chandef
**              - the returned IEEE80211_RC_* bits say exactly which of
**                rx_nss / bandwidth really changed, and nothing else
**              - cfg80211 is told once iff something changed, with the
**                matching STA_OPMODE_* bits and the new values
**            and the wrapper recomputes the min chandef and updates rate
**            control iff something changed, with the same bits and the
**            band's sband
** Contract:  include/linux/ieee80211-vht.h enum ieee80211_vht_opmode_bits
**            ("the NSS value is the value of this field + 1");
**            sta_info.h:483-484 (op_mode_nss, capa_nss), :512 (op_mode_bw);
**            include/net/mac80211.h:2641 (@rx_nss "changed by operating
**            mode notifications and capabilities"), :4010 (RC flags);
**            callers mlme.c:6303 / cfg.c:2752 ignore or use the returned
**            bits for rate control, mlme.c:8478 and iface.c:1743 go
**            through the wrapper
** Inputs:    capa_nss 1..8; the state ieee80211_sta_init_nss_bw_capa leaves
**            on a new station (sta_info.c:3637: rx_nss = capa_nss,
**            op_mode_nss 0, op_mode_bw MAX); the station's usable bandwidth
**            20..320; 1..8 notifications, each any byte (from the air)
** Would catch: NSS off by one or taken from the wrong bits; an NSS above
**            the capability accepted; bandwidth computed before op_mode_bw
**            is updated; a change not reported to rate control (stale rate
**            tables) or reported when nothing changed; bit 2 ignored
** Artifact risk: ieee80211_sta_current_bw is a stand-in returning
**            min (usable, op_mode_bw) (the real one, sta_info.c:3810, adds
**            limits this test leaves open), so the bandwidth VALUES are the
**            stand-in's; what is checked is that vht.c asks after updating
**            op_mode_bw, stores the answer and reports the change */

#include "hegel_c.h"
#include "common.h"

/* Channel Width (bits 0-1) with the 160/80+80 BW bit (bit 2) as index */
static const enum ieee80211_sta_rx_bandwidth opmode_bw[8] = {
  IEEE80211_STA_RX_BW_20, IEEE80211_STA_RX_BW_40,
  IEEE80211_STA_RX_BW_80, IEEE80211_STA_RX_BW_160,
  IEEE80211_STA_RX_BW_20, IEEE80211_STA_RX_BW_40,
  IEEE80211_STA_RX_BW_160, IEEE80211_STA_RX_BW_160,
};

static void
prop_opmode_model (hegel_testcase *tc)
{
  struct vht_env e;
  int      capa = hegel_draw_int (tc, 1, 8);
  int      usable = hegel_draw_int (tc, IEEE80211_STA_RX_BW_20, IEEE80211_STA_RX_BW_320);
  int      n = hegel_draw_int (tc, 1, 8);
  unsigned m_rx_nss = (unsigned) capa;
  unsigned m_op_bw = IEEE80211_STA_RX_BW_MAX;
  unsigned m_bw = (unsigned) usable;
  int      step;

  vht_env_init (&e, hegel_draw_bool (tc) ? NL80211_IFTYPE_STATION : NL80211_IFTYPE_AP);
  vht_log.usable_bw = (enum ieee80211_sta_rx_bandwidth) usable;
  e.link_sta.capa_nss = (u8) capa;
  e.link_sta.op_mode_nss = 0;
  e.pub.rx_nss = (u8) capa;
  e.pub.bandwidth = (enum ieee80211_sta_rx_bandwidth) usable;

  for (step = 0; step < n; step++) {
    u8       opmode = (u8) hegel_draw_int (tc, 0, 255);
    bool     wrapper = hegel_draw_bool (tc);
    unsigned old_rx_nss = e.pub.rx_nss;
    unsigned old_bw = e.pub.bandwidth;
    unsigned old_op_bw = e.link_sta.op_mode_bw;
    unsigned old_op_nss = e.link_sta.op_mode_nss;
    bool     nss_changed, bw_changed;
    u32      changed = 0;
    char     note[96];

    snprintf (note, sizeof (note), "step %d: opmode 0x%02x via %s (capa_nss %d, usable bw %d)",
              step, opmode, wrapper ? "wrapper" : "__handle", capa, usable);
    hegel_note (tc, note);

    vht_log_reset ();
    if (wrapper)
      ieee80211_vht_handle_opmode (&e.sdata, &e.link_sta, opmode, NL80211_BAND_5GHZ);
    else
      changed = __ieee80211_vht_handle_opmode (&e.sdata, &e.link_sta, opmode,
                                               NL80211_BAND_5GHZ);

    if (opmode & 0x80) {
      /* Rx NSS Type 1: "ignore - no support for BF yet" (vht.c:348) */
      HEGEL_ASSERT_EQ (changed, 0u, "beamforming-type notification reported a change");
      HEGEL_ASSERT_EQ (e.pub.rx_nss, old_rx_nss, "beamforming-type notification changed rx_nss");
      HEGEL_ASSERT_EQ (e.pub.bandwidth, old_bw, "beamforming-type notification changed bandwidth");
      HEGEL_ASSERT_EQ (e.link_sta.op_mode_bw, old_op_bw);
      HEGEL_ASSERT_EQ (e.link_sta.op_mode_nss, old_op_nss);
      HEGEL_ASSERT_EQ (vht_log.opmode_notify, 0);
      HEGEL_ASSERT_EQ (vht_log.rc_update, 0);
      HEGEL_ASSERT_EQ (vht_log.min_chandef, 0);
      continue;
    }

    /* the model */
    {
      unsigned nss = ((opmode >> 4) & 7u) + 1u;

      if (nss <= (unsigned) capa)
        m_rx_nss = nss;
    }
    m_op_bw = opmode_bw[opmode & 7];
    m_bw = m_op_bw < (unsigned) usable ? m_op_bw : (unsigned) usable;

    HEGEL_ASSERT_EQ (e.pub.rx_nss, m_rx_nss, "rx_nss after opmode 0x%02x (capa_nss %d)",
                     opmode, capa);
    HEGEL_ASSERT_LE (e.pub.rx_nss, e.link_sta.capa_nss, "rx_nss above the capability");
    HEGEL_ASSERT_EQ (e.link_sta.op_mode_bw, m_op_bw, "op_mode_bw after opmode 0x%02x", opmode);
    HEGEL_ASSERT_EQ (e.pub.bandwidth, m_bw,
                     "bandwidth after opmode 0x%02x (usable %d): computed before "
                     "op_mode_bw was updated?", opmode, usable);

    /* asked once, for TX to this station, on the link's operating chandef */
    HEGEL_ASSERT_EQ (vht_log.cur_bw_calls, 1, "ieee80211_sta_current_bw calls");
    HEGEL_ASSERT (vht_log.cur_bw_link_sta == &e.link_sta
                  && vht_log.cur_bw_chandef == &e.conf.chanreq.oper
                  && vht_log.cur_bw_direction == IEEE80211_STA_BW_TX_TO_STA,
                  "ieee80211_sta_current_bw asked about the wrong station, chandef or direction");

    nss_changed = e.pub.rx_nss != old_rx_nss;
    bw_changed = e.pub.bandwidth != old_bw;

    if (!wrapper) {
      HEGEL_ASSERT_EQ (!!(changed & IEEE80211_RC_NSS_CHANGED), nss_changed,
                       "RC_NSS_CHANGED vs rx_nss %u -> %u", old_rx_nss, (unsigned) e.pub.rx_nss);
      HEGEL_ASSERT_EQ (!!(changed & IEEE80211_RC_BW_CHANGED), bw_changed,
                       "RC_BW_CHANGED vs bandwidth %u -> %u", old_bw, (unsigned) e.pub.bandwidth);
      HEGEL_ASSERT_EQ (changed & ~(u32) (IEEE80211_RC_NSS_CHANGED | IEEE80211_RC_BW_CHANGED), 0u,
                       "unexpected bits in the return value 0x%x", changed);
      HEGEL_ASSERT_EQ (vht_log.rc_update, 0, "__handle_opmode must leave rate control to its caller");
    } else if (nss_changed || bw_changed) {
      u32 want = (nss_changed ? IEEE80211_RC_NSS_CHANGED : 0)
                 | (bw_changed ? IEEE80211_RC_BW_CHANGED : 0);

      HEGEL_ASSERT_EQ (vht_log.rc_update, 1, "rate control not updated after a change");
      HEGEL_ASSERT_EQ (vht_log.rc_changed, want, "bits given to rate control");
      HEGEL_ASSERT (vht_log.rc_sband == &e.band5 && vht_log.rc_link_sta == &e.link_sta,
                    "rate control updated for the wrong band or station");
      HEGEL_ASSERT_EQ (vht_log.min_chandef, 1, "min chandef not recomputed after a change");
      HEGEL_ASSERT_EQ (vht_log.min_chandef_link_id, 0);
    } else {
      HEGEL_ASSERT_EQ (vht_log.rc_update, 0, "rate control updated although nothing changed");
      HEGEL_ASSERT_EQ (vht_log.min_chandef, 0, "min chandef recomputed although nothing changed");
    }

    /* cfg80211 hears about it once, iff something changed */
    HEGEL_ASSERT_EQ (vht_log.opmode_notify, (nss_changed || bw_changed) ? 1 : 0,
                     "cfg80211_sta_opmode_change_notify calls");
    if (vht_log.opmode_notify) {
      u32 flags = vht_log.opmode_info.changed;

      HEGEL_ASSERT_EQ (!!(flags & STA_OPMODE_N_SS_CHANGED), nss_changed);
      HEGEL_ASSERT_EQ (!!(flags & STA_OPMODE_MAX_BW_CHANGED), bw_changed);
      HEGEL_ASSERT_EQ (flags & STA_OPMODE_SMPS_MODE_CHANGED, 0u);
      if (nss_changed)
        HEGEL_ASSERT_EQ (vht_log.opmode_info.rx_nss, e.pub.rx_nss);
      if (bw_changed)
        HEGEL_ASSERT_EQ (vht_log.opmode_info.bw,
                         ieee80211_sta_rx_bw_to_chan_width (e.pub.bandwidth));
      HEGEL_ASSERT (vht_log.opmode_dev == &e.dev && vht_log.opmode_mac == e.link_sta.addr,
                    "cfg80211 notified for the wrong device or address");
    }
  }
}

int
main (void)
{
  hegel_run_test_n (prop_opmode_model, 2000);
  return 0;
}
