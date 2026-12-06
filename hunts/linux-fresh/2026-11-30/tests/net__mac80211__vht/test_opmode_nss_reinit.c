/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/mac80211/vht.c  __ieee80211_vht_handle_opmode(), the Rx NSS
**            part (vht.c:352-371), in the state its caller cfg.c:2730-2752
**            puts the station in
** Property:  after an Operating Mode Notification announcing k spatial
**            streams (k within the station's capability) has been handled,
**            the station's rx_nss is k.  This must also hold when the
**            station's capabilities were re-applied in between and the peer
**            announces the same k again: the NSS limit of an operating mode
**            notification may not be lost
** Contract:  include/net/mac80211.h:2641 "@rx_nss: in HT/VHT, the maximum
**            number of spatial streams the station can receive at the
**            moment, changed by operating mode notifications and
**            capabilities"; sta_info.h:483 "@op_mode_nss: NSS limit as set
**            by operating mode notification, or 0"; rate control transmits
**            with up to rx_nss streams
** Inputs:    capa_nss 2..8, k in 1..capa_nss-1, any Channel Width bits.
**            Sequence: (1) new station, as ieee80211_sta_init_nss_bw_capa
**            leaves it: op_mode_nss 0, rx_nss = capa_nss; (2) notification
**            with NSS k, through the kernel code; (3) the capabilities are
**            applied again, as sta_link_apply_parameters does on every
**            NL80211_CMD_SET_STATION that carries a change (cfg.c:2582-2591,
**            :2730): ieee80211_sta_init_nss_bw_capa sets rx_nss = capa_nss
**            (sta_info.c:3637-3638) and leaves op_mode_nss at k; (4) the
**            same notification again (cfg.c:2752 in the same call when the
**            command carries NL80211_ATTR_OPMODE_NOTIF, or the peer's next
**            action frame, iface.c:1743)
** Would catch: vht.c:356 compares the announced NSS with op_mode_nss, not
**            with the rx_nss in force, so a repeated announcement is
**            skipped even though rx_nss was reset to the full capability:
**            we then transmit with more streams than the peer receives
** Artifact risk: step (3) is NOT kernel code run by this test: sta_info.c
**            cannot be built here, so the test performs the two assignments
**            of sta_info.c:3637-3638 itself (capa_nss unchanged, rx_nss =
**            capa_nss).  If ieee80211_sta_init_nss_bw_capa is changed to
**            honour op_mode_nss, or cannot run on a station that already
**            has one, this test's step (3) is wrong and its red is an
**            artifact.  Expected red from reading. */

#include "hegel_c.h"
#include "common.h"

static void
prop_opmode_nss_reinit (hegel_testcase *tc)
{
  struct vht_env e;
  int capa = hegel_draw_int (tc, 2, 8);
  int k = hegel_draw_int (tc, 1, capa - 1);
  u8  opmode = (u8) (((k - 1) << IEEE80211_OPMODE_NOTIF_RX_NSS_SHIFT)
                     | hegel_draw_int (tc, 0, 7));
  bool via_wrapper = hegel_draw_bool (tc);

  vht_env_init (&e, hegel_draw_bool (tc) ? NL80211_IFTYPE_AP : NL80211_IFTYPE_STATION);

  /* (1) a new station with capa streams */
  e.link_sta.capa_nss = (u8) capa;
  e.link_sta.op_mode_nss = 0;
  e.pub.rx_nss = (u8) capa;
  e.pub.bandwidth = IEEE80211_STA_RX_BW_MAX;

  /* (2) the peer announces k streams */
  __ieee80211_vht_handle_opmode (&e.sdata, &e.link_sta, opmode, NL80211_BAND_5GHZ);
  HEGEL_ASSERT_EQ (e.pub.rx_nss, k, "first notification (capa_nss %d)", capa);

  /* (3) capabilities applied again: sta_info.c:3637-3638 */
  e.link_sta.capa_nss = (u8) capa;
  e.pub.rx_nss = e.link_sta.capa_nss;

  /* (4) the peer announces the same k streams again */
  if (via_wrapper)
    ieee80211_vht_handle_opmode (&e.sdata, &e.link_sta, opmode, NL80211_BAND_5GHZ);
  else
    __ieee80211_vht_handle_opmode (&e.sdata, &e.link_sta, opmode, NL80211_BAND_5GHZ);

  HEGEL_ASSERT_EQ (e.pub.rx_nss, k,
                   "peer announced %d streams (opmode 0x%02x) after its capabilities "
                   "(%d streams) were re-applied; op_mode_nss is %d",
                   k, opmode, capa, (int) e.link_sta.op_mode_nss);
}

int
main (void)
{
  hegel_run_test_n (prop_opmode_nss_reinit, 500);
  return 0;
}
