/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* H10.c: shared generators and checks for comedi cmdtest properties.
**
** A cmd reaches a driver's do_cmdtest from the COMEDI_CMDTEST ioctl
** (comedi_fops.c do_cmdtest_ioctl) after only these checks:
**   - chanlist_len <= s->len_chanlist;
**   - CMDF_WRITE forced on/off by the subdevice's SDF_CMD_READ/WRITE;
**   - if the user passed a chanlist: every entry has chan < n_chan and
**     range < the range table's length (comedi_check_chanlist).  The user
**     may pass NO chanlist (cmd->chanlist == NULL) with any chanlist_len,
**     and a zero-length chanlist comes back as a zero-size allocation.
** Every other field is an arbitrary 32-bit value.  h10c_draw_cmd draws
** exactly that space, biased toward single trigger bits and boundary
** arguments so the deep steps (3, 4, 5) are reached. */
#ifndef H10C_CMD_H
#define H10C_CMD_H

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "hegel_c.h"

typedef int (*h10c_cmdtest_fn) (struct comedi_device *, struct comedi_subdevice *,
                                struct comedi_cmd *);

/* One trigger source: mostly a single TRIG_* bit, sometimes any value. */
static unsigned int h10c_draw_src (hegel_testcase *tc, const unsigned int *likely_srcs,
                                   int n_likely)
{
  int k = hegel_draw_int (tc, 0, n_likely + 9);
  if (k < n_likely)
    return likely_srcs[k];
  if (k < n_likely + 9)
    return 1u << (k - n_likely);              /* TRIG_NONE .. TRIG_OTHER */
  return (unsigned int)hegel_draw_u64 (tc, 0, UINT_MAX);
}

/* One argument: small, timing-sized, near UINT_MAX, flag-bearing, or any. */
static unsigned int h10c_draw_arg (hegel_testcase *tc)
{
  switch (hegel_draw_int (tc, 0, 5)) {
  case 0: return (unsigned int)hegel_draw_u64 (tc, 0, 64);
  case 1: return (unsigned int)hegel_draw_u64 (tc, 0, 100000);
  case 2: return (unsigned int)hegel_draw_u64 (tc, 0, 100000000);
  case 3: return UINT_MAX - (unsigned int)hegel_draw_u64 (tc, 0, 100000000);
  case 4: return ((unsigned int)hegel_draw_u64 (tc, 0, 63) << 26)
                 | (unsigned int)hegel_draw_u64 (tc, 0, 3);
  default: return (unsigned int)hegel_draw_u64 (tc, 0, UINT_MAX);
  }
}

/* A zero-size block, standing in for the kernel's ZERO_SIZE_PTR. */
static unsigned int *h10c_zero_size_chanlist (void)
{
  static unsigned int *p;
  if (!p)
    p = malloc (0);
  return p;
}

struct h10c_chan_space {
  unsigned int n_chan;
  unsigned int n_range;
  unsigned int len_chanlist;
};

/* Fill *cmd with an arbitrary cmd as do_cmdtest_ioctl can deliver it.
** likely[5][] are per-trigger lists of sources the driver accepts
** (start, scan_begin, convert, scan_end, stop). */
static void h10c_draw_cmd (hegel_testcase *tc, struct comedi_cmd *cmd,
                           const struct h10c_chan_space *cs,
                           const unsigned int *const likely[5], const int n_likely[5])
{
  memset (cmd, 0, sizeof (*cmd));
  hegel_start_span (tc, hegel_label ("h10c.cmd"));
  cmd->flags = (unsigned int)hegel_draw_int (tc, 0, 3) << 16;     /* CMDF_ROUND_* */
  cmd->start_src = h10c_draw_src (tc, likely[0], n_likely[0]);
  cmd->start_arg = h10c_draw_arg (tc);
  cmd->scan_begin_src = h10c_draw_src (tc, likely[1], n_likely[1]);
  cmd->scan_begin_arg = h10c_draw_arg (tc);
  cmd->convert_src = h10c_draw_src (tc, likely[2], n_likely[2]);
  cmd->convert_arg = h10c_draw_arg (tc);
  cmd->scan_end_src = h10c_draw_src (tc, likely[3], n_likely[3]);
  cmd->scan_end_arg = h10c_draw_arg (tc);
  cmd->stop_src = h10c_draw_src (tc, likely[4], n_likely[4]);
  cmd->stop_arg = h10c_draw_arg (tc);
  cmd->chanlist_len = (unsigned int)hegel_draw_int (tc, 0, (int)cs->len_chanlist);
  /* scan_end_arg == chanlist_len is what every driver wants: make it common */
  if (hegel_draw_bool (tc))
    cmd->scan_end_arg = cmd->chanlist_len;
  if (hegel_draw_int (tc, 0, 3) == 0) {
    cmd->chanlist = NULL;                      /* CMDTEST without a chanlist */
  } else if (cmd->chanlist_len == 0) {
    cmd->chanlist = h10c_zero_size_chanlist ();
  } else {
    cmd->chanlist = hegel_alloc (tc, cmd->chanlist_len * sizeof (unsigned int));
    for (unsigned int i = 0; i < cmd->chanlist_len; i++) {
      hegel_start_span (tc, hegel_label ("h10c.chanspec"));
      unsigned int chan = (unsigned int)hegel_draw_int (tc, 0, (int)cs->n_chan - 1);
      unsigned int range = (unsigned int)hegel_draw_int (tc, 0, (int)cs->n_range - 1);
      unsigned int aref = (unsigned int)hegel_draw_int (tc, 0, 3);
      unsigned int flags = 0;
      if (hegel_draw_int (tc, 0, 7) == 0)
        flags = (unsigned int)hegel_draw_u64 (tc, 0, 63) << 26;
      cmd->chanlist[i] = CR_PACK_FLAGS (chan, range, aref, flags);
      hegel_stop_span (tc, 0);
    }
  }
  hegel_stop_span (tc, 0);
}

