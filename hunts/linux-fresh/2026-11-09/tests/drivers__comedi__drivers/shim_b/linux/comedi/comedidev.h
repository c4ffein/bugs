/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/comedi/comedidev.h>: only the structures, fields and
** helpers that ni_tio.c, ni_tiocmd.c and mite.c touch.  The comedi_buf_*
** helpers follow the accounting rules of drivers/comedi/comedi_buf.c
** (a subdevice that is always "running"); the comedi_check_trigger_*
** helpers follow comedidev.h's documented semantics. */
#ifndef SHIM_B_COMEDIDEV_H
#define SHIM_B_COMEDIDEV_H

#include <kshim_b.h>
#include <linux/comedi.h>


enum comedi_cb {
  COMEDI_CB_EOS      = BIT (0),
  COMEDI_CB_EOA      = BIT (1),
  COMEDI_CB_BLOCK    = BIT (2),
  COMEDI_CB_EOBUF    = BIT (3),
  COMEDI_CB_ERROR    = BIT (4),
  COMEDI_CB_OVERFLOW = BIT (5),
  COMEDI_CB_ERROR_MASK  = (BIT (4) | BIT (5)),
  COMEDI_CB_CANCEL_MASK = (BIT (1) | BIT (4) | BIT (5)),
};

struct comedi_device;
struct comedi_subdevice;

struct comedi_buf_page {
  void *virt_addr;
  dma_addr_t dma_addr;
};

struct comedi_buf_map {
  struct device *dma_hw_dev;
  struct comedi_buf_page *page_list;
  unsigned int n_pages;
};

struct comedi_async {
  void *prealloc_buf;
  unsigned int prealloc_bufsz;
  struct comedi_buf_map *buf_map;
  unsigned int max_bufsize;
  unsigned int buf_write_count;
  unsigned int buf_write_alloc_count;
  unsigned int buf_read_count;
  unsigned int buf_read_alloc_count;
  unsigned int buf_write_ptr;
  unsigned int buf_read_ptr;
  unsigned int cur_chan;
  unsigned int scans_done;
  unsigned int scan_progress;
  unsigned int munge_chan;
  unsigned int munge_count;
  unsigned int munge_ptr;
  unsigned int events;
  struct comedi_cmd cmd;
  unsigned int cb_mask;
  int (*inttrig)(struct comedi_device *dev, struct comedi_subdevice *s,
                 unsigned int x);
};

struct comedi_subdevice {
  struct comedi_device *device;
  int index;
  int type;
  int n_chan;
  int subdev_flags;
  int len_chanlist;
  void *private;
  struct comedi_async *async;
  void *lock;
  void *busy;
  unsigned int runflags;
  unsigned int maxdata;
};

struct comedi_device {
  int use_count;
  const void *driver;
  void *private;
  struct device *class_dev;
  int minor;
  unsigned int detach_count;
  struct device *hw_dev;
  const char *board_name;
  const void *board_ptr;
  bool attached;
  bool ioenabled;
  unsigned int irq;
  void __iomem *mmio;
  unsigned long iobase;
  unsigned long iolen;
  int n_subdevices;
  struct comedi_subdevice *subdevices;
};

/* ---- trigger checks (comedidev.h semantics) ---- */
static inline int comedi_check_trigger_src (unsigned int *src, unsigned int flags)
{
  unsigned int orig_src = *src;

  *src = orig_src & flags;
  if (*src == TRIG_INVALID || *src != orig_src)
    return -EINVAL;
  return 0;
}

static inline int comedi_check_trigger_is_unique (unsigned int src)
{
  if ((src & (src - 1)) != 0)
    return -EINVAL;
  return 0;
}

static inline int comedi_check_trigger_arg_is (unsigned int *arg, unsigned int val)
{
  if (*arg != val) {
    *arg = val;
    return -EINVAL;
  }
  return 0;
}

static inline int comedi_check_trigger_arg_min (unsigned int *arg, unsigned int val)
{
  if (*arg < val) {
    *arg = val;
    return -EINVAL;
  }
  return 0;
}

static inline int comedi_check_trigger_arg_max (unsigned int *arg, unsigned int val)
{
  if (*arg > val) {
    *arg = val;
    return -EINVAL;
  }
  return 0;
}

/* ---- sample sizes ---- */
static inline unsigned int comedi_bytes_per_sample (struct comedi_subdevice *s)
{
  return (s->subdev_flags & SDF_LSAMPL) ? 4 : 2;
}

static inline unsigned int comedi_bytes_per_scan (struct comedi_subdevice *s)
{
  unsigned int n = s->async ? s->async->cmd.scan_end_arg : 1;

  if (n == 0)
    n = 1;
  return n * comedi_bytes_per_sample (s);
}

static inline void comedi_inc_scan_progress (struct comedi_subdevice *s,
                                             unsigned int num_bytes)
{
  s->async->scan_progress += num_bytes;
}

/* ---- buffer accounting (comedi_buf.c rules; always running) ---- */
static inline unsigned int comedi_buf_write_alloc (struct comedi_subdevice *s,
                                                   unsigned int nbytes)
{
  struct comedi_async *async = s->async;
  unsigned int free_end = async->buf_read_count + async->prealloc_bufsz;
  unsigned int unalloc = free_end - async->buf_write_alloc_count;

  if (nbytes > unalloc)
    nbytes = unalloc;
  async->buf_write_alloc_count += nbytes;
  return nbytes;
}

static inline unsigned int comedi_buf_write_free (struct comedi_subdevice *s,
                                                  unsigned int nbytes)
{
  struct comedi_async *async = s->async;
  unsigned int allocated = async->buf_write_alloc_count - async->buf_write_count;

  if (nbytes > allocated)
    nbytes = allocated;
  async->buf_write_count += nbytes;
  async->munge_count = async->buf_write_count;
  return nbytes;
}

static inline unsigned int comedi_buf_read_alloc (struct comedi_subdevice *s,
                                                  unsigned int nbytes)
{
  struct comedi_async *async = s->async;
  unsigned int available = async->munge_count - async->buf_read_alloc_count;

  if (nbytes > available)
    nbytes = available;
  async->buf_read_alloc_count += nbytes;
  return nbytes;
}

static inline unsigned int comedi_buf_read_free (struct comedi_subdevice *s,
                                                 unsigned int nbytes)
{
  struct comedi_async *async = s->async;
  unsigned int allocated = async->buf_read_alloc_count - async->buf_read_count;

  if (nbytes > allocated)
    nbytes = allocated;
  async->buf_read_count += nbytes;
  return nbytes;
}

#endif /* SHIM_B_COMEDIDEV_H */
