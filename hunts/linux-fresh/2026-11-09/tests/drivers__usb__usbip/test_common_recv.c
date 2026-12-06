/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* usbip_recv (usbip_common.c) over a fake socket that delivers the peer's
** bytes in drawn chunk sizes, may close early or fail at a drawn call.
** Properties:
**   1. NULL socket, NULL buffer or size 0 -> -EINVAL, no socket call;
**   2. with enough bytes, it returns size and the buffer holds exactly the
**      first size bytes the peer sent, however they were chunked;
**   3. it never asks the socket for more than what is left of size, and
**      never consumes more than size bytes of the stream;
**   4. if the peer closes first, it returns 0; if a call fails with -E it
**      returns -E — never a positive count short of size. */
#include "hegel_c.h"
#include "usbip_common.c"
#include "usbip_event.c"
#include "common_gen.h"

static void test_recv (hegel_testcase *tc)
{
  int size = hegel_draw_int (tc, 1, 512);
  int avail = HEGEL_DRAW_BOOL () ? hegel_draw_int (tc, size, size + 64) : hegel_draw_int (tc, 0, 600);
  static u8 peer[700];
  hegel_draw_bytes (tc, avail, avail, peer, avail);
  kshim_wire_set (peer, (size_t)avail);
  draw_chunking (tc);
  int fail = HEGEL_DRAW_BOOL ();
  if (fail) {
    kshim_wire.fail_call = hegel_draw_int (tc, 1, 8);
    kshim_wire.fail_ret = -hegel_draw_int (tc, 1, 200);
  }
  char note[128];
  snprintf (note, sizeof note, "size=%d peer has %d bytes, %d chunk sizes, fail at call %d (%d)",
            size, avail, kshim_wire.nchunks, kshim_wire.fail_call, kshim_wire.fail_ret);
  hegel_note (tc, note);

  u8 *buf = calloc (1, (size_t)size);
  int r = usbip_recv (&kshim_socket, buf, size);

  HEGEL_ASSERT (kshim_wire.pos <= (size_t)size, "consumed %zu bytes for a %d-byte read",
                kshim_wire.pos, size);
  HEGEL_ASSERT (kshim_wire.max_request <= (size_t)size, "asked the socket for %zu bytes (size %d)",
                kshim_wire.max_request, size);
  HEGEL_ASSERT (r <= 0 || r == size, "returned a short count %d of %d", r, size);
  if (r == size) {
    HEGEL_ASSERT (memcmp (buf, peer, (size_t)size) == 0, "received bytes differ from what was sent");
  } else if (r == 0) {
    HEGEL_ASSERT (kshim_wire.pos == (size_t)avail && avail < size, "returned 0 without EOF");
  } else {
    HEGEL_ASSERT (fail && r == kshim_wire.fail_ret, "returned %d, socket failed with %d", r,
                  kshim_wire.fail_ret);
  }
  if (!fail && avail >= size)
    HEGEL_ASSERT (r == size, "enough data, no error, but returned %d", r);
  free (buf);
}

static void test_einval (hegel_testcase *tc)
{
  int which = hegel_draw_int (tc, 0, 2);
  u8 b[8];
  kshim_wire_set (b, sizeof b);
  int r;
  if (which == 0) r = usbip_recv (NULL, b, 8);
  else if (which == 1) r = usbip_recv (&kshim_socket, NULL, 8);
  else r = usbip_recv (&kshim_socket, b, 0);
  HEGEL_ASSERT (r == -EINVAL, "case %d returned %d", which, r);
  HEGEL_ASSERT (kshim_wire.calls == 0, "case %d called the socket", which);
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_recv, 1000);
  rc |= hegel_run_test_result_n (test_einval, 50);
  return rc;
}
