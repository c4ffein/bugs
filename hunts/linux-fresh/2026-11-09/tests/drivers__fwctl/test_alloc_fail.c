/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Allocation-failure paths of drivers/fwctl/main.c (the __free()/guard()
** cleanup paths): one allocation, chosen by the test, fails in the sequence
**   device alloc -> open (uctx) -> INFO (driver data) -> RPC (in copy,
**   driver reply) -> RPC again.
** Properties: each step either succeeds or reports -ENOMEM (NULL for the
** device alloc), never anything else; a failed open leaves no uctx and no
** device reference; nothing leaks (allocation counter), the device is
** released exactly once at teardown and its IDA id is freed. */
#include "h24_fwctl.h"

static void test_alloc_fail (hegel_testcase *tc)
{
  struct fake_dev *dev;
  struct inode inode;
  struct file f = { 0 };
  int opened = 0, devnum, k;
  long r;
  char note[48];

  memset (&cfg, 0, sizeof cfg);
  HEGEL_ASSERT (fwctl_init () == 0, "fwctl_init");
  h_fail_alloc_at = hegel_draw_int (tc, 0, 6);
  h_alloc_seq = 0;
  snprintf (note, sizeof note, "allocation #%d fails", h_fail_alloc_at);
  hegel_note (tc, note);

  dev = fwctl_alloc_device (NULL, &fake_ops_info, struct fake_dev, fwctl);
  if (!dev) {
    HEGEL_ASSERT (h_fail_alloc_at == 0, "device alloc failed without an injected failure");
    HEGEL_ASSERT (h_live_allocs == 0, "failed device alloc leaked %ld", h_live_allocs);
    for (k = 0; k < FWCTL_MAX_DEVICES; k++)
      HEGEL_ASSERT (!fwctl_ida.used[k], "failed device alloc kept IDA id %d", k);
    return;
  }
  devnum = (int) (dev->fwctl.dev.devt - fwctl_dev);
  HEGEL_ASSERT (fwctl_register (&dev->fwctl) == 0, "register");
  inode.i_cdev = &dev->fwctl.cdev;

  r = fwctl_fops.open (&inode, &f);
  HEGEL_ASSERT (r == 0 || r == -ENOMEM, "open returned %ld", r);
  opened = r == 0;
  if (!opened)
    HEGEL_ASSERT (dev->fwctl.dev.refcount == 1, "failed open left refcount %d",
                  dev->fwctl.dev.refcount);

  if (opened) {
    struct fwctl_info info = { .size = sizeof info };
    unsigned char out[32], in[16] = { 1, 2, 3 }, rout[64];
    struct fwctl_rpc rpc;
    info.device_data_len = sizeof out;
    info.out_device_data = (u64) (uintptr_t) out;
    cfg.info_len = 20;
    r = h_ioctl (&(struct h_env) { dev, inode, f }, FWCTL_INFO, &info);
    HEGEL_ASSERT (r == 0 || r == -ENOMEM, "INFO returned %ld", r);
    for (k = 0; k < 2; k++) {
      memset (&rpc, 0, sizeof rpc);
      rpc.size = sizeof rpc;
      rpc.scope = FWCTL_RPC_CONFIGURATION;
      rpc.in_len = sizeof in;
      rpc.out_len = sizeof rout;
      rpc.in = (u64) (uintptr_t) in;
      rpc.out = (u64) (uintptr_t) rout;
      cfg.rpc_mode = 0;
      cfg.rpc_out_len = 40;
      r = h_ioctl (&(struct h_env) { dev, inode, f }, FWCTL_RPC, &rpc);
      HEGEL_ASSERT (r == 0 || r == -ENOMEM, "RPC %d returned %ld", k, r);
      HEGEL_ASSERT (h_live_allocs == 2, "after RPC %d: %ld live allocations, expected 2", k,
                    h_live_allocs);
    }
    fwctl_fops.release (&inode, &f);
  }
  fwctl_unregister (&dev->fwctl);
  dev->dead = 1;
  {
    int rel = h_device_releases;
    fwctl_put (&dev->fwctl);
    HEGEL_ASSERT (h_device_releases == rel + 1, "device not released exactly once");
  }
  HEGEL_ASSERT (!fwctl_ida.used[devnum], "IDA id %d not freed", devnum);
  HEGEL_ASSERT (h_live_allocs == 0, "%ld allocations leaked", h_live_allocs);
}

int main (void)
{
  hegel_run_test_n (test_alloc_fail, 200);
  return 0;
}
