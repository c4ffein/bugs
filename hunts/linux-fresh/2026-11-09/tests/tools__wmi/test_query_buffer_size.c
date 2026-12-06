/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Contract of query_buffer_size(): EXIT_SUCCESS means *buffer_size holds the
** u64 the device node returned; anything else is an error.
**
**   node absent            -> non-zero return
**   node yields >= 8 bytes -> EXIT_SUCCESS, *size == first 8 bytes (host order)
**   node yields  < 8 bytes -> must not report EXIT_SUCCESS with a partly
**                             written or untouched *size
**
** The function ignores fread()'s result, so a short read returns
** EXIT_SUCCESS with whatever the caller had in *size, low bytes overwritten.
** (main() pre-zeroes it and rejects 0, but a 1..7-byte read gives a small
** non-zero size, and main() then mallocs that many bytes: see
** test_main_small_size.c.) */
#define WMI_SAFE_SPRINTF 1
#include "wmi_fake.h"
#include "dell-smbios-example.c"
#undef main
#undef printf

static void test_size (hegel_testcase *tc)
{
  static uint8_t dev[16];
  int present = hegel_draw_int (tc, 0, 7) != 0;
  int n = hegel_draw_bytes (tc, 0, 16, dev, sizeof dev);
  uint64_t before = hegel_draw_bool (tc) ? 0 : hegel_draw_u64 (tc, 0, UINT64_MAX);

  char note[96];
  snprintf (note, sizeof note, "node present=%d, %d bytes, *size before=%llx", present, n,
            (unsigned long long) before);
  hegel_note (tc, note);

  fake_reset ();
  if (present)
    fake_set_file (&fake.dev, (const char *) dev, (size_t) n);

  __u64 size = before;
  int ret = query_buffer_size (&size);

  if (!present) {
    HEGEL_ASSERT (ret != EXIT_SUCCESS, "absent node: ret=%d", ret);
    HEGEL_ASSERT (size == before, "absent node changed *size");
    return;
  }
  if (n >= 8) {
    uint64_t want;
    memcpy (&want, dev, 8);
    HEGEL_ASSERT (ret == EXIT_SUCCESS, "8+ bytes but ret=%d", ret);
    HEGEL_ASSERT (size == want, "size=%llx, node said %llx", (unsigned long long) size,
                  (unsigned long long) want);
  } else {
    HEGEL_ASSERT (ret != EXIT_SUCCESS, "short read (%d bytes) reported success, size=%llx", n,
                  (unsigned long long) size);
  }
}

int main (void)
{
  hegel_run_test_n (test_size, 1000);
  return 0;
}
