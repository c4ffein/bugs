/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* extra_fw.h — the translation unit for tests of rtl8192ee/fw.c.
**
** Every test_fw_*.c includes this header only.  It compiles
** rtl8192ee/fw.c straight from the kernel checkout, then the fake adapter
** (rtl_harness.h) and stubs written from the documented behaviour of the
** rtlwifi core functions fw.c calls:
**   dev_alloc_skb / skb_put_data   a heap sk_buff with a data buffer;
**   rtl_fill_dummy  (efuse.c)      pads the length to a multiple of 4,
**                                  writing the zero padding into the
**                                  buffer past the old end, as the core
**                                  does;
**   rtl_fw_page_write (efuse.c)    selects the page in the low 3 bits of
**                                  REG_MCUFWDL + 2 and writes the bytes,
**                                  one write8 each, at 0x1000 + i (PCI);
**   rtl_cmd_send_packet (core.c)   copies the packet into fw_cmd_pkt[],
**                                  frees it, returns fw_cmd_send_ok;
**   rtl92ee_dm_dynamic_arfb_select (dm.c) records its arguments;
**   cfg->ops->get_btc_status and the btcoexist ops: return the fw_btc_*
**                                  globals a test sets.
** fw_new() also installs a write8 hook that maps every byte written to the
** firmware window (0x1000..0x1FFF) to its 32 KiB image offset (page * 4096
** + offset, page = REG_MCUFWDL + 2 & 7 at the time) and counts writes per
** offset (fw_mem[] / fw_cnt[]), so a download can be compared with the
** image without the harness's 4096-entry write log. */
#ifndef EXTRA_FW_H
#define EXTRA_FW_H

#include <errno.h>
#include "kshim.h"

#ifndef noinline_for_stack
#define noinline_for_stack __attribute__((noinline))
#endif
#ifndef noinline
#define noinline __attribute__((noinline))
#endif

/* sk_buff allocation (macros: never clash with a later kshim definition) */
static inline struct sk_buff *fw_dev_alloc_skb(unsigned int len)
{
  struct sk_buff *skb = calloc(1, sizeof *skb);

  if (!skb)
    return NULL;
  skb->head = calloc(1, len ? len : 1);
  if (!skb->head) {
    free(skb);
    return NULL;
  }
  skb->data = skb->head;
  skb->truesize = len;
  return skb;
}
static inline void *fw_skb_put_data(struct sk_buff *skb, const void *data, unsigned int len)
{
  u8 *t = skb_put(skb, len);

  memcpy(t, data, len);
  return t;
}
static inline void fw_free_skb(struct sk_buff *skb)
{
  if (skb) {
    free(skb->head);
    free(skb);
  }
}
#define dev_alloc_skb(len)          fw_dev_alloc_skb(len)
#define skb_put_data(skb, d, len)   fw_skb_put_data((skb), (d), (len))

#include "rtl8192ee/fw.c"
#include "rtl_harness.h"

/* ---- efuse.c helpers ---- */
void rtl_fill_dummy(u8 *pfwbuf, u32 *pfwlen)
{
  u32 len = *pfwlen;

  while (len % 4) {
    pfwbuf[len] = 0;
    len++;
  }
  *pfwlen = len;
}

void rtl_fw_page_write(struct ieee80211_hw *hw, u32 page, u8 *buffer, u32 size)
{
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  u8 v = (u8)((rtl_read_byte(rtlpriv, REG_MCUFWDL + 2) & 0xF8) | (page & 0x07));
  u32 i;

  rtl_write_byte(rtlpriv, REG_MCUFWDL + 2, v);
  if (rtlpriv->rtlhal.interface == INTF_PCI)
    for (i = 0; i < size; i++)
      rtl_write_byte(rtlpriv, 0x1000 + i, buffer[i]);
}

/* ---- core.c: rtl_cmd_send_packet ---- */
#define FW_CMD_PKT_MAX 2048
static u8 fw_cmd_pkt[FW_CMD_PKT_MAX];
static unsigned int fw_cmd_pkt_len;
static int fw_cmd_pkt_n;
static bool fw_cmd_send_ok = true;

bool rtl_cmd_send_packet(struct ieee80211_hw *hw, struct sk_buff *skb)
{
  (void)hw;
  fw_cmd_pkt_n++;
  fw_cmd_pkt_len = skb->len;
  memcpy(fw_cmd_pkt, skb->data, min(skb->len, (unsigned int)FW_CMD_PKT_MAX));
  fw_free_skb(skb);
  return fw_cmd_send_ok;
}

/* ---- dm.c: rtl92ee_dm_dynamic_arfb_select ---- */
static int fw_arfb_n;
static u8 fw_arfb_rate;
static bool fw_arfb_collision;

void rtl92ee_dm_dynamic_arfb_select(struct ieee80211_hw *hw, u8 rate, bool collision_state)
{
  (void)hw;
  fw_arfb_n++;
  fw_arfb_rate = rate;
  fw_arfb_collision = collision_state;
}

