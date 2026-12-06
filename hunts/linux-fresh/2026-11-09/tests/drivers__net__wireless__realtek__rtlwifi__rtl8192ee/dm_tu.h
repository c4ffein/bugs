/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* dm_tu.h — the translation unit for tests of rtl8192ee/dm.c (dynamic
** mechanisms: DIG, false-alarm counters, RSSI monitor, rate-adaptive state,
** primary-CCA, ATC / crystal-cap tracking).
**
** Compiles stats.c + trx.c (via trx_tu.h, so a test can feed received
** frames through rtl92ee_rx_query_desc into the dm state) and dm.c from the
** checkout, then stubs:
**   rtl92ee_fill_h2c_cmd  (fw.c) records every H2C command in dmt_h2c[];
**   rtl_dm_diginit        (core.c) the DIG table defaults core.c documents;
**   dmt_install_ops()     the hal ops dm.c calls through rtlpriv->cfg->ops:
**                         get_btc_status (false), get_hw_reg (not in FW
**                         power save, RF on), set_hw_reg / update_rate_tbl
**                         (no-ops). */
#ifndef DM_TU_H
#define DM_TU_H

#include "kshim.h"
#include "extra_dm.h"
#include "trx_tu.h"
#include "rtl8192ee/dm.c"

#define DMT_H2C_MAX 64
struct dmt_h2c { u8 id; u32 len; u8 buf[8]; };
static struct dmt_h2c dmt_h2c[DMT_H2C_MAX];
static int dmt_nh2c;

void rtl92ee_fill_h2c_cmd(struct ieee80211_hw *hw, u8 element_id, u32 cmd_len, u8 *cmdbuffer)
{
  (void)hw;
  if (dmt_nh2c < DMT_H2C_MAX) {
    dmt_h2c[dmt_nh2c].id = element_id;
    dmt_h2c[dmt_nh2c].len = cmd_len;
    memset(dmt_h2c[dmt_nh2c].buf, 0, sizeof dmt_h2c[dmt_nh2c].buf);
    memcpy(dmt_h2c[dmt_nh2c].buf, cmdbuffer, cmd_len < 8 ? cmd_len : 8);
  }
  dmt_nh2c++;
}

void rtl_dm_diginit(struct ieee80211_hw *hw, u32 cur_igvalue)
{
  struct dig_t *d = &rtl_priv(hw)->dm_digtable;

  d->dig_enable_flag = true;
  d->cur_igvalue = cur_igvalue;
  d->pre_igvalue = 0;
  d->rx_gain_max = DM_DIG_MAX;
  d->rx_gain_min = DM_DIG_MIN;
  d->pre_cck_cca_thres = 0xff;
  d->cur_cck_cca_thres = 0x83;
  d->forbidden_igi = DM_DIG_MIN;
  d->large_fa_hit = 0;
  d->recover_cnt = 0;
  d->dig_min_0 = 0x25;
  d->dig_min_1 = 0x25;
  d->media_connect_0 = false;
  d->media_connect_1 = false;
}

static bool dmt_btc_status(void) { return false; }
static void dmt_get_hw_reg(struct ieee80211_hw *hw, u8 variable, u8 *val)
{
  (void)hw;
  if (variable == HW_VAR_FW_PSMODE_STATUS)
    *(bool *)val = false;
  else if (variable == HW_VAR_FWLPS_RF_ON)
    *(bool *)val = true;
}
static void dmt_set_hw_reg(struct ieee80211_hw *hw, u8 variable, u8 *val)
{
  (void)hw; (void)variable; (void)val;
}
static void dmt_update_rate_tbl(struct ieee80211_hw *hw, struct ieee80211_sta *sta,
                                u8 rssi_level, bool update_bw)
{
  (void)hw; (void)sta; (void)rssi_level; (void)update_bw;
}

static struct ieee80211_hw *dmt_new(void)
{
  struct ieee80211_hw *hw = rh_new();
  struct rh_adapter *a = rh_adapter_of(hw);
  struct rtl_priv *rtlpriv = rtl_priv(hw);

  a->ops.get_btc_status = dmt_btc_status;
  a->ops.get_hw_reg = dmt_get_hw_reg;
  a->ops.set_hw_reg = dmt_set_hw_reg;
  a->ops.update_rate_tbl = dmt_update_rate_tbl;
  INIT_LIST_HEAD(&rtlpriv->entry_list);
  dmt_nh2c = 0;
  return hw;
}

#endif /* DM_TU_H */
