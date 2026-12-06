/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* FWCTL_INFO with device_data_len == 0 on input (drivers/fwctl/main.c
** fwctl_cmd_info).  The uapi doc says of device_data_len: "On input the
** length of the out_device_data memory. On output the size of the kernel's
** device_data which may be larger or smaller than the input. Maybe 0 on
** input." - i.e. a zero-length call is the size query.  The core only calls
** ops->info() when device_data_len != 0, so the query reports 0 whatever
** the driver's data size is.
** Property: for a driver whose info() returns N bytes, an INFO call with
** device_data_len 0 succeeds, writes no device data, and reports N; and a
** follow-up call with the reported size returns the same N bytes. */
#include "h24_fwctl.h"

static void test_size_query (hegel_testcase *tc)
{
  struct h_env e;
  struct fwctl_info *info = malloc (sizeof *info);
  long r;
  char note[64];

  h_env_up (&e, &fake_ops_info);
  cfg.info_len = (size_t) hegel_draw_int (tc, 0, 256);
  cfg.info_seed = (unsigned) hegel_draw_int (tc, 0, 255);
  snprintf (note, sizeof note, "driver info length %zu", cfg.info_len);
  hegel_note (tc, note);

  memset (info, 0, sizeof *info);
  info->size = sizeof *info;
  info->device_data_len = 0;
  info->out_device_data = 0;
  r = h_ioctl (&e, FWCTL_INFO, info);
  HEGEL_ASSERT (r == 0, "size query returned %ld", r);
  HEGEL_ASSERT (info->device_data_len == cfg.info_len,
                "size query reported device_data_len %u, the driver's data is %zu bytes",
                info->device_data_len, cfg.info_len);

  if (info->device_data_len) {
    u32 n = info->device_data_len;
    unsigned char *out = malloc (n);
    info->size = sizeof *info;
    info->out_device_data = (u64) (uintptr_t) out;
    r = h_ioctl (&e, FWCTL_INFO, info);
    HEGEL_ASSERT (r == 0 && info->device_data_len == n, "second call: %ld, len %u", r,
                  info->device_data_len);
    for (u32 i = 0; i < n; i++)
      HEGEL_ASSERT (out[i] == fake_byte (cfg.info_seed, i), "data byte %u differs", i);
    free (out);
  }
  h_env_down (&e);
  HEGEL_ASSERT (h_live_allocs == 0, "%ld allocations leaked", h_live_allocs);
  free (info);
}

int main (void)
{
  hegel_run_test_n (test_size_query, 300);
  return 0;
}
