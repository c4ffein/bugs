/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (mite.c, mite_sync_dma for a memory-to-device channel), against
** the comedi buffer's accounting rules: the buffer holds data the writer
** published (read <= read_alloc <= write, modulo 2^32), the MITE has read
** N bytes from memory (device address register = N - f, f bytes in the
** FIFO).  After the sync:
**   - read_alloc covers everything published (it reserves all it can);
**   - read_count never moves backwards and never passes read_alloc;
**   - for a finite command (stop_src TRIG_COUNT), read_count never passes
**     stop_arg * bytes_per_scan;
**   - for continuous output with finite regeneration (TRIG_NONE with a
**     non-zero stop_arg) nothing is freed;
**   - otherwise, with no underrun flagged, read_count ends at N when N is
**     ahead of it and within what was reserved.
** Counts start near 0 for TRIG_COUNT (stop_count is absolute) and anywhere,
** including across the 2^32 wrap, for TRIG_NONE. */
#include "drivers/comedi/drivers/mite.c"
#include "mite_fake.h"

static void test_sync_output (hegel_testcase *tc)
{
  struct mite mite;
  struct mite_channel *ch;
  unsigned int size = (unsigned int)hegel_draw_int (tc, 1, 16) << PAGE_SHIFT;
  bool count = hegel_draw_bool (tc);
  unsigned int stop_arg = (unsigned int)hegel_draw_int (tc, 0, count ? 0xffffff : 3);
  unsigned int chans = (unsigned int)hegel_draw_int (tc, 1, 8);
  bool lsampl = hegel_draw_bool (tc);
  unsigned int base = count ? (unsigned int)hegel_draw_int (tc, 0, 1 << 20)
                            : (unsigned int)hegel_draw_u64 (tc, 0, UINT32_MAX);
  unsigned int pub = (unsigned int)hegel_draw_int (tc, 0, (int)size);
  unsigned int ra_off = (unsigned int)hegel_draw_int (tc, 0, (int)pub);
  unsigned int f = (unsigned int)hegel_draw_int (tc, 0, 255);
  int off = hegel_draw_int (tc, -300, (int)size + 300);
  unsigned int rc = base, ra = base + ra_off, wc = base + pub;
  unsigned int N = rc + (unsigned int)off;
  unsigned int stop_count, rc2, ra2;
  bool finite_regen;
  char buf[224];

  mf_reset (0);
  memset (&mite, 0, sizeof mite);
  mite.mmio = mf_bar0;
  ch = &mite.channels[hegel_draw_int (tc, 0, MAX_MITE_DMA_CHANNELS - 1)];
  ch->mite = &mite;
  ch->channel = (unsigned int)(ch - mite.channels);
  ch->dir = COMEDI_OUTPUT;

  mf_sub.subdev_flags = lsampl ? SDF_LSAMPL : 0;
  mf_async.prealloc_bufsz = size;
  mf_async.cmd.stop_src = count ? TRIG_COUNT : TRIG_NONE;
  mf_async.cmd.stop_arg = stop_arg;
  mf_async.cmd.scan_end_arg = chans;
  mf_async.cmd.chanlist_len = chans;
  mf_async.buf_read_count = rc;
  mf_async.buf_read_alloc_count = ra;
  mf_async.buf_write_count = mf_async.buf_write_alloc_count = mf_async.munge_count = wc;
  mf_set_reg (MITE_DAR (ch->channel), N - f);
  mf_set_reg (MITE_FCR (ch->channel), f);
  stop_count = stop_arg * comedi_bytes_per_scan (&mf_sub);
  finite_regen = !count && stop_count != 0;
  snprintf (buf, sizeof buf,
            "size %u %s stop_arg %u (%u bytes) read %u read_alloc %u write %u; DMA read %u (%u in fifo)",
            size, count ? "TRIG_COUNT" : "TRIG_NONE", stop_arg, stop_count, rc, ra, wc, N, f);
  hegel_note (tc, buf);

  mite_sync_dma (ch, &mf_sub);
  rc2 = mf_async.buf_read_count;
  ra2 = mf_async.buf_read_alloc_count;

  HEGEL_ASSERT (ra2 == wc, "read_alloc %u, expected everything published (%u)", ra2, wc);
  HEGEL_ASSERT (rc2 - rc <= ra2 - rc, "read_count %u moved backwards or past read_alloc %u "
                "(was %u)", rc2, ra2, rc);
  if (count && rc <= stop_count)
    HEGEL_ASSERT (rc2 <= stop_count, "finite command: read_count %u passed stop count %u",
                  rc2, stop_count);
  if (finite_regen)
    HEGEL_ASSERT (rc2 == rc, "finite regeneration freed %u bytes", rc2 - rc);
  else if (!(mf_async.events & COMEDI_CB_OVERFLOW) && (int)(N - rc) > 0 &&
           (int)(N - ra) <= 0 && (!count || N <= stop_count))
    HEGEL_ASSERT (rc2 == N, "read_count %u, expected the DMA position %u", rc2, N);
}

int main (void)
{
  hegel_run_test_n (test_sync_output, 1000);
  return 0;
}
