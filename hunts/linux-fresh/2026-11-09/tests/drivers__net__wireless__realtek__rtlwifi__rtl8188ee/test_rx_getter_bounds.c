/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (robustness): every RX descriptor getter in trx.h, applied to an
** arbitrary RX descriptor, reads only within RX_DESC_SIZE bytes.  The
** descriptor is a tight heap allocation of exactly RX_DESC_SIZE, so ASan's
** redzone turns any read past word 7 (buff_addr64, the deepest documented
** access) into a failure - the net under the whole getter family on hostile
** input (a frame the hardware wrote).  Each getter must also just return,
** never crash, on fully random bytes. */
#include <stdlib.h>
#include "rtl_trx_harness.h"

typedef u32 (*getter_fn) (__le32 *);

/* every get_rx_desc_* / get_rx_status_desc_* returns int or u32; cast to a
** common u32-returning type for the table */
#define G(f) ((getter_fn) (f)),
#define N(f) #f,
#define LIST_RX_GET(X) \
  X (get_rx_desc_pkt_len) X (get_rx_desc_crc32) X (get_rx_desc_icv) \
  X (get_rx_desc_drv_info_size) X (get_rx_desc_security) X (get_rx_desc_qos) \
  X (get_rx_desc_shift) X (get_rx_desc_physt) X (get_rx_desc_swdec) X (get_rx_desc_ls) \
  X (get_rx_desc_fs) X (get_rx_desc_eor) X (get_rx_desc_own) X (get_rx_desc_macid) \
  X (get_rx_desc_paggr) X (get_rx_desc_faggr) X (get_rx_desc_a1_fit) X (get_rx_desc_a2_fit) \
  X (get_rx_desc_pam) X (get_rx_desc_pwr) X (get_rx_desc_md) X (get_rx_desc_mf) \
  X (get_rx_desc_type) X (get_rx_desc_mc) X (get_rx_desc_bc) X (get_rx_desc_seq) \
  X (get_rx_desc_frag) X (get_rx_desc_rxmcs) X (get_rx_desc_rxht) X (get_rx_status_desc_rx_gf) \
  X (get_rx_desc_splcp) X (get_rx_desc_bw) X (get_rx_desc_htc) X (get_rx_status_desc_eosp) \
  X (get_rx_status_desc_bssid_fit) X (get_rx_status_desc_rpt_sel) \
  X (get_rx_status_desc_pattern_match) X (get_rx_status_desc_unicast_match) \
  X (get_rx_status_desc_magic_match) X (get_rx_desc_iv1) X (get_rx_desc_tsfl) \
  X (get_rx_desc_buff_addr) X (get_rx_desc_buff_addr64)

static getter_fn   getters[] = { LIST_RX_GET(G) };
static const char *names[]   = { LIST_RX_GET(N) };

static void test_rx_getters (hegel_testcase *tc)
{
  int n = (int) (sizeof getters / sizeof *getters);
  int i, k;
  /* exactly RX_DESC_SIZE bytes, max-aligned, so ASan guards both ends */
  __le32 *d = (__le32 *) hegel_alloc (tc, RX_DESC_SIZE);
  uint8_t bytes[RX_DESC_SIZE];

  hegel_draw_bytes (tc, RX_DESC_SIZE, RX_DESC_SIZE, bytes, RX_DESC_SIZE);
  memcpy (d, bytes, RX_DESC_SIZE);

  for (i = 0; i < n; i++) {
    volatile u32 v = getters[i] (d);   /* ASan fires here on an over-read */
    (void) v;
  }
  /* the pkt_len getter's field is 14 bits: the value must fit */
  k = (int) get_rx_desc_pkt_len (d);
  HEGEL_ASSERT (k >= 0 && k < (1 << 14), "get_rx_desc_pkt_len returned 0x%x, wider than 14 bits",
                k);
  (void) names;
}

int main (void)
{
  rtl_run (test_rx_getters, 2000);
  return 0;
}
