/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* PIO receive (usbhs_fifo_pio_pop_handler, fifo.c) against a CFIFO model.
**
** One receive request of `len` bytes (buffer allocated to exactly `len`
** bytes at any alignment, so ASan sees any overrun) on a receiving pipe of
** any type; the peer then sends USB packets of at most maxp bytes, the
** stream ending at the first short (possibly zero-length) packet.  Each
** packet is loaded into the FIFO and the ready interrupt fired, sometimes
** with the FIFO port busy first.  Properties:
**   - the buffer holds exactly the first min(len, sent) bytes of the stream,
**     and actual equals that count; nothing past the buffer is written;
**   - done() runs once, exactly when the buffer is full or a short packet
**     arrived, and never otherwise;
**   - after done, the receive interrupt is off and the pipe not running;
**   - a zero-length packet completes the request with zero = 1 and the
**     FIFO cleared (BCLR);
**   - the PID never takes a transition the manual forbids. */
#include "usbhs_harness.h"

static void test_pio_pop (hegel_testcase *tc)
{
  int is_host = hegel_draw_bool (tc);
  h_setup (tc, is_host, hegel_draw_bool (tc), 1);

  int ci = hegel_draw_int (tc, 0, h_npipes - 1);
  int type = h_cfg[ci].type;
  int maxp = h_draw_maxp (tc, type);
  struct usbhs_pipe *pipe = h_alloc_pipe (ci, 0);
  HEGEL_ASSERT (pipe != NULL, "no pipe of type %d although the table has one", type);
  int dcp = usbhs_pipe_is_dcp (pipe);
  if (!dcp)
    HEGEL_ASSERT (usbhs_pipe_is_dir_in (pipe), "receive pipe not marked as receive");
  usbhs_pipe_config_update (pipe, 0, (u16)hegel_draw_int (tc, 1, 15), (u16)maxp);
  pipe->handler = &usbhs_fifo_pio_pop_handler;
  h_ndone = 0;

  int maxlen = maxp * 24 < 2048 ? maxp * 24 : 2048;
  int len = hegel_draw_int (tc, 0, maxlen);
  int off = hegel_draw_int (tc, 0, 3);
  u8 *raw = malloc ((size_t)len + (size_t)off);
  u8 *buf = raw + off;
  memset (buf, 0xA5, (size_t)len);

  /* the peer's stream */
  int npk = hegel_draw_int (tc, 1, 30);
  static u8 stream[30 * 1024];
  int plen[30];
  int sent = 0, k, nreal = 0;
  for (k = 0; k < npk; k++) {
    int full = hegel_draw_bool (tc);
    plen[k] = full ? maxp : hegel_draw_int (tc, 0, maxp - 1);
    if (plen[k] > 0) hegel_draw_bytes (tc, plen[k], plen[k], stream + sent, plen[k]);
    sent += plen[k];
    nreal++;
    if (!full) break;
  }
  char note[160];
  snprintf (note, sizeof note, "pipe %d type=%d maxp=%d host=%d len=%d off=%d packets=%d sent=%d",
            usbhs_pipe_number (pipe), type, maxp, is_host, len, off, nreal, sent);
  hegel_note (tc, note);

  usbhs_pkt_init (&h_pkts[0]);
  usbhs_pkt_push (pipe, &h_pkts[0], h_done, buf, len, 0, -1);
  usbhs_pkt_start (pipe);

  int pnum = usbhs_pipe_number (pipe);
  u16 bit = (u16)(1u << pnum);
  int delivered = 0, expect_done_at = -1, flaky = 4;
  int had_zlp = 0;
  for (k = 0; k < nreal && h_ndone == 0; k++) {
    if (plen[k] == 0) had_zlp = 1;   /* a ZLP reaching a pending request */
    h_rx_load (stream + delivered, plen[k]);
    int tries;
    for (tries = 0; tries < 50 && h_rx_loaded && h_ndone == 0; tries++) {
      HEGEL_ASSERT (h_mod.irq_brdysts & bit,
                    "hang: packet %d waiting, request not done, receive interrupt disabled", k);
      if (flaky > 0 && hegel_draw_int (tc, 0, 3) == 0) { flaky--; h_frdy_off = 1; }
      struct usbhs_irq_state st;
      memset (&st, 0, sizeof st);
      st.brdysts = bit;
      usbhsf_irq_ready (&h_priv, &st);
      h_frdy_off = 0;
      if (h_rx_pos >= h_rx_len || h_ndone) h_rx_loaded = 0;   /* drained */
    }
    HEGEL_ASSERT (!h_rx_loaded || h_ndone, "packet %d never read", k);
    delivered += plen[k];
    int room_full = delivered >= len;
    int is_short = plen[k] < maxp;
    if (expect_done_at < 0 && (room_full || is_short)) expect_done_at = k;
  }

  int got = delivered < len ? delivered : len;
  HEGEL_ASSERT (h_ndone <= 1, "done() ran %d times", h_ndone);
  if (expect_done_at >= 0)
    HEGEL_ASSERT (h_ndone == 1, "request should have completed at packet %d", expect_done_at);
  else
    HEGEL_ASSERT (h_ndone == 0, "request completed without a short packet or a full buffer");
  HEGEL_ASSERT (h_pkts[0].actual == got, "actual=%d, expected %d (len=%d sent=%d)",
                h_pkts[0].actual, got, len, sent);
  HEGEL_ASSERT (memcmp (buf, stream, (size_t)got) == 0, "received bytes differ from the stream");
  if (h_ndone) {
    HEGEL_ASSERT (!(h_mod.irq_brdysts & bit), "receive interrupt still on after done");
    HEGEL_ASSERT (!usbhs_pipe_is_running (pipe), "pipe still running after done");
    if (had_zlp) {
      HEGEL_ASSERT (h_pkts[0].zero == 1, "ZLP completed the request without zero = 1");
      HEGEL_ASSERT (h_bclr_count > 0, "ZLP left in the FIFO (no BCLR)");
    }
  }
  HEGEL_ASSERT (h_hp[pnum].illegal == 0, "pipe %d: %d forbidden PID transitions", pnum,
                h_hp[pnum].illegal);

  free (raw);
  h_teardown ();
}

int main (void)
{
  hegel_run_test_n (test_pio_pop, 1000);
  return 0;
}
