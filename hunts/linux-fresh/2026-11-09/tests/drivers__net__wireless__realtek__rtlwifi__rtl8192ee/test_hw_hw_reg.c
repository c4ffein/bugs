/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl92ee_set_hw_reg / rtl92ee_get_hw_reg and the small register helpers
** (update_interrupt_mask, set_network_type / set_check_bssid), driven by a
** drawn sequence of operations on one adapter; after each operation its
** own contract is checked against the fake register file:
**   RCR          set then get returns the value; REG_RCR holds it;
**   ETHER_ADDR / BSSID  the 6 bytes land at REG_MACID / REG_BSSID;
**   BASIC_RATE   RRSR = (v & 0x15f) | 0xd with bit 1 clear, nothing else;
**   AMPDU_FACTOR f <= 3: each of the 4 AGGLEN_LMT bytes has both nibbles
**                <= min(4 << f, 15) and <= the default's; f > 3: no write;
**   RETRY_LIMIT  REG_RETRY_LIMIT = r << 8 | r;
**   AID          REG_BCN_PSR_RPT keeps its top 2 bits, low bits = aid;
**   CORRECT_TSF  set writes mac->tsf, get reads it back (64-bit round
**                trip), BCN_CTRL bit 3 ends set again;
**   FW_PSMODE_STATUS  set then get round trip;
**   update_interrupt_mask(add, rm): mask = (old | add) & ~rm, in HIMR;
**   set_network_type(t): 0 for unspecified / ad-hoc / mesh / station / AP
**                (MSR low 2 bits = no-link / ad-hoc / infra / AP, no-link
**                unless AP or linked; MSR high bits kept; BSSID filtering
**                in RCR on iff linked and not AP / mesh), -EOPNOTSUPP and
**                MSR untouched for any other type. */
#include "extra_hw.h"

static void led_stub(struct ieee80211_hw *hw, enum led_ctl_mode ledaction)
{
  (void)hw; (void)ledaction;
}

static u16 r16(u32 a) { return rh_r16(NULL, a); }
static u32 r32(u32 a) { return rh_r32(NULL, a); }

enum { OP_RCR, OP_ETHER, OP_BSSID, OP_BRATE, OP_AMPDU, OP_RETRY, OP_AID, OP_TSF, OP_PSMODE,
       OP_IRQ, OP_NETTYPE, OP_N };

