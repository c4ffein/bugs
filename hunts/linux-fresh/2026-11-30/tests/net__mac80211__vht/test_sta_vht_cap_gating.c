/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/mac80211/vht.c  ieee80211_vht_cap_ie_to_sta_vht_cap(),
**            the conditions under which a station gets VHT at all
** Property:  a station is VHT only if it is HT, sent a VHT element, we
**            support VHT ourselves and, when a band is given, at least one
**            of its channels is enabled and allows 80 MHz.  Otherwise the
**            station's VHT capabilities are cleared completely, whatever was
**            there before (a station can be updated more than once), and
**            neither the A-MSDU limit nor the aggregates are touched.  When
**            all conditions hold and both sides support stream 1, the
**            station is VHT.
** Contract:  vht.c:141 "Allow VHT if at least one channel on the sband
**            supports 80 MHz"; vht.c:128-134; include/net/mac80211.h:2629;
**            include/net/cfg80211.h:77,88 (IEEE80211_CHAN_DISABLED,
**            _NO_80MHZ); callers cfg.c:2689 (re-run on every station
**            update that carries VHT caps), mlme.c:6154, ibss.c:1013,
**            mesh_plink.c:458
** Inputs:    each condition drawn independently; band absent, or 0..6
**            channels with flags drawn per channel (other flag bits any),
**            in a heap block of exactly n_channels entries; the station's
**            previous vht_cap filled with 0xA5 bytes
** Would catch: stale capabilities surviving a downgrade (memset after the
**            early returns); || / && slips in the conditions; the channel
**            loop reading one entry too many (ASan) or stopping one short;
**            DISABLED or NO_80MHZ tested alone
** Artifact risk: struct ieee80211_supported_band / ieee80211_channel are
**            reduced shims (only channels, n_channels, flags), so the loop
**            sees the same fields but not the kernel's element size */

#include "hegel_c.h"
#include "common.h"

static void
prop_sta_cap_gating (hegel_testcase *tc)
{
  static const struct ieee80211_sta_vht_cap zero_cap;
  struct vht_env                   e;
  struct ieee80211_sta_vht_cap     own;
  struct ieee80211_vht_cap *       ie = NULL;
  struct ieee80211_supported_band *sband = NULL;
  struct ieee80211_channel *       chans = NULL;
  struct ieee80211_sta_vht_cap     got;
  bool ht = hegel_draw_int (tc, 0, 3) != 0;
  bool have_ie = hegel_draw_int (tc, 0, 3) != 0;
  bool own_vht = hegel_draw_int (tc, 0, 3) != 0;
  bool band_ok = true;
  bool expect_vht;

  vht_env_init (&e, gen_iftype (tc));
  e.pub.ht_cap.ht_supported = ht;
  memset (&e.pub.vht_cap, 0xA5, sizeof (e.pub.vht_cap));
  e.pub.agg.max_amsdu_len = 1;

  if (hegel_draw_bool (tc)) {
    int n = hegel_draw_int (tc, 0, 6);
    int i;

    /* exactly n entries (malloc (0) is fine: it is never read) */
    chans = malloc ((size_t) n * sizeof (*chans));
    if (n > 0 && !chans)
      hegel_health_fail ("malloc failed");
    band_ok = false;
    for (i = 0; i < n; i++) {
      bool disabled = hegel_draw_bool (tc);
      bool no_80 = hegel_draw_bool (tc);
      u32  other = gen_u32 (tc)
                   & ~(u32) (IEEE80211_CHAN_DISABLED | IEEE80211_CHAN_NO_80MHZ);

      chans[i].flags = other | (disabled ? IEEE80211_CHAN_DISABLED : 0)
                       | (no_80 ? IEEE80211_CHAN_NO_80MHZ : 0);
      if (!disabled && !no_80)
        band_ok = true;
    }
    sband = &e.band5;
    sband->channels = chans;
    sband->n_channels = n;
  }

  gen_own_cap (tc, &own, true);
  own.vht_supported = own_vht;
  if (have_ie)
    ie = gen_peer_ie (tc, true);

  ieee80211_vht_cap_ie_to_sta_vht_cap (&e.sdata, sband, &own, ie, NULL, &e.link_sta);

  expect_vht = ht && have_ie && own_vht && band_ok;
  memcpy (&got, &e.pub.vht_cap, sizeof (got));

  if (!expect_vht) {
    HEGEL_ASSERT_BYTES_EQ (&got, &zero_cap, sizeof (got),
                           "stale VHT caps: ht %d, element %d, own VHT %d, band usable %d",
                           (int) ht, (int) have_ie, (int) own_vht, (int) band_ok);
    HEGEL_ASSERT_EQ (e.pub.agg.max_amsdu_len, 1, "A-MSDU limit changed for a non-VHT station");
    HEGEL_ASSERT_EQ (vht_log.recalc_aggregates, 0, "aggregates recomputed for a non-VHT station");
  } else {
    HEGEL_ASSERT (got.vht_supported,
                  "VHT refused: ht, element, own VHT, usable band and stream 1 on both sides");
    HEGEL_ASSERT_EQ (vht_log.recalc_aggregates, 1, "ieee80211_sta_recalc_aggregates calls");
  }

  free (ie);
  free (chans);
}

int
main (void)
{
  hegel_run_test_n (prop_sta_cap_gating, 3000);
  return 0;
}
