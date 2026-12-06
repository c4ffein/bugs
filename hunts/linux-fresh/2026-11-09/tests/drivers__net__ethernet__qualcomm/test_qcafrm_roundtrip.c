/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Round-trip: qcafrm_create_header + payload + qcafrm_create_footer, fed
** byte by byte to qcafrm_fsm_decode (drivers/net/ethernet/qualcomm/
** qca_7k_common.c), in UART mode (qcafrm_fsm_init_uart) and SPI mode
** (qcafrm_fsm_init_spi, with the 4-byte hardware length prefix).
**
** For 1..4 back-to-back frames whose lengths lie in
** [QCAFRM_MIN_LEN, buf_len], buf_len in [QCAFRM_MIN_LEN, QCAFRM_MAX_LEN + 64]:
**   - every byte but the last of a frame returns QCAFRM_GATHER;
**   - the last byte returns the frame length, and buf holds the payload;
**   - the decoder is back in its initial state after each frame;
**   - nothing is written outside buf (exact-size malloc, ASan). */

#include "qca_harness.h"

#define MAX_FRAMES 4

static void test_roundtrip (hegel_testcase * tc)
{
  bool spi = hegel_draw_bool (tc);
  u16 buf_len = (u16) hegel_draw_int (tc, QCAFRM_MIN_LEN, QCAFRM_MAX_LEN + 64);
  int nframes = hegel_draw_int (tc, 1, MAX_FRAMES);
  u8 * buf = malloc (buf_len);
  u8 * payload = malloc (buf_len);
  u8 * stream = malloc ((size_t) buf_len + 16);
  HEGEL_ASSERT (buf && payload && stream, "malloc");
  struct qcafrm_handle h;
  memset (&h, 0, sizeof h);
  if (spi) qcafrm_fsm_init_spi (&h);
  else     qcafrm_fsm_init_uart (&h);
  char msg[128];

  for (int f = 0; f < nframes; f++) {
    u16 len;
    switch (hegel_draw_int (tc, 0, 3)) {
    case 0:  len = QCAFRM_MIN_LEN; break;
    case 1:  len = buf_len; break;
    default: len = (u16) hegel_draw_int (tc, QCAFRM_MIN_LEN, buf_len); break;
    }
    int fill = hegel_draw_int (tc, 0, 2);
    if (fill == 2)
      hegel_draw_bytes (tc, len, len, payload, len);
    else
      memset (payload, fill == 0 ? 0xAA : 0x55, len);
    size_t n = h_encode (stream, payload, len, spi);
    snprintf (msg, sizeof msg, "frame %d: %s, len %u, buf_len %u, fill %d", f,
              spi ? "spi" : "uart", len, buf_len, fill);
    hegel_note (tc, msg);
    memset (buf, 0, buf_len);
    for (size_t i = 0; i < n; i++) {
      s32 r = qcafrm_fsm_decode (&h, buf, buf_len, stream[i]);
      if (i + 1 < n) {
        HEGEL_ASSERT (r == QCAFRM_GATHER, "byte %zu of %zu returned %d (%s)", i, n, r,
                      h_ret_name (r));
      } else {
        HEGEL_ASSERT (r == len, "last byte returned %d (%s), frame length %u", r,
                      h_ret_name (r), len);
      }
    }
    HEGEL_ASSERT (memcmp (buf, payload, len) == 0, "decoded payload differs");
    HEGEL_ASSERT (h.state == h.init, "decoder not back to its initial state after a frame");
  }
  free (buf);
  free (payload);
  free (stream);
}

int main (void)
{
  hegel_run_test_n (test_roundtrip, 1000);
  return 0;
}
