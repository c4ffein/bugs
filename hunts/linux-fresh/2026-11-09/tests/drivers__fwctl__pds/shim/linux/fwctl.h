/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/fwctl.h>: the fwctl core reduced to what a driver sees
** (device + uctx + ops), with alloc/put counted for leak checks. */
#ifndef KSHIM_FWCTL_H
#define KSHIM_FWCTL_H
#include <kshim_base.h>
#include <uapi/fwctl/fwctl.h>

struct fwctl_device;
struct fwctl_uctx;

struct fwctl_ops {
  enum fwctl_device_type device_type;
  size_t uctx_size;
  int (*open_uctx) (struct fwctl_uctx *uctx);
  void (*close_uctx) (struct fwctl_uctx *uctx);
  void *(*info) (struct fwctl_uctx *uctx, size_t *length);
  void *(*fw_rpc) (struct fwctl_uctx *uctx, enum fwctl_rpc_scope scope,
                   void *rpc_in, size_t in_len, size_t *out_len);
};

struct fwctl_device {
  struct device dev;
  const struct fwctl_ops *ops;
  int registered;
};

struct fwctl_uctx {
  struct fwctl_device *fwctl;
};

static inline struct fwctl_device *_fwctl_alloc_device (struct device *parent,
                                                        const struct fwctl_ops *ops,
                                                        size_t size)
{
  if (kshim_fault ())
    return NULL;
  struct fwctl_device *f = calloc (1, size);
  if (!f)
    return NULL;
  f->dev.parent = parent;
  f->ops = ops;
  kshim_live_fwctl++;
  return f;
}
#define fwctl_alloc_device(parent, ops, drv_struct, member) \
  ((drv_struct *) _fwctl_alloc_device ((parent), (ops), sizeof (drv_struct)))

static inline void fwctl_put (struct fwctl_device *f)
{
  if (f->registered)
    hegel_fail ("fwctl_put on a still-registered device");
  kshim_live_fwctl--;
  free (f);
}
static inline int fwctl_register (struct fwctl_device *f)
{
  if (kshim_fault ())
    return -ENOMEM;
  f->registered = 1;
  return 0;
}
static inline void fwctl_unregister (struct fwctl_device *f)
{
  f->registered = 0;
}
#endif
