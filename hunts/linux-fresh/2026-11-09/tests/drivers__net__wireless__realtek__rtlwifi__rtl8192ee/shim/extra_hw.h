/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* extra_hw.h — the translation unit for tests of rtl8192ee/hw.c.
**
** Every test_hw_*.c includes this one header and nothing else from the
** driver.  It compiles, straight from the kernel checkout:
**   rtl8192ee/hw.c      the code under test (static helpers reachable);
**   rtl8192ee/pwrseq.c  the power-sequence tables hw.c refers to (data only);
** then the fake adapter (rtl_harness.h) and small stubs, written here from
** the documented behaviour of the rtlwifi core functions hw.c calls on the
** paths the tests exercise:
**   rtl92ee_fill_h2c_cmd  (fw.c)  records every H2C command (id, length,
**                                 bytes; exactly cmd_len bytes are read);
**   rtl_cam_*             (cam.c) record every CAM call; get_free_entry
**                                 returns hw_cam_free_entry;
**   rtl_get_hwinfo        (efuse.c) copies efuse_map[EFUSE_INIT_MAP] into
**                                 hwinfo and parses the id / VID / DID /
**                                 SVID / SMID / MAC / channel plan / version
**                                 / customer id from the offsets in params;
**   channel5g[] / channel5g_80m[] (core.c) generated from the 802.11 5 GHz
**                                 channelization: 7 blocks of 7 channels.
** Functions hw.c calls only on paths no test reaches (phy/dm/led/pwrseq
** parsing, download_fw, ...) are left to the Makefile's lazy-binding net. */
#ifndef EXTRA_HW_H
#define EXTRA_HW_H

#include <errno.h>
#include "kshim.h"

#ifndef noinline_for_stack
#define noinline_for_stack __attribute__((noinline))
#endif
#ifndef noinline
#define noinline __attribute__((noinline))
#endif

#include "rtl8192ee/hw.c"
#include "rtl8192ee/pwrseq.c"
#include "rtl_harness.h"

/* ---- channel plan (core.c's arrays, generated) ---- */
u8 channel5g[CHANNEL_MAX_NUMBER_5G];
u8 channel5g_80m[CHANNEL_MAX_NUMBER_5G_80M];

static void hw_channels_init(void)
{
  static const u8 block_start[7] = { 36, 52, 100, 116, 132, 149, 165 };
  int b, k;

  for (b = 0; b < 7; b++) {
    for (k = 0; k < 7; k++)
      channel5g[b * 7 + k] = (u8)(block_start[b] + 2 * k);
    channel5g_80m[b] = (u8)(block_start[b] + 6);
  }
}

/* ---- H2C command log (stub of fw.c's rtl92ee_fill_h2c_cmd) ---- */
#define HW_H2C_MAX 64
struct hw_h2c { u8 id; u32 len; u8 buf[8]; };
static struct hw_h2c hw_h2c_log[HW_H2C_MAX];
static int hw_h2c_n;

void rtl92ee_fill_h2c_cmd(struct ieee80211_hw *hw, u8 element_id, u32 cmd_len, u8 *cmdbuffer)
{
  struct hw_h2c *h;
  u32 i;

  (void)hw;
  if (hw_h2c_n >= HW_H2C_MAX) {
    hw_h2c_n++;
    return;
  }
  h = &hw_h2c_log[hw_h2c_n++];
  memset(h, 0, sizeof *h);
  h->id = element_id;
  h->len = cmd_len;
  for (i = 0; i < cmd_len && i < 8; i++)
    h->buf[i] = cmdbuffer[i];
}

/* ---- CAM call log (stubs of cam.c) ---- */
enum hw_cam_op { CAM_OP_ADD, CAM_OP_DELETE_ONE, CAM_OP_MARK_INVALID, CAM_OP_EMPTY,
                 CAM_OP_GET_FREE, CAM_OP_DEL };
#define HW_CAM_MAX 64
struct hw_cam_call {
  enum hw_cam_op op;
  u8 mac[ETH_ALEN];
  int has_mac;
  u32 key_id;
  u32 entry;
  u32 enc;
  u32 default_key;
  const u8 *key;
};
static struct hw_cam_call hw_cam_log[HW_CAM_MAX];
static int hw_cam_n;
static u8 hw_cam_free_entry;

static struct hw_cam_call *hw_cam_rec(enum hw_cam_op op, const u8 *mac)
{
  static struct hw_cam_call sink;
  struct hw_cam_call *c = hw_cam_n < HW_CAM_MAX ? &hw_cam_log[hw_cam_n] : &sink;

