/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* PIO transmit (usbhs_fifo_pio_push_handler, fifo.c) against a CFIFO model.
**
** Property: queue 1..3 packets on one pipe (any type, host or gadget,
** byte-addressable CFIFO or not, buffers at any alignment), start the
** queue and answer every enabled ready/empty interrupt, sometimes with the
** pipe or the FIFO port busy.  Then:
**   - every packet's done() runs exactly once, in queue order;
**   - the bytes on the wire are the buffers, concatenated, unchanged;
**   - they go out in maxp-sized USB packets, the last one short, plus one
**     zero-length packet when `zero` is set and the length is a non-zero
**     multiple of maxp (a 0-byte request sends exactly one ZLP);
**   - no FIFO selection writes more than maxp bytes;
**   - a request's first packet carries the requested DATA0/DATA1 toggle;
**   - the PID never takes a transition the manual forbids;
**   - at the end the pipe's interrupt is off and the pipe is not running;
**   - work pending never sits with its interrupt disabled (a hang). */
#include "usbhs_harness.h"

static void test_pio_push (hegel_testcase *tc)
{
  int is_host = hegel_draw_bool (tc);
  int byte_addr = hegel_draw_bool (tc);
  h_setup (tc, is_host, byte_addr, 1);

  int ci = hegel_draw_int (tc, 0, h_npipes - 1);
  int type = h_cfg[ci].type;
  int maxp = h_draw_maxp (tc, type);
  struct usbhs_pipe *pipe = h_alloc_pipe (ci, 1);
  HEGEL_ASSERT (pipe != NULL, "no pipe of type %d although the table has one", type);
  int dcp = usbhs_pipe_is_dcp (pipe);
  if (!dcp)
    HEGEL_ASSERT (!usbhs_pipe_is_dir_in (pipe), "transmit pipe marked as receive");

  usbhs_pipe_config_update (pipe, 0, (u16)hegel_draw_int (tc, 1, 15), (u16)maxp);
  pipe->handler = &usbhs_fifo_pio_push_handler;
  h_tx_maxp = maxp;
  h_tx_npkts = 0;
  h_tx_stream_n = 0;
  h_ndone = 0;

  int npk = hegel_draw_int (tc, 1, 3);
  int maxlen = maxp * 40 < 2048 ? maxp * 40 : 2048;
  u8 *raw[H_MAX_PKTS] = { 0 };
  u8 *bufs[H_MAX_PKTS] = { 0 };
  int lens[H_MAX_PKTS], zeros[H_MAX_PKTS], seqs[H_MAX_PKTS];
  char note[160];
  int k;

  for (k = 0; k < npk; k++) {
    int off;
    hegel_start_span (tc, hegel_label ("usbhs.push.pkt"));
    lens[k] = hegel_draw_int (tc, 0, maxlen);
    off = hegel_draw_int (tc, 0, 3);
    zeros[k] = hegel_draw_bool (tc);
    seqs[k] = hegel_draw_int (tc, -1, 1);
    raw[k] = malloc ((size_t)lens[k] + (size_t)off + 1);
    bufs[k] = raw[k] + off;
    if (lens[k] > 0) hegel_draw_bytes (tc, lens[k], lens[k], bufs[k], lens[k]);
    hegel_stop_span (tc, 0);
    snprintf (note, sizeof note, "pkt %d: len=%d off=%d zero=%d seq=%d", k, lens[k], off,
              zeros[k], seqs[k]);
    hegel_note (tc, note);
  }
  snprintf (note, sizeof note, "pipe %d type=%d maxp=%d host=%d byte_addr=%d npipes=%d",
            usbhs_pipe_number (pipe), type, maxp, is_host, byte_addr, h_npipes);
  hegel_note (tc, note);

  for (k = 0; k < npk; k++) {
    usbhs_pkt_init (&h_pkts[k]);
    usbhs_pkt_push (pipe, &h_pkts[k], h_done, bufs[k], lens[k], zeros[k], seqs[k]);
  }
  usbhs_pkt_start (pipe);

  int pnum = usbhs_pipe_number (pipe);
  u16 bit = (u16)(1u << pnum);
  int flaky = 6, iter, frdy_flakes = 0;
  for (iter = 0; iter < 20000 && h_ndone < npk; iter++) {
    u16 enabled = dcp ? h_mod.irq_bempsts : h_mod.irq_brdysts;
    HEGEL_ASSERT (enabled & bit,
                  "hang: %d of %d requests done, but the pipe's interrupt is disabled",
                  h_ndone, npk);
    if (flaky > 0 && hegel_draw_int (tc, 0, 3) == 0) {
      flaky--;
      if (hegel_draw_bool (tc)) h_bsts_busy = 1; else { h_frdy_off = 1; frdy_flakes++; }
    }
    struct usbhs_irq_state st;
    memset (&st, 0, sizeof st);
    if (dcp) { st.bempsts = bit; usbhsf_irq_empty (&h_priv, &st); }
    else     { st.brdysts = bit; usbhsf_irq_ready (&h_priv, &st); }
    h_bsts_busy = h_frdy_off = 0;
  }

  HEGEL_ASSERT (h_ndone == npk, "done() ran %d times for %d requests", h_ndone, npk);
  for (k = 0; k < npk; k++)
    HEGEL_ASSERT (h_done_order[k] == k, "done() #%d was for request %d", k, h_done_order[k]);

  /* expected packets */
  int exp_len[H_PKT_MAX];
  int exp_first[H_MAX_PKTS];
  int ne = 0, total = 0;
  for (k = 0; k < npk; k++) {
    int rem = lens[k];
    exp_first[k] = ne;
    if (rem == 0) { if (ne < H_PKT_MAX) exp_len[ne] = 0; ne++; }
    while (rem > 0) {
      int l = rem < maxp ? rem : maxp;
      if (ne < H_PKT_MAX) exp_len[ne] = l;
      ne++;
      rem -= l;
    }
    if (lens[k] > 0 && lens[k] % maxp == 0 && zeros[k]) {
      if (ne < H_PKT_MAX) exp_len[ne] = 0;
      ne++;
    }
    total += lens[k];
  }

  HEGEL_ASSERT (h_tx_overflow == 0, "a FIFO selection wrote more than maxp=%d bytes", maxp);
  HEGEL_ASSERT (h_tx_n == 0, "%d bytes left in the FIFO without BVAL (never sent)", h_tx_n);
  HEGEL_ASSERT (h_tx_stream_n == total, "%d bytes on the wire, expected %d",
                h_tx_stream_n, total);
  HEGEL_ASSERT (h_tx_npkts == ne, "%d USB packets on the wire, expected %d",
                h_tx_npkts, ne);
  int off = 0;
  for (k = 0; k < npk; k++) {
    HEGEL_ASSERT (memcmp (h_tx_stream + off, bufs[k], (size_t)lens[k]) == 0,
                  "request %d: wire bytes differ from the buffer", k);
    off += lens[k];
  }
  for (k = 0; k < ne && k < H_PKT_MAX; k++)
    HEGEL_ASSERT (h_tx_pkt_len[k] == exp_len[k], "USB packet %d is %d bytes, expected %d",
                  k, h_tx_pkt_len[k], exp_len[k]);
  for (k = 0; k < npk; k++)
    if (seqs[k] >= 0 && exp_first[k] < H_PKT_MAX)
      HEGEL_ASSERT (h_tx_pkt_seq[exp_first[k]] == seqs[k],
                    "request %d asked for DATA%d, first packet went out as DATA%d", k, seqs[k],
                    h_tx_pkt_seq[exp_first[k]]);
  for (k = 0; k < npk; k++)
    HEGEL_ASSERT (h_pkts[k].actual == lens[k], "request %d: actual=%d length=%d", k,
                  h_pkts[k].actual, lens[k]);

  HEGEL_ASSERT (h_hp[pnum].illegal == 0, "pipe %d: %d forbidden PID transitions", pnum,
                h_hp[pnum].illegal);
  HEGEL_ASSERT (!((dcp ? h_mod.irq_bempsts : h_mod.irq_brdysts) & bit),
                "interrupt still enabled after the last request completed");
  HEGEL_ASSERT (!usbhs_pipe_is_running (pipe), "pipe still marked running after completion");
  /* a FIFO-not-ready retry returns -EBUSY, which usbhsf_irq_ready logs */
  if (frdy_flakes == 0)
    HEGEL_ASSERT (kshim_dev_err_count == 0, "%d dev_err() on a valid transfer",
                  kshim_dev_err_count);

  for (k = 0; k < npk; k++) free (raw[k]);
  h_teardown ();
}

int main (void)
{
  hegel_run_test_n (test_pio_push, 1000);
  return 0;
}
