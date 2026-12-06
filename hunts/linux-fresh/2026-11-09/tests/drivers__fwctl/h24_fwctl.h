/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for drivers/fwctl/main.c (H24): the file is #included straight
** from the checkout (reaching its static fops), on top of shim/h24_kshim.h.
** A fake driver records what the core hands it and returns configurable
** results; "user memory" is ordinary malloc'd memory, so ASan sees any
** access past what userspace provided. */
#ifndef H24_FWCTL_H
#define H24_FWCTL_H

#include "hegel_c.h"
#include "drivers/fwctl/main.c"

struct fake_dev {
  struct fwctl_device fwctl;
  int dead; /* set by the test once fwctl_unregister returned */
};

struct fake_uctx {
  struct fwctl_uctx uctx;
  int closed;
};

static struct fake_cfg {
  int unregistered;          /* set by the test after fwctl_unregister */
  int ops_after_unregister;  /* driver ops called after unregister */
  int open_fail;             /* errno open_uctx returns (0 = succeed) */
  int opens, closes, double_close;
  /* info */
  long info_err;             /* != 0: info returns ERR_PTR(info_err) */
  size_t info_len;           /* length of the device data the driver returns */
  unsigned info_seed;
  size_t info_len_in;        /* *length as the core passed it in */
  int info_calls;
  /* rpc */
  int rpc_mode;              /* 0 new buffer, 1 reuse rpc_in, 2 ERR_PTR(-EIO) */
  size_t rpc_out_len;        /* what the driver reports in *out_len */
  unsigned rpc_seed;
  int rpc_calls;
  u32 rpc_scope;
  size_t rpc_in_len, rpc_out_len_in;
  unsigned char rpc_in[512]; /* first bytes of rpc_in, as the driver saw them */
} cfg;

static unsigned char fake_byte (unsigned seed, size_t i)
{
  return (unsigned char) (seed + i * 7u + (i >> 8));
}

static void fake_check_alive (struct fwctl_uctx *uctx)
{
  struct fake_dev *fd = container_of (uctx->fwctl, struct fake_dev, fwctl);
  if (cfg.unregistered || fd->dead)
    cfg.ops_after_unregister++;
}

static int fake_open_uctx (struct fwctl_uctx *uctx)
{
  struct fake_uctx *fu = container_of (uctx, struct fake_uctx, uctx);
  fake_check_alive (uctx);
  if (cfg.open_fail)
    return -cfg.open_fail;
  fu->closed = 0;
  cfg.opens++;
  return 0;
}

static void fake_close_uctx (struct fwctl_uctx *uctx)
{
  struct fake_uctx *fu = container_of (uctx, struct fake_uctx, uctx);
  fake_check_alive (uctx);
  if (fu->closed)
    cfg.double_close++;
  fu->closed = 1;
  cfg.closes++;
}

static void *fake_info (struct fwctl_uctx *uctx, size_t *length)
{
  unsigned char *p;
  fake_check_alive (uctx);
  cfg.info_calls++;
  cfg.info_len_in = *length;
  if (cfg.info_err)
    return ERR_PTR (cfg.info_err);
  p = kmalloc (cfg.info_len, GFP_KERNEL);
  if (!p)
    return ERR_PTR (-ENOMEM);
  for (size_t i = 0; i < cfg.info_len; i++)
    p[i] = fake_byte (cfg.info_seed, i);
  *length = cfg.info_len;
  return p;
}

static void *fake_rpc (struct fwctl_uctx *uctx, enum fwctl_rpc_scope scope, void *rpc_in,
                       size_t in_len, size_t *out_len)
{
  unsigned char *out;
  size_t n;
  fake_check_alive (uctx);
  cfg.rpc_calls++;
  cfg.rpc_scope = scope;
  cfg.rpc_in_len = in_len;
  cfg.rpc_out_len_in = *out_len;
  memcpy (cfg.rpc_in, rpc_in, in_len < sizeof cfg.rpc_in ? in_len : sizeof cfg.rpc_in);
  switch (cfg.rpc_mode) {
  case 0:
    n = cfg.rpc_out_len;
    out = kvzalloc (n, GFP_KERNEL);
    if (!out)
      return ERR_PTR (-ENOMEM);
    break;
  case 1:
    /* reply in place: never more than the input buffer holds */
    n = cfg.rpc_out_len < in_len ? cfg.rpc_out_len : in_len;
    out = rpc_in;
    break;
  default:
    return ERR_PTR (-EIO);
  }
  for (size_t i = 0; i < n; i++)
    out[i] = fake_byte (cfg.rpc_seed, i);
  *out_len = n;
  return out;
}

static const struct fwctl_ops fake_ops_info = {
  .device_type = FWCTL_DEVICE_TYPE_MLX5,
  .uctx_size = sizeof (struct fake_uctx),
  .open_uctx = fake_open_uctx,
  .close_uctx = fake_close_uctx,
  .info = fake_info,
  .fw_rpc = fake_rpc,
};

static const struct fwctl_ops fake_ops_noinfo = {
  .device_type = FWCTL_DEVICE_TYPE_PDS,
  .uctx_size = sizeof (struct fake_uctx),
  .open_uctx = fake_open_uctx,
  .close_uctx = fake_close_uctx,
  .info = NULL,
  .fw_rpc = fake_rpc,
};

/* One registered device with one open file: the common setup. */
struct h_env {
  struct fake_dev *dev;
  struct inode inode;
  struct file file;
};

static void h_env_up (struct h_env *e, const struct fwctl_ops *ops)
{
  int r;
  memset (&cfg, 0, sizeof cfg);
  r = fwctl_init ();
  if (r) { hegel_health_fail ("fwctl_init failed"); return; }
  e->dev = fwctl_alloc_device (NULL, ops, struct fake_dev, fwctl);
  if (!e->dev) { hegel_health_fail ("fwctl_alloc_device failed"); return; }
  r = fwctl_register (&e->dev->fwctl);
  if (r) { hegel_health_fail ("fwctl_register failed"); return; }
  e->inode.i_cdev = &e->dev->fwctl.cdev;
  e->file.private_data = NULL;
  r = fwctl_fops.open (&e->inode, &e->file);
  if (r) { hegel_health_fail ("open failed"); return; }
}

static void h_env_down (struct h_env *e)
{
  fwctl_fops.release (&e->inode, &e->file);
  fwctl_unregister (&e->dev->fwctl);
  cfg.unregistered = 1;
  fwctl_put (&e->dev->fwctl);
}

static long h_ioctl (struct h_env *e, unsigned int cmd, void *arg)
{
  return fwctl_fops.unlocked_ioctl (&e->file, cmd, (unsigned long) (uintptr_t) arg);
}

#endif /* H24_FWCTL_H */
