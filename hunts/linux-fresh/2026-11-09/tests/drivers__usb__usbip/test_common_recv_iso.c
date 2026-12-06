/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* usbip_recv_iso (usbip_common.c): reading the iso packet descriptors that
** follow a CMD_SUBMIT / RET_SUBMIT from a possibly hostile peer.  The URB is
** allocated with exactly `alloc` descriptors (ASan sees past it) and
** number_of_packets <= alloc, as usbip_pack_ret_submit / stub_rx leave it.
** Properties:
**   1. a non-iso pipe returns 0 and reads nothing;
**   2. number_of_packets <= 0 or > USBIP_MAX_ISO_PACKETS -> -EPROTO, reads
**      nothing, and number_of_packets is zeroed (the comment's promise);
**   3. it reads exactly np*16 bytes or fails; a short stream -> -EPIPE with
**      a TCP error event raised for the device's side;
**   4. on success (returns np*16): every frame's actual_length <=
**      transfer_buffer_length and their exact (64-bit) sum equals the URB's
**      actual_length — the check the code makes in a u32;
**   5. descriptors past number_of_packets are never written.
** Wire modes: consistent descriptors, arbitrary bytes, a short stream, and
** a boundary mode whose frame lengths sum to 2^32 + actual_length. */
#include "hegel_c.h"
#include "usbip_common.c"
#include "usbip_event.c"
#include "common_gen.h"

enum { W_CONSISTENT, W_RANDOM, W_SHORT, W_SUM_WRAP, W_END };

static unsigned long tcp_error_event (enum usbip_side s)
{
  return (s == USBIP_STUB || s == USBIP_VUDC) ? SDEV_EVENT_ERROR_TCP : VDEV_EVENT_ERROR_TCP;
}

static void check_recv_iso (hegel_testcase *tc, int mode)
{
  enum usbip_side side = draw_side (tc);
  int alloc, np;
  u32 tbl, actual = 0;
  if (mode == W_SUM_WRAP) {
    alloc = np = USBIP_MAX_ISO_PACKETS;
    tbl = (1u << 22) + 8 + (u32)hegel_draw_int (tc, 0, 4096);
  } else {
    alloc = hegel_draw_int (tc, 1, 64);
    np = hegel_draw_int (tc, 1, alloc);
    tbl = (u32)hegel_draw_int (tc, 0, 4096);
  }
  struct urb *u = alloc_urb (alloc, tbl);
  u->pipe = make_pipe (PIPE_ISOCHRONOUS, hegel_draw_int (tc, 1, 15), 2, HEGEL_DRAW_BOOL ());
  u->number_of_packets = np;
  /* Sentinel in every descriptor so writes are visible. */
  for (int i = 0; i < alloc; i++) {
    u->iso_frame_desc[i].offset = 0xdead0000u + (unsigned)i;
    u->iso_frame_desc[i].length = 0xbeefu;
    u->iso_frame_desc[i].actual_length = 0xfeedu;
    u->iso_frame_desc[i].status = -1;
  }

  size_t need = (size_t)np * 16;
  u8 *peer = calloc (1, need + 16);
  size_t peer_len = need;
  u64 sum = 0;
  if (mode == W_CONSISTENT || mode == W_SHORT) {
    for (int i = 0; i < np; i++) {
      u32 al = tbl ? (u32)hegel_draw_int (tc, 0, (int)tbl) : 0;
      u32 len = al + (u32)hegel_draw_int (tc, 0, 64);
      put_be32 (peer + 16 * i + 0, (u32)hegel_draw_int (tc, 0, (int)tbl));
      put_be32 (peer + 16 * i + 4, len);
      put_be32 (peer + 16 * i + 8, al);
      put_be32 (peer + 16 * i + 12, (u32)hegel_draw_int (tc, -200, 0));
      sum += al;
    }
    actual = HEGEL_DRAW_BOOL () ? (u32)sum : (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
    if (mode == W_SHORT)
      peer_len = (size_t)hegel_draw_int (tc, 0, (int)need - 1);
  } else if (mode == W_RANDOM) {
    hegel_draw_bytes (tc, (int)need, (int)need, peer, (int)need);
    actual = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  } else {
    /* Frame lengths, each <= tbl, summing to 2^32 + actual. */
    actual = (u32)hegel_draw_int (tc, 0, 4096);
    u64 total = (1ull << 32) + actual;
    for (int i = 0; i < np; i++) {
      u32 al = (u32)(total / (u64)np + ((u64)i < total % (u64)np ? 1 : 0));
      put_be32 (peer + 16 * i + 0, 0);
      put_be32 (peer + 16 * i + 4, al);
      put_be32 (peer + 16 * i + 8, al);
      put_be32 (peer + 16 * i + 12, 0);
    }
  }
  u->actual_length = actual;
  kshim_wire_set (peer, peer_len);
  if (mode != W_SUM_WRAP)
    draw_chunking (tc);
  struct usbip_device *ud = alloc_ud (side);

  int nonisoc = mode != W_SUM_WRAP && hegel_draw_int (tc, 0, 9) == 0;
  if (nonisoc)
    u->pipe = make_pipe (hegel_draw_int (tc, PIPE_INTERRUPT, PIPE_BULK), 1, 2, 1);
  char note[160];
  snprintf (note, sizeof note, "mode=%d side=%d alloc=%d np=%d tbl=%u actual=%u peer=%zu/%zu "
            "nonisoc=%d", mode, side, alloc, np, tbl, actual, peer_len, need, nonisoc);
  hegel_note (tc, note);

  int r = usbip_recv_iso (ud, u);

  if (nonisoc) {
    HEGEL_ASSERT (r == 0 && kshim_wire.calls == 0, "non-iso pipe: returned %d, %d socket calls",
                  r, kshim_wire.calls);
    goto out;
  }
  HEGEL_ASSERT (kshim_wire.pos <= need, "consumed %zu bytes, descriptors are %zu", kshim_wire.pos,
                need);
  for (int i = np; i < alloc; i++)
    HEGEL_ASSERT (u->iso_frame_desc[i].offset == 0xdead0000u + (unsigned)i
                  && u->iso_frame_desc[i].actual_length == 0xfeedu,
                  "descriptor %d (past number_of_packets %d) was written", i, np);
  if (r == (int)need) {
    u64 s = 0;
    for (int i = 0; i < np; i++) {
      HEGEL_ASSERT (u->iso_frame_desc[i].actual_length <= tbl,
                    "accepted frame %d actual_length %u > buffer %u", i,
                    u->iso_frame_desc[i].actual_length, tbl);
      s += u->iso_frame_desc[i].actual_length;
    }
    HEGEL_ASSERT (s == (u64)u->actual_length,
                  "accepted frames summing to %llu bytes for actual_length %u",
                  (unsigned long long)s, u->actual_length);
  } else if (r == -EPIPE) {
    HEGEL_ASSERT ((ud->event & tcp_error_event (side)) == tcp_error_event (side),
                  "-EPIPE without a TCP error event (event 0x%lx)", ud->event);
  } else {
    HEGEL_ASSERT (r == -EPROTO || r == -ENOMEM, "unexpected return %d", r);
  }
  if (mode == W_SHORT)
    HEGEL_ASSERT (r == -EPIPE, "short descriptor stream (%zu of %zu): returned %d", peer_len, need, r);
  if (mode == W_CONSISTENT && actual == (u32)sum)
    HEGEL_ASSERT (r == (int)need, "consistent descriptors rejected: %d", r);
out:
  free (peer);
  drain_events ();
  free (ud);
  free_urb (u);
}

static void test_bad_np (hegel_testcase *tc)
{
  enum usbip_side side = draw_side (tc);
  struct urb *u = alloc_urb (0, 64);
  u->pipe = make_pipe (PIPE_ISOCHRONOUS, 1, 2, 1);
  u->number_of_packets = HEGEL_DRAW_BOOL () ? hegel_draw_int (tc, INT32_MIN, 0)
                                            : hegel_draw_int (tc, USBIP_MAX_ISO_PACKETS + 1, INT32_MAX);
  u8 peer[16] = { 0 };
  kshim_wire_set (peer, sizeof peer);
  struct usbip_device *ud = alloc_ud (side);
  int np = u->number_of_packets;
  char note[64];
  snprintf (note, sizeof note, "np=%d", np);
  hegel_note (tc, note);
  int r = usbip_recv_iso (ud, u);
  HEGEL_ASSERT (r == -EPROTO, "np=%d returned %d", np, r);
  HEGEL_ASSERT (u->number_of_packets == 0, "np=%d left number_of_packets = %d", np,
                u->number_of_packets);
  HEGEL_ASSERT (kshim_wire.calls == 0, "np=%d read the socket", np);
  drain_events ();
  free (ud);
  free_urb (u);
}

static void test_consistent (hegel_testcase *tc) { check_recv_iso (tc, W_CONSISTENT); }
static void test_random (hegel_testcase *tc)     { check_recv_iso (tc, W_RANDOM); }
static void test_short (hegel_testcase *tc)      { check_recv_iso (tc, W_SHORT); }
static void test_sum_wrap (hegel_testcase *tc)   { check_recv_iso (tc, W_SUM_WRAP); }

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_consistent, 1000);
  rc |= hegel_run_test_result_n (test_random, 1000);
  rc |= hegel_run_test_result_n (test_short, 500);
  rc |= hegel_run_test_result_n (test_bad_np, 300);
  rc |= hegel_run_test_result_n (test_sum_wrap, 50);
  return rc;
}
