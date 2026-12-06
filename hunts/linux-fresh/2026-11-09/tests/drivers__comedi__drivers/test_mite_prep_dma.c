/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (mite.c, mite_prep_dma / mite_dma_arm / mite_done), against the
** kernel-doc ("num_device_bits / num_memory_bits: 8, 16, or 32-bits") and
** the register layout mite.c defines:
**   - for every channel, direction and valid width pair: the channel is
**     reset, CHCR selects short link chaining with DMA, DONE and link
**     interrupts and burst, DEV_TO_MEM exactly for input channels, and the
**     16/32 byte swap exactly for (device 16, memory 32); MCR/DCR carry the
**     memory/device port sizes, DCR the DRQ line of the channel; DAR is
**     reset to 0; the link address is the ring's bus address; no "bug!"
**     warning is printed;
**   - an invalid width (anything else) is reported (pr_warn), not silently
**     programmed;
**   - after mite_dma_arm the channel is not done until the status register
**     reports DONE, and mite_done then acknowledges it (CHOR_CLRDONE). */
#include "drivers/comedi/drivers/mite.c"
#include "mite_fake.h"

static unsigned int psize (unsigned int bits)
{
  switch (bits) {
  case 8:  return CR_PSIZE8;
  case 16: return CR_PSIZE16;
  case 32: return CR_PSIZE32;
  default: return 0;
  }
}

static unsigned int draw_width (hegel_testcase *tc, bool *valid)
{
  static const unsigned int w[] = { 8, 16, 32 };

  if (hegel_draw_int (tc, 0, 7) == 0) {
    unsigned int x = (unsigned int)hegel_draw_int (tc, 0, 64);

    *valid = x == 8 || x == 16 || x == 32;
    return x;
  }
  *valid = true;
  return w[hegel_draw_int (tc, 0, 2)];
}

static void test_prep_dma (hegel_testcase *tc)
{
  struct mite *mite;
  struct mite_ring *ring;
  struct mite_channel *ch;
  unsigned int c, dev_bits, mem_bits, chcr, want, rl;
  bool dev_ok, mem_ok, input = hegel_draw_bool (tc);
  int warns;
  char buf[128];

  mf_reset (8u << 16);
  mite = mite_attach (&mf_cdev, false);
  HEGEL_ASSERT (mite != NULL && mite->num_channels == 8, "mite_attach failed");
  ring = mite_alloc_ring (mite);
  mf_buffer ((unsigned int)hegel_draw_int (tc, 1, 4));
  HEGEL_ASSERT (mite_buf_change (ring, &mf_sub) == 0, "mite_buf_change failed");
  c = (unsigned int)hegel_draw_int (tc, 0, 7);
  ch = mite_request_channel_in_range (mite, ring, c, c);
  HEGEL_ASSERT (ch != NULL && ch->channel == c, "could not get channel %u", c);
  ch->dir = input ? COMEDI_INPUT : COMEDI_OUTPUT;
  dev_bits = draw_width (tc, &dev_ok);
  mem_bits = draw_width (tc, &mem_ok);
  snprintf (buf, sizeof buf, "channel %u %s device %u bits memory %u bits", c,
            input ? "input" : "output", dev_bits, mem_bits);
  hegel_note (tc, buf);

  warns = kshim_b_pr_warn_count;
  mite_prep_dma (ch, dev_bits, mem_bits);
  HEGEL_ASSERT ((kshim_b_pr_warn_count - warns) == (!dev_ok) + (!mem_ok),
                "%d warnings for widths %u/%u", kshim_b_pr_warn_count - warns, dev_bits, mem_bits);

  rl = CR_RL (7);   /* 1 + ilog2(64) */
  chcr = mf_reg (MITE_CHCR (c));
  want = CHCR_SET_DMA_IE | CHCR_LINKSHORT | CHCR_SET_DONE_IE | CHCR_BURSTEN | CHCR_SET_LC_IE;
  if (mem_bits == 32 && dev_bits == 16)
    want |= CHCR_BYTE_SWAP_DEVICE | CHCR_BYTE_SWAP_MEMORY;
  if (input)
    want |= CHCR_DEV_TO_MEM;
  HEGEL_ASSERT (chcr == want, "CHCR 0x%08x, expected 0x%08x", chcr, want);
  HEGEL_ASSERT (mf_reg (MITE_CHOR (c)) == (CHOR_DMARESET | CHOR_FRESET), "channel not reset");
  if (mem_ok)
    HEGEL_ASSERT (mf_reg (MITE_MCR (c)) == (rl | CR_ASEQUP | psize (mem_bits)),
                  "MCR 0x%08x for %u-bit memory", mf_reg (MITE_MCR (c)), mem_bits);
  if (dev_ok)
    HEGEL_ASSERT (mf_reg (MITE_DCR (c)) == (rl | CR_ASEQUP | CR_PORTIO | CR_AMDEVICE |
                                            CR_REQS ((c & 3) | 4) | psize (dev_bits)),
                  "DCR 0x%08x for %u-bit device on channel %u", mf_reg (MITE_DCR (c)), dev_bits, c);
  HEGEL_ASSERT (mf_reg (MITE_DAR (c)) == 0, "DAR not reset");
  HEGEL_ASSERT (mf_reg (MITE_LKCR (c)) == (rl | CR_ASEQUP | CR_PSIZE32), "LKCR wrong");
  HEGEL_ASSERT (mf_reg (MITE_LKAR (c)) == (u32)ring->dma_addr, "LKAR 0x%08x, ring at 0x%08x",
                mf_reg (MITE_LKAR (c)), (u32)ring->dma_addr);

  mite_dma_arm (ch);
  HEGEL_ASSERT (mf_reg (MITE_CHOR (c)) == CHOR_START, "arm did not write CHOR_START");
  mf_set_reg (MITE_CHSR (c), 0);
  HEGEL_ASSERT (mite_done (ch) == 0, "channel done right after arming");
  mf_set_reg (MITE_CHSR (c), CHSR_DONE);
  HEGEL_ASSERT (mite_done (ch) == 1, "DONE status not reported");
  HEGEL_ASSERT (mf_reg (MITE_CHOR (c)) == CHOR_CLRDONE, "DONE not acknowledged");

  mite_release_channel (ch);
  mite_free_ring (ring);
  mite_detach (mite);
  mf_buffer_free ();
}

int main (void)
{
  hegel_run_test_n (test_prep_dma, 500);
  return 0;
}
