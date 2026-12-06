/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* usbip_recv_xbuff (usbip_common.c): receiving the data stage into the URB,
** linear buffer or scatter-gather list.  Properties:
**   1. direction gate: on the server (stub, vudc) only OUT URBs read data,
**      size = transfer_buffer_length; on the client (vhci) only IN URBs,
**      size = actual_length; the other direction returns 0, reads nothing;
**   2. size <= 0 returns 0 and reads nothing;
**   3. size > transfer_buffer_length (a hostile actual_length) -> -EPIPE
**      with a TCP error event, nothing read;
**   4. otherwise, with enough bytes: returns size, the URB's buffer (or the
**      SG entries in order) holds exactly the first size bytes sent, no SG
**      entry is written past its length (each is calloc'd exactly), and no
**      more than size bytes are consumed;
**   5. a short stream -> -EPIPE with a TCP error event. */
#include "hegel_c.h"
#include "usbip_common.c"
#include "usbip_event.c"
#include "common_gen.h"

static unsigned long tcp_error_event (enum usbip_side s)
{
  return (s == USBIP_STUB || s == USBIP_VUDC) ? SDEV_EVENT_ERROR_TCP : VDEV_EVENT_ERROR_TCP;
}

static void test_xbuff (hegel_testcase *tc)
{
  enum usbip_side side = draw_side (tc);
  int server = side == USBIP_STUB || side == USBIP_VUDC;
  int in = HEGEL_DRAW_BOOL ();
  u32 tbl = (u32)hegel_draw_int (tc, 0, 2048);
  int use_sg = HEGEL_DRAW_BOOL ();
  struct urb *u = alloc_urb (0, use_sg ? 0 : tbl);
  u->transfer_buffer_length = tbl;
  u->pipe = make_pipe (hegel_draw_int (tc, PIPE_ISOCHRONOUS, PIPE_BULK), 1, 2, in);
  int hostile = !server && hegel_draw_int (tc, 0, 4) == 0;
  u->actual_length = hostile ? (u32)hegel_draw_u64 (tc, 0, UINT32_MAX)
                             : (tbl ? (u32)hegel_draw_int (tc, 0, (int)tbl) : 0);

  /* SG list: entries covering at least tbl bytes, each a separate block. */
  struct scatterlist sg[16];
  int nsg = 0;
  if (use_sg) {
    u32 covered = 0;
    while (nsg < 16 && (covered < tbl || nsg == 0)) {
      unsigned int l = (unsigned int)hegel_draw_int (tc, 1, 512);
      sg[nsg].length = l;
      sg[nsg].buf = calloc (1, l);
      covered += l;
      nsg++;
    }
    hegel_assume (tc, covered >= tbl);
    u->sg = sg;
    u->num_sgs = nsg;
  }

  int size = server ? (int)tbl : (int)u->actual_length;
  int dir_ok = server ? !in : in;
  int enough = HEGEL_DRAW_BOOL ();
  int avail = enough ? (size > 0 ? size : 0) + hegel_draw_int (tc, 0, 32)
                     : hegel_draw_int (tc, 0, 4096);
  u8 *peer = calloc (1, (size_t)avail + 1);
  hegel_draw_bytes (tc, avail, avail, peer, avail);
  kshim_wire_set (peer, (size_t)avail);
  draw_chunking (tc);
  struct usbip_device *ud = alloc_ud (side);
  char note[160];
  snprintf (note, sizeof note, "side=%d in=%d tbl=%u actual=%u size=%d sg=%d(n=%d) peer=%d",
            side, in, tbl, u->actual_length, size, use_sg, nsg, avail);
  hegel_note (tc, note);

  int r = usbip_recv_xbuff (ud, u);

  HEGEL_ASSERT (kshim_wire.pos <= (size_t)(size > 0 ? size : 0),
                "consumed %zu bytes for a %d-byte data stage", kshim_wire.pos, size);
  if (!dir_ok || size <= 0) {
    HEGEL_ASSERT (r == 0 && kshim_wire.calls == 0, "nothing to receive, returned %d after %d calls",
                  r, kshim_wire.calls);
  } else if ((u32)size > tbl) {
    HEGEL_ASSERT (r == -EPIPE && kshim_wire.calls == 0, "size %d > buffer %u: returned %d, %d calls",
                  size, tbl, r, kshim_wire.calls);
    HEGEL_ASSERT ((ud->event & tcp_error_event (side)) == tcp_error_event (side), "no TCP error event");
  } else if (avail >= size) {
    HEGEL_ASSERT (r == size, "enough data: returned %d, expected %d", r, size);
    if (!use_sg) {
      HEGEL_ASSERT (memcmp (u->transfer_buffer, peer, (size_t)size) == 0, "data differs");
    } else {
      int off = 0;
      for (int i = 0; i < nsg && off < size; i++) {
        int n = (int)sg[i].length < size - off ? (int)sg[i].length : size - off;
        HEGEL_ASSERT (memcmp (sg[i].buf, peer + off, (size_t)n) == 0, "sg entry %d differs", i);
        off += n;
      }
    }
  } else {
    HEGEL_ASSERT (r == -EPIPE, "short stream (%d of %d): returned %d", avail, size, r);
    HEGEL_ASSERT ((ud->event & tcp_error_event (side)) == tcp_error_event (side), "no TCP error event");
  }
  for (int i = 0; i < nsg; i++)
    free (sg[i].buf);
  free (peer);
  drain_events ();
  free (ud);
  free_urb (u);
}

int main (void)
{
  return hegel_run_test_result_n (test_xbuff, 1500);
}
