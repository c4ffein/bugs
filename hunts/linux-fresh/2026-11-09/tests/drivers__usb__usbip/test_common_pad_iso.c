/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* usbip_pad_iso (usbip_common.c): on the client, the frames of an iso IN
** transfer arrive packed back to back (actual_length bytes each); pad_iso
** moves each one to its frame offset.  Differential against a model:
**   1. valid layouts (increasing, non-overlapping frames inside the buffer,
**      actual <= length, frame 0 at offset 0): afterwards every frame's
**      actual_length bytes sit at its offset and equal what was sent;
**   2. the same with frame 0 at a non-zero offset (the URB API allows any
**      offsets): frame 0's data must land at its offset too;
**   3. arbitrary descriptors (as a hostile server may send): no access
**      outside the transfer buffer (ASan), whatever the values;
**   4. non-iso pipes, np == 0 or actual_length == 0 leave the buffer alone. */
#include "hegel_c.h"
#include "usbip_common.c"
#include "usbip_event.c"
#include "common_gen.h"

typedef struct { int np; u32 tbl; u32 off[64], len[64], act[64]; } layout;

/* Increasing, non-overlapping frames; offset0 chosen by the caller's mode. */
static int gen_layout (hegel_testcase *tc, layout *L, int first_at_zero)
{
  L->np = hegel_draw_int (tc, 1, 64);
  u32 pos = first_at_zero ? 0 : (u32)hegel_draw_int (tc, 1, 64);
  for (int i = 0; i < L->np; i++) {
    if (i > 0)
      pos += (u32)hegel_draw_int (tc, 0, 16);     /* gap */
    L->off[i] = pos;
    L->len[i] = (u32)hegel_draw_int (tc, 0, 64);
    L->act[i] = L->len[i] ? (u32)hegel_draw_int (tc, 0, (int)L->len[i]) : 0;
    pos += L->len[i];
  }
  L->tbl = pos + (u32)hegel_draw_int (tc, 0, 32);
  return 1;
}

static void check_layout (hegel_testcase *tc, int first_at_zero)
{
  layout L;
  gen_layout (tc, &L, first_at_zero);
  u32 total = 0;
  for (int i = 0; i < L.np; i++) total += L.act[i];
  hegel_assume (tc, L.tbl > 0);
  struct urb *u = alloc_urb (L.np, L.tbl);
  u->pipe = make_pipe (PIPE_ISOCHRONOUS, 1, 2, 1);
  u->actual_length = total;
  u8 *packed = calloc (1, total + 1);
  for (u32 k = 0; k < total; k++) packed[k] = (u8)(k * 7 + 1);
  memset (u->transfer_buffer, 0, L.tbl);
  memcpy (u->transfer_buffer, packed, total);
  for (int i = 0; i < L.np; i++) {
    u->iso_frame_desc[i].offset = L.off[i];
    u->iso_frame_desc[i].length = L.len[i];
    u->iso_frame_desc[i].actual_length = L.act[i];
  }
  char note[96];
  snprintf (note, sizeof note, "np=%d tbl=%u packed=%u off0=%u", L.np, L.tbl, total, L.off[0]);
  hegel_note (tc, note);
  struct usbip_device *ud = alloc_ud (USBIP_VHCI);

  usbip_pad_iso (ud, u);

  const u8 *buf = u->transfer_buffer;
  u32 src = 0;
  for (int i = 0; i < L.np; i++) {
    HEGEL_ASSERT (memcmp (buf + L.off[i], packed + src, L.act[i]) == 0,
                  "frame %d (offset %u, %u bytes, packed at %u) not where it belongs",
                  i, L.off[i], L.act[i], src);
    src += L.act[i];
  }
  free (packed);
  free (ud);
  free_urb (u);
}

static void test_layout_first_at_zero (hegel_testcase *tc) { check_layout (tc, 1); }
static void test_layout_first_offset (hegel_testcase *tc)  { check_layout (tc, 0); }

static void test_hostile (hegel_testcase *tc)
{
  int np = hegel_draw_int (tc, 1, 32);
  u32 tbl = (u32)hegel_draw_int (tc, 1, 512);
  struct urb *u = alloc_urb (np, tbl);
  u->pipe = make_pipe (PIPE_ISOCHRONOUS, 1, 2, 1);
  u->actual_length = (u32)hegel_draw_int (tc, 0, (int)tbl);
  for (int i = 0; i < np; i++) {
    int wide = hegel_draw_int (tc, 0, 3) == 0;
    u->iso_frame_desc[i].offset = wide ? (u32)hegel_draw_u64 (tc, 0, UINT32_MAX)
                                       : (u32)hegel_draw_int (tc, 0, (int)tbl + 8);
    u->iso_frame_desc[i].actual_length = wide ? (u32)hegel_draw_u64 (tc, 0, UINT32_MAX)
                                              : (u32)hegel_draw_int (tc, 0, (int)tbl + 8);
  }
  char note[64];
  snprintf (note, sizeof note, "np=%d tbl=%u actual=%u", np, tbl, u->actual_length);
  hegel_note (tc, note);
  struct usbip_device *ud = alloc_ud (USBIP_VHCI);
  usbip_pad_iso (ud, u);              /* ASan is the oracle */
  free (ud);
  free_urb (u);
}

static void test_noop_cases (hegel_testcase *tc)
{
  int which = hegel_draw_int (tc, 0, 2);
  int np = which == 1 ? 0 : hegel_draw_int (tc, 1, 8);
  struct urb *u = alloc_urb (np > 0 ? np : 1, 256);
  u->number_of_packets = np;
  u->pipe = make_pipe (which == 0 ? hegel_draw_int (tc, PIPE_INTERRUPT, PIPE_BULK)
                                  : PIPE_ISOCHRONOUS, 1, 2, 1);
  u->actual_length = which == 2 ? 0 : (u32)hegel_draw_int (tc, 1, 255);
  for (int i = 0; i < np; i++) {
    u->iso_frame_desc[i].offset = (u32)hegel_draw_int (tc, 0, 200);
    u->iso_frame_desc[i].actual_length = (u32)hegel_draw_int (tc, 0, 50);
  }
  u8 before[256];
  hegel_draw_bytes (tc, 256, 256, before, 256);
  memcpy (u->transfer_buffer, before, 256);
  struct usbip_device *ud = alloc_ud (USBIP_VHCI);
  usbip_pad_iso (ud, u);
  HEGEL_ASSERT (memcmp (u->transfer_buffer, before, 256) == 0, "case %d changed the buffer", which);
  free (ud);
  free_urb (u);
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_layout_first_at_zero, 1000);
  rc |= hegel_run_test_result_n (test_layout_first_offset, 1000);
  rc |= hegel_run_test_result_n (test_hostile, 1000);
  rc |= hegel_run_test_result_n (test_noop_cases, 300);
  return rc;
}