  hw_cam_n++;
  memset(c, 0, sizeof *c);
  c->op = op;
  if (mac) {
    memcpy(c->mac, mac, ETH_ALEN);
    c->has_mac = 1;
  }
  return c;
}

u8 rtl_cam_add_one_entry(struct ieee80211_hw *hw, const u8 *mac_addr, u32 ul_key_id,
                         u32 ul_entry_idx, u32 ul_enc_alg, u32 ul_default_key, u8 *key_content)
{
  struct hw_cam_call *c = hw_cam_rec(CAM_OP_ADD, mac_addr);

  (void)hw;
  c->key_id = ul_key_id;
  c->entry = ul_entry_idx;
  c->enc = ul_enc_alg;
  c->default_key = ul_default_key;
  c->key = key_content;
  return 1;
}

int rtl_cam_delete_one_entry(struct ieee80211_hw *hw, u8 *mac_addr, u32 ul_key_id)
{
  struct hw_cam_call *c = hw_cam_rec(CAM_OP_DELETE_ONE, mac_addr);

  (void)hw;
  c->key_id = ul_key_id;
  return 0;
}

void rtl_cam_mark_invalid(struct ieee80211_hw *hw, u8 uc_index)
{
  (void)hw;
  hw_cam_rec(CAM_OP_MARK_INVALID, NULL)->entry = uc_index;
}

void rtl_cam_empty_entry(struct ieee80211_hw *hw, u8 uc_index)
{
  (void)hw;
  hw_cam_rec(CAM_OP_EMPTY, NULL)->entry = uc_index;
}

u8 rtl_cam_get_free_entry(struct ieee80211_hw *hw, u8 *sta_addr)
{
  (void)hw;
  hw_cam_rec(CAM_OP_GET_FREE, sta_addr);
  return hw_cam_free_entry;
}

void rtl_cam_del_entry(struct ieee80211_hw *hw, u8 *sta_addr)
{
  (void)hw;
  hw_cam_rec(CAM_OP_DEL, sta_addr);
}

/* ---- rtl_get_hwinfo (stub of efuse.c, from its documented contract) ----
** params: [0] expected EEPROM id, [1..4] offsets of VID/DID/SVID/SMID,
** [5] MAC offset, [6] channel plan, [7] version, [8] customer id,
** [9] the channel plan to use.  Returns 1 (and sets autoload_failflag)
** when the map does not start with the id. */
int rtl_get_hwinfo(struct ieee80211_hw *hw, struct rtl_priv *rtlpriv, int max_size,
                   u8 *hwinfo, const int *params)
{
  struct rtl_efuse *e = rtl_efuse(rtl_priv(hw));
  u16 id;

  (void)rtlpriv;
  if (e->epromtype != EEPROM_BOOT_EFUSE)
    return 1;
  memcpy(hwinfo, &e->efuse_map[EFUSE_INIT_MAP][0], max_size);
  id = (u16)(hwinfo[0] | (hwinfo[1] << 8));
  e->autoload_failflag = (id != params[0]);
  if (e->autoload_failflag)
    return 1;
  e->eeprom_vid = get_unaligned_le16(&hwinfo[params[1]]);
  e->eeprom_did = get_unaligned_le16(&hwinfo[params[2]]);
  e->eeprom_svid = get_unaligned_le16(&hwinfo[params[3]]);
  e->eeprom_smid = get_unaligned_le16(&hwinfo[params[4]]);
  memcpy(e->dev_addr, &hwinfo[params[5]], 6);
  e->eeprom_channelplan = hwinfo[params[6]];
  e->eeprom_version = (u8)get_unaligned_le16(&hwinfo[params[7]]);
  e->txpwr_fromeprom = true;
  e->eeprom_oemid = hwinfo[params[8]];
  e->channel_plan = params[9];
  return 0;
}

/* ---- adapter helpers ---- */
static struct pci_dev hw_pdev;

/* A fresh adapter whose cfg->ops get/set_hw_reg are the driver's own (the
** driver re-enters itself through them), with a valid PCI device. */
static struct ieee80211_hw *hw_new(void)
{
  struct ieee80211_hw *hw = rh_new();
  struct rh_adapter *a = rh_adapter_of(hw);

  a->ops.get_hw_reg = rtl92ee_get_hw_reg;
  a->ops.set_hw_reg = rtl92ee_set_hw_reg;
  rtl_pcidev(rtl_pcipriv(hw))->pdev = &hw_pdev;
  rtl_pcipriv(hw)->dev.pdev = &hw_pdev;
  hw_h2c_n = 0;
  hw_cam_n = 0;
  hw_cam_free_entry = 0;
  hw_channels_init();
  return hw;
}

#endif /* EXTRA_HW_H */
