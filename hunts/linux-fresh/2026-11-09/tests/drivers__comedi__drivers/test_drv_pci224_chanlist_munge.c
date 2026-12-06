/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* amplc_pci224.c: pci224_ao_check_chanlist and pci224_ao_munge.
**
** Properties:
**  1. chanlist model (from the check's own messages): a list of valid
**     entries is accepted iff it has no duplicate channel and every
**     entry's range maps to the same jumper setting
**     (board->ao_range_check: all equal on PCI224, {0,1} vs {2,3} on
**     PCI234);
**  2. munge round trip: every sample v in [0, maxdata] becomes the
**     16-bit DAC code the DACCON polarity expects — v << (16 - ao_bits)
**     for a unipolar range, that minus 32768 (two's complement) for a
**     bipolar one — so decoding the code gives v back, and the order of
**     samples is preserved (monotonic codes). */
#include "hegel_c.h"
#include "drivers/comedi/drivers/amplc_pci224.c"
#include "comedi_stubs.h"

static void setup (hegel_testcase *tc, struct comedi_device *dev, struct comedi_subdevice *s,
                   struct comedi_async *async, const struct pci224_board **out)
{
  int model = hegel_draw_int (tc, 0, 1);
  const struct pci224_board *board = &pci224_boards[model];
  memset (dev, 0, sizeof *dev);
  memset (s, 0, sizeof *s);
  memset (async, 0, sizeof *async);
  dev->board_ptr = board;
  s->device = dev;
  s->async = async;
  s->n_chan = board->ao_chans;
  s->maxdata = (1 << board->ao_bits) - 1;
  s->range_table = board->ao_range;
  s->len_chanlist = s->n_chan;
  *out = board;
  hegel_note (tc, board->name);
}

static void test_chanlist (hegel_testcase *tc)
{
  static struct comedi_device dev;
  static struct comedi_subdevice s;
  static struct comedi_async async;
  const struct pci224_board *board;
  setup (tc, &dev, &s, &async, &board);

  unsigned int len = (unsigned int)hegel_draw_int (tc, 1, (int)board->ao_chans);
  unsigned int *list = hegel_alloc (tc, len * sizeof (unsigned int));
  bool dup = false, mixed = false;
  unsigned int seen = 0;
  for (unsigned int i = 0; i < len; i++) {
    unsigned int chan = (unsigned int)hegel_draw_int (tc, 0, (int)board->ao_chans - 1);
    unsigned int range = (unsigned int)hegel_draw_int (tc, 0, board->ao_range->length - 1);
    list[i] = CR_PACK (chan, range, AREF_GROUND);
    if (seen & (1u << chan))
      dup = true;
    seen |= 1u << chan;
    if (board->ao_range_check[range] != board->ao_range_check[CR_RANGE (list[0])])
      mixed = true;
  }
  struct comedi_cmd cmd;
  memset (&cmd, 0, sizeof cmd);
  cmd.chanlist = list;
  cmd.chanlist_len = len;
  int ret = pci224_ao_check_chanlist (&dev, &s, &cmd);
  HEGEL_ASSERT ((ret == 0) == (!dup && !mixed),
                "check_chanlist=%d but duplicate=%d incompatible-ranges=%d", ret, dup, mixed);
}

static void test_munge (hegel_testcase *tc)
{
  static struct comedi_device dev;
  static struct comedi_subdevice s;
  static struct comedi_async async;
  const struct pci224_board *board;
  setup (tc, &dev, &s, &async, &board);

  unsigned int range = (unsigned int)hegel_draw_int (tc, 0, board->ao_range->length - 1);
  unsigned int chanspec = CR_PACK (0, range, AREF_GROUND);
  async.cmd.chanlist = &chanspec;
  async.cmd.chanlist_len = 1;
  bool unipolar = (board->ao_hwrange[range] & PCI224_DACCON_POLAR_MASK)
                  == PCI224_DACCON_POLAR_UNI;
  unsigned int shift = 16 - board->ao_bits;

  unsigned int n = (unsigned int)hegel_draw_int (tc, 1, 32);
  unsigned short *in = hegel_alloc (tc, n * sizeof (unsigned short));
  unsigned short *buf = hegel_alloc (tc, n * sizeof (unsigned short));
  for (unsigned int i = 0; i < n; i++)
    in[i] = (unsigned short)hegel_draw_int (tc, 0, (int)s.maxdata);
  memcpy (buf, in, n * sizeof (unsigned short));
  pci224_ao_munge (&dev, &s, buf, n * sizeof (unsigned short), 0);

  for (unsigned int i = 0; i < n; i++) {
    long code = unipolar ? (long)buf[i] : (long)(int16_t)buf[i];
    long expect = unipolar ? ((long)in[i] << shift) : ((long)in[i] << shift) - 32768;
    HEGEL_ASSERT (code == expect, "sample %u: %u -> code %ld, expected %ld (%s)", i, in[i],
                  code, expect, unipolar ? "unipolar" : "bipolar");
    long back = unipolar ? (code >> shift) : ((code + 32768) >> shift);
    HEGEL_ASSERT (back == in[i], "sample %u does not decode back: %u -> %ld", i, in[i], back);
    if (i > 0 && in[i] > in[i - 1]) {
      long prev = unipolar ? (long)buf[i - 1] : (long)(int16_t)buf[i - 1];
      HEGEL_ASSERT (code > prev, "munge is not monotonic at sample %u", i);
    }
  }
}

int main (void)
{
  hegel_run_test_n (test_chanlist, 1000);
  hegel_run_test_n (test_munge, 1000);
  return 0;
}
