/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* trx_tu.h — the translation unit for tests of rtl8192ee/trx.c.
**
** Compiles, straight from the kernel checkout: rtlwifi/stats.c (the real
** rx power / EVM / signal-scale helpers trx.c calls) and rtl8192ee/trx.c;
** then the fake adapter (rtl_harness.h) and stubs for the three rtlwifi
** base.c functions trx.c calls (base.c itself is not compiled):
**   rtl_get_tcb_desc     leaves the tcb as the test filled it (tests choose
**                        the rate / RTS / bandwidth the core would pick);
**   rtl_set_tx_report    no-op (no tx-report feature in these tests);
**   rtlwifi_rate_mapping desc rate -> mac80211 index, as base.c does for
**                        the legacy and HT rates this chip reports. */
#ifndef TRX_TU_H
#define TRX_TU_H

#include "kshim.h"
#include "stats.c"
#include "rtl8192ee/trx.c"
#include "rtl_harness.h"

void rtl_get_tcb_desc(struct ieee80211_hw *hw, struct ieee80211_tx_info *info,
                      struct ieee80211_sta *sta, struct sk_buff *skb,
                      struct rtl_tcb_desc *tcb_desc)
{
  (void)hw; (void)info; (void)sta; (void)skb; (void)tcb_desc;
}

void rtl_set_tx_report(struct rtl_tcb_desc *ptcb_desc, u8 *pdesc, struct ieee80211_hw *hw,
                       struct rtlwifi_tx_info *info)
{
  (void)ptcb_desc; (void)pdesc; (void)hw; (void)info;
}

int rtlwifi_rate_mapping(struct ieee80211_hw *hw, bool isht, bool isvht, u8 desc_rate)
{
  (void)hw; (void)isvht;
  if (isht && desc_rate >= DESC_RATEMCS0 && desc_rate <= DESC_RATEMCS15)
    return desc_rate - DESC_RATEMCS0;
  if (desc_rate <= DESC_RATE54M)
    return desc_rate;           /* 1M..54M are indices 0..11 */
  return 0;
}

/* The rtl_pci behind an adapter, with a PCI device so &pdev->dev is valid. */
static struct pci_dev trx_pdev;
static struct rtl_pci *trx_pci(struct ieee80211_hw *hw)
{
  struct rtl_pci *pci = rtl_pcidev(rtl_pcipriv(hw));
  pci->pdev = &trx_pdev;
  return pci;
}

#endif /* TRX_TU_H */
