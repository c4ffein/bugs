/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl92ee_dm_check_rssi_monitor() in AP / ad-hoc mode: one pass over the
** associated stations (rtlpriv->entry_list) that finds the weakest and the
** strongest station and reports RSSI to the firmware (H2C_92E_RSSI_REPORT,
** 4 bytes: [0] station index, [1] 0x20, [2] RSSI, [3] 0), then a report for
** the default port when the driver runs rate adaptation (dm.useramask).
**
** 1. test_rssi_min_max: entry_min/max_undec_sm_pwdb are the min / max of the
**    stations' RSSI (0 when no station is associated), the DIG minimum RSSI
**    follows the minimum on a linked AP, and there is exactly one report
**    per station plus one if useramask.
** 2. test_rssi_report_per_station: report k carries station k's own RSSI.
**    (The code fills byte 2 from dm->undec_sm_pwdb — the default port's
**    value — for every station.) */
#include "dm_tu.h"

#define MAX_STA 8

struct sta_set { int n; long pwdb[MAX_STA]; };

static struct ieee80211_hw *setup(hegel_testcase *tc, struct sta_set *s)
{
  struct ieee80211_hw *hw = dmt_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  int i;
  char note[64];

  rtlpriv->mac80211.opmode = hegel_draw_bool(tc) ? NL80211_IFTYPE_AP : NL80211_IFTYPE_ADHOC;
  rtlpriv->mac80211.link_state = MAC80211_LINKED;
  rtlpriv->dm.undec_sm_pwdb = hegel_draw_int(tc, 0, 100);
  rtlpriv->dm.useramask = hegel_draw_bool(tc);
  s->n = hegel_draw_int(tc, 0, MAX_STA);
  for (i = 0; i < s->n; i++) {
    struct rtl_sta_info *e = hegel_alloc(tc, sizeof *e);
    s->pwdb[i] = hegel_draw_int(tc, 0, 100);
    e->rssi_stat.undec_sm_pwdb = s->pwdb[i];
    dmt_list_add_tail(&e->list, &rtlpriv->entry_list);
    snprintf(note, sizeof note, "station %d: rssi %ld", i, s->pwdb[i]);
    hegel_note(tc, note);
  }
  return hw;
}

static void test_rssi_min_max(hegel_testcase *tc)
{
  struct sta_set s;
  struct ieee80211_hw *hw = setup(tc, &s);
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  long mn = 0xff, mx = 0;
  int i, reports = 0;

  for (i = 0; i < s.n; i++) {
    if (s.pwdb[i] < mn) mn = s.pwdb[i];
    if (s.pwdb[i] > mx) mx = s.pwdb[i];
  }
  if (mn == 0xff) mn = 0;
  rtl92ee_dm_check_rssi_monitor(hw);
  HEGEL_ASSERT(rtlpriv->dm.entry_max_undec_sm_pwdb == mx, "entry max %ld, stations' max %ld",
               rtlpriv->dm.entry_max_undec_sm_pwdb, mx);
  HEGEL_ASSERT(rtlpriv->dm.entry_min_undec_sm_pwdb == mn, "entry min %ld, stations' min %ld",
               rtlpriv->dm.entry_min_undec_sm_pwdb, mn);
  HEGEL_ASSERT(rtlpriv->dm_digtable.rssi_val_min == (u8)mn, "DIG min rssi %u, expected %ld",
               rtlpriv->dm_digtable.rssi_val_min, mn);
  for (i = 0; i < dmt_nh2c && i < DMT_H2C_MAX; i++)
    if (dmt_h2c[i].id == H2C_92E_RSSI_REPORT)
      reports++;
  HEGEL_ASSERT(reports == s.n + (rtlpriv->dm.useramask ? 1 : 0),
               "%d RSSI reports for %d stations (useramask %d)", reports, s.n,
               rtlpriv->dm.useramask);
  rh_free(hw);
}

static void test_rssi_report_per_station(hegel_testcase *tc)
{
  struct sta_set s;
  struct ieee80211_hw *hw = setup(tc, &s);
  int i;

  hegel_assume(tc, s.n >= 1);
  rtl92ee_dm_check_rssi_monitor(hw);
  for (i = 0; i < s.n && i < dmt_nh2c; i++)
    HEGEL_ASSERT(dmt_h2c[i].id == H2C_92E_RSSI_REPORT && dmt_h2c[i].buf[2] == (u8)s.pwdb[i],
                 "report %d (station %d, rssi %ld) carries rssi %u (default port has %ld)", i,
                 i, s.pwdb[i], dmt_h2c[i].buf[2], rtl_priv(hw)->dm.undec_sm_pwdb);
  rh_free(hw);
}

int main(void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n(test_rssi_min_max, 500);
  rc |= hegel_run_test_result_n(test_rssi_report_per_station, 500);
  return rc;
}
