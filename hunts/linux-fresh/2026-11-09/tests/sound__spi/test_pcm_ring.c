/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* at73c213 playback path against a model of the SSC's PDC (a DMA with a
** current and a "next" buffer): open, hw_params, prepare, trigger START,
** then the PDC consumes a drawn number of 16-bit words at a time; each
** time the current buffer runs out it reloads from TNPR/TNCR and raises
** ENDTX, which runs the driver's interrupt handler (no latency).
** Properties:
**   - hw_params sets TFMR.DATNB = channels - 1 and keeps every other TFMR bit;
**   - prepare points TPR at period 0 and TNPR at period 1, both counters
**     at period_size * channels words;
**   - every TNPR the handler programs is the start of a period inside the
**     buffer, with a full period count, and the PDC never starves;
**   - pointer() always equals the model's position (words played /
**     channels, modulo buffer_size) and stays below buffer_size;
**   - one snd_pcm_period_elapsed per period;
**   - STOP disables ENDTX and the PDC; close drops the SSC clock enable;
**   - an unknown trigger command is -EINVAL. */
#include "at73_harness.h"

static void test_ring (hegel_testcase *tc)
{
  struct snd_at73c213 *chip;
  struct snd_pcm_substream *ss;
  struct snd_pcm_runtime *rt;
  struct snd_pcm_hw_params hp;
  int channels, fbytes, periods, pmin, pmax, psize, r, steps, s;
  u32 tfmr0, tfmr, datnb_mask, words_per_period, block, dma, buf_bytes;
  u32 tpr, tcr, tnpr, tncr;
  uint64_t total = 0;
  int reloads = 0;
  char buf[200];

  at73_world_reset ();
  chip = hegel_alloc (tc, sizeof *chip);
  chip->spi = hegel_alloc (tc, sizeof *chip->spi);
  chip->ssc = ssc_request (0);
  chip->bitrate = 48000;
  rt = hegel_alloc (tc, sizeof *rt);
  ss = hegel_alloc (tc, sizeof *ss);
  ss->private_data = chip;
  ss->runtime = rt;

  /* a hardware configuration the snd_pcm_hardware limits allow */
  channels = hegel_draw_int (tc, 1, 2);
  fbytes = 2 * channels;
  periods = hegel_draw_int (tc, 4, 127);
  pmin = (512 + fbytes - 1) / fbytes;
  pmax = (65535 / periods) / fbytes;
  hegel_assume (tc, pmin <= pmax);
  psize = hegel_draw_int (tc, pmin, pmax);
  rt->channels = (unsigned int) channels;
  rt->frame_bits = 16u * (unsigned int) channels;
  rt->periods = (unsigned int) periods;
  rt->period_size = (snd_pcm_uframes_t) psize;
  rt->buffer_size = (snd_pcm_uframes_t) psize * (snd_pcm_uframes_t) periods;
  dma = 0x20000000u + 4u * (u32) hegel_draw_int (tc, 0, 0x10000);
  rt->dma_addr = dma;
  words_per_period = (u32) psize * (u32) channels;
  block = 2u * words_per_period;
  buf_bytes = block * (u32) periods;
  snprintf (buf, sizeof buf, "channels %d, periods %d, period %d frames, dma %#x",
            channels, periods, psize, dma);
  hegel_note (tc, buf);

  r = snd_at73c213_pcm_open (ss);
  HEGEL_ASSERT (r == 0, "open returned %d", r);
  HEGEL_ASSERT (rt->hw.rate_min == 48000 && rt->hw.rate_max == 48000,
                "open: rate range [%u, %u], chip bitrate 48000", rt->hw.rate_min, rt->hw.rate_max);
  HEGEL_ASSERT (at73w.ssc_clk.enable_count == 1, "open: ssc clock enables %d",
                at73w.ssc_clk.enable_count);

  tfmr0 = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  at73w.mmio[SSC_TFMR / 4] = tfmr0;
  hp.channels = (unsigned int) channels;
  r = snd_at73c213_pcm_hw_params (ss, &hp);
  tfmr = at73w.mmio[SSC_TFMR / 4];
  datnb_mask = ((1u << SSC_TFMR_DATNB_SIZE) - 1) << SSC_TFMR_DATNB_OFFSET;
  HEGEL_ASSERT (r == 0, "hw_params returned %d", r);
  HEGEL_ASSERT (SSC_BFEXT (TFMR_DATNB, tfmr) == (u32) channels - 1,
                "TFMR.DATNB %u for %d channels", SSC_BFEXT (TFMR_DATNB, tfmr), channels);
  HEGEL_ASSERT ((tfmr & ~datnb_mask) == (tfmr0 & ~datnb_mask),
                "hw_params changed TFMR bits outside DATNB: %#x -> %#x", tfmr0, tfmr);

  r = snd_at73c213_pcm_prepare (ss);
  HEGEL_ASSERT (r == 0, "prepare returned %d", r);
  tpr = at73w.mmio[SSC_PDC_TPR / 4];
  tcr = at73w.mmio[SSC_PDC_TCR / 4];
  tnpr = at73w.mmio[SSC_PDC_TNPR / 4];
  tncr = at73w.mmio[SSC_PDC_TNCR / 4];
  HEGEL_ASSERT (tpr == dma && tcr == words_per_period, "prepare: TPR %#x TCR %u", tpr, tcr);
  HEGEL_ASSERT (tnpr == dma + block && tncr == words_per_period, "prepare: TNPR %#x TNCR %u",
                tnpr, tncr);

  r = snd_at73c213_pcm_trigger (ss, SNDRV_PCM_TRIGGER_START);
  HEGEL_ASSERT (r == 0, "trigger START returned %d", r);
  HEGEL_ASSERT ((at73w.imr & SSC_BIT (IMR_ENDTX)) && at73w.pdc_enabled,
                "START: ENDTX %s, PDC %s", (at73w.imr & SSC_BIT (IMR_ENDTX)) ? "on" : "off",
                at73w.pdc_enabled ? "on" : "off");

  steps = hegel_draw_int (tc, 1, 200);
  for (s = 0; s < steps; s++) {
    u32 w = (u32) hegel_draw_int (tc, 1, (int) (3 * words_per_period));
    snd_pcm_uframes_t pos, expect;
    while (w > 0) {
      u32 take = w < tcr ? w : tcr;
      tpr += 2u * take;
      tcr -= take;
      w -= take;
      total += take;
      if (tcr == 0) {
        HEGEL_ASSERT (tncr != 0, "PDC starved: no next buffer after %llu words",
                      (unsigned long long) total);
        tpr = tnpr;
        tcr = tncr;
        tncr = 0;
        at73w.mmio[SSC_PDC_TPR / 4] = tpr;
        at73w.mmio[SSC_PDC_TCR / 4] = tcr;
        at73w.mmio[SSC_PDC_TNCR / 4] = 0;
        reloads++;
        r = snd_at73c213_interrupt (at73w.ssc_irq, chip);
        HEGEL_ASSERT (r == IRQ_HANDLED, "interrupt %d returned %d", reloads, r);
        tnpr = at73w.mmio[SSC_PDC_TNPR / 4];
        tncr = at73w.mmio[SSC_PDC_TNCR / 4];
        HEGEL_ASSERT (tnpr >= dma && tnpr - dma < buf_bytes && (tnpr - dma) % block == 0,
                      "interrupt %d: TNPR %#x not a period start in [%#x, %#x)", reloads, tnpr,
                      dma, dma + buf_bytes);
        HEGEL_ASSERT (tnpr != tpr, "interrupt %d: next buffer is the one playing (%#x)",
                      reloads, tnpr);
        HEGEL_ASSERT (tncr == words_per_period, "interrupt %d: TNCR %u", reloads, tncr);
      }
    }
    at73w.mmio[SSC_PDC_TPR / 4] = tpr;
    pos = snd_at73c213_pcm_pointer (ss);
    expect = (snd_pcm_uframes_t) ((total / (uint64_t) channels) % rt->buffer_size);
    HEGEL_ASSERT (pos < rt->buffer_size, "pointer %lu >= buffer_size %lu", pos, rt->buffer_size);
    HEGEL_ASSERT (pos == expect, "after %llu words: pointer %lu, the PDC is at frame %lu",
                  (unsigned long long) total, pos, expect);
  }
  HEGEL_ASSERT (at73w.period_elapsed == reloads, "%d periods elapsed reported for %d periods",
                at73w.period_elapsed, reloads);

  r = snd_at73c213_pcm_trigger (ss, SNDRV_PCM_TRIGGER_STOP);
  HEGEL_ASSERT (r == 0, "trigger STOP returned %d", r);
  HEGEL_ASSERT (!(at73w.imr & SSC_BIT (IMR_ENDTX)) && !at73w.pdc_enabled,
                "STOP left ENDTX or the PDC on");
  r = snd_at73c213_pcm_trigger (ss, hegel_draw_int (tc, 2, 100));
  HEGEL_ASSERT (r == -EINVAL, "unknown trigger returned %d", r);
  r = snd_at73c213_pcm_close (ss);
  HEGEL_ASSERT (r == 0 && at73w.ssc_clk.enable_count == 0 && at73w.clk_underflow == 0,
                "close: ret %d, ssc clock enables %d", r, at73w.ssc_clk.enable_count);
  HEGEL_ASSERT (chip->substream == NULL, "close left the substream");
  HEGEL_ASSERT (at73w.mmio_bad == 0, "MMIO outside the SSC window");
}

int main (void)
{
  hegel_run_test_n (test_ring, 1000);
  return 0;
}
