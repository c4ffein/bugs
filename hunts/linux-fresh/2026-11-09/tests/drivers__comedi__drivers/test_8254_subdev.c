/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* comedi_8254_subdevice_init and the subdevice's insn_read / insn_write /
** insn_config (drivers/comedi/drivers/comedi_8254.c) on the bus model.
**
** Properties (model), over a drawn sequence of instructions on channels
** 0..2 (the comedi core checks chan < n_chan = 3) with counters marked busy
** by drawn comedi_8254_set_busy calls (counter 0..4; >= 3 is ignored):
**  - init: counter subdevice, 3 channels, maxdata 0xffff, readable +
**    writable, private = the handle;
**  - a busy channel answers -EBUSY to every instruction, without bus access;
**  - insn_read returns n and fills data[0..n-1] with the counter's count;
**  - insn_write returns n and loads data[n-1] (masked by the driver's
**    0xffff limit: a larger value is not written); n = 0 writes nothing;
**  - insn_config: RESET -> mode 0 binary; SET_COUNTER_MODE data[1] -> that
**    mode, or -EINVAL for a mode > MODE5|BCD; 8254_READ_STATUS -> data[1] =
**    the chip's status byte; any other id -> the driver's insn_config hook
**    when set (its return value passed through), else -EINVAL. */
#include "t8254_common.h"

static int hook_calls;
static int hook_config (struct comedi_device * dev, struct comedi_subdevice * s,
                        struct comedi_insn * insn, unsigned int * data)
{
  hook_calls++;
  return 4242;
}

