/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* _rtl92ee_fill_h2c_command(): writes one H2C command into a hardware
** mailbox (HMEBOX_0..3, with an extension register HMEBOX_EXT_n for
** commands of 4..7 bytes) and rotates to the next box.
**
** We make every box immediately writable (REG_CR != 0xEA => the driver
** treats the last H2C as already read) and the RF active, then send a
** drawn sequence of commands and check, against a model of the mailbox
** protocol:
**   - the command lands in box number = the box the driver last used,
**     starting at last_hmeboxnum and advancing (boxnum + 1) mod 4 after
**     each command;
**   - for cmd_len 1..3: box_reg byte 0 = element id, bytes 1..cmd_len =
**     the command bytes, the rest 0; the extension register untouched;
**   - for cmd_len 4..7: box_ext_reg bytes 0..cmd_len-4 = command bytes
**     3..cmd_len-1, rest 0; box_reg byte 0 = element id, bytes 1..3 =
**     command bytes 0..2;
**   - exactly 4 bytes of each written register come from the model (no
**     neighbouring register byte is disturbed). */
#include "extra_fw.h"

static void test_h2c_mailbox(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = fw_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_hal *hal = rtl_hal(rtlpriv);
  int ncmds = hegel_draw_int(tc, 1, 10);
  int start = hegel_draw_int(tc, 0, 3);
  int k;

  rtlpriv->psc.dot11_psmode = EACTIVE;
  rtlpriv->psc.inactive_pwrstate = ERFON;
  hal->last_hmeboxnum = (u8)start;
  rh_mac[REG_CR] = 0x00;        /* != 0xEA: box counts as read */

  for (k = 0; k < ncmds; k++) {
    u8 id = (u8)hegel_draw_int(tc, 0, 255);
    u32 len = (u32)hegel_draw_int(tc, 1, 7);
    u8 cmd[8] = { 0 };
    int boxnum = hal->last_hmeboxnum;
    u32 box = fw_box_reg(boxnum), ext = fw_ext_reg(boxnum);
    u8 want_box[4] = { 0 }, want_ext[4] = { 0 };
    u32 j;
    char msg[64];

    hegel_draw_bytes(tc, (int)len, (int)len, cmd, (int)len);
    snprintf(msg, sizeof msg, "cmd %d: box %d id 0x%02x len %u", k, boxnum, id, len);
    hegel_note(tc, msg);
    /* Mark every box register as "untouched" with a sentinel. */
    memset(&rh_mac[REG_HMEBOX_0], 0xA5, 4 * 4);
    memset(&rh_mac[REG_HMEBOX_EXT_0], 0xA5, 4 * 4);

    _rtl92ee_fill_h2c_command(hw, id, len, cmd);

    want_box[0] = id;
    if (len <= 3) {
      for (j = 0; j < len; j++)
        want_box[1 + j] = cmd[j];
    } else {
      for (j = 0; j < 3; j++)
        want_box[1 + j] = cmd[j];
      for (j = 0; j < len - 3; j++)
        want_ext[j] = cmd[3 + j];
    }
    for (j = 0; j < 4; j++) {
      HEGEL_ASSERT(rh_mac[box + j] == want_box[j], "cmd %d box %d byte %u = 0x%02x, want 0x%02x",
                   k, boxnum, j, rh_mac[box + j], want_box[j]);
      if (len <= 3)
        HEGEL_ASSERT(rh_mac[ext + j] == 0xA5, "cmd %d: ext register written for a %u-byte cmd",
                     k, len);
      else
        HEGEL_ASSERT(rh_mac[ext + j] == want_ext[j], "cmd %d ext byte %u = 0x%02x, want 0x%02x",
                     k, j, rh_mac[ext + j], want_ext[j]);
    }
    HEGEL_ASSERT(hal->last_hmeboxnum == (boxnum + 1) % 4, "cmd %d: last box %u, expected %d", k,
                 hal->last_hmeboxnum, (boxnum + 1) % 4);
    HEGEL_ASSERT(!hal->h2c_setinprogress, "cmd %d: h2c_setinprogress left set", k);
  }
  rh_free(hw);
}

int main(void)
{
  hegel_run_test_n(test_h2c_mailbox, 1000);
  return 0;
}
