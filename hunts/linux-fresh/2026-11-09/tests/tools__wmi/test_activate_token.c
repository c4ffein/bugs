/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Properties of activate_token():
**
** 1. request contract: for an existing token, exactly one DELL_WMI_SMBIOS_CMD
**    ioctl with CLASS_TOKEN_WRITE / SELECT_TOKEN_STD, input[0] == location
**    and input[1] == the token's value (what the kernel itself writes to
**    activate a token: dell_set_std_token_value(.., USE_TVAL) in
**    drivers/platform/x86/dell/dell-laptop.c uses token->value); a missing
**    token gives a non-zero result and no ioctl.
** 2. round-trip against a firmware model (one location, a current value;
**    TOKEN_WRITE stores input[1], TOKEN_READ returns it in output[1]): after a
**    successful activate_token(t), query_token(t) reports active (== 1),
**    since token_is_active() defines active as output[1] == value.
**
** activate_token() writes input[1] = 1 and discards the value find_token()
** read, so both properties hold only for tokens whose value is 1. */
#define WMI_SAFE_SPRINTF 1
#include "wmi_fake.h"
#include "dell-smbios-example.c"
#undef main
#undef printf

static uint16_t fw_location;
static uint32_t fw_current;

static int fw_answer (struct dell_wmi_smbios_buffer *b)
{
  b->std.output[0] = 0;
  b->std.output[1] = 0;
  if (b->std.cmd_select != SELECT_TOKEN_STD || b->std.input[0] != fw_location) {
    b->std.output[0] = 0xfffffffeu;
    return 0;
  }
  if (b->std.cmd_class == CLASS_TOKEN_WRITE)
    fw_current = b->std.input[1];
  else if (b->std.cmd_class == CLASS_TOKEN_READ)
    b->std.output[1] = fw_current;
  else
    b->std.output[0] = 0xfffffffeu;
  return 0;
}

static void setup_token (hegel_testcase *tc, uint16_t *token, uint16_t *location,
                         uint16_t *value, int *exists)
{
  static char vfile[16], lfile[16];
  *token = (uint16_t) hegel_draw_int (tc, 0, 0xffff);
  *exists = hegel_draw_int (tc, 0, 5) != 0;
  *location = (uint16_t) hegel_draw_int (tc, 1, 0xffff);
  *value = (uint16_t) hegel_draw_int (tc, 0, 0xffff);
  snprintf (vfile, sizeof vfile, "%04x\n", *value);
  snprintf (lfile, sizeof lfile, "%04x\n", *location);
  fake_reset ();
  if (*exists) {
    struct fake_token *t = fake_add_token (*token);
    fake_set_file (&t->value, vfile, strlen (vfile));
    fake_set_file (&t->location, lfile, strlen (lfile));
  }
  char note[128];
  snprintf (note, sizeof note, "token=%04x exists=%d location=%04x value=%04x",
            *token, *exists, *location, *value);
  hegel_note (tc, note);
}

static struct dell_wmi_smbios_buffer *new_buffer (hegel_testcase *tc)
{
  size_t sz = sizeof (struct dell_wmi_smbios_buffer);
  struct dell_wmi_smbios_buffer *b = hegel_alloc (tc, sz);
  b->length = sz;
  return b;
}

static void test_request (hegel_testcase *tc)
{
  uint16_t token, location, value;
  int exists;
  setup_token (tc, &token, &location, &value, &exists);
  int ioctl_fails = hegel_draw_int (tc, 0, 4) == 0;
  fake.ioctl_ret = ioctl_fails;

  int ret = activate_token (new_buffer (tc), token);

  if (!exists) {
    HEGEL_ASSERT (ret != 0, "missing token activated (ret 0)");
    HEGEL_ASSERT (fake.n_ioctl == 0, "%d ioctls for a missing token", fake.n_ioctl);
    return;
  }
  HEGEL_ASSERT (fake.n_ioctl == 1, "%d ioctls", fake.n_ioctl);
  HEGEL_ASSERT (fake.last_req == DELL_WMI_SMBIOS_CMD, "request %lx", fake.last_req);
  HEGEL_ASSERT (fake.last_class == CLASS_TOKEN_WRITE && fake.last_select == SELECT_TOKEN_STD,
                "request %u/%u, want token write std", fake.last_class, fake.last_select);
  HEGEL_ASSERT (fake.last_in[0] == location, "input[0]=%x want %x", fake.last_in[0], location);
  HEGEL_ASSERT (ioctl_fails ? ret != 0 : ret == 0, "ioctl_fails=%d ret=%d", ioctl_fails, ret);
  HEGEL_ASSERT (fake.last_in[1] == value, "activation writes input[1]=%x, token value is %x",
                fake.last_in[1], value);
}

static void test_roundtrip (hegel_testcase *tc)
{
  uint16_t token, location, value;
  int exists;
  setup_token (tc, &token, &location, &value, &exists);
  hegel_assume (tc, exists);
  fw_location = location;
  fw_current = (uint32_t) hegel_draw_int (tc, 0, 0xffff);
  fake.firmware = fw_answer;

  struct dell_wmi_smbios_buffer *b = new_buffer (tc);
  int ret = activate_token (b, token);
  HEGEL_ASSERT (ret == 0, "activate failed: %d", ret);
  int active = query_token (token, b);
  HEGEL_ASSERT (active == 1, "after activate_token, query_token=%d (firmware holds %x, value %x)",
                active, fw_current, value);
}

int main (void)
{
  int failed = 0;
  failed |= hegel_run_test_result_n (test_request, 1000);
  failed |= hegel_run_test_result_n (test_roundtrip, 1000);
  return failed;
}
