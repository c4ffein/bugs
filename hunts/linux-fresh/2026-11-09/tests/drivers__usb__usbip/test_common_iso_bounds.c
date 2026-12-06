/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* The iso frame descriptors a peer sends end up in the URB that is then
** handed on: on the server (stub, vudc) to usb_submit_urb, whose HCD DMAs
** each frame at transfer_buffer + offset for length bytes; on the client
** (vhci), after usbip_pad_iso, to the class driver's completion, which reads
** actual_length bytes at transfer_buffer + offset.  The receive path is
** where those wire values get validated (usbip_recv_iso checks each
** actual_length; usbip_pad_iso checks offsets only for frames it moves).
** Properties, for any descriptors a peer can send that usbip_recv_iso
** accepts:
**   1. server side: every frame [offset, offset + length) lies inside the
**      transfer buffer;
**   2. client side, after usbip_pad_iso: every frame
**      [offset, offset + actual_length) lies inside the transfer buffer.
** Offsets and lengths are drawn mostly in range, sometimes past the end. */
#include "hegel_c.h"
#include "usbip_common.c"
#include "usbip_event.c"
#include "common_gen.h"

static void check_bounds (hegel_testcase *tc, int client)
{
  int np = hegel_draw_int (tc, 1, 16);
  u32 tbl = (u32)hegel_draw_int (tc, 1, 1024);
  struct urb *u = alloc_urb (np, tbl);
  u->pipe = make_pipe (PIPE_ISOCHRONOUS, 1, 2, client);
  u8 *peer = calloc (1, (size_t)np * 16);
  u64 sum = 0;
  for (int i = 0; i < np; i++) {
    int bad = hegel_draw_int (tc, 0, 7) == 0;
    u32 off = bad ? (u32)hegel_draw_u64 (tc, 0, UINT32_MAX) : (u32)hegel_draw_int (tc, 0, (int)tbl);
    u32 len = (u32)hegel_draw_int (tc, 0, (int)tbl);
    u32 al = (u32)hegel_draw_int (tc, 0, (int)tbl);
    put_be32 (peer + 16 * i + 0, off);
    put_be32 (peer + 16 * i + 4, len);
    put_be32 (peer + 16 * i + 8, al);
    put_be32 (peer + 16 * i + 12, 0);
    sum += al;
  }
  hegel_assume (tc, sum <= UINT32_MAX);
  u->actual_length = (u32)sum;
  kshim_wire_set (peer, (size_t)np * 16);
  struct usbip_device *ud = alloc_ud (client ? USBIP_VHCI : (HEGEL_DRAW_BOOL () ? USBIP_STUB : USBIP_VUDC));
  char note[64];
  snprintf (note, sizeof note, "%s np=%d tbl=%u actual=%u", client ? "client" : "server", np, tbl,
            u->actual_length);
  hegel_note (tc, note);

  int r = usbip_recv_iso (ud, u);
  hegel_assume (tc, r == np * 16);          /* only what the receive path accepts */
  if (client)
    usbip_pad_iso (ud, u);
  for (int i = 0; i < np; i++) {
    struct usb_iso_packet_descriptor *d = &u->iso_frame_desc[i];
    u64 end = (u64)d->offset + (client ? d->actual_length : d->length);
    HEGEL_ASSERT (end <= tbl, "%s frame %d: offset %u + %s %u = %llu past the %u-byte buffer",
                  client ? "client" : "server", i, d->offset, client ? "actual_length" : "length",
                  client ? d->actual_length : d->length, (unsigned long long)end, tbl);
  }
  free (peer);
  drain_events ();
  free (ud);
  free_urb (u);
}

static void test_server_frames (hegel_testcase *tc) { check_bounds (tc, 0); }
static void test_client_frames (hegel_testcase *tc) { check_bounds (tc, 1); }

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_server_frames, 1000);
  rc |= hegel_run_test_result_n (test_client_frames, 1000);
  return rc;
}
