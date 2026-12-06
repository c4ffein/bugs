/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* acp5x_i2s_trigger (acp5x-i2s.c) against a register model, over any
** sequence of trigger commands on the four streams (SP / HS block x
** playback / capture), clock provider or consumer, TDM on/off.
**
** Run 1, after every command:
**   - START / RESUME / PAUSE_RELEASE: the stream's watermark register =
**     period bytes, its ring buffer size = buffer bytes, its enable bit
**     (ITER/IRER bit 0) set, the block's IER = 1, the stream's bytescount
**     snapshot = the linear position counter; as clock provider the
**     block's MSTRCLKGEN carries master, TDM, lrclk and bclk dividers;
**   - STOP / SUSPEND / PAUSE_PUSH: the enable bit cleared, and a block's
**     IER cleared exactly when neither of its directions is enabled;
**   - any other command: -EINVAL, nothing written;
**   - registers the model does not touch keep their values.
** Run 2: the MSTRCLKGEN word written has its 10 reserved high bits clear
** (acp5x_set_i2s_clk fills a stack union field by field; the stack is
** painted first so leftover bits would show). */
#include "acp5x-i2s.c"
#include "vg_fake.h"

static int run;

struct vstream {
  struct i2s_stream_instance rtd;
  struct snd_pcm_runtime runtime;
  struct snd_pcm_substream ss;
  u32 water, ring, en, ier, clk, poshi, poslo;
  int hs, dir;
};

static void __attribute__ ((noinline)) paint_stack (void)
{
  volatile unsigned char junk[4096];
  size_t i;
  for (i = 0; i < sizeof junk; i++)
    junk[i] = 0xA5;
}

