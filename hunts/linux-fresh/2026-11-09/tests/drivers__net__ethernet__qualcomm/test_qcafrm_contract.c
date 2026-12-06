/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Contracts of drivers/net/ethernet/qualcomm/qca_7k_common.c:
**
**   qcafrm_create_header (buf, len): writes AA AA AA AA, len little-endian,
**     00 00, returns QCAFRM_HEADER_LEN; NULL buf returns 0;
**   qcafrm_create_footer (buf): writes 55 55, returns QCAFRM_FOOTER_LEN;
**     NULL returns 0;
**   qcafrm_fsm_decode, after a header announcing any 16-bit length L and
**     buf_len B (B <= QCAFRM_MAX_LEN + 64): the 8th header byte returns
**     QCAFRM_INVLEN iff L < QCAFRM_MIN_LEN or L > B (decoder back to its
**     initial state), else GATHER, and then L payload bytes + footer give L;
**   resynchronisation: from the initial state, after any garbage prefix
**     that ends with the decoder back in its initial state, a well-formed
**     frame decodes. */

#include "qca_harness.h"

static void test_header_footer (hegel_testcase * tc)
{
  u16 len = (u16) hegel_draw_int (tc, 0, 0xFFFF);
  u8 * hb = malloc (QCAFRM_HEADER_LEN);
  u8 * fb = malloc (QCAFRM_FOOTER_LEN);
  HEGEL_ASSERT (hb && fb, "malloc");
  HEGEL_ASSERT (qcafrm_create_header (NULL, len) == 0, "header on NULL did not return 0");
  HEGEL_ASSERT (qcafrm_create_footer (NULL) == 0, "footer on NULL did not return 0");
  HEGEL_ASSERT (qcafrm_create_header (hb, len) == QCAFRM_HEADER_LEN, "header length");
  const u8 want[QCAFRM_HEADER_LEN] = { 0xAA, 0xAA, 0xAA, 0xAA, (u8) len, (u8) (len >> 8), 0, 0 };
  HEGEL_ASSERT (memcmp (hb, want, QCAFRM_HEADER_LEN) == 0, "header bytes for len 0x%04x", len);
  HEGEL_ASSERT (qcafrm_create_footer (fb) == QCAFRM_FOOTER_LEN, "footer length");
  HEGEL_ASSERT (fb[0] == 0x55 && fb[1] == 0x55, "footer bytes");
  free (hb);
  free (fb);
}

static void test_length_gate (hegel_testcase * tc)
{
  bool spi = hegel_draw_bool (tc);
  u16 buf_len = (u16) hegel_draw_int (tc, 0, QCAFRM_MAX_LEN + 64);
  u16 len;
  switch (hegel_draw_int (tc, 0, 4)) {
  case 0:  len = QCAFRM_MIN_LEN - 1; break;
  case 1:  len = QCAFRM_MIN_LEN; break;
  case 2:  len = buf_len; break;
  case 3:  len = (u16) (buf_len + 1); break;
  default: len = (u16) hegel_draw_int (tc, 0, 0xFFFF); break;
  }
  u8 * buf = malloc (buf_len ? buf_len : 1);
  u8 * stream = malloc (16);
  HEGEL_ASSERT (buf && stream, "malloc");
  struct qcafrm_handle h;
  memset (&h, 0, sizeof h);
  if (spi) qcafrm_fsm_init_spi (&h);
  else     qcafrm_fsm_init_uart (&h);
  size_t n = 0;
  if (spi) { stream[n++] = 0; stream[n++] = 0; stream[n++] = 0x12; stream[n++] = 0x34; }
  n += qcafrm_create_header (stream + n, len);
  char msg[96];
  snprintf (msg, sizeof msg, "%s, header len %u, buf_len %u", spi ? "spi" : "uart", len, buf_len);
  hegel_note (tc, msg);
  s32 r = QCAFRM_GATHER;
  for (size_t i = 0; i < n; i++) {
    r = qcafrm_fsm_decode (&h, buf, buf_len, stream[i]);
    if (i + 1 < n)
      HEGEL_ASSERT (r == QCAFRM_GATHER, "header byte %zu returned %d", i, r);
  }
  bool bad = len < QCAFRM_MIN_LEN || len > buf_len;
  if (bad) {
    HEGEL_ASSERT (r == QCAFRM_INVLEN, "length %u with buf_len %u: %d, not INVLEN", len, buf_len, r);
    HEGEL_ASSERT (h.state == h.init, "INVLEN did not reset the decoder");
  } else {
    HEGEL_ASSERT (r == QCAFRM_GATHER, "valid length %u returned %d", len, r);
    for (u16 i = 0; i < len; i++)
      HEGEL_ASSERT (qcafrm_fsm_decode (&h, buf, buf_len, (u8) i) == QCAFRM_GATHER,
                    "payload byte %u not GATHER", i);
    HEGEL_ASSERT (qcafrm_fsm_decode (&h, buf, buf_len, 0x55) == QCAFRM_GATHER, "first 0x55");
    r = qcafrm_fsm_decode (&h, buf, buf_len, 0x55);
    HEGEL_ASSERT (r == len, "frame of %u bytes returned %d", len, r);
    for (u16 i = 0; i < len; i++)
      HEGEL_ASSERT (buf[i] == (u8) i, "payload byte %u wrong", i);
  }
  free (buf);
  free (stream);
}

static void test_resync (hegel_testcase * tc)
{
  bool spi = hegel_draw_bool (tc);
  u16 buf_len = QCAFRM_MAX_LEN;
  u8 * buf = malloc (buf_len);
  u8 garbage[96];
  u8 * stream = malloc ((size_t) buf_len + 16);
  u8 * payload = malloc (buf_len);
  HEGEL_ASSERT (buf && stream && payload, "malloc");
  struct qcafrm_handle h;
  memset (&h, 0, sizeof h);
  if (spi) qcafrm_fsm_init_spi (&h);
  else     qcafrm_fsm_init_uart (&h);
  int ng = hegel_draw_bytes (tc, 0, (int) sizeof garbage, garbage, (int) sizeof garbage);
  for (int i = 0; i < ng; i++)
    (void) qcafrm_fsm_decode (&h, buf, buf_len, garbage[i]);
  hegel_assume (tc, h.state == h.init);
  u16 len = (u16) hegel_draw_int (tc, QCAFRM_MIN_LEN, buf_len);
  hegel_draw_bytes (tc, len, len, payload, len);
  size_t n = h_encode (stream, payload, len, spi);
  s32 r = QCAFRM_GATHER;
  for (size_t i = 0; i < n; i++)
    r = qcafrm_fsm_decode (&h, buf, buf_len, stream[i]);
  HEGEL_ASSERT (r == len, "after %d garbage bytes, a %u-byte frame returned %d (%s)", ng, len, r,
                h_ret_name (r));
  HEGEL_ASSERT (memcmp (buf, payload, len) == 0, "payload differs after resync");
  free (buf);
  free (stream);
  free (payload);
}

int main (void)
{
  int fail = 0;
  fail |= hegel_run_test_result_n (test_header_footer, 500);
  fail |= hegel_run_test_result_n (test_length_gate, 1000);
  fail |= hegel_run_test_result_n (test_resync, 1000);
  return fail;
}
