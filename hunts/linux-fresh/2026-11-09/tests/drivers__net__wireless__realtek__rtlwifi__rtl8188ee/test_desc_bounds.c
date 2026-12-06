/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (robustness / boundary): every TX and RX descriptor setter in
** trx.h, called with an arbitrary 32-bit value on a zeroed descriptor,
** writes only within the descriptor (TX_DESC_SIZE / RX_DESC_SIZE bytes) and
** leaves the guard words intact (ASan catches any stray write too).  A
** setter whose word offset is wrong writes out of bounds - a real memory
** bug - so this is the cheap net under the whole accessor family. */
#include <stdlib.h>
#include "rtl_trx_harness.h"

typedef void (*setter_fn) (__le32 *, u32);

#define LIST_TX(X) \
  X (set_tx_desc_pkt_size) X (set_tx_desc_offset) X (set_tx_desc_bmc) X (set_tx_desc_htc) \
  X (set_tx_desc_last_seg) X (set_tx_desc_first_seg) X (set_tx_desc_linip) X (set_tx_desc_own) \
  X (set_tx_desc_macid) X (set_tx_desc_queue_sel) X (set_tx_desc_rate_id) \
  X (set_tx_desc_nav_use_hdr) X (set_tx_desc_sec_type) X (set_tx_desc_pkt_offset) \
  X (set_tx_desc_agg_enable) X (set_tx_desc_rdg_enable) X (set_tx_desc_more_frag) \
  X (set_tx_desc_ampdu_density) X (set_tx_desc_antsel_a) X (set_tx_desc_antsel_b) \
  X (set_tx_desc_seq) X (set_tx_desc_hwseq_en) X (set_tx_desc_rts_rate) X (set_tx_desc_qos) \
  X (set_tx_desc_use_rate) X (set_tx_desc_disable_fb) X (set_tx_desc_cts2self) \
  X (set_tx_desc_rts_enable) X (set_tx_desc_hw_rts_enable) X (set_tx_desc_tx_sub_carrier) \
  X (set_tx_desc_tx_stbc) X (set_tx_desc_data_bw) X (set_tx_desc_rts_short) \
  X (set_tx_desc_rts_bw) X (set_tx_desc_rts_sc) X (set_tx_desc_rts_stbc) X (set_tx_desc_tx_rate) \
  X (set_tx_desc_data_shortgi) X (set_tx_desc_data_rate_fb_limit) \
  X (set_tx_desc_rts_rate_fb_limit) X (set_tx_desc_max_agg_num) X (set_tx_desc_antsel_c) \
  X (set_tx_desc_tx_buffer_size) X (set_tx_desc_tx_buffer_address) \
  X (set_tx_desc_next_desc_address)

#define LIST_RX(X) \
  X (set_rx_desc_pkt_len) X (set_rx_desc_eor) X (set_rx_desc_own) X (set_rx_desc_buff_addr) \
  X (set_rx_desc_buff_addr64)

#define REF(f)  f,
#define NAME(f) #f,
static setter_fn   tx_fns[] = { LIST_TX(REF) };
static const char *tx_nm[]  = { LIST_TX(NAME) };
static setter_fn   rx_fns[] = { LIST_RX(REF) };
static const char *rx_nm[]  = { LIST_RX(NAME) };

static void test_bounds (hegel_testcase *tc)
{
  tx_buf b;
  int is_tx = hegel_draw_int (tc, 0, 1);
  u32 v = (u32) hegel_draw_i64 (tc, 0, 0xFFFFFFFFLL);
  int ntx = (int) (sizeof tx_fns / sizeof *tx_fns);
  int nrx = (int) (sizeof rx_fns / sizeof *rx_fns);
  int top, limit;
  char note[80];

  tx_buf_init (&b);
  if (is_tx) {
    int i = hegel_draw_int (tc, 0, ntx - 1);
    snprintf (note, sizeof note, "%s(0x%x)", tx_nm[i], v);
    hegel_note (tc, note);
    tx_fns[i] (b.desc, v);
    limit = TX_WORDS;
  } else {
    int i = hegel_draw_int (tc, 0, nrx - 1);
    snprintf (note, sizeof note, "%s(0x%x)", rx_nm[i], v);
    hegel_note (tc, note);
    rx_fns[i] (b.desc, v);
    limit = RX_WORDS;
  }
  tx_buf_check_guards (tc, &b, "a descriptor setter");
  top = tx_buf_top_word (&b);
  HEGEL_ASSERT (top < limit, "setter touched word %d, past the %d-word %s descriptor",
                top, limit, is_tx ? "TX" : "RX");
}

int main (void)
{
  rtl_run (test_bounds, 2000);
  return 0;
}