static void test_hw_reg(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = hw_new();
  struct rtl_priv *rtlpriv = rtl_priv(hw);
  struct rtl_mac *mac = rtl_mac(rtlpriv);
  struct rtl_pci *pci = rtl_pcidev(rtl_pcipriv(hw));
  int nops = hegel_draw_int(tc, 1, 12);
  int k, i;

  rh_adapter_of(hw)->ops.led_control = led_stub;
  for (k = 0; k < nops; k++) {
    int op = hegel_draw_int(tc, 0, OP_N - 1);
    char msg[48];

    snprintf(msg, sizeof msg, "op %d = %d", k, op);
    hegel_note(tc, msg);
    switch (op) {
    case OP_RCR: {
      u32 v = (u32)hegel_draw_u64(tc, 0, 0xffffffffu), got = 0;
      rtl92ee_set_hw_reg(hw, HW_VAR_RCR, (u8 *)&v);
      rtl92ee_get_hw_reg(hw, HW_VAR_RCR, (u8 *)&got);
      HEGEL_ASSERT(got == v && r32(REG_RCR) == v, "RCR 0x%x: get 0x%x reg 0x%x", v, got,
                   r32(REG_RCR));
      break; }
    case OP_ETHER:
    case OP_BSSID: {
      u8 a[ETH_ALEN];
      u32 base = op == OP_ETHER ? REG_MACID : REG_BSSID;
      hegel_draw_bytes(tc, ETH_ALEN, ETH_ALEN, a, ETH_ALEN);
      rtl92ee_set_hw_reg(hw, op == OP_ETHER ? HW_VAR_ETHER_ADDR : HW_VAR_BSSID, a);
      HEGEL_ASSERT(!memcmp(&rh_mac[base], a, ETH_ALEN), "address not at 0x%x", base);
      break; }
    case OP_BRATE: {
      u16 v = (u16)hegel_draw_int(tc, 0, 0xffff);
      u16 want = (u16)(((v & 0x15f) | 0xd) & ~BIT(1));
      rtl92ee_set_hw_reg(hw, HW_VAR_BASIC_RATE, (u8 *)&v);
      HEGEL_ASSERT(r16(REG_RRSR) == want, "basic rate 0x%x -> RRSR 0x%x, expected 0x%x", v,
                   r16(REG_RRSR), want);
      break; }
    case OP_AMPDU: {
      static const u8 dflt[4] = { 0x41, 0xa8, 0x72, 0xb9 };
      u8 f = (u8)hegel_draw_int(tc, 0, 255);
      int before = rh_nwlog;
      rtl92ee_set_hw_reg(hw, HW_VAR_AMPDU_FACTOR, &f);
      if (f > 3) {
        HEGEL_ASSERT(rh_nwlog == before, "AMPDU factor %u wrote registers", f);
        break;
      }
      for (i = 0; i < 4; i++) {
        u8 r = rh_mac[REG_AGGLEN_LMT + i];
        u8 lim = (u8)min(4 << f, 15);
        HEGEL_ASSERT((r >> 4) <= lim && (r & 15) <= lim && (r >> 4) <= (dflt[i] >> 4) &&
                     (r & 15) <= (dflt[i] & 15),
                     "AMPDU factor %u: AGGLEN_LMT+%d = 0x%02x (limit %u)", f, i, r, lim);
      }
      break; }
    case OP_RETRY: {
      u8 r = (u8)hegel_draw_int(tc, 0, 255);
      rtl92ee_set_hw_reg(hw, HW_VAR_RETRY_LIMIT, &r);
      HEGEL_ASSERT(r16(REG_RETRY_LIMIT) == (u16)(r << 8 | r), "retry %u -> 0x%x", r,
                   r16(REG_RETRY_LIMIT));
      break; }
    case OP_AID: {
      u16 old = r16(REG_BCN_PSR_RPT);
      mac->assoc_id = (u16)hegel_draw_int(tc, 0, 2007);
      rtl92ee_set_hw_reg(hw, HW_VAR_AID, NULL);
      HEGEL_ASSERT(r16(REG_BCN_PSR_RPT) == (u16)((old & 0xC000) | mac->assoc_id),
                   "aid %u: BCN_PSR_RPT 0x%x (was 0x%x)", mac->assoc_id, r16(REG_BCN_PSR_RPT),
                   old);
      break; }
    case OP_TSF: {
      u8 ibss = (u8)HEGEL_DRAW_BOOL();
      u64 got = 0;
      mac->tsf = hegel_draw_u64(tc, 0, UINT64_MAX);
      rtl92ee_set_hw_reg(hw, HW_VAR_CORRECT_TSF, &ibss);
      rtl92ee_get_hw_reg(hw, HW_VAR_CORRECT_TSF, (u8 *)&got);
      HEGEL_ASSERT(got == mac->tsf, "TSF 0x%llx read back 0x%llx",
                   (unsigned long long)mac->tsf, (unsigned long long)got);
      HEGEL_ASSERT(rh_mac[REG_BCN_CTRL] & BIT(3), "BCN_CTRL bit 3 left clear");
      break; }
    case OP_PSMODE: {
      bool v = HEGEL_DRAW_BOOL(), got = !v;
      rtl92ee_set_hw_reg(hw, HW_VAR_FW_PSMODE_STATUS, (u8 *)&v);
      rtl92ee_get_hw_reg(hw, HW_VAR_FW_PSMODE_STATUS, (u8 *)&got);
      HEGEL_ASSERT(got == v, "psmode %d read back %d", v, got);
      break; }
    case OP_IRQ: {
      u32 add = (u32)hegel_draw_u64(tc, 0, 0xffffffffu);
      u32 rm = (u32)hegel_draw_u64(tc, 0, 0xffffffffu);
      u32 want = (pci->irq_mask[0] | add) & ~rm;
      rtl92ee_update_interrupt_mask(hw, add, rm);
      HEGEL_ASSERT(pci->irq_mask[0] == want && r32(REG_HIMR) == want && pci->irq_enabled,
                   "irq mask 0x%x HIMR 0x%x, expected 0x%x", pci->irq_mask[0], r32(REG_HIMR),
                   want);
      break; }
    case OP_NETTYPE: {
      enum nl80211_iftype t = (enum nl80211_iftype)hegel_draw_int(tc, 0, NL80211_IFTYPE_NAN);
      u8 msr_before = (u8)hegel_draw_int(tc, 0, 255);
      int rc, supported, mode, linked;
      u32 rcr;

      mac->link_state = (enum rtl_link_state)hegel_draw_int(tc, 0, 3);
      rh_mac[MSR] = msr_before;
      rc = rtl92ee_set_network_type(hw, t);
      supported = t == NL80211_IFTYPE_UNSPECIFIED || t == NL80211_IFTYPE_ADHOC ||
                  t == NL80211_IFTYPE_MESH_POINT || t == NL80211_IFTYPE_STATION ||
                  t == NL80211_IFTYPE_AP;
      if (!supported) {
        HEGEL_ASSERT(rc == -EOPNOTSUPP && rh_mac[MSR] == msr_before,
                     "type %d: rc %d, MSR 0x%x (was 0x%x)", t, rc, rh_mac[MSR], msr_before);
        break;
      }
      HEGEL_ASSERT(rc == 0, "type %d: rc %d", t, rc);
      mode = t == NL80211_IFTYPE_AP ? MSR_AP : t == NL80211_IFTYPE_STATION ? MSR_INFRA :
             t == NL80211_IFTYPE_UNSPECIFIED ? MSR_NOLINK : MSR_ADHOC;
      if (mode != MSR_AP && mac->link_state < MAC80211_LINKED)
        mode = MSR_NOLINK;
      HEGEL_ASSERT(rh_mac[MSR] == ((msr_before & 0xfc) | mode),
                   "type %d link %d: MSR 0x%x, expected 0x%x", t, mac->link_state, rh_mac[MSR],
                   (msr_before & 0xfc) | mode);
      /* set_check_bssid is called (and writes RCR) only when LINKED with a
      ** non-AP/mesh type (filtering on), or when not LINKED (off); LINKED
      ** AP/mesh leaves RCR untouched, so we only check the first two. */
      if (mac->link_state == MAC80211_LINKED &&
          (t == NL80211_IFTYPE_AP || t == NL80211_IFTYPE_MESH_POINT))
        break;
      linked = mac->link_state == MAC80211_LINKED;
      rcr = r32(REG_RCR);
      HEGEL_ASSERT(!!(rcr & RCR_CBSSID_DATA) == linked && !!(rcr & RCR_CBSSID_BCN) == linked &&
                   pci->receive_config == rcr,
                   "type %d link %d: RCR 0x%x (cfg 0x%x), bssid check expected %d", t,
                   mac->link_state, rcr, pci->receive_config, linked);
      break; }
    }
  }
  rh_free(hw);
}

int main(void)
{
  hegel_run_test_n(test_hw_reg, 1000);
  return 0;
}
