/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Differential + robustness: qcafrm_fsm_decode (drivers/net/ethernet/
** qualcomm/qca_7k_common.c) against the reference decoder in
** qca_harness.h, on streams mixing well-formed frames, corrupted frames
** (a flipped header / length / footer byte, truncation, a wrong length)
** and random bytes.
**
** Per byte: the same return value as the reference, and the same bytes
** written to buf; nothing written outside buf (exact-size malloc, ASan);
** every return is GATHER, NOHEAD, NOTAIL, INVLEN or a length in
** [QCAFRM_MIN_LEN, buf_len]; after any non-GATHER return the decoder is
** back in its initial state.
**
** Run 1: buf_len up to QCAFRM_MAX_LEN + 64 (what the drivers pass:
** skb_tailroom of an mtu + VLAN_ETH_HLEN skb).  Expected green.
** Run 2: buf_len up to 65535 (the parameter is a u16 with no documented
** bound).  The kernel keeps the remaining byte count in the state
** variable itself ("The frame length is used as the state until the end
** of the Ethernet frame"), and the header states are 0x7FF5..0x8000: a
** frame of 0x7FF4 bytes or more counts down through them and is parsed as
** a header mid-frame.  Expected red? (latent: no in-tree caller passes
** such a buffer). */

#include "qca_harness.h"

#define MAX_PIECES 6

static bool g_large;

static void test_differential (hegel_testcase * tc)
{
  bool spi = hegel_draw_bool (tc);
  u16 buf_len;
  if (g_large)
    buf_len = (u16) hegel_draw_int (tc, 0x7FF0, 0xFFFF);
  else
    buf_len = (u16) hegel_draw_int (tc, 0, QCAFRM_MAX_LEN + 64);
  u8 * kbuf = malloc (buf_len ? buf_len : 1);
  u8 * rbuf = malloc (buf_len ? buf_len : 1);
  u8 * payload = malloc (0x10000);
  u8 * stream = malloc (0x10000 + 32);
  HEGEL_ASSERT (kbuf && rbuf && payload && stream, "malloc");
  memset (kbuf, 0, buf_len ? buf_len : 1);
  memset (rbuf, 0, buf_len ? buf_len : 1);
  struct qcafrm_handle h;
  memset (&h, 0, sizeof h);
  if (spi) qcafrm_fsm_init_spi (&h);
  else     qcafrm_fsm_init_uart (&h);
  struct ref_dec ref;
  ref_init (&ref, spi);
  char msg[160];
  size_t total = 0;

  int pieces = hegel_draw_int (tc, 1, MAX_PIECES);
  for (int p = 0; p < pieces; p++) {
    size_t n;
    int kind = hegel_draw_int (tc, 0, 3);
    if (kind == 3) {
      /* random bytes */
      n = (size_t) hegel_draw_bytes (tc, 0, 64, stream, 64);
    } else {
      u16 len;
      if (g_large && hegel_draw_bool (tc))
        len = (u16) hegel_draw_int (tc, 0x7FF0, buf_len);
      else
        len = (u16) hegel_draw_int (tc, QCAFRM_MIN_LEN, QCAFRM_MAX_LEN + 64);
      memset (payload, (u8) hegel_draw_int (tc, 0, 255), len);
      n = h_encode (stream, payload, len, spi);
      if (kind == 1) {
        /* corrupt one byte of the framing */
        size_t hdr = spi ? 4 : 0;
        size_t pos;
        switch (hegel_draw_int (tc, 0, 2)) {
        case 0:  pos = (size_t) hegel_draw_int (tc, 0, (int) (hdr + 7)); break;
        case 1:  pos = n - 1 - (size_t) hegel_draw_int (tc, 0, 1); break;
        default: pos = hdr + 4 + (size_t) hegel_draw_int (tc, 0, 1); break;
        }
        stream[pos] ^= (u8) hegel_draw_int (tc, 1, 255);
      } else if (kind == 2) {
        n = (size_t) hegel_draw_int (tc, 0, (int) n - 1);   /* truncated */
      }
    }
    snprintf (msg, sizeof msg, "piece %d: kind %d, %zu bytes (%s, buf_len %u)", p, kind, n,
              spi ? "spi" : "uart", buf_len);
    hegel_note (tc, msg);
    for (size_t i = 0; i < n; i++, total++) {
      s32 rk = qcafrm_fsm_decode (&h, kbuf, buf_len, stream[i]);
      s32 rr = ref_decode (&ref, rbuf, buf_len, stream[i]);
      HEGEL_ASSERT (rk == rr, "stream byte %zu (0x%02x): kernel %d (%s), reference %d (%s)",
                    total, stream[i], rk, h_ret_name (rk), rr, h_ret_name (rr));
      HEGEL_ASSERT (rk == QCAFRM_GATHER || rk == QCAFRM_NOHEAD || rk == QCAFRM_NOTAIL
                    || rk == QCAFRM_INVLEN || (rk >= QCAFRM_MIN_LEN && rk <= buf_len),
                    "return value %d out of domain", rk);
      if (rk != QCAFRM_GATHER)
        HEGEL_ASSERT (h.state == h.init, "return %s did not reset the decoder", h_ret_name (rk));
      if (rk > 0)
        HEGEL_ASSERT (memcmp (kbuf, rbuf, (size_t) rk) == 0, "decoded frame bytes differ");
    }
  }
  free (kbuf);
  free (rbuf);
  free (payload);
  free (stream);
}

int main (void)
{
  int fail = 0;
  g_large = false;
  fail |= hegel_run_test_result_n (test_differential, 2000);
  g_large = true;
  fail |= hegel_run_test_result_n (test_differential, 300);
  return fail;
}
