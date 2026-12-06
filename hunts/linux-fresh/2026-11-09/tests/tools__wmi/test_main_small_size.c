/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Robustness: main() must not write past its ioctl buffer, whatever size the
** node reports.  main() mallocs exactly the reported size and then fills
** buffer->length and buffer->std (offsets 0..43 of the packed struct, which
** is sizeof (struct dell_wmi_smbios_buffer) == 52 bytes) with no check that
** the size covers the struct; a short read of the node (1..7 bytes, see
** test_query_buffer_size.c) yields such a size too.  Expected: ASan
** heap-buffer-overflow for sizes below the struct.  The real driver reports
** req_buf_size well above the struct, so this is a missing sanity check in
** the sample rather than a reachable failure on Dell firmware. */
#define WMI_SAFE_SPRINTF 1
#include "wmi_fake.h"
#include "dell-smbios-example.c"
#undef main
#undef printf

static void test_small (hegel_testcase *tc)
{
  static uint64_t size_word;
  int short_read = hegel_draw_bool (tc);
  size_t nbytes = short_read ? (size_t) hegel_draw_int (tc, 1, 7) : 8;
  size_word = (uint64_t) hegel_draw_int (tc, 1, 2 * (int) sizeof (struct dell_wmi_smbios_buffer));
  hegel_assume (tc, nbytes == 8 || (size_word >> (8 * nbytes)) == 0);
  hegel_assume (tc, size_word != 0);

  char note[96];
  snprintf (note, sizeof note, "node yields %zu byte(s), size %llu (struct is %zu)", nbytes,
            (unsigned long long) size_word, sizeof (struct dell_wmi_smbios_buffer));
  hegel_note (tc, note);

  fake_reset ();
  fake_set_file (&fake.dev, (const char *) &size_word, nbytes);
  (void) dell_example_main ();
}

int main (void)
{
  hegel_run_test_n (test_small, 500);
  return 0;
}
