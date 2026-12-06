/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl92ee_read_eeprom_info() end to end over an arbitrary logical efuse map
** (rtl_get_hwinfo is a stub that copies efuse_map[0], see extra_hw.h).
**
** Robustness: any map, any REG_9346CR boot bits — no out-of-bounds access
** (ASan), no WARN.
** Contract, when the chip says "autoload OK" (9346CR bit 5) from efuse
** (bit 4 clear) and the map starts with the 0x8129 id:
**   channel_plan = the PROM's channel plan byte (0xB8);
**   eeprom_oemid = byte 0xC5, blank (0xFF) -> 0;
**   crystalcap   = byte 0xB9, blank -> 0x20;
**   bt coexist   = (byte 0xC1 >> 5) == 1; board_type = byte 0xC1 >> 5
**                  (blank -> 0), plus BIT(2) with bt coexist; the HAL copy
**                  equals the efuse one;
**   oem id       = Lenovo iff DID 0x818B, SVID 0x10EC, SMID 0x001B and
**                  customer id 0, else default.
** Otherwise (bad id, or autoload not OK) the PROM fields stay untouched.
** Always: the chip is 2T2R and both rx paths are enabled. */
#include "extra_hw.h"

static void test_eeprom(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = hw_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_efuse *e = rtl_efuse(rtlpriv);
  struct rtl_hal *hal = rtl_hal(rtlpriv);
  u8 *map = e->efuse_map[EFUSE_INIT_MAP];
  bool autoload = HEGEL_DRAW_BOOL();
  bool from_eeprom = hegel_draw_int(tc, 0, 7) == 0;
  bool good_id = hegel_draw_int(tc, 0, 7) != 0;
  bool lenovo = HEGEL_DRAW_BOOL();
  u8 opt, xtal, oem;
  bool ok;

  hegel_draw_bytes(tc, HWSET_MAX_SIZE, HWSET_MAX_SIZE, map, HWSET_MAX_SIZE);
  if (good_id) {
    map[0] = RTL8192E_EEPROM_ID & 0xff;
    map[1] = RTL8192E_EEPROM_ID >> 8;
  }
  if (lenovo) {
    put_unaligned_le16(0x818B, &map[EEPROM_DID]);
    put_unaligned_le16(0x10EC, &map[EEPROM_SVID]);
    put_unaligned_le16(0x001B, &map[EEPROM_SMID]);
    if (HEGEL_DRAW_BOOL())
      map[EEPROM_CUSTOMER_ID] = 0;
  }
  e->channel_plan = 0x77;
  e->crystalcap = 0x77;
  rh_mac[REG_9346CR] = (u8)((autoload ? BIT(5) : 0) | (from_eeprom ? BIT(4) : 0));
  {
    char msg[96];
    snprintf(msg, sizeof msg, "autoload=%d eeprom=%d id=%02x%02x opt=0x%02x tx11=0x%02x",
             autoload, from_eeprom, map[1], map[0], map[EEPROM_RF_BOARD_OPTION_92E],
             map[EEPROM_TX_PWR_INX + 1]);
    hegel_note(tc, msg);
  }

  rtl92ee_read_eeprom_info(hw);

  HEGEL_ASSERT(rtlpriv->phy.rf_type == RF_2T2R, "rf_type %u", rtlpriv->phy.rf_type);
  HEGEL_ASSERT(rtlpriv->phy.rfpath_rx_enable[0] && rtlpriv->phy.rfpath_rx_enable[1],
               "rx paths not both enabled");

  ok = autoload && !from_eeprom && map[0] == (RTL8192E_EEPROM_ID & 0xff) &&
       map[1] == (RTL8192E_EEPROM_ID >> 8);
  if (!ok) {
    HEGEL_ASSERT(e->channel_plan == 0x77 && e->crystalcap == 0x77,
                 "PROM fields changed without a valid PROM: plan 0x%x xtal 0x%x",
                 e->channel_plan, e->crystalcap);
    rh_free(hw);
    return;
  }

  opt = map[EEPROM_RF_BOARD_OPTION_92E];
  xtal = map[EEPROM_XTAL_92E];
  oem = map[EEPROM_CUSTOMER_ID];
  HEGEL_ASSERT(e->channel_plan == map[EEPROM_CHANNELPLAN], "channel plan 0x%x, PROM 0x%x",
               e->channel_plan, map[EEPROM_CHANNELPLAN]);
  HEGEL_ASSERT(e->eeprom_oemid == (oem == 0xFF ? 0 : oem), "oemid 0x%x, PROM 0x%x",
               e->eeprom_oemid, oem);
  HEGEL_ASSERT(e->crystalcap == (xtal == 0xFF ? 0x20 : xtal), "crystalcap 0x%x, PROM 0x%x",
               e->crystalcap, xtal);
  {
    u8 bt = ((opt & 0xe0) >> 5) == 1;
    u8 want = opt == 0xFF ? 0 : (u8)((opt & 0xE0) >> 5);

    if (bt)
      want |= BIT(2);
    HEGEL_ASSERT(rtlpriv->btcoexist.btc_info.btcoexist == bt, "btcoexist %u from option 0x%x",
                 rtlpriv->btcoexist.btc_info.btcoexist, opt);
    HEGEL_ASSERT(e->board_type == want, "board_type 0x%x from option 0x%x, expected 0x%x",
                 e->board_type, opt, want);
    HEGEL_ASSERT(hal->board_type == e->board_type, "hal board_type 0x%x != efuse 0x%x",
                 hal->board_type, e->board_type);
  }
  {
    bool is_lenovo = e->eeprom_did == 0x818B && e->eeprom_svid == 0x10EC &&
                     e->eeprom_smid == 0x001B && e->eeprom_oemid == 0;
    HEGEL_ASSERT(hal->oem_id == (is_lenovo ? RT_CID_819X_LENOVO : RT_CID_DEFAULT),
                 "oem_id %u (did %04x svid %04x smid %04x cid %u)", hal->oem_id,
                 e->eeprom_did, e->eeprom_svid, e->eeprom_smid, e->eeprom_oemid);
  }
  rh_free(hw);
}

int main(void)
{
  hegel_run_test_n(test_eeprom, 1000);
  return 0;
}
