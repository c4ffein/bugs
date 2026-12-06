/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* usbip_alloc_iso_desc_pdu (sender) -> wire -> usbip_recv_iso (receiver),
** usbip_common.c.  Properties:
**   1. the sender's buffer is np*16 bytes and *bufflen says so;
**   2. each descriptor is four big-endian u32 in the order offset, length,
**      actual_length, status (struct usbip_iso_packet_descriptor);
**   3. a receiver URB of the same shape (np, buffer size, actual_length =
**      sum of frame actual lengths) accepts it and ends up with exactly the
**      sender's offset / length / actual_length / status per frame;
**   4. an allocation failure returns NULL and leaves *bufflen alone. */
#include "hegel_c.h"
#include "usbip_common.c"
#include "usbip_event.c"
#include "common_gen.h"

static void test_iso_roundtrip (hegel_testcase *tc)
{
  int np = hegel_draw_int (tc, 1, 128);
  u32 tbl = (u32)hegel_draw_int (tc, 0, 8192);
  struct urb *a = alloc_urb (np, tbl);
  u64 sum = 0;
  for (int i = 0; i < np; i++) {
    struct usb_iso_packet_descriptor *d = &a->iso_frame_desc[i];
    d->offset = (unsigned)hegel_draw_int (tc, 0, (int)tbl);
    d->length = (unsigned)hegel_draw_int (tc, 0, (int)tbl);
    d->actual_length = tbl ? (unsigned)hegel_draw_int (tc, 0, (int)tbl) : 0;
    d->status = hegel_draw_int (tc, -200, 0);
    sum += d->actual_length;
  }
  hegel_assume (tc, sum <= UINT32_MAX);
  a->actual_length = (u32)sum;
  char note[96];
  snprintf (note, sizeof note, "np=%d tbl=%u sum=%llu", np, tbl, (unsigned long long)sum);
  hegel_note (tc, note);

  ssize_t len = -12345;
  struct usbip_iso_packet_descriptor *pdu = usbip_alloc_iso_desc_pdu (a, &len);
  HEGEL_ASSERT (pdu != NULL, "allocation failed with no failure injected");
  HEGEL_ASSERT (len == (ssize_t)np * 16, "bufflen %zd for %d packets", len, np);
  const u8 *w = (const u8 *)pdu;
  for (int i = 0; i < np; i++) {
    struct usb_iso_packet_descriptor *d = &a->iso_frame_desc[i];
    HEGEL_ASSERT (get_be32 (w + 16 * i + 0) == d->offset, "frame %d offset on the wire", i);
    HEGEL_ASSERT (get_be32 (w + 16 * i + 4) == d->length, "frame %d length on the wire", i);
    HEGEL_ASSERT (get_be32 (w + 16 * i + 8) == d->actual_length, "frame %d actual on the wire", i);
    HEGEL_ASSERT (get_be32 (w + 16 * i + 12) == (u32)d->status, "frame %d status on the wire", i);
  }

  struct urb *b = alloc_urb (np, tbl);
  b->pipe = make_pipe (PIPE_ISOCHRONOUS, 1, 2, HEGEL_DRAW_BOOL ());
  b->actual_length = a->actual_length;
  kshim_wire_set ((const u8 *)pdu, (size_t)len);
  draw_chunking (tc);
  struct usbip_device *ud = alloc_ud (draw_side (tc));
  int r = usbip_recv_iso (ud, b);
  HEGEL_ASSERT (r == (int)len, "receiver returned %d for %zd bytes", r, len);
  for (int i = 0; i < np; i++) {
    struct usb_iso_packet_descriptor *x = &a->iso_frame_desc[i], *y = &b->iso_frame_desc[i];
    HEGEL_ASSERT (x->offset == y->offset && x->length == y->length
                  && x->actual_length == y->actual_length && x->status == y->status,
                  "frame %d: sent (%u,%u,%u,%d) received (%u,%u,%u,%d)", i, x->offset, x->length,
                  x->actual_length, x->status, y->offset, y->length, y->actual_length, y->status);
  }
  kfree (pdu);
  drain_events ();
  free (ud);
  free_urb (a);
  free_urb (b);
}

static void test_iso_alloc_fail (hegel_testcase *tc)
{
  int np = hegel_draw_int (tc, 1, 16);
  struct urb *a = alloc_urb (np, 64);
  kshim_alloc_fail_at = kshim_alloc_calls + 1;
  ssize_t len = -7;
  struct usbip_iso_packet_descriptor *pdu = usbip_alloc_iso_desc_pdu (a, &len);
  HEGEL_ASSERT (pdu == NULL, "allocation failure not reported");
  HEGEL_ASSERT (len == -7, "bufflen written on failure: %zd", len);
  free_urb (a);
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_iso_roundtrip, 1000);
  rc |= hegel_run_test_result_n (test_iso_alloc_fail, 50);
  return rc;
}
