/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Model of query_token() / token_is_active().
**
** main() prints query_token()'s result as "token is: %d" and treats a
** non-zero result for CAPSULE_DIS_TOKEN as "disabled token is active, enable
** the other one", so the contract is:
**
**   ret == 1  iff  the token exists (both sysfs files, location != 0), the
**                  ioctl succeeds, output[0] == 0 (SMBIOS success) and
**                  output[1] == the token's value
**   ret == 0  when the token exists and is not active (or SMBIOS failed)
**   ret <  0  when the ioctl itself fails
**   exactly one ioctl when the token exists, with DELL_WMI_SMBIOS_CMD,
**   CLASS_TOKEN_READ / SELECT_TOKEN_STD and input[0] == location; none if not.
**
** Files are written newline-terminated ("%04x\n") so find_token's
** unterminated-buffer parse (test_find_token_parse.c) does not interfere. */
#define WMI_SAFE_SPRINTF 1
#include "wmi_fake.h"
#include "dell-smbios-example.c"
#undef main
#undef printf

static uint32_t draw_status (hegel_testcase *tc)
{
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0: return 0;
  case 1: return 0xffffffffu;  /* -1: completed with error */
  case 2: return 0xfffffffeu;  /* -2: function not supported */
  default: return (uint32_t) hegel_draw_u64 (tc, 0, 0xffffffffu);
  }
}

static void test_query (hegel_testcase *tc)
{
  uint16_t token = (uint16_t) hegel_draw_int (tc, 0, 0xffff);
  int exists = hegel_draw_bool (tc);
  uint16_t location = (uint16_t) hegel_draw_int (tc, 0, 0xffff);
  uint16_t value = (uint16_t) hegel_draw_int (tc, 0, 0xffff);
  int ioctl_fails = hegel_draw_int (tc, 0, 4) == 0;
  uint32_t out0 = draw_status (tc);
  uint32_t out1 = hegel_draw_bool (tc) ? value : (uint32_t) hegel_draw_u64 (tc, 0, 0xffffffffu);

  static char vfile[16], lfile[16];
  snprintf (vfile, sizeof vfile, "%04x\n", value);
  snprintf (lfile, sizeof lfile, "%04x\n", location);

  char note[160];
  snprintf (note, sizeof note,
            "token=%04x exists=%d location=%04x value=%04x ioctl_fails=%d out=[%x,%x]",
            token, exists, location, value, ioctl_fails, out0, out1);
  hegel_note (tc, note);

  fake_reset ();
  fake.ioctl_ret = ioctl_fails;
  fake.out[0] = out0;
  fake.out[1] = out1;
  if (exists) {
    struct fake_token *t = fake_add_token (token);
    fake_set_file (&t->value, vfile, strlen (vfile));
    fake_set_file (&t->location, lfile, strlen (lfile));
  }

  size_t sz = sizeof (struct dell_wmi_smbios_buffer);
  struct dell_wmi_smbios_buffer *buffer = hegel_alloc (tc, sz);
  buffer->length = sz;

  int ret = query_token (token, buffer);

  int found = exists && location != 0;
  int active = found && !ioctl_fails && out0 == 0 && out1 == value;

  HEGEL_ASSERT (fake.n_ioctl == (found ? 1 : 0), "%d ioctls, token found=%d", fake.n_ioctl, found);
  if (found) {
    HEGEL_ASSERT (fake.last_req == DELL_WMI_SMBIOS_CMD, "ioctl request %lx", fake.last_req);
    HEGEL_ASSERT (fake.last_class == CLASS_TOKEN_READ && fake.last_select == SELECT_TOKEN_STD,
                  "request %u/%u, want token read std", fake.last_class, fake.last_select);
    HEGEL_ASSERT (fake.last_in[0] == location, "input[0]=%x, want location %x",
                  fake.last_in[0], location);
  }
  if (found && ioctl_fails)
    HEGEL_ASSERT (ret < 0, "ioctl failed but ret=%d", ret);
  /* the "1 means active" contract main() relies on */
  HEGEL_ASSERT ((ret == 1) == active, "ret=%d but token active=%d (found=%d)", ret, active, found);
}

int main (void)
{
  hegel_run_test_n (test_query, 1000);
  return 0;
}
