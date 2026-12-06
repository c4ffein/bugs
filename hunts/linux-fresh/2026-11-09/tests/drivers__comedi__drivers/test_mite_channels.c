/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (mite.c, mite_attach + mite_request_channel /
** mite_request_channel_in_range / mite_release_channel), model-based: the
** chip signature register advertises 0..15 DMA channels (CSIGR DMAC field);
** mite_attach clamps that to MAX_MITE_DMA_CHANNELS (8).  Over any sequence
** of requests and releases, against a model of which channels are held:
**   - a returned channel has an index the chip has (< num_channels) and
**     within the requested range, was free, and is now held;
**   - NULL is returned exactly when every channel of the range is held;
**   - releasing a held channel frees it; releasing a free one is a no-op.
** Reading mite_request_channel: with num_channels == 0 its range is
** 0..(unsigned)-1, so it hands out channel 0 that the chip does not have
** (and walks past channels[7] once 0..7 are taken).  Expected red when
** the signature reports 0 channels. */
#include "drivers/comedi/drivers/mite.c"
#include "mite_fake.h"

static void test_channels (hegel_testcase *tc)
{
  unsigned int dmac = (unsigned int)hegel_draw_int (tc, 0, 15);
  unsigned int nch;
  struct mite *mite;
  struct mite_ring *rings[MAX_MITE_DMA_CHANNELS];
  struct mite_ring *held[MAX_MITE_DMA_CHANNELS];
  int steps = hegel_draw_int (tc, 1, 24), i, k;
  char buf[128];

  mf_reset (dmac << 16);
  mite = mite_attach (&mf_cdev, hegel_draw_bool (tc));
  HEGEL_ASSERT (mite != NULL, "mite_attach failed");
  nch = (unsigned int)mite->num_channels;
  HEGEL_ASSERT (nch == (dmac > MAX_MITE_DMA_CHANNELS ? MAX_MITE_DMA_CHANNELS : dmac),
                "signature says %u channels, mite has %u", dmac, nch);
  snprintf (buf, sizeof buf, "chip signature DMAC=%u -> num_channels=%u", dmac, nch);
  hegel_note (tc, buf);
  for (k = 0; k < MAX_MITE_DMA_CHANNELS; k++) {
    rings[k] = mite_alloc_ring (mite);
    held[k] = NULL;
  }

  for (i = 0; i < steps; i++) {
    int op = hegel_draw_int (tc, 0, 2);
    struct mite_ring *ring = rings[hegel_draw_int (tc, 0, MAX_MITE_DMA_CHANNELS - 1)];

    if (op == 0 || (op == 1 && nch == 0)) {
      struct mite_channel *ch;
      bool any_free = false;

      for (k = 0; k < (int)nch; k++)
        if (!held[k])
          any_free = true;
      hegel_note (tc, "request any channel");
      ch = mite_request_channel (mite, ring);
      if (!ch) {
        HEGEL_ASSERT (!any_free, "mite_request_channel returned NULL with a channel free");
        continue;
      }
      HEGEL_ASSERT (ch->channel < nch, "mite_request_channel returned channel %u of %u",
                    ch->channel, nch);
      HEGEL_ASSERT (!held[ch->channel], "channel %u handed out twice", ch->channel);
      HEGEL_ASSERT (ch->ring == ring && ch == &mite->channels[ch->channel],
                    "returned channel not bound to the ring");
      held[ch->channel] = ring;
    } else if (op == 1) {
      unsigned int lo = (unsigned int)hegel_draw_int (tc, 0, (int)nch - 1);
      unsigned int hi = (unsigned int)hegel_draw_int (tc, (int)lo, (int)nch - 1);
      struct mite_channel *ch;
      bool any_free = false;

      for (k = (int)lo; k <= (int)hi; k++)
        if (!held[k])
          any_free = true;
      snprintf (buf, sizeof buf, "request a channel in %u..%u", lo, hi);
      hegel_note (tc, buf);
      ch = mite_request_channel_in_range (mite, ring, lo, hi);
      if (!ch) {
        HEGEL_ASSERT (!any_free, "request in %u..%u returned NULL with a channel free", lo, hi);
        continue;
      }
      HEGEL_ASSERT (ch->channel >= lo && ch->channel <= hi,
                    "request in %u..%u returned channel %u", lo, hi, ch->channel);
      HEGEL_ASSERT (!held[ch->channel], "channel %u handed out twice", ch->channel);
      held[ch->channel] = ring;
    } else {
      unsigned int c = (unsigned int)hegel_draw_int (tc, 0, MAX_MITE_DMA_CHANNELS - 1);

      snprintf (buf, sizeof buf, "release channel %u (%s)", c, held[c] ? "held" : "free");
      hegel_note (tc, buf);
      mite_release_channel (&mite->channels[c]);
      held[c] = NULL;
      HEGEL_ASSERT (mite->channels[c].ring == NULL, "released channel %u still bound", c);
    }
    for (k = 0; k < MAX_MITE_DMA_CHANNELS; k++)
      HEGEL_ASSERT (mite->channels[k].ring == held[k], "channel %d binding differs from model", k);
  }
  for (k = 0; k < MAX_MITE_DMA_CHANNELS; k++)
    mite_free_ring (rings[k]);
  mite_detach (mite);
}

int main (void)
{
  hegel_run_test_n (test_channels, 1000);
  return 0;
}
