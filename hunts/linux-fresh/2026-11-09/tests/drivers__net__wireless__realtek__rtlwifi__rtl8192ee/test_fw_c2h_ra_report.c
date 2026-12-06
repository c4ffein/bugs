/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl92ee_c2h_ra_report_handler(hw, cmd_buf, cmd_len): decodes a firmware
** C2H rate-adaptation report and feeds it to the DM.  It computes
**   rate      = cmd_buf[0] & 0x3F
**   collision = cmd_buf[3] & BIT(0)
** and calls rtl92ee_dm_dynamic_arfb_select(hw, rate, collision).
**
** Its caller (base.c rtl_c2h_content_parsing) derives cmd_len from the
** firmware's skb length (skb->len - C2H_DATA_OFFSET) and passes cmd_buf
** pointing into that skb, with NO length check for this command.  So the
** handler dereferences cmd_buf[3] whatever cmd_len is.
**
** Robustness: cmd_buf is a case-owned block of EXACTLY cmd_len bytes
** (ASan red-zones around it), drawn length 0..16.  A read of cmd_buf[3]
** when cmd_len < 4 is an out-of-bounds read of the firmware report buffer
** and fails here under ASan.  Contract (when cmd_len >= 4): the rate and
** collision state handed to the DM match the model. */
#include "extra_fw.h"

static void test_c2h_ra(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = fw_new();
  u8 cmd_len = (u8)hegel_draw_int(tc, 0, 16);
  u8 *cmd_buf = cmd_len ? hegel_alloc(tc, cmd_len) : NULL;
  char msg[32];

  if (cmd_len)
    hegel_draw_bytes(tc, cmd_len, cmd_len, cmd_buf, cmd_len);
  snprintf(msg, sizeof msg, "cmd_len=%u", cmd_len);
  hegel_note(tc, msg);

  rtl92ee_c2h_ra_report_handler(hw, cmd_buf, cmd_len);

  HEGEL_ASSERT(fw_arfb_n == 1, "arfb_select called %d times", fw_arfb_n);
  if (cmd_len >= 4) {
    HEGEL_ASSERT(fw_arfb_rate == (cmd_buf[0] & 0x3F), "rate 0x%x, expected 0x%x", fw_arfb_rate,
                 cmd_buf[0] & 0x3F);
    HEGEL_ASSERT(fw_arfb_collision == (bool)(cmd_buf[3] & BIT(0)), "collision %d, expected %d",
                 fw_arfb_collision, (bool)(cmd_buf[3] & BIT(0)));
  }
  rh_free(hw);
}

int main(void)
{
  hegel_run_test_n(test_c2h_ra, 1000);
  return 0;
}
