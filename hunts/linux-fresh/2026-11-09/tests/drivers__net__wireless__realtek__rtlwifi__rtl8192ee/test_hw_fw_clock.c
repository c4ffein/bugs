/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* _rtl92ee_set_fw_clock_on() / _rtl92ee_set_fw_clock_off(): the firmware
** 32k-clock handshake.  Both use rtlhal->fw_clk_change_in_progress (under
** fw_ps_lock) as the "a clock change is running" flag: clock-off waits or
** reschedules while it is set, and sets it itself around its RPWM write.
**
** Property (mutual exclusion contract): while either direction performs
** its RPWM step (cfg->ops get/set_hw_reg(HW_VAR_SET_RPWM), observed by a
** hook), fw_clk_change_in_progress is true; when the function returns it
** is false again.  Also: clock-on, in low-power state with an ACK'd RPWM
** and the CPWM interrupt pending, leaves fw_ps_state = RF on; clock-off
** leaves fw_ps_state = the requested RPWM state.
** Generated: direction, rpwm value, the HISR contents, whether the fw is
** already in low power, need_turn_off_ckk. */
#include "extra_hw.h"

static int clk_seen;            /* RPWM steps observed */
static int clk_unguarded;       /* ... of which with the flag clear */
static struct ieee80211_hw *clk_hw;

static void clk_observe(void)
{
  clk_seen++;
  if (!rtl_hal(rtl_priv(clk_hw))->fw_clk_change_in_progress)
    clk_unguarded++;
}

static void hook_get(struct ieee80211_hw *hw, u8 variable, u8 *val)
{
  if (variable == HW_VAR_SET_RPWM)
    clk_observe();
  rtl92ee_get_hw_reg(hw, variable, val);
}

static void hook_set(struct ieee80211_hw *hw, u8 variable, u8 *val)
{
  if (variable == HW_VAR_SET_RPWM)
    clk_observe();
  rtl92ee_set_hw_reg(hw, variable, val);
}

static void test_fw_clock(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = hw_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_hal *hal = rtl_hal(rtlpriv);
  bool on = HEGEL_DRAW_BOOL();
  u8 rpwm = (u8)hegel_draw_int(tc, 0, 255);
  u32 hisr = (u32)hegel_draw_u64(tc, 0, 0xffffffffu);
  bool low = HEGEL_DRAW_BOOL();
  bool need_off = HEGEL_DRAW_BOOL();
  char msg[96];

  clk_hw = hw;
  clk_seen = clk_unguarded = 0;
  rh_adapter_of(hw)->ops.get_hw_reg = hook_get;
  rh_adapter_of(hw)->ops.set_hw_reg = hook_set;
  hal->fw_ready = true;
  rtlpriv->psc.fw_current_inpsmode = true;
  rtlpriv->psc.rfpwr_state = ERFON;
  hal->allow_sw_to_change_hwclc = true;
  hal->fw_ps_state = low ? FW_PS_STATE_RF_OFF_LOW_PWR : FW_PS_STATE_RF_ON_92E;
  hal->fw_clk_change_in_progress = false;
  memcpy(&rh_mac[REG_HISR], &hisr, 4);
  snprintf(msg, sizeof msg, "on=%d rpwm=0x%02x hisr=0x%08x low=%d", on, rpwm, hisr, low);
  hegel_note(tc, msg);

  if (on)
    _rtl92ee_set_fw_clock_on(hw, rpwm, need_off);
  else
    _rtl92ee_set_fw_clock_off(hw, rpwm);

  HEGEL_ASSERT(!hal->fw_clk_change_in_progress, "in-progress flag left set (on=%d)", on);
  HEGEL_ASSERT(clk_unguarded == 0, "%s: %d of %d RPWM steps ran with "
               "fw_clk_change_in_progress clear", on ? "clock on" : "clock off",
               clk_unguarded, clk_seen);
  if (on && low && (rpwm & FW_PS_ACK) && (hisr & IMR_CPWM))
    HEGEL_ASSERT(hal->fw_ps_state == FW_PS_STATE_RF_ON_92E, "clock on: ps state 0x%x",
                 hal->fw_ps_state);
  if (!on && !low)
    HEGEL_ASSERT(hal->fw_ps_state == FW_PS_STATE(rpwm), "clock off: ps state 0x%x, want 0x%x",
                 hal->fw_ps_state, FW_PS_STATE(rpwm));
  rh_free(hw);
}

int main(void)
{
  hegel_run_test_n(test_fw_clock, 500);
  return 0;
}
