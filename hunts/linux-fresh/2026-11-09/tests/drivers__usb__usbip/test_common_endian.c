/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* usbip_header_correct_endian (usbip_common.c).  Properties:
**   1. round trip: send then receive restores every byte of the 48-byte
**      header, for each of the four commands and for unknown commands;
**   2. wire format: after "send", the basic header is five big-endian u32
**      (command, seqnum, devid, direction, ep) and the command-specific
**      fields are big-endian at their documented offsets;
**   3. an unknown command converts only the basic header and leaves the
**      20 bytes of the union untouched (both ways);
**   4. the receive side dispatches on the converted command: a header
**      built on the wire (big-endian bytes) decodes to the native values. */
#include "hegel_c.h"
#include "usbip_common.c"
#include "usbip_event.c"
#include "common_gen.h"

_Static_assert (sizeof (struct usbip_header) == 48, "usbip_header is 48 bytes on the wire");

static u32 draw_command (hegel_testcase *tc)
{
  if (hegel_draw_int (tc, 0, 4) > 0)
    return (u32)hegel_draw_int (tc, USBIP_CMD_SUBMIT, USBIP_RET_UNLINK);
  return (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
}

/* How many u32 words of the union a command's header converts. */
static int union_words (u32 cmd)
{
  switch (cmd) {
  case USBIP_CMD_SUBMIT: return 5;  /* + 8 setup bytes, not converted */
  case USBIP_RET_SUBMIT: return 5;
  case USBIP_CMD_UNLINK: return 1;
  case USBIP_RET_UNLINK: return 1;
  default: return 0;
  }
}

static void test_roundtrip (hegel_testcase *tc)
{
  struct usbip_header h, orig;
  u32 cmd = draw_command (tc);
  hegel_draw_bytes (tc, sizeof h, sizeof h, (uint8_t *)&h, sizeof h);
  h.base.command = cmd;
  memcpy (&orig, &h, sizeof h);
  char buf[64];
  snprintf (buf, sizeof buf, "command=0x%x", cmd);
  hegel_note (tc, buf);

  usbip_header_correct_endian (&h, 1);
  /* 2: wire format */
  const u8 *w = (const u8 *)&h;
  HEGEL_ASSERT (get_be32 (w + 0) == orig.base.command, "command not big-endian on the wire");
  HEGEL_ASSERT (get_be32 (w + 4) == orig.base.seqnum, "seqnum not big-endian on the wire");
  HEGEL_ASSERT (get_be32 (w + 8) == orig.base.devid, "devid not big-endian on the wire");
  HEGEL_ASSERT (get_be32 (w + 12) == orig.base.direction, "direction not big-endian");
  HEGEL_ASSERT (get_be32 (w + 16) == orig.base.ep, "ep not big-endian on the wire");
  const u8 *ow = (const u8 *)&orig;
  int nw = union_words (cmd);
  for (int i = 0; i < 5; i++) {
    u32 native;
    memcpy (&native, ow + 20 + 4 * i, 4);
    if (i < nw)
      HEGEL_ASSERT (get_be32 (w + 20 + 4 * i) == native, "union word %d not big-endian (cmd 0x%x)",
                    i, cmd);
    else
      HEGEL_ASSERT (memcmp (w + 20 + 4 * i, ow + 20 + 4 * i, 4) == 0,
                    "union word %d changed although cmd 0x%x has no such field", i, cmd);
  }
  HEGEL_ASSERT (memcmp (w + 40, ow + 40, 8) == 0, "setup / trailing bytes changed on send");

  /* 1: back */
  usbip_header_correct_endian (&h, 0);
  HEGEL_ASSERT (memcmp (&h, &orig, sizeof h) == 0, "send+receive did not restore the header (cmd 0x%x)",
                cmd);
}

static void test_decode_wire (hegel_testcase *tc)
{
  /* Build the header the way a peer puts it on the wire. */
  u8 w[48];
  hegel_draw_bytes (tc, 48, 48, w, 48);
  u32 cmd = draw_command (tc);
  put_be32 (w, cmd);
  u8 copy[48];
  memcpy (copy, w, 48);
  struct usbip_header h;
  memcpy (&h, w, 48);
  usbip_header_correct_endian (&h, 0);
  HEGEL_ASSERT (h.base.command == cmd, "command decoded as 0x%x, sent 0x%x", h.base.command, cmd);
  HEGEL_ASSERT (h.base.seqnum == get_be32 (copy + 4), "seqnum decoded wrong");
  int nw = union_words (cmd);
  const u8 *hw = (const u8 *)&h;
  for (int i = 0; i < 5; i++) {
    u32 got;
    memcpy (&got, hw + 20 + 4 * i, 4);
    if (i < nw)
      HEGEL_ASSERT (got == get_be32 (copy + 20 + 4 * i), "union word %d decoded wrong (cmd 0x%x)",
                    i, cmd);
    else
      HEGEL_ASSERT (memcmp (hw + 20 + 4 * i, copy + 20 + 4 * i, 4) == 0,
                    "union word %d changed on receive (cmd 0x%x)", i, cmd);
  }
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_roundtrip, 1000);
  rc |= hegel_run_test_result_n (test_decode_wire, 1000);
  return rc;
}
