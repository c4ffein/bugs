/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* filename__read_str / sysfs__read_str / procfs__read_str
** (tools/lib/api/fs/fs.c) read a whole file: io__getdelim with delim -1,
** i.e. "until EOF".  Because io__get_char returns signed chars, a byte 0xff
** (== -1 == the delim) or any byte >= 0x80 (negative == "EOF") ends the
** read early, so binary or UTF-8 sysfs/procfs content comes back truncated
** with err == 0.
** Property: for arbitrary file content, err == 0, *sizep == file size and
** the buffer holds the file's bytes followed by '\0'.  The three entry
** points are exercised (SYSFS_PATH / PROCFS_PATH point at the scratch dir). */
#include "h24_util.h"
#include "fs/fs.c"

#define MAXLEN 700

static void test_read_str (hegel_testcase *tc)
{
  uint8_t *data = hegel_alloc (tc, MAXLEN);
  int len = hegel_draw_bytes (tc, 0, MAXLEN, data, MAXLEN);
  int api = hegel_draw_int (tc, 0, 2);
  char path[128], note[96];
  char *buf = (char *) 0x1;
  size_t size = (size_t) -1;
  int err;

  h24_path (path, sizeof path, "str");
  h24_write_file (path, data, (size_t) len);
  snprintf (note, sizeof note, "len=%d api=%d", len, api);
  hegel_note (tc, note);

  if (api == 0)
    err = filename__read_str (path, &buf, &size);
  else if (api == 1)
    err = sysfs__read_str ("str", &buf, &size);
  else
    err = procfs__read_str ("str", &buf, &size);

  HEGEL_ASSERT (err == 0, "read_str returned %d", err);
  HEGEL_ASSERT (buf != NULL, "buf NULL with err 0");
  HEGEL_ASSERT (size == (size_t) len, "size %zu, file has %d bytes", size, len);
  HEGEL_ASSERT (memcmp (buf, data, (size_t) len) == 0, "content differs from the file");
  HEGEL_ASSERT (buf[len] == '\0', "not NUL-terminated");
  free (buf);
}

int main (void)
{
  h24_base_init ();
  setenv ("SYSFS_PATH", h24_base, 1);
  setenv ("PROCFS_PATH", h24_base, 1);
  return h24_run (test_read_str, 1000);
}