static void test_trigger (hegel_testcase *tc)
{
  static const int cmds[] = { SNDRV_PCM_TRIGGER_START, SNDRV_PCM_TRIGGER_STOP,
                              SNDRV_PCM_TRIGGER_PAUSE_PUSH, SNDRV_PCM_TRIGGER_PAUSE_RELEASE,
                              SNDRV_PCM_TRIGGER_SUSPEND, SNDRV_PCM_TRIGGER_RESUME,
                              SNDRV_PCM_TRIGGER_DRAIN, 42 };
  static const u32 tracked[] = {
    ACP_I2S_TX_INTR_WATERMARK_SIZE, ACP_I2S_RX_INTR_WATERMARK_SIZE, ACP_HS_TX_INTR_WATERMARK_SIZE,
    ACP_HS_RX_INTR_WATERMARK_SIZE, ACP_I2S_TX_RINGBUFSIZE, ACP_I2S_RX_RINGBUFSIZE,
    ACP_HS_TX_RINGBUFSIZE, ACP_HS_RX_RINGBUFSIZE, ACP_I2STDM_ITER, ACP_I2STDM_IRER,
    ACP_HSTDM_ITER, ACP_HSTDM_IRER, ACP_I2STDM_IER, ACP_HSTDM_IER, ACP_I2STDM0_MSTRCLKGEN,
    ACP_I2STDM2_MSTRCLKGEN, ACP_I2STDM_TXFRMT, ACP_I2STDM_RXFRMT, ACP_HSTDM_TXFRMT,
    ACP_HSTDM_RXFRMT,
  };
  struct vstream st[4];
  struct i2s_dev_data adata;
  struct snd_soc_dai dai;
  u32 model[ARRAY_SIZE (tracked)];
  int n, k, i;

  vg_mmio_open ();
  memset (&adata, 0, sizeof adata);
  adata.master_mode = hegel_draw_int (tc, 0, 1);
  adata.tdm_mode = hegel_draw_int (tc, 0, 1);
  adata.acp5x_base = acp_mmio.mem;
  dai.drvdata = &adata;
  for (i = 0; i < (int) ARRAY_SIZE (tracked); i++)
    vg_set_reg (tracked[i], run == 2 ? 0 : (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu));

  for (k = 0; k < 4; k++) {
    struct vstream *v = &st[k];
    unsigned int bits = 16u << hegel_draw_int (tc, 0, 1);
    memset (v, 0, sizeof *v);
    v->hs = k >> 1;
    v->dir = k & 1;
    v->rtd.acp5x_base = acp_mmio.mem;
    v->rtd.i2s_instance = v->hs ? I2S_HS_INSTANCE : I2S_SP_INSTANCE;
    v->rtd.lrclk_div = (u32) hegel_draw_int (tc, 0, 511);
    v->rtd.bclk_div = (u32) hegel_draw_int (tc, 0, 2047);
    v->runtime.private_data = &v->rtd;
    v->runtime.frame_bits = 2 * bits;
    v->runtime.period_size = (snd_pcm_uframes_t) hegel_draw_int (tc, 1, 8192 * 8 / (2 * bits));
    v->runtime.buffer_size = v->runtime.period_size * (snd_pcm_uframes_t) hegel_draw_int (tc, 2, 8);
    v->ss.stream = v->dir;
    v->ss.runtime = &v->runtime;
    v->water = v->dir ? (v->hs ? ACP_HS_RX_INTR_WATERMARK_SIZE : ACP_I2S_RX_INTR_WATERMARK_SIZE)
                      : (v->hs ? ACP_HS_TX_INTR_WATERMARK_SIZE : ACP_I2S_TX_INTR_WATERMARK_SIZE);
    v->ring = v->dir ? (v->hs ? ACP_HS_RX_RINGBUFSIZE : ACP_I2S_RX_RINGBUFSIZE)
                     : (v->hs ? ACP_HS_TX_RINGBUFSIZE : ACP_I2S_TX_RINGBUFSIZE);
    v->en = v->dir ? (v->hs ? ACP_HSTDM_IRER : ACP_I2STDM_IRER)
                   : (v->hs ? ACP_HSTDM_ITER : ACP_I2STDM_ITER);
    v->ier = v->hs ? ACP_HSTDM_IER : ACP_I2STDM_IER;
    v->clk = v->hs ? ACP_I2STDM2_MSTRCLKGEN : ACP_I2STDM0_MSTRCLKGEN;
    v->poshi = v->dir ? (v->hs ? ACP_HS_RX_LINEARPOSCNTR_HIGH : ACP_I2S_RX_LINEARPOSCNTR_HIGH)
                      : (v->hs ? ACP_HS_TX_LINEARPOSCNTR_HIGH : ACP_I2S_TX_LINEARPOSCNTR_HIGH);
    v->poslo = v->dir ? (v->hs ? ACP_HS_RX_LINEARPOSCNTR_LOW : ACP_I2S_RX_LINEARPOSCNTR_LOW)
                      : (v->hs ? ACP_HS_TX_LINEARPOSCNTR_LOW : ACP_I2S_TX_LINEARPOSCNTR_LOW);
  }
  for (i = 0; i < (int) ARRAY_SIZE (tracked); i++)
    model[i] = vg_reg (tracked[i]);

  n = hegel_draw_int (tc, 1, 12);
  for (i = 0; i < n; i++) {
    struct vstream *v = &st[hegel_draw_int (tc, 0, 3)];
    int cmd = cmds[hegel_draw_int (tc, 0, 7)];
    u32 hi = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu), lo = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
    int rc, r;
    char note[96];
#define M(reg) (*({ int _j; u32 *_p = NULL; \
                    for (_j = 0; _j < (int) ARRAY_SIZE (tracked); _j++) \
                      if (tracked[_j] == (reg)) _p = &model[_j]; _p; }))
    vg_set_reg (v->poshi, hi);
    vg_set_reg (v->poslo, lo);
    snprintf (note, sizeof note, "%s %s cmd %d (master %d tdm %d)", v->hs ? "HS" : "SP",
              v->dir ? "capture" : "playback", cmd, adata.master_mode, adata.tdm_mode);
    hegel_note (tc, note);
    if (run == 2)
      paint_stack ();
    rc = acp5x_i2s_trigger (&v->ss, cmd, &dai);

    switch (cmd) {
    case SNDRV_PCM_TRIGGER_START: case SNDRV_PCM_TRIGGER_RESUME:
    case SNDRV_PCM_TRIGGER_PAUSE_RELEASE:
      M (v->water) = (u32) (v->runtime.period_size * v->runtime.frame_bits / 8);
      M (v->ring) = (u32) (v->runtime.buffer_size * v->runtime.frame_bits / 8);
      if (adata.master_mode)
        M (v->clk) = 1u | ((u32) adata.tdm_mode << 1) | (v->rtd.lrclk_div << 2)
                     | (v->rtd.bclk_div << 11);
      M (v->en) |= 1;
      M (v->ier) = 1;
      HEGEL_ASSERT (rc == 0, "start-like command failed: %d", rc);
      HEGEL_ASSERT (v->rtd.bytescount == (((u64) hi << 32) | lo),
                    "bytescount snapshot 0x%llx, counter 0x%08x%08x",
                    (unsigned long long) v->rtd.bytescount, hi, lo);
      break;
    case SNDRV_PCM_TRIGGER_STOP: case SNDRV_PCM_TRIGGER_SUSPEND:
    case SNDRV_PCM_TRIGGER_PAUSE_PUSH:
      M (v->en) &= ~1u;
      if (!(M (ACP_HSTDM_ITER) & 1) && !(M (ACP_HSTDM_IRER) & 1))
        M (ACP_HSTDM_IER) = 0;
      if (!(M (ACP_I2STDM_ITER) & 1) && !(M (ACP_I2STDM_IRER) & 1))
        M (ACP_I2STDM_IER) = 0;
      HEGEL_ASSERT (rc == 0, "stop-like command failed: %d", rc);
      break;
    default:
      HEGEL_ASSERT (rc == -EINVAL, "command %d: rc %d", cmd, rc);
      break;
    }
    if (run == 2) {
      if (adata.master_mode && rc == 0 && (cmd == SNDRV_PCM_TRIGGER_START
                                           || cmd == SNDRV_PCM_TRIGGER_RESUME
                                           || cmd == SNDRV_PCM_TRIGGER_PAUSE_RELEASE))
        HEGEL_ASSERT ((vg_reg (v->clk) >> 22) == 0, "MSTRCLKGEN 0x%08x: reserved bits 22-31 set",
                      vg_reg (v->clk));
      continue;
    }
    for (r = 0; r < (int) ARRAY_SIZE (tracked); r++) {
      u32 got = vg_reg (tracked[r]), want = model[r];
      if ((tracked[r] == ACP_I2STDM0_MSTRCLKGEN || tracked[r] == ACP_I2STDM2_MSTRCLKGEN)
          && adata.master_mode) {
        got &= 0x003FFFFFu;       /* reserved bits: run 2's business */
        want &= 0x003FFFFFu;
      }
      HEGEL_ASSERT (got == want, "after cmd %d on %s %s: reg 0x%07x = 0x%08x, model 0x%08x", cmd,
                    v->hs ? "HS" : "SP", v->dir ? "capture" : "playback", tracked[r], got, want);
    }
#undef M
  }
  vg_mmio_close ();
}

int main (void)
{
  int rc = 0;
  run = 1;
  rc |= hegel_run_test_result_n (test_trigger, 1000);
  run = 2;
  rc |= hegel_run_test_result_n (test_trigger, 300);
  return rc;
}
