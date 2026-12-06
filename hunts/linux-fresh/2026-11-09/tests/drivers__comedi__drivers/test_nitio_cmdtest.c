/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (ni_tiocmd.c, ni_tio_cmdtest), the comedi cmdtest contract:
**   - idempotence: a command that passes (returns 0) passes again and is
**     left unchanged by both calls;
**   - steps 3+ only fix arguments: when cmdtest returns 3 or more, no
**     *_src field was changed, and running cmdtest again on the fixed-up
**     command does not return 1 or 2;
**   - the return value is always one of 0..5.
** Commands are drawn around the valid space: each source a single trigger
** bit, a combination, or a raw word; arguments 0, chanlist_len, a register
** value or a device-global PFI name.  The routing tables are a fake that
** accepts PFI0..15 as counter gate sources (register values 1..16). */
#include "drivers/comedi/drivers/ni_tio.c"
#include "drivers/comedi/drivers/ni_tiocmd.c"
#include "nitio_fake.h"

/* ---- stand-ins for the mite and ni_routes symbols ni_tiocmd.c links to ---- */
void mite_dma_arm (struct mite_channel *mite_chan) { (void)mite_chan; }
void mite_dma_disarm (struct mite_channel *mite_chan) { (void)mite_chan; }
void mite_prep_dma (struct mite_channel *mite_chan, unsigned int num_device_bits,
                    unsigned int num_memory_bits)
{
  (void)mite_chan; (void)num_device_bits; (void)num_memory_bits;
}
int mite_done (struct mite_channel *mite_chan) { (void)mite_chan; return 1; }
void mite_ack_linkc (struct mite_channel *mite_chan, struct comedi_subdevice *s, bool sync)
{
  (void)mite_chan; (void)s; (void)sync;
}

static bool fake_is_gate (int dest)
{
  return dest >= (int)NI_CtrGate (0) && dest <= (int)NI_CtrGate (-1);
}

s8 ni_route_to_register (const int src, const int dest, const struct ni_route_tables *tables)
{
  (void)tables;
  if (fake_is_gate (dest) && src >= (int)NI_PFI (0) && src <= (int)NI_PFI (15))
    return (s8)(src - (int)NI_PFI (0) + 1);
  return -1;
}

int ni_find_route_source (const u8 src_sel_reg_value, const int dest,
                          const struct ni_route_tables *tables)
{
  (void)tables;
  if (fake_is_gate (dest) && src_sel_reg_value >= 1 && src_sel_reg_value <= 16)
    return (int)NI_PFI (src_sel_reg_value - 1);
  return -EINVAL;
}

/* A trigger source: usually one of the bits the field accepts (pref, so
** that passing commands are common), sometimes any single bit, a pair of
** bits, or a raw word. */
static unsigned int draw_src (hegel_testcase *tc, unsigned int pref)
{
  static const unsigned int bits[] = {
    TRIG_NONE, TRIG_NOW, TRIG_FOLLOW, TRIG_TIME, TRIG_TIMER,
    TRIG_COUNT, TRIG_EXT, TRIG_INT, TRIG_OTHER,
  };
  unsigned int pick[9], n = 0, i;

  for (i = 0; i < 9; i++)
    if (pref & bits[i])
      pick[n++] = bits[i];
  switch (hegel_draw_int (tc, 0, 7)) {
  case 0:
    return bits[hegel_draw_int (tc, 0, 8)] | bits[hegel_draw_int (tc, 0, 8)];
  case 1:
    return (unsigned int)hegel_draw_u64 (tc, 0, UINT32_MAX);
  case 2:
    return bits[hegel_draw_int (tc, 0, 8)];
  default:
    return pick[hegel_draw_int (tc, 0, (int)n - 1)];
  }
}

static unsigned int draw_arg (hegel_testcase *tc, unsigned int chanlist_len)
{
  switch (hegel_draw_int (tc, 0, 4)) {
  case 0:  return chanlist_len;
  case 1:  return (unsigned int)hegel_draw_int (tc, 0, 40);
  case 2:  return NI_PFI (hegel_draw_int (tc, 0, 63)) | (hegel_draw_bool (tc) ? CR_INVERT : 0u);
  case 3:  return (unsigned int)hegel_draw_u64 (tc, 0, UINT32_MAX);
  default: return 0;
  }
}

