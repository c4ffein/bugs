/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* acp5x_dma_pointer (acp5x-pcm-dma.c): the hardware position of a stream.
**
** At trigger start acp5x_i2s_trigger snapshots the 64-bit linear position
** counter into rtd->bytescount; the pointer callback reports
** (counter - snapshot) mod buffer bytes, in frames.
**
** Properties, for any stream (SP / HS, playback / capture), frame size
** (2 channels x 8/16/32 bits), buffer size the hardware constraints allow
** (2..8 periods of 1..8 KB), snapshot and counter at or past it:
**   - the pointer is (counter - snapshot) % buffer_bytes, in frames;
**   - in particular it is 0 right after start (counter == snapshot) and
**     after every whole number of buffers;
**   - it is always < buffer_size. */
#include "acp5x-pcm-dma.c"
#include "vg_fake.h"

static void test_pointer (hegel_testcase *tc)
{
  struct i2s_stream_instance rtd;
  struct snd_pcm_runtime rt;
  struct snd_pcm_substream ss;
  struct snd_soc_component comp;
  int dir = hegel_draw_int (tc, 0, 1), hs = hegel_draw_int (tc, 0, 1);
  unsigned int frame_bits = 2 * (8u << hegel_draw_int (tc, 0, 2));
  unsigned int period_bytes = (unsigned int) hegel_draw_int (tc, 1024 / 64, 8192 / 64) * 64;
  unsigned int periods = (unsigned int) hegel_draw_int (tc, 2, 8);
  unsigned int buf_bytes = period_bytes * periods;
  u64 start, cur, delta;
  snd_pcm_uframes_t pos, want;
  u32 hi_reg, lo_reg;
  int mode = hegel_draw_int (tc, 0, 3);
  char note[160];

  hegel_assume (tc, buf_bytes % (frame_bits / 8) == 0);
  vg_mmio_open ();
  memset (&rtd, 0, sizeof rtd);
  memset (&rt, 0, sizeof rt);
  memset (&ss, 0, sizeof ss);
  rtd.acp5x_base = acp_mmio.mem;
  rtd.i2s_instance = hs ? I2S_HS_INSTANCE : I2S_SP_INSTANCE;
  rt.private_data = &rtd;
  rt.frame_bits = frame_bits;
  rt.buffer_size = buf_bytes * 8 / frame_bits;
  rt.period_size = period_bytes * 8 / frame_bits;
  ss.stream = dir;
  ss.runtime = &rt;

  start = hegel_draw_u64 (tc, 0, UINT64_MAX);
  if (mode == 0)
    delta = 0;                                          /* just started */
  else if (mode == 1)
    delta = (u64) buf_bytes * (u64) hegel_draw_int (tc, 1, 1000);  /* whole buffers */
  else
    delta = hegel_draw_u64 (tc, 0, (u64) 1 << 40);
  hegel_assume (tc, start <= UINT64_MAX - delta);       /* the counter does not wrap 2^64 */
  cur = start + delta;
  rtd.bytescount = start;

  if (dir == SNDRV_PCM_STREAM_PLAYBACK) {
    hi_reg = hs ? ACP_HS_TX_LINEARPOSCNTR_HIGH : ACP_I2S_TX_LINEARPOSCNTR_HIGH;
    lo_reg = hs ? ACP_HS_TX_LINEARPOSCNTR_LOW : ACP_I2S_TX_LINEARPOSCNTR_LOW;
  } else {
    hi_reg = hs ? ACP_HS_RX_LINEARPOSCNTR_HIGH : ACP_I2S_RX_LINEARPOSCNTR_HIGH;
    lo_reg = hs ? ACP_HS_RX_LINEARPOSCNTR_LOW : ACP_I2S_RX_LINEARPOSCNTR_LOW;
  }
  vg_set_reg (hi_reg, (u32) (cur >> 32));
  vg_set_reg (lo_reg, (u32) cur);
  snprintf (note, sizeof note, "%s %s frame %u bits, buffer %u bytes, snapshot 0x%llx, counter "
            "+%llu", hs ? "HS" : "SP", dir ? "capture" : "playback", frame_bits, buf_bytes,
            (unsigned long long) start, (unsigned long long) delta);
  hegel_note (tc, note);

  pos = acp5x_dma_pointer (&comp, &ss);
  want = (snd_pcm_uframes_t) ((delta % buf_bytes) * 8 / frame_bits);
  HEGEL_ASSERT (pos < rt.buffer_size, "pointer %lu outside a %lu-frame buffer", pos, rt.buffer_size);
  HEGEL_ASSERT (pos == want, "pointer %lu frames, %llu bytes after the start snapshot is frame %lu",
                pos, (unsigned long long) delta, want);
  vg_mmio_close ();
}

int main (void)
{
  hegel_run_test_n (test_pointer, 1000);
  return 0;
}