/* ---- bt-coexist ops ---- */
static bool fw_btc_on;
static bool fw_btc_ctrl_lps, fw_btc_lps_on;
static u8 fw_btc_lps_val, fw_btc_rpwm_val;
static u8 fw_btc_rec[16];
static int fw_btc_rec_len = -1;

static bool fw_get_btc_status(void) { return fw_btc_on; }
static bool fw_btc_is_ctrl_lps(struct rtl_priv *p) { (void)p; return fw_btc_ctrl_lps; }
static bool fw_btc_is_lps_on(struct rtl_priv *p) { (void)p; return fw_btc_lps_on; }
static u8 fw_btc_get_lps(struct rtl_priv *p) { (void)p; return fw_btc_lps_val; }
static u8 fw_btc_get_rpwm(struct rtl_priv *p) { (void)p; return fw_btc_rpwm_val; }
static void fw_btc_record(struct rtl_priv *p, u8 *buf, u8 len)
{
  (void)p;
  fw_btc_rec_len = len;
  memcpy(fw_btc_rec, buf, min((int)len, 16));
}
static struct rtl_btc_ops fw_btc_ops;

/* ---- firmware window recorder ---- */
#define FW_IMG_MAX (8 * 4096)
static u8 fw_mem[FW_IMG_MAX];
static u16 fw_cnt[FW_IMG_MAX];
static int fw_stray;            /* fw-window writes with no page selected */

static void fw_w8(struct rtl_priv *p, u32 a, u8 v)
{
  if (a >= 0x1000 && a < 0x2000) {
    u32 off = (u32)(rh_mac[REG_MCUFWDL + 2] & 7) * 4096 + (a - 0x1000);
    fw_mem[off] = v;
    if (fw_cnt[off] < 0xffff)
      fw_cnt[off]++;
  }
  rh_w8(p, a, v);
}

static struct pci_dev fw_pdev;

static struct ieee80211_hw *fw_new(void)
{
  struct ieee80211_hw *hw = rh_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rh_adapter *a = rh_adapter_of(hw);

  a->ops.get_btc_status = fw_get_btc_status;
  fw_btc_ops.btc_is_bt_ctrl_lps = fw_btc_is_ctrl_lps;
  fw_btc_ops.btc_is_bt_lps_on = fw_btc_is_lps_on;
  fw_btc_ops.btc_get_lps_val = fw_btc_get_lps;
  fw_btc_ops.btc_get_rpwm_val = fw_btc_get_rpwm;
  fw_btc_ops.btc_record_pwr_mode = fw_btc_record;
  rtlpriv->btcoexist.btc_ops = &fw_btc_ops;
  fw_btc_on = fw_btc_ctrl_lps = fw_btc_lps_on = false;
  fw_btc_rec_len = -1;
  rtlpriv->io.write8 = fw_w8;
  rtl_pcipriv(hw)->dev.pdev = &fw_pdev;
  rtlpriv->rtlhal.fw_ready = true;
  rtlpriv->rtlhal.interface = INTF_PCI;
  memset(fw_mem, 0, sizeof fw_mem);
  memset(fw_cnt, 0, sizeof fw_cnt);
  fw_stray = 0;
  fw_cmd_pkt_n = 0;
  fw_cmd_pkt_len = 0;
  fw_cmd_send_ok = true;
  fw_arfb_n = 0;
  return hw;
}

/* ---- H2C mailbox decoding (REG_HMEBOX_n / REG_HMEBOX_EXT_n) ---- */
static u32 fw_box_reg(int n) { return REG_HMEBOX_0 + 4 * (u32)n; }
static u32 fw_ext_reg(int n) { return REG_HMEBOX_EXT_0 + 4 * (u32)n; }

/* Put the adapter in a state where one rtl92ee_fill_h2c_cmd lands in box 0
** immediately (RF active, fw ready, box reported read). */
static void fw_arm_h2c(struct ieee80211_hw *hw)
{
  struct rtl_priv *rtlpriv = rtl_priv(hw);

  rtlpriv->psc.dot11_psmode = EACTIVE;
  rtlpriv->psc.inactive_pwrstate = ERFON;
  rtl_hal(rtlpriv)->last_hmeboxnum = 0;
  rtl_hal(rtlpriv)->fw_ready = true;
  rh_mac[REG_CR] = 0x00;
}

/* Recover the element id and up to 7 command bytes of the single H2C that
** fw_arm_h2c()'d code just sent into box 0. */
static u8 fw_decode_h2c(u8 *out /* [7] */)
{
  u32 box = fw_box_reg(0), ext = fw_ext_reg(0);
  int j;

  for (j = 0; j < 3; j++)
    out[j] = rh_mac[box + 1 + j];
  for (j = 0; j < 4; j++)
    out[3 + j] = rh_mac[ext + j];
  return rh_mac[box];           /* element id */
}

#endif /* EXTRA_FW_H */
