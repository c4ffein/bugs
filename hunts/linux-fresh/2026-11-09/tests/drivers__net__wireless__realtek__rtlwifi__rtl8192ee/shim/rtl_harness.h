/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl_harness.h — a fake rtl8192ee adapter for userspace tests.
**
** Include AFTER the rtlwifi code (the .c under test, which brings wifi.h and
** pci.h).  rh_new() builds an ieee80211_hw whose rtl_priv has:
**   - io.read8/16/32 and write8/16/32 over a 64 KiB fake MAC register file
**     (rh_mac[]), with a log of every write (rh_wlog / rh_nwlog);
**   - cfg->ops->get/set_bbreg over a 64 KiB fake baseband space (rh_bb[],
**     32-bit words addressed by byte address), get/set_rfreg over 4 RF
**     paths x 256 20-bit registers (rh_rf[][]);
**   - cfg->mod_params (dma64 off by default);
**   - the rtl_pci_priv behind rtl_priv->priv (rtl_pcipriv / rtl_pcidev);
**   - hw->conf.chandef.chan pointing at a 2.4 GHz channel 1.
** Everything is calloc'd, so every field starts at zero.  rh_free() frees it.
** Tests may set rh_bb / rh_rf / rh_mac contents before calling the driver. */
#ifndef RTL_HARNESS_H
#define RTL_HARNESS_H

#define RH_MAC_SIZE  0x10000u
#define RH_BB_SIZE   0x10000u
#define RH_WLOG_MAX  4096

static u8  rh_mac[RH_MAC_SIZE + 8];
static u32 rh_bb[RH_BB_SIZE / 4];
static u32 rh_rf[4][256];

struct rh_write { u32 addr; u32 val; u8 width; };
static struct rh_write rh_wlog[RH_WLOG_MAX];
static int rh_nwlog;

static void rh_log(u32 addr, u32 val, u8 width)
{
  if (rh_nwlog < RH_WLOG_MAX) {
    rh_wlog[rh_nwlog].addr = addr;
    rh_wlog[rh_nwlog].val = val;
    rh_wlog[rh_nwlog].width = width;
  }
  rh_nwlog++;
}

static void rh_w8(struct rtl_priv *p, u32 a, u8 v)
{ (void)p; rh_log(a, v, 1); rh_mac[a % RH_MAC_SIZE] = v; }
static void rh_w16(struct rtl_priv *p, u32 a, u16 v)
{ (void)p; rh_log(a, v, 2); memcpy(&rh_mac[a % RH_MAC_SIZE], &v, 2); }
static void rh_w32(struct rtl_priv *p, u32 a, u32 v)
{ (void)p; rh_log(a, v, 4); memcpy(&rh_mac[a % RH_MAC_SIZE], &v, 4); }
static void rh_wchunk(struct rtl_priv *p, u32 a, u32 len, u8 *d)
{
  u32 i;
  (void)p;
  for (i = 0; i < len; i++) rh_mac[(a + i) % RH_MAC_SIZE] = d[i];
}
static u8 rh_r8(struct rtl_priv *p, u32 a)
{ (void)p; return rh_mac[a % RH_MAC_SIZE]; }
static u16 rh_r16(struct rtl_priv *p, u32 a)
{ u16 v; (void)p; memcpy(&v, &rh_mac[a % RH_MAC_SIZE], 2); return v; }
static u32 rh_r32(struct rtl_priv *p, u32 a)
{ u32 v; (void)p; memcpy(&v, &rh_mac[a % RH_MAC_SIZE], 4); return v; }

static u32 rh_mask_get(u32 reg, u32 mask)
{
  if (!mask) return 0;
  return (reg & mask) >> __builtin_ctz(mask);
}
static u32 rh_mask_set(u32 reg, u32 mask, u32 data)
{
  if (mask == 0xffffffffu) return data;
  if (!mask) return reg;
  return (reg & ~mask) | ((data << __builtin_ctz(mask)) & mask);
}
static u32 rh_get_bbreg(struct ieee80211_hw *hw, u32 addr, u32 mask)
{ (void)hw; return rh_mask_get(rh_bb[(addr % RH_BB_SIZE) / 4], mask); }
static void rh_set_bbreg(struct ieee80211_hw *hw, u32 addr, u32 mask, u32 data)
{
  u32 *r = &rh_bb[(addr % RH_BB_SIZE) / 4];
  (void)hw;
  *r = rh_mask_set(*r, mask, data);
}
static u32 rh_get_rfreg(struct ieee80211_hw *hw, enum radio_path path, u32 addr, u32 mask)
{ (void)hw; return rh_mask_get(rh_rf[path & 3][addr & 0xff], mask & 0xfffff); }
static void rh_set_rfreg(struct ieee80211_hw *hw, enum radio_path path, u32 addr, u32 mask,
                         u32 data)
{
  u32 *r = &rh_rf[path & 3][addr & 0xff];
  (void)hw;
  *r = rh_mask_set(*r, mask, data) & 0xfffff;
}

struct rh_adapter {
  struct ieee80211_hw hw;
  struct ieee80211_channel chan;
  struct rtl_hal_cfg cfg;
  struct rtl_hal_ops ops;
  struct rtl_mod_params mod;
  struct rtl_priv *priv;
};

static struct ieee80211_hw *rh_new(void)
{
  struct rh_adapter *a = calloc(1, sizeof *a);
  struct rtl_priv *p = calloc(1, sizeof(struct rtl_priv) + sizeof(struct rtl_pci_priv));

  if (!a || !p) abort();
  memset(rh_mac, 0, sizeof rh_mac);
  memset(rh_bb, 0, sizeof rh_bb);
  memset(rh_rf, 0, sizeof rh_rf);
  rh_nwlog = 0;
  a->priv = p;
  a->hw.priv = p;
  a->chan.band = NL80211_BAND_2GHZ;
  a->chan.center_freq = 2412;
  a->chan.hw_value = 1;
  a->hw.conf.chandef.chan = &a->chan;
  a->ops.get_bbreg = rh_get_bbreg;
  a->ops.set_bbreg = rh_set_bbreg;
  a->ops.get_rfreg = rh_get_rfreg;
  a->ops.set_rfreg = rh_set_rfreg;
  a->cfg.ops = &a->ops;
  a->cfg.mod_params = &a->mod;
  a->cfg.write_readback = false;
  p->hw = &a->hw;
  p->cfg = &a->cfg;
  p->io.write8 = rh_w8;
  p->io.write16 = rh_w16;
  p->io.write32 = rh_w32;
  p->io.write_chunk = rh_wchunk;
  p->io.read8 = rh_r8;
  p->io.read16 = rh_r16;
  p->io.read32 = rh_r32;
  return &a->hw;
}

/* The adapter owning hw (hw is its first member). */
static struct rh_adapter *rh_adapter_of(struct ieee80211_hw *hw)
{
  return (struct rh_adapter *)hw;
}

static void rh_free(struct ieee80211_hw *hw)
{
  struct rh_adapter *a = rh_adapter_of(hw);
  free(a->priv);
  free(a);
}

#endif /* RTL_HARNESS_H */
