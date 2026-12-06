/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* filename__read_str (tools/lib/api/fs/fs.c) on 7-bit content (NUL bytes
** included), lengths across the 128-byte io buffer and staging buffer: the
** same roundtrip property as test_fs_read_str.c with the signed-char issue
** out of the way, so a failure here is a different bug (sizes, refills,
** embedded NULs, the empty file).
** Property: err == 0, *sizep == file size, bytes equal, NUL after them. */
#include "h24_util.h"
#include "fs/fs.c"

#define MAXLEN 2100

static void test_read_str_ascii (hegel_testcase *tc)
{
  uint8_t *data = hegel_alloc (tc, MAXLEN);
  int len = hegel_draw_bytes (tc, 0, MAXLEN, data, MAXLEN);
  char path[128], note[48];
  char *buf = NULL;
  size_t size = (size_t) -1;
  int err, i;

  for (i = 0; i < len; i++)
    data[i] &= 0x7f;
  h24_path (path, sizeof path, "ascii");
  h24_write_file (path, data, (size_t) len);
  snprintf (note, sizeof note, "len=%d", len);
  hegel_note (tc, note);

  err = filename__read_str (path, &buf, &size);
  HEGEL_ASSERT (err == 0, "read_str returned %d", err);
  HEGEL_ASSERT (buf != NULL, "buf NULL with err 0");
  HEGEL_ASSERT (size == (size_t) len, "size %zu, file has %d bytes", size, len);
  HEGEL_ASSERT (memcmp (buf, data, (size_t) len) == 0, "content differs from the file");
  HEGEL_ASSERT (buf[len] == '\0', "not NUL-terminated");
  free (buf);

  /* a missing file is -errno, buffer untouched semantics aside */
  {
    char missing[160];
    h24_path (missing, sizeof missing, "does-not-exist");
    buf = NULL;
    err = filename__read_str (missing, &buf, &size);
    HEGEL_ASSERT (err == -ENOENT, "missing file returned %d, expected -ENOENT", err);
  }
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_read_str_ascii, 1000);
}
