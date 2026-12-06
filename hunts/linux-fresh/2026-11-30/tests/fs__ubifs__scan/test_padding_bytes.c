/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ubifs/scan.c  scan_padding_bytes() (static), and the part
**            of ubifs_scan_a_node() that needs no node check
** Property:  for a buffer of len >= 8 bytes that does not start with the
**            node magic:
**             - scan_padding_bytes (buf, len) is m, the number of leading
**               0xCE bytes counted up to min (28, len), when m is 8, 16 or
**               24, and SCANNED_GARBAGE (0) otherwise;
**             - ubifs_scan_a_node returns SCANNED_EMPTY_SPACE when the first
**               four bytes are 0xFF, and the same as scan_padding_bytes
**               otherwise;
**             - neither reads past buf + len (exact-size heap buffer: ASan).
** Contract:  scan.c:20-27 ("returns the number of padding bytes on success
**            and %SCANNED_GARBAGE on failure"); io.c:312-346 (padding bytes
**            are written only when fewer than UBIFS_PAD_NODE_SZ = 28 bytes
**            are to be padded, and UBIFS pads in multiples of 8); scan.c:65
**            (magic 0xFFFFFFFF is empty space).  ubifs_scan (scan.c:265)
**            and ubifs_recover_leb (recovery.c:637) call with len >= 8.
** Inputs:    len 8..96; a run of 0..len padding bytes, drawn on purpose at
**            0, 1, 7, 8, 9, 15, 16, 17, 23, 24, 25, 27, 28, 29, 32 or
**            anywhere, followed by a byte that is not the padding byte and
**            then arbitrary bytes; or four 0xFF bytes first.
** Would catch: counting past len or past 28; accepting a run that is not a
**            multiple of 8 (the scan position would leave the 8-byte grid);
**            a run of 24 at the very end of the buffer read one byte too
**            far.
** Artifact risk: built with HUNT_NO_IO_C: io.c is not compiled into this
**            test, and the stand-in ubifs_check_node is never reached
**            because no input starts with the node magic.  The model is
**            the three lines in expected_pad () below. */
#define HUNT_NO_IO_C
#include "common.h"

/* Leading padding bytes, at most 28 and at most len; a valid run is 8, 16
** or 24 long. */
static int expected_pad (const uint8_t *buf, int len)
{
  int m = 0;

  while (m < len && m < 28 && buf[m] == UBIFS_PADDING_BYTE)
    m++;
  return (m == 8 || m == 16 || m == 24) ? m : SCANNED_GARBAGE;
}

static void test_padding_bytes (hegel_testcase *tc)
{
  static const int   runs[] = { 0, 1, 7, 8, 9, 15, 16, 17, 23, 24, 25, 27, 28, 29, 32 };
  struct hunt_env *  e = hunt_env_new (tc, false);
  struct ubifs_info *c = &e->c;
  int                quiet = hegel_draw_bool (tc);
  int                len = hegel_draw_int (tc, 8, 96);
  int                offs = 8 * hegel_draw_int (tc, 0, (c->leb_size - 96) / 8);
  int                mode = hegel_draw_int (tc, 0, 2);
  int                run = 0, ret, want;
  uint8_t *          buf;
  char               note[160];

  buf = malloc ((size_t) len);
  if (!buf)
    abort ();
  hegel_draw_bytes (tc, len, len, buf, len);

  if (mode == 2) {              /* erased space first */
    memset (buf, 0xFF, 4);
  } else {
    run = mode == 0 ? runs[hegel_draw_int (tc, 0, 14)] : hegel_draw_int (tc, 0, len);
    if (run > len)
      run = len;
    memset (buf, UBIFS_PADDING_BYTE, (size_t) run);
    if (run < len && buf[run] == UBIFS_PADDING_BYTE)
      buf[run] = 0xCD;          /* the run is exactly `run` bytes long */
  }
  /* a node magic would need the node check, which this test leaves out */
  hegel_assume (tc, hunt_le32 (buf) != UBIFS_NODE_MAGIC);

  snprintf (note, sizeof (note), "len %d, %d padding bytes first, mode %d, offs %d, quiet %d",
            len, run, mode, offs, quiet);
  hegel_note (tc, note);

  want = expected_pad (buf, len);
  ret = scan_padding_bytes (buf, len);
  HEGEL_ASSERT_EQ (ret, want, "scan_padding_bytes, %d padding bytes in a %d-byte buffer", run,
                   len);

  if (hunt_le32 (buf) == 0xFFFFFFFFu)
    want = SCANNED_EMPTY_SPACE;
  ret = ubifs_scan_a_node (c, buf, len, e->lnum, offs, quiet);
  HEGEL_ASSERT_EQ (ret, want, "ubifs_scan_a_node, %d padding bytes in a %d-byte buffer", run,
                   len);
  free (buf);
}

int main (void)
{
  hegel_run_test_n (test_padding_bytes, 3000);
  return 0;
}