static void h10c_note_cmd (hegel_testcase *tc, const char *tag, const struct comedi_cmd *c)
{
  char buf[512];
  snprintf (buf, sizeof buf,
            "%s: flags=0x%x start=0x%x/%u scan_begin=0x%x/%u convert=0x%x/%u "
            "scan_end=0x%x/%u stop=0x%x/%u chanlist=%s len=%u",
            tag, c->flags, c->start_src, c->start_arg, c->scan_begin_src, c->scan_begin_arg,
            c->convert_src, c->convert_arg, c->scan_end_src, c->scan_end_arg,
            c->stop_src, c->stop_arg, c->chanlist ? "yes" : "NULL", c->chanlist_len);
  hegel_note (tc, buf);
  if (c->chanlist) {
    int off = snprintf (buf, sizeof buf, "%s chanlist:", tag);
    for (unsigned int i = 0; i < c->chanlist_len && off < (int)sizeof buf - 24; i++)
      off += snprintf (buf + off, sizeof buf - off, " %u/%u/%u%s", CR_CHAN (c->chanlist[i]),
                       CR_RANGE (c->chanlist[i]), CR_AREF (c->chanlist[i]),
                       (c->chanlist[i] & CR_FLAGS_MASK) ? "+f" : "");
    hegel_note (tc, buf);
  }
}

/* The scalar fields of a cmd (everything but the chanlist pointer). */
static int h10c_cmd_same (const struct comedi_cmd *a, const struct comedi_cmd *b)
{
  return a->flags == b->flags && a->start_src == b->start_src && a->start_arg == b->start_arg
      && a->scan_begin_src == b->scan_begin_src && a->scan_begin_arg == b->scan_begin_arg
      && a->convert_src == b->convert_src && a->convert_arg == b->convert_arg
      && a->scan_end_src == b->scan_end_src && a->scan_end_arg == b->scan_end_arg
      && a->stop_src == b->stop_src && a->stop_arg == b->stop_arg
      && a->chanlist_len == b->chanlist_len && a->chanlist == b->chanlist;
}

/* The convergence contract every cmdtest is used under (comedilib and
** userspace loop "cmdtest until it stops changing"):
**   (a) a cmd the driver accepts (returns 0) is left unchanged;
**   (b) a cmd the driver fixed at step 3 or 4 settles: retesting the
**       driver's own output reaches 0 (or 5: a chanlist the driver
**       cannot fix, or a stable 3: the cmd unchanged, nothing left to
**       fix) within a few passes, never bouncing back to 1/2, and never
**       cycling at 3/4 with a cmd that keeps changing.
** Returns the final result. */
static int h10c_check_convergence (hegel_testcase *tc, h10c_cmdtest_fn fn,
                                   struct comedi_device *dev, struct comedi_subdevice *s,
                                   struct comedi_cmd *cmd)
{
  struct comedi_cmd before = *cmd;
  int r = fn (dev, s, cmd);
  char msg[64];
  snprintf (msg, sizeof msg, "pass 1 -> %d", r);
  hegel_note (tc, msg);
  if (r == 0) {
    h10c_note_cmd (tc, "after", cmd);
    HEGEL_ASSERT (h10c_cmd_same (&before, cmd),
                  "cmdtest returned 0 but changed the cmd");
    return 0;
  }
  if (r < 3)
    return r;                    /* bad trigger sources: nothing to converge */
  for (int pass = 2; pass <= 6; pass++) {
    struct comedi_cmd prev = *cmd;
    int r2 = fn (dev, s, cmd);
    snprintf (msg, sizeof msg, "pass %d -> %d", pass, r2);
    hegel_note (tc, msg);
    h10c_note_cmd (tc, "now", cmd);
    HEGEL_ASSERT (r2 >= 3,
                  "retesting the driver's own fixed cmd failed at step %d", r2);
    if (r2 == 0) {
      HEGEL_ASSERT (h10c_cmd_same (&prev, cmd),
                    "cmdtest returned 0 but changed the cmd");
      return 0;
    }
    if (r2 == 5)
      return 5;
    /* a stable step-3 rejection (nothing left to fix, cmd unchanged) is
    ** the driver saying "impossible": the loop stops there, which is fine */
    if (r2 == 3 && h10c_cmd_same (&prev, cmd))
      return 3;
    if (pass == 6)
      HEGEL_ASSERT (0, "cmdtest still returns %d after %d passes on its own output",
                    r2, pass);
  }
  return r;
}

#endif /* H10C_CMD_H */