static void test_8254_subdev (hegel_testcase * tc)
{
  char buf[200];
  struct t8254_chip ch;
  struct comedi_device dev;
  struct comedi_subdevice s;
  unsigned data[17];
  int busy[3] = { 0, 0, 0 };

  memset (&dev, 0, sizeof dev);
  memset (&s, 0, sizeof s);
  t8254_draw_chip (tc, &ch, 0);
  int with_hook = hegel_draw_int (tc, 0, 1);
  if (with_hook)
    ch.t->insn_config = hook_config;
  hook_calls = 0;

  comedi_8254_subdevice_init (&s, ch.t);
  HEGEL_ASSERT (s.type == COMEDI_SUBD_COUNTER && s.n_chan == 3 && s.maxdata == 0xffff
                && (s.subdev_flags & SDF_READABLE) && (s.subdev_flags & SDF_WRITABLE)
                && s.private == ch.t && s.insn_read && s.insn_write && s.insn_config,
                "subdevice_init left the subdevice incomplete");

  hegel_collection c = hegel_collection_new (tc, 0, 25);
  while (hegel_collection_more (tc, c)) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int op = hegel_draw_int (tc, 0, 3);
    unsigned chan = (unsigned) hegel_draw_int (tc, 0, 2);
    struct comedi_insn insn;
    memset (&insn, 0, sizeof insn);
    memset (data, 0, sizeof data);
    insn.chanspec = chan | ((unsigned) hegel_draw_int (tc, 0, 3) << 16);  /* range bits */
    insn.n = (unsigned) hegel_draw_int (tc, 0, 16);
    unsigned long acc0 = shim_bus_accesses;
    int r;

    if (op == 0) {                      /* set_busy */
      unsigned ctr = (unsigned) hegel_draw_int (tc, 0, 4);
      int b = hegel_draw_int (tc, 0, 1);
      hegel_stop_span (tc, 0);
      snprintf (buf, sizeof buf, "set_busy(%u, %d)", ctr, b);
      hegel_note (tc, buf);
      comedi_8254_set_busy (ch.t, ctr, b);
      if (ctr < 3)
        busy[ctr] = b;
      HEGEL_ASSERT (ch.t->busy[0] == busy[0] && ch.t->busy[1] == busy[1]
                    && ch.t->busy[2] == busy[2], "%s: busy flags %d%d%d", buf,
                    ch.t->busy[0], ch.t->busy[1], ch.t->busy[2]);
      continue;
    }
    if (op == 1) {                      /* read */
      hegel_stop_span (tc, 0);
      snprintf (buf, sizeof buf, "insn_read chan %u n %u%s", chan, insn.n,
                busy[chan] ? " (busy)" : "");
      hegel_note (tc, buf);
      r = s.insn_read (&dev, &s, &insn, data);
      if (busy[chan]) {
        HEGEL_ASSERT (r == -EBUSY && shim_bus_accesses == acc0, "%s: returned %d", buf, r);
      } else {
        unsigned i;
        HEGEL_ASSERT (r == (int) insn.n, "%s: returned %d", buf, r);
        for (i = 0; i < insn.n; i++)
          HEGEL_ASSERT (data[i] == M.c[chan].ce, "%s: data[%u] = 0x%x, count 0x%x", buf, i,
                        data[i], M.c[chan].ce);
        HEGEL_ASSERT (data[insn.n] == 0, "%s: wrote data[%u] past n", buf, insn.n);
      }
    } else if (op == 2) {               /* write */
      unsigned i;
      for (i = 0; i < insn.n; i++)
        data[i] = (unsigned) hegel_draw_int (tc, 0, 0x1ffff);
      hegel_stop_span (tc, 0);
      unsigned ce0 = M.c[chan].ce, loads0 = M.c[chan].nloads;
      snprintf (buf, sizeof buf, "insn_write chan %u n %u last 0x%x%s", chan, insn.n,
                insn.n ? data[insn.n - 1] : 0, busy[chan] ? " (busy)" : "");
      hegel_note (tc, buf);
      r = s.insn_write (&dev, &s, &insn, data);
      if (busy[chan]) {
        HEGEL_ASSERT (r == -EBUSY && shim_bus_accesses == acc0, "%s: returned %d", buf, r);
      } else {
        HEGEL_ASSERT (r == (int) insn.n, "%s: returned %d", buf, r);
        if (insn.n && data[insn.n - 1] <= 0xffff)
          HEGEL_ASSERT (M.c[chan].ce == data[insn.n - 1] && M.c[chan].nloads == loads0 + 1,
                        "%s: count 0x%x", buf, M.c[chan].ce);
        else
          HEGEL_ASSERT (M.c[chan].ce == ce0 && M.c[chan].nloads == loads0,
                        "%s: count changed to 0x%x", buf, M.c[chan].ce);
      }
    } else {                            /* config */
      static const unsigned ids[] = { INSN_CONFIG_RESET, INSN_CONFIG_SET_COUNTER_MODE,
                                      INSN_CONFIG_8254_READ_STATUS, INSN_CONFIG_DIO_QUERY };
      unsigned id = ids[hegel_draw_int (tc, 0, 3)];
      unsigned mode = (unsigned) hegel_draw_int (tc, 0, 15);
      hegel_stop_span (tc, 0);
      data[0] = id;
      data[1] = mode;
      if (insn.n < 2)
        insn.n = 2;
      unsigned nmodes0 = M.c[chan].nmodes;
      int hook0 = hook_calls;
      snprintf (buf, sizeof buf, "insn_config chan %u id %u mode 0x%x%s", chan, id, mode,
                busy[chan] ? " (busy)" : "");
      hegel_note (tc, buf);
      r = s.insn_config (&dev, &s, &insn, data);
      if (busy[chan]) {
        HEGEL_ASSERT (r == -EBUSY && shim_bus_accesses == acc0, "%s: returned %d", buf, r);
      } else if (id == INSN_CONFIG_RESET) {
        HEGEL_ASSERT (r == (int) insn.n && M.c[chan].nmodes == nmodes0 + 1
                      && M.c[chan].ctrl == (0x30 | I8254_MODE0 | I8254_BINARY),
                      "%s: returned %d, control 0x%02x", buf, r, M.c[chan].ctrl);
      } else if (id == INSN_CONFIG_SET_COUNTER_MODE) {
        if (mode <= (I8254_MODE5 | I8254_BCD))
          HEGEL_ASSERT (r == (int) insn.n && M.c[chan].ctrl == (0x30 | mode),
                        "%s: returned %d, control 0x%02x", buf, r, M.c[chan].ctrl);
        else
          HEGEL_ASSERT (r == -EINVAL && M.c[chan].nmodes == nmodes0, "%s: returned %d", buf, r);
      } else if (id == INSN_CONFIG_8254_READ_STATUS) {
        unsigned want = (unsigned) (M.c[chan].out << 7) | (unsigned) (M.c[chan].null_count << 6)
                        | M.c[chan].ctrl;
        HEGEL_ASSERT (r == (int) insn.n && data[1] == want, "%s: returned %d status 0x%x, "
                      "chip 0x%x", buf, r, data[1], want);
      } else {
        if (with_hook)
          HEGEL_ASSERT (r == 4242 && hook_calls == hook0 + 1, "%s: hook not called (r %d)", buf,
                        r);
        else
          HEGEL_ASSERT (r == -EINVAL, "%s: returned %d", buf, r);
      }
    }
    HEGEL_ASSERT (!M.bad, "%s: %s", buf, M.bad_msg);
  }
  hegel_collection_free (tc, c);
  kfree (ch.t);
}

int main (void)
{
  hegel_run_test_n (test_8254_subdev, 1000);
  return 0;
}
