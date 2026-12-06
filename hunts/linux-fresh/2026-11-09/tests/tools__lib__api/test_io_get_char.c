/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* io__get_char (tools/lib/api/io.h) claims "similar semantics to fgetc":
** every byte of the file comes back as a value in 0..255, and only the end
** of the file (or an error) yields a negative value.  The buffer is a plain
** `char *`, so on targets where char is signed a byte >= 0x80 comes back
** negative and is indistinguishable from EOF for every caller that tests
** `ch < 0` (io__getdelim, io__get_hex, io__get_dec, filename__read_str).
**
** Property: reading a file of arbitrary bytes, with any buffer size, returns
** each byte as (unsigned char) value, then -1 with io->eof set. */
#include "h24_util.h"
#include "io.h"

#define MAXLEN 600

static void test_get_char (hegel_testcase *tc)
{
  uint8_t *data = hegel_alloc (tc, MAXLEN);
  int len = hegel_draw_bytes (tc, 0, MAXLEN, data, MAXLEN);
  unsigned int buf_len = (unsigned) hegel_draw_int (tc, 1, 64);
  char *buf = hegel_alloc (tc, buf_len);
  char path[128], note[128];
  struct io io;
  int fd, i;

  h24_path (path, sizeof path, "bytes");
  h24_write_file (path, data, (size_t) len);
  snprintf (note, sizeof note, "len=%d buf_len=%u", len, buf_len);
  hegel_note (tc, note);

  fd = open (path, O_RDONLY);
  if (fd < 0) { hegel_health_fail ("open"); return; }
  io__init (&io, fd, buf, buf_len);

  for (i = 0; i < len; i++) {
    int ch = io__get_char (&io);
    if (ch != (int) data[i])
      close (fd);
    HEGEL_ASSERT (ch == (int) data[i],
                  "byte %d: io__get_char returned %d, file holds 0x%02x (%d)",
                  i, ch, data[i], data[i]);
  }
  {
    int ch = io__get_char (&io);
    close (fd);
    HEGEL_ASSERT (ch == -1, "after %d bytes expected EOF (-1), got %d", len, ch);
    HEGEL_ASSERT (io.eof, "EOF returned but io.eof not set");
  }
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_get_char, 1000);
}
