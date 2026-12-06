/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The driver-side contract of fwctl_ops.info (include/linux/fwctl.h):
** "On input length indicates the size of the user buffer on output it
** indicates the size of the memory. The driver can ignore length on input".
** fwctl_cmd_info (drivers/fwctl/main.c) passes &driver_info_len, which it
** initialised to 0, not the user's device_data_len.  The in-tree drivers
** ignore the input, so this is a documentation/behaviour mismatch that a
** driver trusting the doc (sizing its reply to the user buffer) would hit.
** Property: when info() runs, *length on entry == the user's
** device_data_len. */
#include "h24_fwctl.h"

static void test_length_in (hegel_testcase *tc)
{
  struct h_env e;
  u32 dlen = (u32) hegel_draw_int (tc, 1, 4096);
  struct fwctl_info *info = malloc (sizeof *info);
  unsigned char *out = malloc (dlen);
  long r;
  char note[48];

  h_env_up (&e, &fake_ops_info);
  cfg.info_len = (size_t) hegel_draw_int (tc, 0, 64);
  snprintf (note, sizeof note, "device_data_len=%u", dlen);
  hegel_note (tc, note);
  memset (info, 0, sizeof *info);
  info->size = sizeof *info;
  info->device_data_len = dlen;
  info->out_device_data = (u64) (uintptr_t) out;
  r = h_ioctl (&e, FWCTL_INFO, info);
  HEGEL_ASSERT (r == 0, "returned %ld", r);
  HEGEL_ASSERT (cfg.info_calls == 1, "info() called %d times", cfg.info_calls);
  HEGEL_ASSERT (cfg.info_len_in == dlen, "info() got *length = %zu on input, user buffer is %u",
                cfg.info_len_in, dlen);
  h_env_down (&e);
  free (info);
  free (out);
}

int main (void)
{
  hegel_run_test_n (test_length_in, 200);
  return 0;
}
