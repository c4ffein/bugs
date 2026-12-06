/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Behavioural stand-ins for the three comedi core helpers comedi_8255.c
** calls (they live in drivers/comedi/drivers.c and comedi_fops.c, outside
** this module).  Written from their kernel-doc:
**   comedi_alloc_spriv      zeroed allocation hung on s->private (NULL on
**                           failure; failures injected via shim slab.h);
**   comedi_dio_update_state data[0] = mask of channels to change (limited
**                           to the subdevice's channels), data[1] = their
**                           new values; updates s->state, returns the mask;
**   comedi_dio_insn_config  INPUT / OUTPUT clear / set the channel group's
**                           io_bits (mask, or the channel's own bit when 0)
**                           and return 0; QUERY stores COMEDI_INPUT/OUTPUT
**                           in data[1] and returns insn->n; else -EINVAL.
** Include after the kernel .c. */
#ifndef COMEDI_CORE_STUBS_H
#define COMEDI_CORE_STUBS_H

void * comedi_alloc_spriv (struct comedi_subdevice * s, size_t size)
{
  void * p = kzalloc (size, GFP_KERNEL);
  s->private = p;
  return p;
}

unsigned int comedi_dio_update_state (struct comedi_subdevice * s, unsigned int * data)
{
  unsigned int chans = s->n_chan >= 32 ? 0xffffffffu : ((1u << s->n_chan) - 1);
  unsigned int change = data[0] & chans;
  if (change != 0)
    s->state = (s->state & ~change) | (data[1] & change);
  return change;
}

int comedi_dio_insn_config (struct comedi_device * dev, struct comedi_subdevice * s,
                            struct comedi_insn * insn, unsigned int * data, unsigned int mask)
{
  unsigned int chan = CR_CHAN (insn->chanspec);
  (void) dev;
  if (mask == 0 && chan < 32)
    mask = 1u << chan;
  if (data[0] == INSN_CONFIG_DIO_INPUT) {
    s->io_bits &= ~mask;
    return 0;
  }
  if (data[0] == INSN_CONFIG_DIO_OUTPUT) {
    s->io_bits |= mask;
    return 0;
  }
  if (data[0] == INSN_CONFIG_DIO_QUERY) {
    data[1] = (s->io_bits & mask) ? COMEDI_OUTPUT : COMEDI_INPUT;
    return (int) insn->n;
  }
  return -EINVAL;
}

#endif
