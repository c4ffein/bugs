/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Property: find_token() builds its two sysfs paths without writing past the
** local arrays that hold them, for every 16-bit token id.
**
** The paths are "<46-char tokens dir>/%04x_value" (57 chars + NUL) and
** ".../%04x_location" (60 chars + NUL), stored in char[57] and char[60].
** The checking sprintf from wmi_fake.h fails the case before the write when
** output + NUL exceeds __builtin_object_size of the destination; without it,
** ASan's sprintf interceptor reports the same one-byte stack overflow. */
#include "wmi_fake.h"
#include "dell-smbios-example.c"
#undef main
#undef printf

static void test_path_fits (hegel_testcase *tc)
{
  uint16_t token = (uint16_t) hegel_draw_int (tc, 0, 0xffff);
  char note[64];
  snprintf (note, sizeof note, "token=%04x", token);
  hegel_note (tc, note);

  fake_reset ();
  struct fake_token *t = fake_add_token (token);
  fake_set_file (&t->value, "00000001", 8);
  fake_set_file (&t->location, "00000002", 8);

  __u16 location = 0, value = 0;
  (void) find_token (token, &location, &value);
}

int main (void)
{
  hegel_run_test_n (test_path_fits, 300);
  return 0;
}
