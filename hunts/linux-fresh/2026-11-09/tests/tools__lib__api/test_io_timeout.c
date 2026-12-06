/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* io__fill_buffer's timeout path (tools/lib/api/io.h): with io->timeout_ms
** set, a poll() precedes each read.
** Property 1: a pipe holding data whose writer is closed is read completely
** and exactly (POLLIN|POLLHUP must still read), then -1 / eof.
** Property 2: a pipe whose writer stays open and holds nothing times out:
** -1, io->eof set, errno == ETIMEDOUT.
** Content is 7-bit (the signed-char issue is test_io_get_char.c's). */
#include "h24_util.h"
#include "io.h"

#define MAXLEN 4000 /* < pipe capacity: written before reading, no writer thread */

static void test_timeout (hegel_testcase *tc)
{
  int idle = hegel_draw_bool (tc);
  int timeout = hegel_draw_int (tc, 1, 30);
  unsigned int buf_len = (unsigned) hegel_draw_int (tc, 1, 64);
  char *buf = hegel_alloc (tc, buf_len);
  uint8_t *data = hegel_alloc (tc, MAXLEN);
  int len = 0, p[2], i;
  struct io io;
  char note[96];

  if (!idle) {
    len = hegel_draw_bytes (tc, 0, MAXLEN, data, MAXLEN);
    for (i = 0; i < len; i++)
      data[i] &= 0x7f;
  }
  snprintf (note, sizeof note, "idle=%d timeout=%d buf_len=%u len=%d", idle, timeout, buf_len, len);
  hegel_note (tc, note);

  if (pipe (p)) { hegel_health_fail ("pipe"); return; }
  if (len > 0 && write (p[1], data, (size_t) len) != len) {
    hegel_health_fail ("pipe write");
    return;
  }
  if (!idle)
    close (p[1]);

  io__init (&io, p[0], buf, buf_len);
  io.timeout_ms = timeout;

  for (i = 0; i < len; i++) {
    int ch = io__get_char (&io);
    HEGEL_ASSERT (ch == data[i], "byte %d: got %d, pipe holds %d", i, ch, data[i]);
  }
  errno = 0;
  {
    int ch = io__get_char (&io);
    int e = errno;
    HEGEL_ASSERT (ch == -1, "expected -1 at end, got %d", ch);
    HEGEL_ASSERT (io.eof, "eof not set");
    if (idle)
      HEGEL_ASSERT (e == ETIMEDOUT, "idle pipe: errno %d, expected ETIMEDOUT", e);
  }
  close (p[0]);
  if (idle)
    close (p[1]);
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_timeout, 300);
}
