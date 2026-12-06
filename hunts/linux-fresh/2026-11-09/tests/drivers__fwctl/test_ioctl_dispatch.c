/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* fwctl_fops_ioctl dispatch (drivers/fwctl/main.c): only the exact numbers
** FWCTL_INFO and FWCTL_RPC are commands; anything else ("The IOCTL number
** itself is not supported", uapi doc) is -ENOIOCTLCMD (ENOTTY to userspace)
** before any user memory is read or any driver op runs.
** The argument points into a faulting range, so a command that wrongly
** dispatches shows up as -EFAULT (get_user) instead of -ENOIOCTLCMD.
** Cmd numbers: arbitrary u32, and near misses of the real ones (other
** type byte, size or direction bits, nr +- 1). */
#include "h24_fwctl.h"

static void test_dispatch (hegel_testcase *tc)
{
  struct h_env e;
  static unsigned char trap[64];
  unsigned int cmd;
  int kind = hegel_draw_int (tc, 0, 2);
  long r;
  char note[64];

  h_env_up (&e, &fake_ops_info);
  if (kind == 0) {
    cmd = (unsigned) hegel_draw_u64 (tc, 0, UINT32_MAX);
  } else {
    unsigned dir = (unsigned) hegel_draw_int (tc, 0, 3);
    unsigned type = hegel_draw_bool (tc) ? FWCTL_TYPE : (unsigned) hegel_draw_int (tc, 0, 255);
    unsigned nr = (unsigned) hegel_draw_int (tc, 0, 4);
    unsigned size = hegel_draw_bool (tc) ? 0 : (unsigned) hegel_draw_int (tc, 0, 0x3fff);
    cmd = _IOC (dir, type, nr, size);
  }
  snprintf (note, sizeof note, "cmd=0x%08x", cmd);
  hegel_note (tc, note);

  h_fault_lo = (uintptr_t) trap;
  h_fault_hi = (uintptr_t) trap + sizeof trap;
  r = h_ioctl (&e, cmd, trap);
  h_fault_lo = h_fault_hi = 0;

  if (cmd == FWCTL_INFO || cmd == FWCTL_RPC) {
    HEGEL_ASSERT (r == -EFAULT, "real command 0x%x with faulting arg returned %ld", cmd, r);
  } else {
    HEGEL_ASSERT (r == -ENOIOCTLCMD, "cmd 0x%08x is not a fwctl command but returned %ld", cmd,
                  r);
  }
  HEGEL_ASSERT (cfg.info_calls == 0 && cfg.rpc_calls == 0, "driver op ran for cmd 0x%x", cmd);
  h_env_down (&e);
  HEGEL_ASSERT (h_live_allocs == 0, "%ld allocations leaked", h_live_allocs);
}

int main (void)
{
  hegel_run_test_n (test_dispatch, 1000);
  return 0;
}
