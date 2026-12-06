/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for drivers/dma/idxd/idxd.h: the idxd core as the iaa sub-driver
** sees it.  Only the fields and helpers iaa_crypto_main.c touches; the
** descriptor path goes to a fake device (kshim_hw_submit, set by the test).
** idxd_alloc_desc / idxd_free_desc keep a ledger (double free fails). */
#ifndef KSHIM_IDXD_H
#define KSHIM_IDXD_H

#include "kshim.h"
#include <uapi/linux/idxd.h>

enum idxd_type { IDXD_TYPE_UNKNOWN = -1, IDXD_TYPE_DSA = 0, IDXD_TYPE_IAX, IDXD_TYPE_MAX };
enum idxd_device_state { IDXD_DEV_HALTED = -1, IDXD_DEV_DISABLED = 0, IDXD_DEV_ENABLED };
enum idxd_wq_type { IDXD_WQT_NONE = 0, IDXD_WQT_KERNEL, IDXD_WQT_USER };
enum idxd_dev_type {
  IDXD_DEV_NONE = -1,
  IDXD_DEV_DSA = 0,
  IDXD_DEV_IAX,
  IDXD_DEV_WQ,
  IDXD_DEV_GROUP,
  IDXD_DEV_ENGINE,
  IDXD_DEV_CDEV,
  IDXD_DEV_CDEV_FILE,
  IDXD_DEV_MAX_TYPE,
};
enum idxd_complete_type {
  IDXD_COMPLETE_NORMAL = 0,
  IDXD_COMPLETE_ABORT,
  IDXD_COMPLETE_DEV_FAIL,
};
enum idxd_op_type { IDXD_OP_BLOCK = 0, IDXD_OP_NONBLOCK = 1 };

struct idxd_dev {
  struct device      conf_dev;
  enum idxd_dev_type type;
};
struct idxd_driver_data { enum idxd_type type; };

struct idxd_device {
  struct idxd_dev           idxd_dev;
  int                       id;
  struct pci_dev           *pdev;
  int                       max_wqs;
  spinlock_t                dev_lock;
  enum idxd_device_state    state;
  struct idxd_driver_data  *data;
  u32                       cmd_status;
};

struct idxd_wq {
  struct idxd_dev        idxd_dev;
  int                    id;
  struct idxd_device    *idxd;
  struct mutex           wq_lock;
  enum idxd_wq_type      type;
  char                   driver_name[32];
  int                    client_count;
  int                    kshim_enabled;
};

struct crypto_ctx {
  struct acomp_req  *req;
  struct crypto_tfm *tfm;
  dma_addr_t         src_addr;
  dma_addr_t         dst_addr;
  bool               compress;
};

struct idxd_desc {
  struct iax_hw_desc           *iax_hw;
  dma_addr_t                    desc_dma;
  struct iax_completion_record *iax_completion;
  dma_addr_t                    compl_dma;
  struct crypto_ctx             crypto;
  struct list_head              list;
  int                           id;
  int                           cpu;
  struct idxd_wq               *wq;
  /* shim bookkeeping */
  int                           kshim_live;
  int                           kshim_pending;   /* submitted with RCI, not completed */
};

struct idxd_device_driver {
  const char          *name;
  enum idxd_dev_type  *type;
  int  (*probe) (struct idxd_dev *idxd_dev);
  void (*remove) (struct idxd_dev *idxd_dev);
  void (*desc_complete) (struct idxd_desc *desc, enum idxd_complete_type comp_type,
                         bool free_desc, void *ctx, u32 *status);
  struct device_driver drv;
};

#define idxd_dev_to_wq(idxd_dev_ptr) container_of (idxd_dev_ptr, struct idxd_wq, idxd_dev)
#define wq_confdev(wq) (&(wq)->idxd_dev.conf_dev)
#define MODULE_ALIAS_IDXD_DEVICE(type) KSHIM_DECL

