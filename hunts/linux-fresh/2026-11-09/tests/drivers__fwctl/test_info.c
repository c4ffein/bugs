/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* FWCTL_INFO (drivers/fwctl/main.c fwctl_cmd_info) against its uapi doc:
**   flags: Must be 0                         -> else -EOPNOTSUPP, nothing written
**   out_device_data: "Pointer to a memory of device_data_len bytes. Kernel
**     will fill the entire memory, zeroing as required."
**   device_data_len: on output "the size of the kernel's device_data".
** With device_data_len > 0 on input (the 0 case is test_info_size_query.c):
**  - driver with info(): the user buffer holds the first
**    min(len, device_data_len) bytes of the driver's data, then zeros up
**    to device_data_len, nothing beyond (exact-size malloc: ASan);
**    device_data_len == driver length; out_device_type == ops->device_type;
**  - info() returning an ERR_PTR: that error, nothing leaked;
**  - driver without info(): the buffer is all zeros, device_data_len 0.
** The driver's buffer is freed exactly once on every path (counted). */
#include "h24_fwctl.h"

static void test_info (hegel_testcase *tc)
{
  struct h_env e;
  int has_info = hegel_draw_int (tc, 0, 3) != 0;
  u32 flags = hegel_draw_int (tc, 0, 5) == 0 ? (u32) hegel_draw_int (tc, 1, 1 << 30) : 0;
  u32 dlen = (u32) hegel_draw_int (tc, 1, 300);
  struct fwctl_info *info = malloc (sizeof *info);
  unsigned char *out = malloc (dlen);
  long r, exp;
  char note[160];

  h_env_up (&e, has_info ? &fake_ops_info : &fake_ops_noinfo);
  cfg.info_len = (size_t) hegel_draw_int (tc, 0, 400);
  cfg.info_seed = (unsigned) hegel_draw_int (tc, 0, 255);
  cfg.info_err = hegel_draw_int (tc, 0, 6) == 0 ? -(long) hegel_draw_int (tc, 1, 133) : 0;
  memset (out, 0xA5, dlen);
  memset (info, 0, sizeof *info);
  info->size = sizeof *info;
  info->flags = flags;
  info->device_data_len = dlen;
  info->out_device_data = (u64) (uintptr_t) out;
  snprintf (note, sizeof note, "has_info=%d flags=0x%x dlen=%u drv_len=%zu drv_err=%ld",
            has_info, flags, dlen, cfg.info_len, cfg.info_err);
  hegel_note (tc, note);

  r = h_ioctl (&e, FWCTL_INFO, info);

  if (flags)
    exp = -EOPNOTSUPP;
  else if (has_info && cfg.info_err)
    exp = cfg.info_err;
  else
    exp = 0;
  HEGEL_ASSERT (r == exp, "returned %ld, expected %ld", r, exp);

  if (flags) {
    for (u32 i = 0; i < dlen; i++)
      HEGEL_ASSERT (out[i] == 0xA5, "flags rejected but out[%u] written", i);
    HEGEL_ASSERT (cfg.info_calls == 0, "info() called despite flags");
  } else if (r == 0) {
    size_t n = has_info ? (cfg.info_len < dlen ? cfg.info_len : dlen) : 0;
    for (u32 i = 0; i < dlen; i++) {
      unsigned char want = i < n ? fake_byte (cfg.info_seed, i) : 0;
      HEGEL_ASSERT (out[i] == want, "out[%u] = 0x%02x, expected 0x%02x (copied %zu)", i, out[i],
                    want, n);
    }
    HEGEL_ASSERT (info->device_data_len == (has_info ? cfg.info_len : 0),
                  "device_data_len %u, driver data is %zu", info->device_data_len,
                  has_info ? cfg.info_len : 0);
    HEGEL_ASSERT (info->out_device_type == (has_info ? FWCTL_DEVICE_TYPE_MLX5
                                                     : FWCTL_DEVICE_TYPE_PDS),
                  "out_device_type %u", info->out_device_type);
    HEGEL_ASSERT (info->size == sizeof *info && info->flags == 0, "size/flags clobbered");
  }
  h_env_down (&e);
  HEGEL_ASSERT (h_live_allocs == 0, "%ld allocations leaked", h_live_allocs);
  free (info);
  free (out);
}

int main (void)
{
  hegel_run_test_n (test_info, 1000);
  return 0;
}
