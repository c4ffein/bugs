/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (round-trip): for every TX/RX descriptor field that has both a
** setter and a getter in trx.h, get(set(desc, v)) == v masked to the
** field's width, on an otherwise-zeroed descriptor.  A mismatch means the
** setter and getter disagree on the field's mask/position (a class of real
** rtlwifi descriptor bugs), or a value wider than the field is silently
** kept.  The whole descriptor is also checked to stay within bounds. */
#include <stdlib.h>
#include "rtl_trx_harness.h"

/* field: setter, getter, bit width (so the expected value is v & ((1<<w)-1)) */
#define TX_PAIRS(X) \
  X (own,              set_tx_desc_own,              get_tx_desc_own,              1) \
  X (tx_buffer_size,   set_tx_desc_tx_buffer_size,   get_tx_desc_tx_buffer_size,   16) \
  X (tx_buffer_addr,   set_tx_desc_tx_buffer_address,get_tx_desc_tx_buffer_address,32)

#define RX_PAIRS(X) \
  X (rx_pkt_len,       set_rx_desc_pkt_len,          get_rx_desc_pkt_len,          14) \
  X (rx_eor,           set_rx_desc_eor,              get_rx_desc_eor,              1) \
  X (rx_own,           set_rx_desc_own,              get_rx_desc_own,              1) \
  X (rx_buff_addr,     set_rx_desc_buff_addr,        get_rx_desc_buff_addr,        32)

static u32 draw_width_value (hegel_testcase *tc, int width)
{
  /* draw across the whole 32-bit range, but bias to boundaries so a field
  ** that is one bit too wide/narrow is found: full range, then the field
  ** edges. */
  int pick = hegel_draw_int (tc, 0, 2);
  if (pick == 0)
    return (u32) hegel_draw_i64 (tc, 0, 0xFFFFFFFFLL);
  if (pick == 1)
    return width >= 32 ? 0xFFFFFFFFu : ((1u << width) - 1u);   /* all field bits */
  return width >= 32 ? 0x80000000u : (1u << (width - 1));       /* top field bit */
}

static u32 field_mask (int width) { return width >= 32 ? 0xFFFFFFFFu : ((1u << width) - 1u); }

static void test_roundtrip (hegel_testcase *tc)
{
  tx_buf b;
  int which;

  tx_buf_init (&b);
  which = hegel_draw_int (tc, 0, 6);
  (void) field_mask;

#define DO(name, setter, getter, width) \
  case idx_##name: { \
    u32 v = draw_width_value (tc, width); \
    char nb[64]; snprintf (nb, sizeof nb, #name " <- 0x%x (w=%d)", v, width); \
    hegel_note (tc, nb); \
    setter (b.desc, v); \
    HEGEL_ASSERT ((u32) getter (b.desc) == (v & field_mask (width)), \
      #name ": set 0x%x, get 0x%x, expected 0x%x", v, (u32) getter (b.desc), \
      v & field_mask (width)); \
    break; }

  enum {
#define ENUM(name, s, g, w) idx_##name,
    TX_PAIRS (ENUM) RX_PAIRS (ENUM)
#undef ENUM
    idx_count
  };

  switch (which) {
    TX_PAIRS (DO)
    RX_PAIRS (DO)
  default: break;
  }
#undef DO

  tx_buf_check_guards (tc, &b, "a descriptor setter");
}

int main (void)
{
  rtl_run (test_roundtrip, 2000);
  return 0;
}