static void test_cmdtest (hegel_testcase *tc)
{
  enum ni_gpct_variant v;
  struct ni_gpct_device *d = nf_draw_device (tc, 0, 2, &v);
  struct ni_gpct *c = nf_draw_counter (tc, d);
  struct comedi_cmd cmd, orig, again;
  unsigned int chanlist[4] = { 0, 0, 0, 0 };
  char buf[256];
  int r1, r2;

  memset (&cmd, 0, sizeof cmd);
  cmd.chanlist_len = (unsigned int)hegel_draw_int (tc, 0, 4);
  cmd.chanlist = cmd.chanlist_len ? chanlist : NULL;
  cmd.flags = hegel_draw_bool (tc) ? CMDF_WAKE_EOS : 0u;
  cmd.start_src = draw_src (tc, TRIG_NOW | TRIG_INT | TRIG_OTHER | TRIG_EXT);
  cmd.start_arg = draw_arg (tc, cmd.chanlist_len);
  cmd.scan_begin_src = draw_src (tc, TRIG_FOLLOW | TRIG_EXT | TRIG_OTHER);
  cmd.scan_begin_arg = draw_arg (tc, cmd.chanlist_len);
  cmd.convert_src = draw_src (tc, TRIG_NOW | TRIG_EXT | TRIG_OTHER);
  cmd.convert_arg = draw_arg (tc, cmd.chanlist_len);
  cmd.scan_end_src = draw_src (tc, TRIG_COUNT);
  cmd.scan_end_arg = draw_arg (tc, cmd.chanlist_len);
  cmd.stop_src = draw_src (tc, TRIG_NONE);
  cmd.stop_arg = draw_arg (tc, cmd.chanlist_len);

  snprintf (buf, sizeof buf,
            "cmd: start %x/%x scan_begin %x/%x convert %x/%x scan_end %x/%x stop %x/%x len %u",
            cmd.start_src, cmd.start_arg, cmd.scan_begin_src, cmd.scan_begin_arg,
            cmd.convert_src, cmd.convert_arg, cmd.scan_end_src, cmd.scan_end_arg,
            cmd.stop_src, cmd.stop_arg, cmd.chanlist_len);
  hegel_note (tc, buf);

  nf_subdev.private = c;
  orig = cmd;
  r1 = ni_tio_cmdtest (&nf_cdev, &nf_subdev, &cmd);
  HEGEL_ASSERT (r1 >= 0 && r1 <= 5, "cmdtest returned %d", r1);
  if (r1 == 0) {
    HEGEL_ASSERT (memcmp (&cmd, &orig, sizeof cmd) == 0, "a passing cmdtest modified the command");
    again = cmd;
    r2 = ni_tio_cmdtest (&nf_cdev, &nf_subdev, &again);
    HEGEL_ASSERT (r2 == 0, "cmdtest not idempotent: second call returned %d", r2);
    HEGEL_ASSERT (memcmp (&cmd, &again, sizeof cmd) == 0, "second cmdtest modified the command");

    /* A command cmdtest accepted must be startable.  TRIG_EXT start
    ** triggers are excluded: ni_tio_cmdtest documents that it does not
    ** check start_arg yet (commented-out ni_check_trigger_arg). */
    if (cmd.start_src != TRIG_EXT) {
      static struct mite_channel chan;
      static struct comedi_async async;
      int r3;

      memset (&chan, 0, sizeof chan);
      memset (&async, 0, sizeof async);
      async.prealloc_bufsz = 4096;
      async.cmd = cmd;
      nf_subdev.async = &async;
      ni_tio_set_mite_channel (c, &chan);
      r3 = ni_tio_cmd (&nf_cdev, &nf_subdev);
      HEGEL_ASSERT (r3 == 0, "cmdtest accepted the command but ni_tio_cmd returned %d", r3);
      ni_tio_cancel (c);
      ni_tio_set_mite_channel (c, NULL);
      nf_subdev.async = NULL;
    }
  } else if (r1 >= 3) {
    HEGEL_ASSERT (cmd.start_src == orig.start_src && cmd.scan_begin_src == orig.scan_begin_src &&
                  cmd.convert_src == orig.convert_src && cmd.scan_end_src == orig.scan_end_src &&
                  cmd.stop_src == orig.stop_src,
                  "cmdtest returned %d but changed a trigger source", r1);
    again = cmd;
    r2 = ni_tio_cmdtest (&nf_cdev, &nf_subdev, &again);
    HEGEL_ASSERT (r2 == 0 || r2 >= 3,
                  "fixed-up command (step %d) now fails trigger checks (step %d)", r1, r2);
  }
  ni_gpct_device_destroy (d);
}

int main (void)
{
  hegel_run_test_n (test_cmdtest, 2000);
  return 0;
}
