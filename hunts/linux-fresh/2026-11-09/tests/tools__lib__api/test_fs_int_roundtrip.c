/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Integer file helpers of tools/lib/api/fs/fs.c:
**  - filename__write_int / sysfs__write_int then filename__read_int /
**    sysfs__read_int / sysctl__read_int give back the value, for every int;
**  - files written the way sysfs/procfs print ints ("%d\n", leading blanks,
**    explicit '+') read back as that value;
**  - an empty file is an error (-1), not a silent 0.
** Writes target a freshly truncated file (the helpers open O_WRONLY without
** O_TRUNC, which is right for sysfs attributes). */
#include "h24_util.h"
#include "fs/fs.c"

static void test_int_roundtrip (hegel_testcase *tc)
{
  int v = hegel_draw_int (tc, INT_MIN, INT_MAX);
  int how = hegel_draw_int (tc, 0, 4);
  char path[128], text[64], note[96];
  int got = 0x5a5a5a5a, err, tl;

  h24_path (path, sizeof path, "sys/kv"); /* sysctl__read_int reads <procfs>/sys/<name> */
  h24_write_file (path, "", 0);
  snprintf (note, sizeof note, "v=%d how=%d", v, how);
  hegel_note (tc, note);

  switch (how) {
  case 0:
    err = filename__write_int (path, v);
    HEGEL_ASSERT (err == 0, "filename__write_int returned %d", err);
    break;
  case 1:
    err = sysfs__write_int ("sys/kv", v);
    HEGEL_ASSERT (err == 0, "sysfs__write_int returned %d", err);
    break;
  case 2:
    tl = snprintf (text, sizeof text, "%d\n", v);
    h24_write_file (path, text, (size_t) tl);
    break;
  case 3:
    tl = snprintf (text, sizeof text, "   \t%+d \n", v);
    h24_write_file (path, text, (size_t) tl);
    break;
  case 4:
    /* empty file stays empty */
    break;
  }

  {
    int reader = hegel_draw_int (tc, 0, 2);
    if (reader == 0)
      err = filename__read_int (path, &got);
    else if (reader == 1)
      err = sysfs__read_int ("sys/kv", &got);
    else
      err = sysctl__read_int ("kv", &got);
    if (how == 4) {
      HEGEL_ASSERT (err != 0, "empty file: reader %d returned 0 (value %d)", reader, got);
    } else {
      HEGEL_ASSERT (err == 0, "reader %d returned %d", reader, err);
      HEGEL_ASSERT (got == v, "reader %d: read %d, wrote %d", reader, got, v);
    }
  }
}

int main (void)
{
  char sys[96];
  h24_base_init ();
  snprintf (sys, sizeof sys, "%s/sys", h24_base);
  mkdir (sys, 0755);
  setenv ("SYSFS_PATH", h24_base, 1);
  setenv ("PROCFS_PATH", h24_base, 1);
  return h24_run (test_int_roundtrip, 1000);
}
