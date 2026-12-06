/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* filename__read_ull (base 0: decimal, 0x hex, 0 octal) and
** filename__read_xll (base 16, optional 0x) of tools/lib/api/fs/fs.c, and
** their sysfs__ wrappers.  Kernel-doc: "Parses @value out of @filename with
** strtoull".
** Property: a file holding v (any u64 below ULLONG_MAX, which the helpers
** reserve as their overflow marker) printed in any notation the base
** accepts, with optional leading blanks and a trailing newline, reads back
** as v with err == 0. */
#include "h24_util.h"
#include "fs/fs.c"
#include <inttypes.h>

static void test_ull_roundtrip (hegel_testcase *tc)
{
  unsigned long long v = hegel_draw_u64 (tc, 0, UINT64_MAX - 1);
  int xll = hegel_draw_bool (tc);
  int fmt = hegel_draw_int (tc, 0, xll ? 2 : 3);
  int blanks = hegel_draw_int (tc, 0, 3);
  int nl = hegel_draw_bool (tc);
  int via_sysfs = hegel_draw_bool (tc);
  unsigned long long got = 12345;
  char path[128], text[64], note[128];
  int tl = 0, err;

  tl += snprintf (text + tl, sizeof text - tl, "%.*s", blanks, "   ");
  if (xll) {
    static const char *f[] = { "%llx", "0x%llx", "%llX" };
    tl += snprintf (text + tl, sizeof text - tl, f[fmt], v);
  } else {
    static const char *f[] = { "%llu", "0x%llx", "0X%llX", "0%llo" };
    tl += snprintf (text + tl, sizeof text - tl, f[fmt], v);
  }
  if (nl)
    text[tl++] = '\n';
  text[tl] = '\0';

  h24_path (path, sizeof path, "ull");
  h24_write_file (path, text, (size_t) tl);
  snprintf (note, sizeof note, "xll=%d sysfs=%d text='%s'", xll, via_sysfs, text);
  hegel_note (tc, note);

  if (xll)
    err = via_sysfs ? sysfs__read_xll ("ull", &got) : filename__read_xll (path, &got);
  else
    err = via_sysfs ? sysfs__read_ull ("ull", &got) : filename__read_ull (path, &got);
  HEGEL_ASSERT (err == 0, "read returned %d for '%s'", err, text);
  HEGEL_ASSERT (got == v, "read %llu, file holds %llu ('%s')", got, v, text);
}

int main (void)
{
  h24_base_init ();
  setenv ("SYSFS_PATH", h24_base, 1);
  return h24_run (test_ull_roundtrip, 1000);
}
