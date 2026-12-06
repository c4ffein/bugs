/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The extensible-struct contract of fwctl ioctls (uapi "General ioctl
** format"; drivers/fwctl/main.c fwctl_fops_ioctl + ucmd_respond), checked
** with FWCTL_INFO / FWCTL_RPC on a struct whose first u32 (size) is drawn:
**  - size < the struct's last mandatory field -> -EINVAL;
**  - size > the kernel struct with any non-zero byte beyond it -> -E2BIG;
**  - otherwise the command runs, and the reply writes back exactly
**    min(size, sizeof struct) bytes: the user buffer is exactly `size`
**    bytes (>= 4) and pre-filled, so a write past it is an ASan error and a
**    write into the tail beyond sizeof struct is visible.
** The commands are made trivial (INFO: flags 0, device_data_len 0; RPC:
** CONFIGURATION scope, zero lengths) so only the struct handling matters. */
#include "h24_fwctl.h"

static void test_struct_size (hegel_testcase *tc)
{
  struct h_env e;
  int rpc = hegel_draw_bool (tc);
  size_t ks = rpc ? sizeof (struct fwctl_rpc) : sizeof (struct fwctl_info);
  u32 usize = (u32) (hegel_draw_int (tc, 0, 9) == 0 ? hegel_draw_int (tc, 0, 70000)
                                                     : hegel_draw_int (tc, 0, 64));
  size_t alloc = usize < 4 ? 4 : usize;
  unsigned char *ub = malloc (alloc), *before = malloc (alloc);
  int dirty_tail = 0;
  long r, exp;
  char note[96];

  h_env_up (&e, &fake_ops_info);
  memset (ub, 0, alloc);
  memcpy (ub, &usize, 4);
  if (rpc)
    ((struct fwctl_rpc *) (void *) ub)->size = usize; /* same bytes; keep layout explicit */
  if (usize > ks && hegel_draw_bool (tc)) {
    size_t at = ks + (size_t) hegel_draw_int (tc, 0, (int) (usize - ks - 1));
    ub[at] = (unsigned char) hegel_draw_int (tc, 1, 255);
    dirty_tail = 1;
  }
  memcpy (before, ub, alloc);
  snprintf (note, sizeof note, "%s usize=%u ksize=%zu dirty_tail=%d", rpc ? "RPC" : "INFO", usize,
            ks, dirty_tail);
  hegel_note (tc, note);

  r = h_ioctl (&e, rpc ? FWCTL_RPC : FWCTL_INFO, ub);
  if (usize < ks)
    exp = -EINVAL;
  else if (dirty_tail)
    exp = -E2BIG;
  else
    exp = 0;
  HEGEL_ASSERT (r == exp, "returned %ld, expected %ld", r, exp);
  if (exp != 0) {
    HEGEL_ASSERT (memcmp (ub, before, alloc) == 0, "user struct modified on error");
  } else {
    HEGEL_ASSERT (alloc <= ks || memcmp (ub + ks, before + ks, alloc - ks) == 0,
                  "reply wrote beyond sizeof struct (%zu) into the user tail", ks);
    if (!rpc) {
      struct fwctl_info *info = (struct fwctl_info *) (void *) ub;
      HEGEL_ASSERT (info->out_device_type == FWCTL_DEVICE_TYPE_MLX5,
                    "out_device_type %u", info->out_device_type);
    }
  }
  h_env_down (&e);
  HEGEL_ASSERT (h_live_allocs == 0, "%ld allocations leaked", h_live_allocs);
  free (ub);
  free (before);
}

int main (void)
{
  hegel_run_test_n (test_struct_size, 1000);
  return 0;
}
