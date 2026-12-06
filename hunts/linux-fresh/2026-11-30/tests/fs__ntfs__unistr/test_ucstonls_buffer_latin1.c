/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_ucstonls(), NLS-table path, caller's
**            buffer (*@outs not NULL)
** Property:  with a buffer of @outs_len bytes the function writes inside
**            those bytes only: a name whose conversion and terminator fit
**            (len + 1 <= @outs_len) is converted and NUL-terminated, any
**            other gives -ENAMETOOLONG; *@outs is unchanged and nothing is
**            allocated or freed.
** Contract:  fs/ntfs/unistr.c:311 ("@outs_len: length of output string
**            buffer in bytes") and 321-322 (the result does not count "the
**            terminating NULL byte", so the terminator is written too and
**            has to fit).  The function's own utf8 path reads the
**            parameter that way: `if (o >= ns_len)` is -ENAMETOOLONG
**            (unistr.c:356-358).  fs/ntfs/dir.c:628-630 passes the full
**            size of its kmalloc'ed buffer (dir.c:778) as @outs_len.
** Inputs:    @outs_len 1..12, the buffer a heap block of exactly that
**            size; a name of 0..12 units in U+0001..U+00FF (one byte each
**            in the default table), heap block of exactly ins_len units.
** Would catch: the terminator written at index @outs_len when the
**            conversion fills the buffer exactly (ASan: 1-byte heap
**            overflow); the caller's buffer freed on the error path.
** Expected:  red?  Reading the source: the loop at unistr.c:363-386 lets
**            uni2char fill all ns_len bytes (it is handed ns_len - o), and
**            `ns[o] = 0` at 388 then stores at ns[ns_len] with no check on
**            this path.  Expected ASan report: heap-buffer-overflow, WRITE
**            of size 1, zero bytes after the buffer, for a name of exactly
**            @outs_len convertible units.
** Artifact risk: NOT reachable from the tree as it stands.  The only
**            caller with its own buffer is readdir (dir.c:628): 1531 bytes
**            for at most 255 units, and no NLS table writes 6 bytes per
**            unit.  A red here is a defect of the function against its
**            documented parameter, to be reported as hardening, not as a
**            live overflow. */
#include "common.h"

static void test_ucstonls_buffer_latin1 (hegel_testcase *tc)
{
  int            outs_len = hegel_draw_int (tc, 1, 12);
  int            len = hegel_draw_int (tc, 0, 12);
  uint16_t      *u = hegel_alloc (tc, ((size_t) len + 1) * sizeof (uint16_t));
  int            i, r;
  __le16        *ins;
  unsigned char *buf, *out;
  char           note[96];

  for (i = 0; i < len; i++)
    u[i] = (uint16_t) hegel_draw_int (tc, 0x01, 0xff);

  snprintf (note, sizeof note, "outs_len=%d ins_len=%d", outs_len, len);
  hegel_note (tc, note);
  hunt_note_units (tc, "name", u, (uint32_t) len);

  ins = hunt_exact_copy (u, (size_t) len * sizeof (uint16_t));
  buf = malloc ((size_t) outs_len);
  if (!buf)
    hegel_health_fail ("host malloc failed");
  memset (buf, 0xA5, (size_t) outs_len);
  out = buf;

  HEGEL_ASSERT_EQ (hunt_nlive, 0, "allocations live before the call");
  hunt_alloc_reset (-1);
  r = ntfs_ucstonls (&hunt_vol_latin1, ins, len, &out, outs_len);

  if (len < outs_len) {
    HEGEL_ASSERT_EQ (r, len, "bytes for %d units in a buffer of %d", len, outs_len);
    for (i = 0; i < len; i++)
      HEGEL_ASSERT_EQ (buf[i], u[i], "byte %d of the converted name", i);
    HEGEL_ASSERT_EQ (buf[len], 0, "terminator after %d bytes", len);
  } else {
    HEGEL_ASSERT_EQ (r, -ENAMETOOLONG,
                     "%d bytes and a terminator do not fit in %d", len, outs_len);
  }
  HEGEL_ASSERT (out == buf, "*outs changed although the caller supplied the buffer");
  HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks allocated although the caller supplied the buffer");

  free (buf);
  free (ins);
}

int main (void)
{
  hegel_run_test_n (test_ucstonls_buffer_latin1, 1000);
  return 0;
}
