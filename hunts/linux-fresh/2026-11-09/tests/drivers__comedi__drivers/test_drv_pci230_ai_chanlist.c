/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* amplc_pci230.c: pci230_ai_check_chanlist.
**
** Property (contract from the driver's own rules and messages): every
** channel list the PCI230 scan hardware supports is accepted.  Built by
** construction from the rules the function states:
**   - one analogue reference for the whole list (single-ended or diff);
**   - differential channels are "0 to max_diff_chan" with
**     max_diff_chan = n_chan/2 - 1 (16 inputs: 8 pairs, 0..7; the same
**     bound pci230_ai_insn_read applies: chan >= n_chan/2 is invalid);
**   - a strictly increasing subsequence, repeated exactly;
**   - all ranges bipolar or all unipolar;
**   - single-ended channels of one pair (2k, 2k+1) share a range;
**   - hardware versions 1..3: a multi-channel sequence starts at 0.
** And the converse on one mutation: a list whose analogue references
** differ is rejected. */
#include "hegel_c.h"
#include "drivers/comedi/drivers/amplc_pci230.c"
#include "comedi_stubs.h"

static void test_ai_chanlist (hegel_testcase *tc)
{
  static struct comedi_device dev;
  static struct comedi_subdevice s;
  static struct pci230_private priv;
  memset (&dev, 0, sizeof dev);
  memset (&s, 0, sizeof s);
  memset (&priv, 0, sizeof priv);
  priv.hwver = (unsigned short)hegel_draw_int (tc, 0, 4);
  dev.board_ptr = &pci230_boards[priv.hwver ? 0 : 2];
  dev.private = &priv;
  s.device = &dev;
  s.n_chan = 16;
  s.range_table = &pci230_ai_range;
  s.len_chanlist = 256;

  bool diff = hegel_draw_bool (tc);
  unsigned int aref = diff ? AREF_DIFF : AREF_GROUND;
  unsigned int maxchan = diff ? s.n_chan / 2 : s.n_chan;   /* exclusive */
  bool bipolar = hegel_draw_bool (tc);
  bool need_ch0 = priv.hwver > 0 && priv.hwver < 4;

  /* the subsequence: a strictly increasing set of channels */
  unsigned int sub[16];
  unsigned int m = 0;
  for (unsigned int c = 0; c < maxchan; c++)
    if (hegel_draw_bool (tc))
      sub[m++] = c;
  if (m == 0)
    sub[m++] = (unsigned int)hegel_draw_int (tc, 0, (int)maxchan - 1);
  if (need_ch0 && m > 1 && sub[0] != 0) {
    for (unsigned int i = m; i > 0; i--)       /* prepend channel 0 */
      sub[i] = sub[i - 1];
    sub[0] = 0;
    m++;
    if (m > maxchan) m = maxchan;
  }
  /* one range per channel pair (diff: per channel), all of one polarity */
  unsigned int range_of[16];
  for (unsigned int c = 0; c < 16; c++)
    range_of[c] = bipolar ? (unsigned int)hegel_draw_int (tc, 0, 3)
                          : (unsigned int)hegel_draw_int (tc, 4, 6);
  unsigned int reps = (unsigned int)hegel_draw_int (tc, 1, 4);
  unsigned int len = m * reps;
  unsigned int *list = hegel_alloc (tc, len * sizeof (unsigned int));
  for (unsigned int r = 0; r < reps; r++)
    for (unsigned int i = 0; i < m; i++) {
      unsigned int c = sub[i];
      unsigned int rg = diff ? range_of[c] : range_of[c >> 1];
      list[r * m + i] = CR_PACK (c, rg, aref);
    }

  struct comedi_cmd cmd;
  memset (&cmd, 0, sizeof cmd);
  cmd.chanlist = list;
  cmd.chanlist_len = len;
  char buf[400];
  int off = snprintf (buf, sizeof buf, "hwver=%u %s %s len=%u:", priv.hwver,
                      diff ? "diff" : "se", bipolar ? "bip" : "uni", len);
  for (unsigned int i = 0; i < len && off < (int)sizeof buf - 16; i++)
    off += snprintf (buf + off, sizeof buf - off, " %u/r%u", CR_CHAN (list[i]),
                     CR_RANGE (list[i]));
  hegel_note (tc, buf);

  int ret = pci230_ai_check_chanlist (&dev, &s, &cmd);
  HEGEL_ASSERT (ret == 0, "valid chanlist rejected (%d)", ret);

  if (len >= 2) {
    unsigned int k = (unsigned int)hegel_draw_int (tc, 1, (int)len - 1);
    unsigned int saved = list[k];
    unsigned int other = diff ? AREF_GROUND : AREF_DIFF;
    if (other == AREF_DIFF && CR_CHAN (saved) >= s.n_chan / 2)
      other = AREF_COMMON;                      /* still a different aref */
    list[k] = CR_PACK (CR_CHAN (saved), CR_RANGE (saved), other);
    ret = pci230_ai_check_chanlist (&dev, &s, &cmd);
    HEGEL_ASSERT (ret != 0, "chanlist mixing analogue references accepted (entry %u)", k);
    list[k] = saved;
  }
}

int main (void)
{
  hegel_run_test_n (test_ai_chanlist, 1000);
  return 0;
}