static inline void idxd_wq_get (struct idxd_wq *wq) { wq->client_count++; }
static inline void idxd_wq_put (struct idxd_wq *wq) { wq->client_count--; }
static inline void idxd_wq_set_private (struct idxd_wq *wq, void *p) { dev_set_drvdata (wq_confdev (wq), p); }
static inline void *idxd_wq_get_private (struct idxd_wq *wq) { return dev_get_drvdata (wq_confdev (wq)); }
static inline int idxd_wq_driver_name_match (struct idxd_wq *wq, struct device *dev)
{
  return strncmp (wq->driver_name, dev->driver->name, strlen (dev->driver->name)) == 0;
}

static int kshim_enable_wq_fail;   /* non-zero: the next idxd_drv_enable_wq fails */
static inline int idxd_drv_enable_wq (struct idxd_wq *wq)
{
  if (kshim_enable_wq_fail) {
    kshim_enable_wq_fail = 0;
    return -EIO;
  }
  if (wq->kshim_enabled)
    kshim_fail ("idxd_drv_enable_wq twice", "enabling a wq that is already enabled");
  wq->kshim_enabled = 1;
  return 0;
}
static inline void idxd_drv_disable_wq (struct idxd_wq *wq)
{
  if (!wq->kshim_enabled)
    kshim_fail ("idxd_drv_disable_wq twice", "disabling a wq that is not enabled");
  wq->kshim_enabled = 0;
}
static inline void idxd_wq_quiesce (struct idxd_wq *wq) { (void) wq; }

static inline int idxd_driver_register (struct idxd_device_driver *drv)
{
  drv->drv.name = drv->name;   /* __idxd_driver_register does this */
  return 0;
}
static inline void idxd_driver_unregister (struct idxd_device_driver *drv) { (void) drv; }

/* ---- descriptors and the fake device ---- */
static long kshim_live_descs;
static int  kshim_desc_alloc_fail;   /* non-zero: the next idxd_alloc_desc fails */
/* The test's device model: called by idxd_submit_desc.  Fills the
** completion record (sync) or leaves it for later (RCI).  Returns 0 or a
** submission error. */
static int (*kshim_hw_submit) (struct idxd_wq *wq, struct idxd_desc *desc);

static inline struct idxd_desc *idxd_alloc_desc (struct idxd_wq *wq, enum idxd_op_type optype)
{
  struct idxd_desc *d;
  (void) optype;
  if (kshim_desc_alloc_fail) {
    kshim_desc_alloc_fail = 0;
    return ERR_PTR (-EIO);
  }
  d = calloc (1, sizeof *d);
  d->iax_hw = calloc (1, sizeof *d->iax_hw);
  d->iax_completion = calloc (1, sizeof *d->iax_completion);
  d->compl_dma = (dma_addr_t) (uintptr_t) d->iax_completion;
  d->wq = wq;
  d->kshim_live = 1;
  kshim_live_descs++;
  return d;
}
static inline void idxd_free_desc (struct idxd_wq *wq, struct idxd_desc *d)
{
  if (d->wq != wq)
    kshim_fail ("idxd_free_desc wrong wq", "idxd_free_desc: descriptor freed to another wq");
  if (!d->kshim_live)
    kshim_fail ("idxd_free_desc double free", "idxd_free_desc: descriptor already freed");
  if (d->kshim_pending)
    kshim_fail ("idxd_free_desc in flight",
                "idxd_free_desc: descriptor still owned by the device");
  d->kshim_live = 0;
  kshim_live_descs--;
  /* keep the memory (poisoned) so a use after free reads a dead descriptor
  ** instead of being silently reused; ASan still sees the inner buffers */
  free (d->iax_hw);
  free (d->iax_completion);
  d->iax_hw = NULL;
  d->iax_completion = NULL;
}
static inline int idxd_submit_desc (struct idxd_wq *wq, struct idxd_desc *d)
{
  if (!d->kshim_live)
    kshim_fail ("idxd_submit_desc dead", "submitting a freed descriptor");
  if (kshim_hw_submit)
    return kshim_hw_submit (wq, d);
  d->iax_completion->status = IAX_COMP_SUCCESS;
  d->iax_completion->output_size = d->iax_hw->max_dst_size;
  return 0;
}

#endif /* KSHIM_IDXD_H */
