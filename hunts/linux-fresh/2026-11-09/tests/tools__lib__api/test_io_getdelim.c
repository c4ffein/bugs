/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* io__getdelim / io__getline (tools/lib/api/io.h): "Read up to and including
** the first delim."  Content is 7-bit (0..127) so the signed-char issue
** covered by test_io_get_char.c does not mask what this test checks: the
** 128-byte staging buffer flush/realloc logic, refills of the io buffer at
** every alignment, and the returned length / NUL termination.
**
** Property: repeatedly calling io__getdelim splits the file into exactly the
** model's records: each record is the bytes up to and including the next
** delim (the last may lack it), the return value equals *line_len_out and the
** record length, line[len] == '\0', and once the file is consumed the call
** returns 0.  Concatenating the records gives back the file. */
#include "h24_util.h"
#include "io.h"

#define MAXLEN 1200

static void test_getdelim (hegel_testcase *tc)
{
  uint8_t *raw = hegel_alloc (tc, MAXLEN);
  int use_getline = hegel_draw_bool (tc);
  int delim = use_getline ? '\n' : hegel_draw_int (tc, 0, 127);
  int len = hegel_draw_bytes (tc, 0, MAXLEN, raw, MAXLEN);
  unsigned int buf_len = (unsigned) hegel_draw_int (tc, 1, 200);
  char *buf = hegel_alloc (tc, buf_len);
  char *data = hegel_alloc (tc, MAXLEN + 1);
  char path[128], note[160];
  struct io io;
  char *line = NULL;
  size_t line_len = 0;
  int fd, pos = 0, calls = 0, i;

  /* Map bytes to 7-bit content; about one byte in eight is the delimiter. */
  for (i = 0; i < len; i++)
    data[i] = ((raw[i] & 0xE0) == 0xE0) ? (char) delim : (char) (raw[i] & 0x7f);

  h24_path (path, sizeof path, "lines");
  h24_write_file (path, data, (size_t) len);
  snprintf (note, sizeof note, "len=%d delim=%d buf_len=%u getline=%d",
            len, delim, buf_len, use_getline);
  hegel_note (tc, note);

  fd = open (path, O_RDONLY);
  if (fd < 0) { hegel_health_fail ("open"); return; }
  io__init (&io, fd, buf, buf_len);

  for (;;) {
    ssize_t ret;
    int exp_len = 0;

    HEGEL_ASSERT (calls <= len + 1, "io__getdelim did not stop after %d calls", calls);
    calls++;
    ret = use_getline ? io__getline (&io, &line, &line_len)
                      : io__getdelim (&io, &line, &line_len, delim);
    HEGEL_ASSERT (ret >= 0, "io__getdelim returned %zd at offset %d", ret, pos);
    HEGEL_ASSERT (line != NULL, "line is NULL after successful call");
    HEGEL_ASSERT ((size_t) ret == line_len,
                  "return %zd != *line_len_out %zu", ret, line_len);
    HEGEL_ASSERT (line[ret] == '\0', "record not NUL-terminated at %zd", ret);

    /* Model record starting at pos. */
    while (pos + exp_len < len) {
      exp_len++;
      if ((unsigned char) data[pos + exp_len - 1] == (unsigned) delim)
        break;
    }
    HEGEL_ASSERT (ret == exp_len,
                  "record at offset %d: length %zd, model says %d", pos, ret, exp_len);
    HEGEL_ASSERT (memcmp (line, data + pos, (size_t) exp_len) == 0,
                  "record at offset %d (len %d) differs from file content", pos, exp_len);
    if (ret == 0)
      break;
    pos += exp_len;
  }
  HEGEL_ASSERT (pos == len, "consumed %d of %d bytes", pos, len);
  free (line);
  close (fd);
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_getdelim, 1000);
}
