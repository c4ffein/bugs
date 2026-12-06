/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl92ee_set_fw_pwrmode_cmd(hw, mode): builds the 7-byte SETPWRMODE H2C
** and sends it.  With BT coexistence off (get_btc_status() false, the
** common case), the command is a pure function of the power mode, the P2P
** flag and the configured DTIM awake interval.  We decode the mailbox
** (extra_fw.h) and check every byte against a model:
**   byte0 = (mode != ACTIVE)         (SET..MODE: mode ? 1 : 0)
**   byte1 = rlbm | (smart_ps << 4)   rlbm: MIN->0, MAX->1, DTIM/other->2;
**           smart_ps = 1 (no BT, no P2P); P2P forces rlbm=1
**   byte2 = awake interval           MIN/MAX->2, DTIM->reg_max_lps_awakeintvl,
**           ACTIVE/other->4; P2P forces 2
**   byte3 = 0
**   byte4 = power state              ACTIVE -> RF_ON|REGISTER_ACTIVE, else 0
**   byte5 = 0x40
**   byte6 = 0
** and the element id is H2C_92E_SETPWRMODE. */
#include "extra_fw.h"

static void test_pwrmode(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = fw_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_ps_ctl *ppsc = rtl_psc(rtlpriv);
  u8 mode = (u8)hegel_draw_int(tc, 0, 5);
  bool p2p = HEGEL_DRAW_BOOL();
  u8 dtim_intvl = (u8)hegel_draw_int(tc, 0, 255);
  u8 out[7], id, rlbm, awake, want1, want4;
  char msg[48];

  fw_arm_h2c(hw);
  fw_btc_on = false;
  rtlpriv->mac80211.p2p = p2p ? 1 : 0;
  ppsc->reg_max_lps_awakeintvl = dtim_intvl;
  ppsc->smart_ps = (u8)hegel_draw_int(tc, 0, 15);  /* ignored when no BT/P2P */
  snprintf(msg, sizeof msg, "mode=%u p2p=%d dtim=%u", mode, p2p, dtim_intvl);
  hegel_note(tc, msg);

  rtl92ee_set_fw_pwrmode_cmd(hw, mode);

  id = fw_decode_h2c(out);
  HEGEL_ASSERT(id == H2C_92E_SETPWRMODE, "element id 0x%x", id);

  switch (mode) {
  case FW_PS_MIN_MODE: rlbm = 0; awake = 2; break;
  case FW_PS_MAX_MODE: rlbm = 1; awake = 2; break;
  case FW_PS_DTIM_MODE: rlbm = 2; awake = dtim_intvl; break;
  default: rlbm = 2; awake = 4; break;
  }
  if (p2p) {
    rlbm = 1;
    awake = 2;
  }
  want1 = (u8)(rlbm | (1u << 4));
  want4 = mode == FW_PS_ACTIVE_MODE ? (u8)FW_PWR_STATE_ACTIVE : (u8)FW_PWR_STATE_RF_OFF;

  HEGEL_ASSERT(out[0] == (mode ? 1 : 0), "byte0 = 0x%x (mode %u)", out[0], mode);
  HEGEL_ASSERT(out[1] == want1, "byte1 = 0x%x, expected 0x%x (rlbm %u)", out[1], want1, rlbm);
  HEGEL_ASSERT(out[2] == awake, "byte2 = 0x%x, expected %u", out[2], awake);
  HEGEL_ASSERT(out[3] == 0, "byte3 = 0x%x", out[3]);
  HEGEL_ASSERT(out[4] == want4, "byte4 = 0x%x, expected 0x%x", out[4], want4);
  HEGEL_ASSERT(out[5] == 0x40, "byte5 = 0x%x", out[5]);
  HEGEL_ASSERT(out[6] == 0, "byte6 = 0x%x", out[6]);
  rh_free(hw);
}

int main(void)
{
  hegel_run_test_n(test_pwrmode, 1000);
  return 0;
}
