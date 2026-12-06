/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* fwctl device / file lifecycle (drivers/fwctl/main.c), a random sequence
** of open / close / ioctl / unregister on up to two devices, then the
** driver's teardown (unregister + fwctl_put) and the remaining closes.
** Properties, from the kernel-doc of fwctl_unregister and the code's own
** comments:
**  - open after unregister is -ENODEV; an ioctl on an FD orphaned by
**    unregister is -ENODEV ("all fops will return -ENODEV");
**  - close_uctx runs exactly once for every successfully opened FD, either
**    at close or at unregister, never twice; no driver op runs after
**    unregister; open_uctx failure does not leak the uctx;
**  - the fwctl_device is released exactly once, only after the driver's put
**    AND the last FD close (FDs keep it alive); its IDA id is freed;
**  - nothing leaks (allocation counter back to 0); lock discipline holds
**    (the shim fails on self-deadlock, unheld unlock, lockdep_assert_held).
** fwctl_register failing (cdev_device_add error) must be recoverable with
** fwctl_put alone. */
#include "h24_fwctl.h"

#define MAXF 6

struct hdev {
  struct fake_dev *dev;
  int registered, unregistered, put;
  struct inode inode;
  struct file f[MAXF];
  int open[MAXF];
  int devnum;
};

static int n_open (struct hdev *d)
{
  int c = 0;
  for (int i = 0; i < MAXF; i++)
    c += d->open[i];
  return c;
}

