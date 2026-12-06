/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee TX descriptor (trx.h): every set_tx_desc_* setter writes only
** its own field.  rtl92ee_tx_fill_desc() writes ~35 fields into one 64-byte
** descriptor in sequence; if two setters share bits, the later one silently
** corrupts the earlier field the hardware then reads (rate, length, queue...).
**
** Property: after any sequence of setter calls, each field reads back the
** last value written to it, and bits no setter owns are untouched.
** Footprints are measured from the setters themselves (fields_check.h). */
#include "kshim.h"
#include "rtl8192ee/trx.h"
#include "fields_check.h"

#define S(name) { #name, name, 0, 0, 0 }

static struct fc_setter txdesc[] = {
  S(set_tx_desc_pkt_size),        S(set_tx_desc_offset),
  S(set_tx_desc_bmc),             S(set_tx_desc_htc),
  S(set_tx_desc_last_seg),        S(set_tx_desc_first_seg),
  S(set_tx_desc_linip),           S(set_tx_desc_own),
  S(set_tx_desc_macid),           S(set_tx_desc_queue_sel),
  S(set_tx_desc_rate_id),         S(set_tx_desc_sec_type),
  S(set_tx_desc_pkt_offset),      S(set_tx_desc_agg_enable),
  S(set_tx_desc_rdg_enable),      S(set_tx_desc_more_frag),
  S(set_tx_desc_ampdu_density),   S(set_tx_desc_use_rate),
  S(set_tx_desc_disable_fb),      S(set_tx_desc_cts2self),
  S(set_tx_desc_rts_enable),      S(set_tx_desc_hw_rts_enable),
  S(set_tx_desc_nav_use_hdr),     S(set_tx_desc_max_agg_num),
  S(set_tx_desc_tx_rate),         S(set_tx_desc_data_rate_fb_limit),
  S(set_tx_desc_rts_rate_fb_limit), S(set_tx_desc_rts_rate),
  S(set_tx_desc_tx_sub_carrier),  S(set_tx_desc_data_bw),
  S(set_tx_desc_rts_short),       S(set_tx_desc_rts_sc),
  S(set_tx_desc_tx_buffer_size),  S(set_tx_desc_seq),
  S(set_tx_desc_tx_buffer_address), S(set_tx_desc_next_desc_address),
};
#define N_TXDESC ((int)ARRAY_SIZE(txdesc))

static void test_txdesc_fields(hegel_testcase *tc)
{
  fc_check(tc, txdesc, N_TXDESC, TX_DESC_SIZE / 4);
}

/* The exact sequence rtl92ee_tx_fill_desc() uses for an HT frame on a 40 MHz
** link: tx_rate first, then data_bw = 1 and the sub-carrier.  The rate the
** hardware reads back must be the rate the driver chose. */
static void test_fill_order_rate_survives(hegel_testcase *tc)
{
  __le32 d[TX_DESC_SIZE / 4];
  /* DESC_RATE1M (0x00) .. DESC_RATEMCS15 (0x1b): the rates the 8192EE sends */
  u32 rate = (u32)hegel_draw_int(tc, 0x00, 0x1b);
  u32 bw = (u32)hegel_draw_int(tc, 0, 1);
  u32 sc = bw ? 3 : (u32)hegel_draw_int(tc, 0, 2);
  u32 got;

  memset(d, 0, sizeof d);
  set_tx_desc_tx_rate(d, rate);
  set_tx_desc_data_bw(d, bw);
  set_tx_desc_tx_sub_carrier(d, sc);
  got = le32_get_bits(d[4], GENMASK(6, 0));
  HEGEL_ASSERT(got == rate, "tx_rate 0x%x became 0x%x after data_bw=%u sub_carrier=%u",
               rate, got, bw, sc);
}

int main(void)
{
  int rc = 0;

  fc_measure(txdesc, N_TXDESC, TX_DESC_SIZE / 4);
  rc |= hegel_run_test_result_n(test_txdesc_fields, 1000);
  rc |= hegel_run_test_result_n(test_fill_order_rate_survives, 300);
  return rc;
}
