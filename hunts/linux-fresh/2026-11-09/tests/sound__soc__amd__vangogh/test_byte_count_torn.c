/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* acp_get_byte_count (acp5x.h): reading the 64-bit linear position
** counter of a running DMA as two 32-bit halves.
**
** The counter keeps counting while the CPU reads it.  The fake MMIO read
** hook returns the current half of a 64-bit counter and then advances the
** counter by a drawn step (bytes the DMA moved between the two reads).
**
** Property, for any stream, counter value and steps: the value returned is
** one the counter actually held during the call, i.e. between its value
** at the first read and at the last read.  Reading HIGH then LOW with no
** re-check returns a value 2^32 too small when LOW wraps in between. */
#include "acp5x-pcm-dma.c"
#include "vg_fake.h"

static u64 counter;
static u64 steps[4];
static int nreads;
static size_t hi_off, lo_off;

static u32 counter_hook (size_t off, u32 stored)
{
  u32 v;
  if (off == hi_off)
    v = (u32) (counter >> 32);
  else if (off == lo_off)
    v = (u32) counter;
  else
    return stored;
  counter += steps[nreads < 4 ? nreads : 3];
  nreads++;
  return v;
}

static void test_torn (hegel_testcase *tc)
{
  struct i2s_stream_instance rtd;
  int dir = hegel_draw_int (tc, 0, 1), hs = hegel_draw_int (tc, 0, 1), i;
  u64 before, after, got;
  u32 hi_reg, lo_reg;
  char note[128];

  vg_mmio_open ();
  memset (&rtd, 0, sizeof rtd);
  rtd.acp5x_base = acp_mmio.mem;
  rtd.i2s_instance = hs ? I2S_HS_INSTANCE : I2S_SP_INSTANCE;
  if (dir == SNDRV_PCM_STREAM_PLAYBACK) {
    hi_reg = hs ? ACP_HS_TX_LINEARPOSCNTR_HIGH : ACP_I2S_TX_LINEARPOSCNTR_HIGH;
    lo_reg = hs ? ACP_HS_TX_LINEARPOSCNTR_LOW : ACP_I2S_TX_LINEARPOSCNTR_LOW;
  } else {
    hi_reg = hs ? ACP_HS_RX_LINEARPOSCNTR_HIGH : ACP_I2S_RX_LINEARPOSCNTR_HIGH;
    lo_reg = hs ? ACP_HS_RX_LINEARPOSCNTR_LOW : ACP_I2S_RX_LINEARPOSCNTR_LOW;
  }
  hi_off = hi_reg - ACP5x_PHY_BASE_ADDRESS;
  lo_off = lo_reg - ACP5x_PHY_BASE_ADDRESS;
  counter = ((u64) hegel_draw_u64 (tc, 0, 0xFFFFFFFu) << 32)
            | (hegel_draw_int (tc, 0, 1) ? (u64) (0xFFFFFFFFu - (u32) hegel_draw_int (tc, 0, 4096))
                                         : hegel_draw_u64 (tc, 0, 0xFFFFFFFFu));
  for (i = 0; i < 4; i++)
    steps[i] = (u64) hegel_draw_int (tc, 0, 8192);
  nreads = 0;
  before = counter;
  snprintf (note, sizeof note, "counter 0x%016llx steps %llu/%llu", (unsigned long long) counter,
            (unsigned long long) steps[0], (unsigned long long) steps[1]);
  hegel_note (tc, note);

  acp_mmio.read_hook = counter_hook;
  got = acp_get_byte_count (&rtd, dir);
  acp_mmio.read_hook = NULL;
  after = counter - steps[nreads > 0 ? (nreads - 1 < 4 ? nreads - 1 : 3) : 0];

  HEGEL_ASSERT (nreads == 2, "%d counter reads", nreads);
  HEGEL_ASSERT (got >= before && got <= after,
                "read 0x%016llx, but the counter went 0x%016llx .. 0x%016llx during the call",
                (unsigned long long) got, (unsigned long long) before,
                (unsigned long long) after);
  vg_mmio_close ();
}

int main (void)
{
  hegel_run_test_n (test_torn, 1000);
  return 0;
}
