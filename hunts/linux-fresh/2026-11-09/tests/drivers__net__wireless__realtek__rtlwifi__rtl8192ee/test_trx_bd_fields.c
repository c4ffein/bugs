/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee buffer descriptors (trx.h): the TX buffer descriptor (segment 0
** = the TX descriptor itself, segments 1..3 = packet buffers; 16 dwords for
** BUFDESC_SEG_NUM = 1) and the RX buffer descriptor (4 dwords).
** Property (fields_check.h): every setter writes only its own field; a field
** reads back the last value written to it.
**
** TX BD: segment 0 is written through set_tx_buff_desc_* and segments 1..3
** through set_txbuffer_desc_*_with_offset(off) (the generic accessors also
** reach segment 0, where they alias set_tx_buff_desc_len_0 on purpose, so
** off = 0 is not part of the group).  64-bit DMA is on so the address-high
** setters write.
** RX BD: what rtl92ee_set_desc(HW_DESC_RX_PREPARE) writes and
** rtl92ee_rx_check_dma_ok() reads back (data length, LS, FS, total length,
** buffer address).  Also: the get_rx_buffer_desc_* getters return what the
** matching setters wrote. */
#include "kshim.h"
#include "rtl8192ee/trx.h"
#include "fields_check.h"

#define S(name) { #name, name, 0, 0, 0 }

#define SEG_SETTERS(o) \
  static void bd_len_##o(__le32 *p, u32 v)   { set_txbuffer_desc_len_with_offset(p, o, v); } \
  static void bd_amsdu_##o(__le32 *p, u32 v) { set_txbuffer_desc_amsdu_with_offset(p, o, v); } \
  static void bd_lo_##o(__le32 *p, u32 v)    { set_txbuffer_desc_add_low_with_offset(p, o, v); } \
  static void bd_hi_##o(__le32 *p, u32 v)    { set_txbuffer_desc_add_high_with_offset(p, o, v, true); }
SEG_SETTERS(1)
SEG_SETTERS(2)
SEG_SETTERS(3)

static void bd_hi_0(__le32 *p, u32 v) { set_tx_buff_desc_addr_high_0(p, v, true); }
static void rx_hi(__le32 *p, u32 v)   { set_rx_buffer_physical_high(p, v, true); }

#define SEG(o) S(bd_len_##o), S(bd_amsdu_##o), S(bd_lo_##o), S(bd_hi_##o)

static struct fc_setter txbd[] = {
  S(set_tx_buff_desc_len_0), S(set_tx_buff_desc_psb), S(set_tx_buff_desc_own),
  S(set_tx_buff_desc_addr_low_0), S(bd_hi_0),
  SEG(1), SEG(2), SEG(3),
};
#define N_TXBD ((int)ARRAY_SIZE(txbd))

static struct fc_setter rxbd[] = {
  S(set_rx_buffer_desc_data_length), S(set_rx_buffer_desc_ls), S(set_rx_buffer_desc_fs),
  S(set_rx_buffer_desc_total_length), S(set_rx_buffer_physical_low), S(rx_hi),
};
#define N_RXBD ((int)ARRAY_SIZE(rxbd))

static void test_txbd_fields(hegel_testcase *tc)
{
  fc_check(tc, txbd, N_TXBD, 16);
}

static void test_rxbd_fields(hegel_testcase *tc)
{
  fc_check(tc, rxbd, N_RXBD, 4);
}

/* Getter/setter pairs on the RX BD: what the hardware-report getters return
** is what was set, for each of LS, FS and total length set together (the
** order rtl92ee_set_desc(HW_DESC_RX_PREPARE) uses: ls, fs, total_length). */
static void test_rxbd_getters(hegel_testcase *tc)
{
  __le32 d[4] = { 0, 0, 0, 0 };
  u32 ls = (u32)hegel_draw_int(tc, 0, 1);
  u32 fs = (u32)hegel_draw_int(tc, 0, 1);
  u32 total = (u32)hegel_draw_int(tc, 0, 0x7fff);

  set_rx_buffer_desc_ls(d, ls);
  set_rx_buffer_desc_fs(d, fs);
  set_rx_buffer_desc_total_length(d, total);
  HEGEL_ASSERT((u32)get_rx_buffer_desc_total_length(d) == total,
               "total_length reads %d, set %u", get_rx_buffer_desc_total_length(d), total);
  HEGEL_ASSERT((u32)get_rx_buffer_desc_ls(d) == ls, "ls reads %d, set %u",
               get_rx_buffer_desc_ls(d), ls);
  HEGEL_ASSERT((u32)get_rx_buffer_desc_fs(d) == fs,
               "fs reads %d, set %u (total_length 0x%x set after it)",
               get_rx_buffer_desc_fs(d), fs, total);
}

int main(void)
{
  int rc = 0;

  fc_measure(txbd, N_TXBD, 16);
  fc_measure(rxbd, N_RXBD, 4);
  rc |= hegel_run_test_result_n(test_txbd_fields, 1000);
  rc |= hegel_run_test_result_n(test_rxbd_fields, 1000);
  rc |= hegel_run_test_result_n(test_rxbd_getters, 300);
  return rc;
}
