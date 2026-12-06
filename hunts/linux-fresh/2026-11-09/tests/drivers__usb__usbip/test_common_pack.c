/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* usbip_pack_pdu (usbip_common.c) through the wire (pack, correct_endian
** send, correct_endian receive, unpack).  Properties:
**   1. CMD_SUBMIT: transfer_buffer_length, start_frame, number_of_packets
**      and interval survive; transfer_flags come back as the sender's flags
**      restricted to the bits the protocol maps, minus
**      URB_NO_TRANSFER_DMA_MAP (the documented tweak) — nothing invented;
**   2. the URB_* <-> USBIP_URB_* flag maps are inverse on the mapped bits
**      and agree with the uapi values (the protocol must not change);
**   3. RET_SUBMIT: status, actual_length, start_frame, error_count survive;
**      number_of_packets survives when 0 <= n <= what the receiving URB was
**      submitted with, and is clamped to 0 otherwise (never above the
**      receiver's iso_frame_desc[] allocation, never negative);
**   4. unknown commands leave the URB untouched. */
#include "hegel_c.h"
#include "usbip_common.c"
#include "usbip_event.c"
#include "common_gen.h"

#define MAPPED_URB_FLAGS (URB_SHORT_NOT_OK | URB_ISO_ASAP | URB_NO_TRANSFER_DMA_MAP \
  | URB_ZERO_PACKET | URB_NO_INTERRUPT | URB_FREE_BUFFER | URB_DIR_IN | URB_DMA_MAP_SINGLE \
  | URB_DMA_MAP_PAGE | URB_DMA_MAP_SG | URB_MAP_LOCAL | URB_SETUP_MAP_SINGLE \
  | URB_SETUP_MAP_LOCAL | URB_DMA_SG_COMBINED | URB_ALIGNED_TEMP_BUFFER)

static unsigned int draw_flags (hegel_testcase *tc)
{
  if (HEGEL_DRAW_BOOL ())
    return (unsigned int)hegel_draw_u64 (tc, 0, UINT32_MAX) & MAPPED_URB_FLAGS;
  return (unsigned int)hegel_draw_u64 (tc, 0, UINT32_MAX);
}

static void wire (struct usbip_header *h)
{
  usbip_header_correct_endian (h, 1);
  usbip_header_correct_endian (h, 0);
}

static void test_cmd_submit (hegel_testcase *tc)
{
  struct urb *a = alloc_urb (0, 0), *b = alloc_urb (0, 0);
  a->transfer_flags = draw_flags (tc);
  a->transfer_buffer_length = (u32)hegel_draw_int (tc, 0, INT32_MAX);
  a->start_frame = HEGEL_DRAW_INT ();
  a->number_of_packets = hegel_draw_int (tc, 0, 4096);
  a->interval = HEGEL_DRAW_INT ();
  char buf[128];
  snprintf (buf, sizeof buf, "flags=0x%x len=%u sf=%d np=%d iv=%d", a->transfer_flags,
            a->transfer_buffer_length, a->start_frame, a->number_of_packets, a->interval);
  hegel_note (tc, buf);

  struct usbip_header h;
  memset (&h, 0, sizeof h);
  h.base.command = USBIP_CMD_SUBMIT;
  usbip_pack_pdu (&h, a, USBIP_CMD_SUBMIT, 1);
  wire (&h);
  usbip_pack_pdu (&h, b, USBIP_CMD_SUBMIT, 0);

  unsigned int want = a->transfer_flags & MAPPED_URB_FLAGS & ~URB_NO_TRANSFER_DMA_MAP;
  HEGEL_ASSERT (b->transfer_flags == want, "flags 0x%x -> 0x%x, expected 0x%x",
                a->transfer_flags, b->transfer_flags, want);
  HEGEL_ASSERT (b->transfer_buffer_length == a->transfer_buffer_length, "length changed");
  HEGEL_ASSERT (b->start_frame == a->start_frame, "start_frame changed");
  HEGEL_ASSERT (b->number_of_packets == a->number_of_packets, "number_of_packets changed");
  HEGEL_ASSERT (b->interval == a->interval, "interval changed");
  free_urb (a);
  free_urb (b);
}

