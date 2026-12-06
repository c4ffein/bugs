/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Property: find_token() returns exactly what the two sysfs files say.
**
**   *value    == (u16) strtol(<bytes of NNNN_value>,    16)
**   *location == (u16) strtol(<bytes of NNNN_location>, 16)
**   return 0 iff both files exist and the location is non-zero, else 2
**
** whatever the stack held before the call.  find_token() fread()s each file
** into one char buf[4096] and hands it to strtol() without NUL-terminating
** it, so the parse can run on into bytes the file did not provide: the
** previous file's tail (location "1" after value "abcd" parses as 0x1bcd) or
** uninitialised stack.  The kernel's value_show/location_show emit "%08x"
** with no newline (drivers/platform/x86/dell/dell-smbios-base.c), so the
** realistic format is exactly the unterminated case.  The test paints the
** stack below its frame with a drawn byte before each call, standing in for
** "whatever was there"; a hex-digit paint makes strtol walk to the end of
** buf (ASan: stack-buffer-overflow READ) or mis-parse (the assert).
**
** WMI_SAFE_SPRINTF: the path-buffer overflow is test_find_token_path_fits.c's
** finding; here paths are truncated (the fake matches them by prefix). */
#define WMI_SAFE_SPRINTF 1
#include "wmi_fake.h"
#include "dell-smbios-example.c"
#undef main
#undef printf

static void __attribute__((noinline)) paint_stack (char c)
{
  volatile char area[32768];
  for (size_t i = 0; i < sizeof area; i++)
    area[i] = c;
}

/* Draws one file's content into buf (NUL-terminated for the oracle; the fake
** serves only the first strlen bytes). */
static void draw_hex_file (hegel_testcase *tc, char *buf, int cap)
{
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  /* what the kernel emits */
    snprintf (buf, cap, "%08x", (unsigned) hegel_draw_int (tc, 0, 0xffff));
    break;
  case 1:
    hegel_draw_regex (tc, "[0-9a-f]{1,8}", buf, cap);
    break;
  default:
    hegel_draw_regex (tc, "[0-9a-f]{1,8}\n", buf, cap);
    break;
  }
}

static void test_parse (hegel_testcase *tc)
{
  static const char paints[] = { 0, '\n', ' ', '0', '1', 'f' };
  char vbuf[32], lbuf[32];
  uint16_t token = (uint16_t) hegel_draw_int (tc, 0, 0xffff);
  int have_value = hegel_draw_int (tc, 0, 9) != 0;
  int have_location = hegel_draw_int (tc, 0, 9) != 0;
  draw_hex_file (tc, vbuf, sizeof vbuf);
  draw_hex_file (tc, lbuf, sizeof lbuf);
  char paint = paints[hegel_draw_int (tc, 0, (int) sizeof paints - 1)];

  char note[160];
  snprintf (note, sizeof note, "token=%04x value=%s%s location=%s%s paint=0x%02x",
            token, have_value ? "" : "(absent)", vbuf,
            have_location ? "" : "(absent)", lbuf, (unsigned char) paint);
  hegel_note (tc, note);

  fake_reset ();
  struct fake_token *t = fake_add_token (token);
  if (have_value) fake_set_file (&t->value, vbuf, strlen (vbuf));
  if (have_location) fake_set_file (&t->location, lbuf, strlen (lbuf));

  uint16_t want_value = (uint16_t) strtol (vbuf, NULL, 16);
  uint16_t want_location = (uint16_t) strtol (lbuf, NULL, 16);

  __u16 location = 0xdead, value = 0xbeef;
  paint_stack (paint);
  int ret = find_token (token, &location, &value);

  if (!have_value) {
    HEGEL_ASSERT (ret == 2, "value file absent: ret=%d, want 2", ret);
    return;
  }
  HEGEL_ASSERT (value == want_value, "value parsed as %04x, file says %04x", value, want_value);
  if (!have_location) {
    HEGEL_ASSERT (ret == 2, "location file absent: ret=%d, want 2", ret);
    return;
  }
  HEGEL_ASSERT (location == want_location, "location parsed as %04x, file says %04x",
                location, want_location);
  HEGEL_ASSERT (ret == (want_location ? 0 : 2), "ret=%d for location %04x", ret, want_location);
}

int main (void)
{
  hegel_run_test_n (test_parse, 1000);
  return 0;
}
