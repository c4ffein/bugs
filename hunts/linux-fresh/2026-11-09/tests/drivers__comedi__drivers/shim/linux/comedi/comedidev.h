/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: the slice of comedidev.h that comedi_8254.c / comedi_8255.c use.
** Constants and struct comedi_insn come from the kernel's uapi comedi.h.
** The comedi core helpers (drivers/comedi/drivers.c, comedi_fops.c: a
** different module) are only declared here; comedi_core_stubs.h defines
** behavioural stand-ins. */
#ifndef SHIM_COMEDIDEV_H
#define SHIM_COMEDIDEV_H
#include <linux/types.h>
#include <linux/errno.h>
#include <linux/math.h>
#include "include/uapi/linux/comedi.h"

struct comedi_device {
  const char * board_name;
  void * private;
  void * pacer;
  void * mmio;
  unsigned long iobase;
};

struct comedi_lrange {
  int length;
};
static const struct comedi_lrange range_unknown = { 1 };
static const struct comedi_lrange range_digital = { 1 };

struct comedi_subdevice;
typedef int comedi_insn_fn (struct comedi_device * dev, struct comedi_subdevice * s,
                            struct comedi_insn * insn, unsigned int * data);

struct comedi_subdevice {
  struct comedi_device * device;
  int type;
  int n_chan;
  int subdev_flags;
  int len_chanlist;
  void * private;
  unsigned int maxdata;
  const struct comedi_lrange * range_table;
  unsigned int state;
  unsigned int io_bits;
  comedi_insn_fn * insn_read;
  comedi_insn_fn * insn_write;
  comedi_insn_fn * insn_bits;
  comedi_insn_fn * insn_config;
};

void * comedi_alloc_spriv (struct comedi_subdevice * s, size_t size);
int comedi_dio_insn_config (struct comedi_device * dev, struct comedi_subdevice * s,
                            struct comedi_insn * insn, unsigned int * data, unsigned int mask);
unsigned int comedi_dio_update_state (struct comedi_subdevice * s, unsigned int * data);
#endif