static void test_flag_maps (hegel_testcase *tc)
{
  unsigned int f = (unsigned int)hegel_draw_u64 (tc, 0, UINT32_MAX);
  unsigned int u = urb_to_usbip (f);
  unsigned int back = usbip_to_urb (u);
  HEGEL_ASSERT (back == (f & MAPPED_URB_FLAGS), "urb 0x%x -> usbip 0x%x -> urb 0x%x", f, u, back);
  /* The wire values are the uapi constants. */
  HEGEL_ASSERT (!!(u & USBIP_URB_SHORT_NOT_OK) == !!(f & URB_SHORT_NOT_OK), "SHORT_NOT_OK");
  HEGEL_ASSERT (!!(u & USBIP_URB_ZERO_PACKET) == !!(f & URB_ZERO_PACKET), "ZERO_PACKET");
  HEGEL_ASSERT (!!(u & USBIP_URB_DIR_IN) == !!(f & URB_DIR_IN), "DIR_IN");
  HEGEL_ASSERT (!!(u & USBIP_URB_ISO_ASAP) == !!(f & URB_ISO_ASAP), "ISO_ASAP");
  unsigned int w = (unsigned int)hegel_draw_u64 (tc, 0, UINT32_MAX);
  unsigned int wu = usbip_to_urb (w);
  HEGEL_ASSERT ((wu & ~MAPPED_URB_FLAGS) == 0, "usbip flags 0x%x produced unknown urb bits 0x%x",
                w, wu & ~MAPPED_URB_FLAGS);
  HEGEL_ASSERT (urb_to_usbip (wu) == (w & urb_to_usbip (MAPPED_URB_FLAGS)),
                "usbip 0x%x -> urb 0x%x -> usbip 0x%x", w, wu, urb_to_usbip (wu));
}

static void test_ret_submit (hegel_testcase *tc)
{
  int submitted = hegel_draw_int (tc, 0, USBIP_MAX_ISO_PACKETS);
  struct urb *a = alloc_urb (0, 0), *b = alloc_urb (submitted, 0);
  a->status = HEGEL_DRAW_INT ();
  a->actual_length = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  a->start_frame = HEGEL_DRAW_INT ();
  int mode = hegel_draw_int (tc, 0, 2);
  a->number_of_packets = mode == 0 ? hegel_draw_int (tc, 0, submitted)
                       : mode == 1 ? HEGEL_DRAW_INT ()
                       : hegel_draw_int (tc, INT32_MIN, -1);
  a->error_count = HEGEL_DRAW_INT ();
  char buf[128];
  snprintf (buf, sizeof buf, "submitted=%d sent np=%d status=%d al=%u", submitted,
            a->number_of_packets, a->status, a->actual_length);
  hegel_note (tc, buf);

  struct usbip_header h;
  memset (&h, 0, sizeof h);
  h.base.command = USBIP_RET_SUBMIT;
  usbip_pack_pdu (&h, a, USBIP_RET_SUBMIT, 1);
  wire (&h);
  usbip_pack_pdu (&h, b, USBIP_RET_SUBMIT, 0);

  HEGEL_ASSERT (b->status == a->status, "status changed");
  HEGEL_ASSERT (b->actual_length == a->actual_length, "actual_length changed");
  HEGEL_ASSERT (b->start_frame == a->start_frame, "start_frame changed");
  HEGEL_ASSERT (b->error_count == a->error_count, "error_count changed");
  HEGEL_ASSERT (b->number_of_packets >= 0 && b->number_of_packets <= submitted,
                "number_of_packets %d after unpack, URB holds %d", b->number_of_packets, submitted);
  if (a->number_of_packets >= 0 && a->number_of_packets <= submitted)
    HEGEL_ASSERT (b->number_of_packets == a->number_of_packets, "valid np %d became %d",
                  a->number_of_packets, b->number_of_packets);
  else
    HEGEL_ASSERT (b->number_of_packets == 0, "invalid np %d became %d", a->number_of_packets,
                  b->number_of_packets);
  free_urb (a);
  free_urb (b);
}

static void test_unknown_cmd (hegel_testcase *tc)
{
  u32 cmd = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
  hegel_assume (tc, cmd != USBIP_CMD_SUBMIT && cmd != USBIP_RET_SUBMIT);
  struct urb *b = alloc_urb (2, 16);
  b->status = 7; b->actual_length = 3; b->transfer_flags = 0x41;
  struct urb snap = *b;
  struct usbip_header h;
  hegel_draw_bytes (tc, sizeof h, sizeof h, (uint8_t *)&h, sizeof h);
  usbip_pack_pdu (&h, b, (int)cmd, HEGEL_DRAW_BOOL ());
  HEGEL_ASSERT (memcmp (&snap, b, sizeof snap) == 0, "unknown command 0x%x changed the urb", cmd);
  free_urb (b);
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_cmd_submit, 1000);
  rc |= hegel_run_test_result_n (test_flag_maps, 1000);
  rc |= hegel_run_test_result_n (test_ret_submit, 1000);
  rc |= hegel_run_test_result_n (test_unknown_cmd, 300);
  return rc;
}
