/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (differential, against RFC 1951 section 3.2.6): the "fixed"
** compression mode's tables are DEFLATE's fixed Huffman code, entry =
** (code length << 15) | code, with the codes built here independently by
** the RFC's canonical-code algorithm from the fixed code lengths; and every
** device the driver binds gets an AECS table carrying exactly those tables
** and a fixed-Huffman block header (BFINAL=1, BTYPE=01: 3 bits = 0x3) with
** a zero crc / xor checksum. */
#include "iaa_harness.h"

static unsigned rfc_len (int sym)
{
  if (sym < 144) return 8;
  if (sym < 256) return 9;
  if (sym < 280) return 7;
  return 8;
}

/* RFC 1951 3.2.2: canonical codes from lengths */
static void rfc_codes (const unsigned *len, int n, unsigned *code)
{
  unsigned bl_count[16] = { 0 }, next_code[16] = { 0 }, c = 0;
  int i, bits;
  for (i = 0; i < n; i++)
    bl_count[len[i]]++;
  bl_count[0] = 0;
  for (bits = 1; bits < 16; bits++) {
    c = (c + bl_count[bits - 1]) << 1;
    next_code[bits] = c;
  }
  for (i = 0; i < n; i++)
    code[i] = len[i] ? next_code[len[i]]++ : 0;
}

static void test_tables (hegel_testcase *tc)
{
  unsigned ll_len[288], ll_code[288], d_len[30], d_code[30];
  int i, nwq[2], maxw[2] = { 2, 2 }, ndev, d;
  struct iaa_device *dev;

  for (i = 0; i < 288; i++)
    ll_len[i] = rfc_len (i);
  rfc_codes (ll_len, 288, ll_code);
  for (i = 0; i < 30; i++)
    d_len[i] = 5;
  rfc_codes (d_len, 30, d_code);

  HEGEL_ASSERT (sizeof fixed_ll_sym / sizeof fixed_ll_sym[0] == 286, "ll table size");
  for (i = 0; i < 286; i++)
    HEGEL_ASSERT (fixed_ll_sym[i] == ((ll_len[i] << 15) | ll_code[i]),
                  "ll symbol %d: table 0x%x, RFC 1951 0x%x", i, fixed_ll_sym[i],
                  (ll_len[i] << 15) | ll_code[i]);
  for (i = 0; i < 30; i++)
    HEGEL_ASSERT (fixed_d_sym[i] == ((d_len[i] << 15) | d_code[i]),
                  "distance symbol %d: table 0x%x, RFC 1951 0x%x", i, fixed_d_sym[i],
                  (d_len[i] << 15) | d_code[i]);

  /* every bound device gets the tables in its AECS record */
  h_tc = tc;
  h_draw_topology (tc, 4, 2);
  ndev = hegel_draw_int (tc, 1, 2);
  for (d = 0; d < ndev; d++)
    nwq[d] = hegel_draw_int (tc, 1, 2);
  h_platform (ndev, nwq, maxw);
  HEGEL_ASSERT (h_module_init () == 0, "iaa_crypto_init_module failed");
  for (d = 0; d < ndev; d++)
    for (i = 0; i < nwq[d]; i++)
      HEGEL_ASSERT (h_probe (d, i) == 0, "probe of %d.%d failed", d, i);

  list_for_each_entry (dev, &iaa_devices, list) {
    struct iaa_device_compression_mode *m = dev->compression_modes[IAA_MODE_FIXED];
    struct aecs_comp_table_record *t;
    HEGEL_ASSERT (m != NULL, "bound device %d has no fixed mode", dev->idxd->id);
    HEGEL_ASSERT (m->name && !strcmp (m->name, "fixed"), "device mode name '%s'",
                  m->name ? m->name : "(null)");
    t = m->aecs_comp_table;
    HEGEL_ASSERT (t != NULL, "no AECS table");
    HEGEL_ASSERT (m->aecs_comp_table_dma_addr == (dma_addr_t) (uintptr_t) t, "dma handle");
    HEGEL_ASSERT (memcmp (t->ll_sym, fixed_ll_sym, sizeof fixed_ll_sym) == 0, "ll_sym copy");
    HEGEL_ASSERT (memcmp (t->d_sym, fixed_d_sym, sizeof fixed_d_sym) == 0, "d_sym copy");
    HEGEL_ASSERT (t->num_output_accum_bits == FIXED_HDR_SIZE, "header bits %u",
                  t->num_output_accum_bits);
    HEGEL_ASSERT (t->output_accum[0] == (FIXED_HDR | 1), "header byte 0x%x",
                  t->output_accum[0]);
    for (i = 1; i < (int) sizeof t->output_accum; i++)
      HEGEL_ASSERT (t->output_accum[i] == 0, "stray accumulator byte %d", i);
    HEGEL_ASSERT (t->crc == 0 && t->xor_checksum == 0, "crc/xor not reset");
  }
}

int main (void)
{
  h_run (test_tables, 100);
  return 0;
}
