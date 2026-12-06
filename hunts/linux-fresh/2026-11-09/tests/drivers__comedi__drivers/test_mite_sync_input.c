/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (mite.c, mite_sync_dma for a device-to-memory channel), against
** the comedi buffer's accounting rules (comedi_buf.c; counts are free
** running u32 and wrap): with the buffer in any consistent state
** (read <= write <= write_alloc <= read + size, modulo 2^32, counts placed
** anywhere including across the 2^32 wrap) and the MITE reporting M bytes
** written to memory (device address register = M + f, f bytes still in the
** FIFO):
**   - write_alloc ends at read + size (everything free is reserved);
**   - if M runs past the space reserved BEFORE the call, the call flags
**     COMEDI_CB_OVERFLOW and publishes nothing;
**   - otherwise write_count ends at M when M is ahead of it and stays put
**     when M is behind it (the conservative lower bound), COMEDI_CB_BLOCK
**     is raised exactly when it advanced, and scan progress grows by the
**     same amount;
**   - write_count never passes write_alloc. */
#include "drivers/comedi/drivers/mite.c"
#include "mite_fake.h"

static void test_sync_input (hegel_testcase *tc)
{
  struct mite mite;
  struct mite_channel *ch;
  unsigned int size = (unsigned int)hegel_draw_int (tc, 1, 16) << PAGE_SHIFT;
  unsigned int base = (unsigned int)hegel_draw_u64 (tc, 0, UINT32_MAX);
  unsigned int w = (unsigned int)hegel_draw_int (tc, 0, (int)size);
  unsigned int a = (unsigned int)hegel_draw_int (tc, 0, (int)(size - w));
  unsigned int f = (unsigned int)hegel_draw_int (tc, 0, 255);
  int off = hegel_draw_int (tc, -300, (int)size + 300);
  unsigned int rc = base, wc = base + w, wa = wc + a, old_alloc = wa;
  unsigned int M = wc + (unsigned int)off;
  bool overflow;
  char buf[192];

  mf_reset (0);
  memset (&mite, 0, sizeof mite);
  mite.mmio = mf_bar0;
  ch = &mite.channels[hegel_draw_int (tc, 0, MAX_MITE_DMA_CHANNELS - 1)];
  ch->mite = &mite;
  ch->channel = (unsigned int)(ch - mite.channels);
  ch->dir = COMEDI_INPUT;

  mf_async.prealloc_bufsz = size;
  mf_async.buf_read_count = mf_async.buf_read_alloc_count = rc;
  mf_async.buf_write_count = mf_async.munge_count = wc;
  mf_async.buf_write_alloc_count = wa;
  mf_set_reg (MITE_DAR (ch->channel), M + f);
  mf_set_reg (MITE_FCR (ch->channel), f | (0x10u << 16));
  snprintf (buf, sizeof buf, "size %u read %u write %u alloc %u; DMA wrote %u (+%u in fifo)",
            size, rc, wc, wa, M, f);
  hegel_note (tc, buf);

  mite_sync_dma (ch, &mf_sub);

  HEGEL_ASSERT (mf_async.buf_write_alloc_count == rc + size,
                "write_alloc %u, expected read + size = %u", mf_async.buf_write_alloc_count,
                rc + size);
  overflow = (int)(M - old_alloc) > 0;
  if (overflow) {
    HEGEL_ASSERT (mf_async.events & COMEDI_CB_OVERFLOW, "DMA past the reserved area not flagged");
    HEGEL_ASSERT (mf_async.buf_write_count == wc, "overflowing sync published data");
  } else {
    unsigned int want = (int)(M - wc) > 0 ? M : wc;

    HEGEL_ASSERT (!(mf_async.events & COMEDI_CB_OVERFLOW), "spurious overflow (M %u, alloc %u)",
                  M, old_alloc);
    HEGEL_ASSERT (mf_async.buf_write_count == want, "write_count %u, expected %u",
                  mf_async.buf_write_count, want);
    HEGEL_ASSERT (!!(mf_async.events & COMEDI_CB_BLOCK) == (want != wc),
                  "BLOCK event %s but write_count %s",
                  (mf_async.events & COMEDI_CB_BLOCK) ? "raised" : "not raised",
                  want != wc ? "advanced" : "did not move");
    HEGEL_ASSERT (mf_async.scan_progress == want - wc, "scan progress %u, expected %u",
                  mf_async.scan_progress, want - wc);
  }
  HEGEL_ASSERT (mf_async.buf_write_alloc_count - mf_async.buf_write_count <= size,
                "write_count passed write_alloc");
}

int main (void)
{
  hegel_run_test_n (test_sync_input, 1000);
  return 0;
}
