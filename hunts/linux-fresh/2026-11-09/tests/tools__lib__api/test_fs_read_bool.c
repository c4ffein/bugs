/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* sysfs__read_bool (tools/lib/api/fs/fs.c): the first byte decides —
** '1' 'y' 'Y' -> true, '0' 'n' 'N' -> false, anything else (and an empty
** file) -> -1 with *value untouched; a missing file -> -errno.
** Property: the result matches that table for any file content. */
#include "h24_util.h"
#include "fs/fs.c"

static void test_read_bool (hegel_testcase *tc)
{
  static const char pick[] = "10yYnN tf\n";
  uint8_t data[32];
  int len, ret, exp_ret, missing = hegel_draw_int (tc, 0, 9) == 0;
  bool value = true, exp_val = false; /* true = "untouched" sentinel on error paths */
  char path[128], note[64];

  len = hegel_draw_bytes (tc, 0, sizeof data, data, sizeof data);
  if (len > 0 && hegel_draw_bool (tc))
    data[0] = (uint8_t) pick[hegel_draw_int (tc, 0, (int) sizeof pick - 2)];
  h24_path (path, sizeof path, "b");
  unlink (path);
  if (!missing)
    h24_write_file (path, data, (size_t) len);
  snprintf (note, sizeof note, "missing=%d len=%d first=0x%02x", missing, len,
            len ? data[0] : 0);
  hegel_note (tc, note);

  if (missing)
    exp_ret = -ENOENT;
  else if (len == 0)
    exp_ret = -1;
  else switch (data[0]) {
  case '1': case 'y': case 'Y': exp_ret = 0; exp_val = true; break;
  case '0': case 'n': case 'N': exp_ret = 0; exp_val = false; break;
  default: exp_ret = -1;
  }

  ret = sysfs__read_bool ("b", &value);
  HEGEL_ASSERT (ret == exp_ret, "returned %d, expected %d", ret, exp_ret);
  if (exp_ret == 0)
    HEGEL_ASSERT (value == exp_val, "value %d, expected %d", value, exp_val);
  else
    HEGEL_ASSERT (value == true, "value written on error");
}

int main (void)
{
  h24_base_init ();
  setenv ("SYSFS_PATH", h24_base, 1);
  return h24_run (test_read_bool, 500);
}