static void test_lifecycle (hegel_testcase *tc)
{
  int ndev = hegel_draw_int (tc, 1, 2);
  int nops = hegel_draw_int (tc, 0, 30);
  struct hdev *d = hegel_alloc (tc, sizeof (struct hdev) * 2);
  int i, op, expect_closes = 0, opened_ok = 0;
  char note[96];

  memset (&cfg, 0, sizeof cfg);
  HEGEL_ASSERT (fwctl_init () == 0, "fwctl_init");
  for (i = 0; i < ndev; i++) {
    int fail_reg = hegel_draw_int (tc, 0, 9) == 0;
    d[i].dev = fwctl_alloc_device (NULL, &fake_ops_info, struct fake_dev, fwctl);
    HEGEL_ASSERT (d[i].dev != NULL, "alloc device %d failed", i);
    d[i].devnum = (int) (d[i].dev->fwctl.dev.devt - fwctl_dev);
    HEGEL_ASSERT (d[i].devnum >= 0 && d[i].devnum < FWCTL_MAX_DEVICES && fwctl_ida.used[d[i].devnum],
                  "device %d: devnum %d not allocated in the IDA", i, d[i].devnum);
    {
      char want[32];
      snprintf (want, sizeof want, "fwctl%d", d[i].devnum);
      HEGEL_ASSERT (strcmp (dev_name (&d[i].dev->fwctl.dev), want) == 0,
                    "device %d named '%s', expected '%s'", i, dev_name (&d[i].dev->fwctl.dev),
                    want);
    }
    h_cdev_add_ret = fail_reg ? -EBUSY : 0;
    d[i].registered = fwctl_register (&d[i].dev->fwctl) == 0;
    h_cdev_add_ret = 0;
    HEGEL_ASSERT (d[i].registered == !fail_reg, "register result");
    d[i].unregistered = !d[i].registered; /* never usable */
    d[i].inode.i_cdev = &d[i].dev->fwctl.cdev;
  }
  if (ndev == 2)
    HEGEL_ASSERT (d[0].devnum != d[1].devnum, "two devices share devnum %d", d[0].devnum);

  for (op = 0; op < nops; op++) {
    int which = hegel_draw_int (tc, 0, ndev - 1);
    int kind = hegel_draw_int (tc, 0, 3);
    struct hdev *x = &d[which];
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    if (!x->registered) { hegel_stop_span (tc, 1); continue; }
    switch (kind) {
    case 0: { /* open */
      int k, r, fail;
      for (k = 0; k < MAXF && x->open[k]; k++)
        ;
      if (k == MAXF) break;
      fail = hegel_draw_int (tc, 0, 4) == 0 ? EIO : 0;
      cfg.open_fail = fail;
      x->f[k].private_data = NULL;
      r = fwctl_fops.open (&x->inode, &x->f[k]);
      cfg.open_fail = 0;
      snprintf (note, sizeof note, "dev %d open slot %d (fail=%d) -> %d", which, k, fail, r);
      hegel_note (tc, note);
      if (x->unregistered) {
        HEGEL_ASSERT (r == -ENODEV, "open after unregister returned %d", r);
      } else if (fail) {
        HEGEL_ASSERT (r == -EIO, "failing open_uctx: open returned %d", r);
      } else {
        HEGEL_ASSERT (r == 0, "open returned %d", r);
        x->open[k] = 1;
        opened_ok++;
      }
      break;
    }
    case 1: { /* close */
      int k = hegel_draw_int (tc, 0, MAXF - 1);
      if (!x->open[k]) break;
      snprintf (note, sizeof note, "dev %d close slot %d", which, k);
      hegel_note (tc, note);
      HEGEL_ASSERT (fwctl_fops.release (&x->inode, &x->f[k]) == 0, "release failed");
      x->open[k] = 0;
      break;
    }
    case 2: { /* ioctl INFO */
      int k = hegel_draw_int (tc, 0, MAXF - 1);
      struct fwctl_info info = { .size = sizeof info };
      long r;
      if (!x->open[k]) break;
      r = fwctl_fops.unlocked_ioctl (&x->f[k], FWCTL_INFO, (unsigned long) (uintptr_t) &info);
      snprintf (note, sizeof note, "dev %d ioctl slot %d -> %ld", which, k, r);
      hegel_note (tc, note);
      HEGEL_ASSERT (r == (x->unregistered ? -ENODEV : 0), "ioctl returned %ld (unregistered=%d)",
                    r, x->unregistered);
      break;
    }
    case 3: /* unregister */
      if (x->unregistered) break;
      snprintf (note, sizeof note, "dev %d unregister with %d open", which, n_open (x));
      hegel_note (tc, note);
      {
        int closes = cfg.closes;
        /* only this device's ops become dead; track per call */
        fwctl_unregister (&x->dev->fwctl);
        x->dev->dead = 1;
        HEGEL_ASSERT (cfg.closes - closes == n_open (x),
                      "unregister closed %d uctx, %d were open", cfg.closes - closes, n_open (x));
      }
      x->unregistered = 1;
      break;
    }
    hegel_stop_span (tc, 0);
  }

  /* Driver teardown, then the stragglers close their FDs. */
  for (i = 0; i < ndev; i++) {
    int releases = h_device_releases, k;
    if (d[i].registered && !d[i].unregistered)
      fwctl_unregister (&d[i].dev->fwctl);
    d[i].unregistered = 1;
    d[i].dev->dead = 1; /* from here on, no op of this device may run */
    fwctl_put (&d[i].dev->fwctl);
    if (n_open (&d[i]))
      HEGEL_ASSERT (h_device_releases == releases,
                    "device %d released while %d FDs still hold it", i, n_open (&d[i]));
    for (k = 0; k < MAXF; k++)
      if (d[i].open[k]) {
        HEGEL_ASSERT (fwctl_fops.release (&d[i].inode, &d[i].f[k]) == 0, "late release failed");
        d[i].open[k] = 0;
      }
    HEGEL_ASSERT (h_device_releases == releases + 1, "device %d released %d times", i,
                  h_device_releases - releases);
    HEGEL_ASSERT (!fwctl_ida.used[d[i].devnum], "device %d: IDA id %d not freed", i,
                  d[i].devnum);
  }
  expect_closes = opened_ok;
  HEGEL_ASSERT (cfg.double_close == 0, "close_uctx ran twice for a uctx");
  HEGEL_ASSERT (cfg.closes == expect_closes, "close_uctx ran %d times for %d opened FDs",
                cfg.closes, expect_closes);
  HEGEL_ASSERT (cfg.ops_after_unregister == 0, "%d driver ops after unregister",
                cfg.ops_after_unregister);
  HEGEL_ASSERT (h_live_allocs == 0, "%ld allocations leaked", h_live_allocs);
}

int main (void)
{
  hegel_run_test_n (test_lifecycle, 1500);
  return 0;
}
