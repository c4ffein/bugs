/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (field independence): any two DISTINCT TX descriptor setters in
** trx.h commute - set_a(v_a) then set_b(v_b) yields the same descriptor as
** set_b(v_b) then set_a(v_a).  le32p_replace_bits only touches its own
** mask, so two setters commute exactly when their bitfields are disjoint;
** a pair that does NOT commute shares bits, i.e. two distinct named fields
** overlap in the descriptor layout - a real bug.  Getter-free, so it
** covers every TX field, not just the few with a getter. */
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
  X (set_tx_desc_tx_buffer_size)

#define REF(f)  f,
#define NAME(f) #f,
static setter_fn   fns[] = { LIST_TX(REF) };
static const char *nm[]  = { LIST_TX(NAME) };

static void test_isolation (hegel_testcase *tc)
{
  tx_buf b1, b2;
  int n = (int) (sizeof fns / sizeof *fns);
  int a = hegel_draw_int (tc, 0, n - 1);
  int c = hegel_draw_int (tc, 0, n - 1);
  u32 va, vc;
  int w;
  char note[120];

  hegel_assume (tc, a != c);
  va = (u32) hegel_draw_i64 (tc, 0, 0xFFFFFFFFLL);
  vc = (u32) hegel_draw_i64 (tc, 0, 0xFFFFFFFFLL);
  snprintf (note, sizeof note, "%s(0x%x) vs %s(0x%x)", nm[a], va, nm[c], vc);
  hegel_note (tc, note);

  tx_buf_init (&b1);
  tx_buf_init (&b2);
  fns[a] (b1.desc, va);
  fns[c] (b1.desc, vc);
  fns[c] (b2.desc, vc);
  fns[a] (b2.desc, va);

  for (w = 0; w < TX_WORDS; w++)
    HEGEL_ASSERT (le32_to_cpu (b1.desc[w]) == le32_to_cpu (b2.desc[w]),
      "%s and %s do not commute at word %d (0x%x vs 0x%x): their fields overlap",
      nm[a], nm[c], w, le32_to_cpu (b1.desc[w]), le32_to_cpu (b2.desc[w]));
  tx_buf_check_guards (tc, &b1, "a descriptor setter");
  tx_buf_check_guards (tc, &b2, "a descriptor setter");
}

int main (void)
{
  rtl_run (test_isolation, 3000);
  return 0;
}
