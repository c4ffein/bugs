/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* acp5x_i2s_hwparams / acp5x_i2s_set_fmt (acp5x-i2s.c).
**
** Run 1 (registers, clock consumer): for any format, direction, instance
** (from the card's platform info, or none), TDM on/off and prior register
** contents: rc == 0 exactly for U8/S8/S16_LE/S24_LE/S32_LE; then the
** ITER/IRER of the chosen block has SAMP_LEN (bits 3-5) = the format's
** code (0/0/2/4/5) and every other bit as before except bit 1, set in TDM
** mode, where the TXFRMT/RXFRMT register also holds tdm_fmt; the other
** block's registers are untouched.
** Run 2 (clock provider): every format and rate the DAI driver advertises
** in acp5x_i2s_dai (S8, U8, S16_LE, S32_LE; SNDRV_PCM_RATE_8000_96000)
** is accepted by hw_params.
** Run 3 (clock provider): an accepted rate gets dividers with
** rate * lrclk_div * bclk_div equal to the 196.608 MHz every exact entry
** of the table implies (8 kHz * 32 * 768, 48 kHz * 64 * 64, ...), so the
** frame clock is the rate asked for.
** Run 4 (set_fmt): returns 0 only for I2S / DSP_A with a clocking it
** handles (BP_FP / BC_FC), setting tdm_mode / master_mode accordingly. */
#include "acp5x-i2s.c"
#include "vg_fake.h"

static int run;

static const int all_formats[] = {
  SNDRV_PCM_FORMAT_S8, SNDRV_PCM_FORMAT_U8, SNDRV_PCM_FORMAT_S16_LE, SNDRV_PCM_FORMAT_S16_BE,
  SNDRV_PCM_FORMAT_S24_LE, SNDRV_PCM_FORMAT_S32_LE, SNDRV_PCM_FORMAT_FLOAT_LE,
  SNDRV_PCM_FORMAT_S24_3LE,
};

static int samp_code (int fmt)
{
  switch (fmt) {
  case SNDRV_PCM_FORMAT_S8: case SNDRV_PCM_FORMAT_U8: return 0;
  case SNDRV_PCM_FORMAT_S16_LE: return 2;
  case SNDRV_PCM_FORMAT_S24_LE: return 4;
  case SNDRV_PCM_FORMAT_S32_LE: return 5;
  default: return -1;
  }
}

struct vg_i2s {
  struct i2s_dev_data adata;
  struct i2s_stream_instance rtd;
  struct snd_pcm_runtime runtime;
  struct snd_pcm_substream ss;
  struct snd_soc_pcm_runtime soc;
  struct snd_soc_card card;
  struct acp5x_platform_info pinfo;
  struct snd_soc_dai dai;
};

static void vg_i2s_setup (struct vg_i2s *s, int dir, int with_pinfo, int instance)
{
  memset (s, 0, sizeof *s);
  s->rtd.acp5x_base = acp_mmio.mem;
  s->runtime.private_data = &s->rtd;
  s->ss.stream = dir;
  s->ss.runtime = &s->runtime;
  s->ss.soc_rtd = &s->soc;
  s->soc.card = &s->card;
  s->pinfo.play_i2s_instance = (u16) instance;
  s->pinfo.cap_i2s_instance = (u16) instance;
  s->card.drvdata = with_pinfo ? &s->pinfo : NULL;
  s->dai.drvdata = &s->adata;
}

static void test_hwparams (hegel_testcase *tc)
{
  struct vg_i2s s;
  struct snd_pcm_hw_params p;
  int dir = hegel_draw_int (tc, 0, 1);
  int with_pinfo = hegel_draw_int (tc, 0, 3) != 0;
  int instance = hegel_draw_int (tc, 0, 3);       /* 1 SP, 2 HS, others: default branch */
  int hs = with_pinfo && instance == I2S_HS_INSTANCE;
  int fmt, rc, i;
  unsigned int rate;
  u32 reg, frmt, oreg, ofrmt;
  u32 before[4];
  static const u32 regs[2][2][2] = {      /* [hs][dir] = { ITER/IRER, FRMT } */
    { { ACP_I2STDM_ITER, ACP_I2STDM_TXFRMT }, { ACP_I2STDM_IRER, ACP_I2STDM_RXFRMT } },
    { { ACP_HSTDM_ITER, ACP_HSTDM_TXFRMT }, { ACP_HSTDM_IRER, ACP_HSTDM_RXFRMT } },
  };
  char note[128];

  vg_mmio_open ();
  vg_i2s_setup (&s, dir, with_pinfo, instance);
  s.adata.tdm_mode = hegel_draw_int (tc, 0, 1);
  s.adata.tdm_fmt = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  if (run == 1) {
    s.adata.master_mode = 0;
    fmt = all_formats[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (all_formats) - 1)];
    rate = vg_rate_of_bit[hegel_draw_int (tc, 0, VG_N_RATE_BITS - 1)];
  } else {
    /* an advertised format and rate */
    const struct snd_soc_pcm_stream *caps = dir == SNDRV_PCM_STREAM_PLAYBACK
                                            ? &acp5x_i2s_dai.playback : &acp5x_i2s_dai.capture;
    int fbits[64], rbits[32], nf = 0, nr = 0, b;
    s.adata.master_mode = 1;
    for (b = 0; b < 64; b++)
      if ((caps->formats >> b) & 1)
        fbits[nf++] = b;
    for (b = 0; b < VG_N_RATE_BITS; b++)
      if ((caps->rates >> b) & 1)
        rbits[nr++] = b;
    if (nf == 0 || nr == 0) {
      hegel_health_fail ("acp5x_i2s_dai advertises no format or no rate");
      return;
    }
    fmt = fbits[hegel_draw_int (tc, 0, nf - 1)];
    rate = vg_rate_of_bit[rbits[hegel_draw_int (tc, 0, nr - 1)]];
  }
  reg = regs[hs][dir][0];
  frmt = regs[hs][dir][1];
  oreg = regs[!hs][dir][0];
  ofrmt = regs[!hs][dir][1];
  for (i = 0; i < 4; i++)
    vg_set_reg ((u32[]) { reg, frmt, oreg, ofrmt }[i], (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu));
  for (i = 0; i < 4; i++)
    before[i] = vg_reg ((u32[]) { reg, frmt, oreg, ofrmt }[i]);
  vg_params (&p, fmt, rate, 16384);
  snprintf (note, sizeof note, "%s pinfo %d instance %d tdm %d master %d format %d rate %u",
            dir ? "capture" : "playback", with_pinfo, instance, s.adata.tdm_mode,
            s.adata.master_mode, fmt, rate);
  hegel_note (tc, note);

  rc = acp5x_i2s_hwparams (&s.ss, &p, &s.dai);

  if (run == 1) {
    int code = samp_code (fmt);
    u32 want;
    HEGEL_ASSERT ((rc == 0) == (code >= 0), "format %d: rc %d", fmt, rc);
    if (rc == 0) {
      want = (before[0] & ~ACP5x_ITER_IRER_SAMP_LEN_MASK) | ((u32) code << 3);
      if (s.adata.tdm_mode)
        want |= 0x2;
      HEGEL_ASSERT (vg_reg (reg) == want, "ITER/IRER 0x%08x, want 0x%08x (before 0x%08x)",
                    vg_reg (reg), want, before[0]);
      HEGEL_ASSERT (vg_reg (frmt) == (s.adata.tdm_mode ? s.adata.tdm_fmt : before[1]),
                    "FRMT 0x%08x (tdm %d, tdm_fmt 0x%08x, before 0x%08x)", vg_reg (frmt),
                    s.adata.tdm_mode, s.adata.tdm_fmt, before[1]);
    }
    HEGEL_ASSERT (vg_reg (oreg) == before[2] && vg_reg (ofrmt) == before[3],
                  "the other I2S block's registers changed");
  } else if (run == 2) {
    HEGEL_ASSERT (rc == 0, "advertised format %d at %u Hz rejected by hw_params in clock-provider "
                  "mode (%d)", fmt, rate, rc);
  } else {
    hegel_assume (tc, rc == 0);
    HEGEL_ASSERT ((uint64_t) rate * s.rtd.lrclk_div * s.rtd.bclk_div == 196608000ULL,
                  "%u Hz gets lrclk %u bclk %u: frame clock %.1f Hz", rate, s.rtd.lrclk_div,
                  s.rtd.bclk_div, 196608000.0 / ((double) s.rtd.lrclk_div * s.rtd.bclk_div));
    HEGEL_ASSERT (s.rtd.lrclk_div < 512 && s.rtd.bclk_div < 2048,
                  "dividers do not fit MSTRCLKGEN's 9 / 11-bit fields");
  }
  vg_mmio_close ();
}

static void test_set_fmt (hegel_testcase *tc)
{
  static const unsigned int formats[] = { SND_SOC_DAIFMT_I2S, SND_SOC_DAIFMT_RIGHT_J,
                                          SND_SOC_DAIFMT_LEFT_J, SND_SOC_DAIFMT_DSP_A,
                                          SND_SOC_DAIFMT_DSP_B, SND_SOC_DAIFMT_PDM, 0 };
  static const unsigned int clocks[] = { SND_SOC_DAIFMT_CBP_CFP, SND_SOC_DAIFMT_CBC_CFP,
                                         SND_SOC_DAIFMT_CBP_CFC, SND_SOC_DAIFMT_CBC_CFC, 0 };
  struct i2s_dev_data adata;
  struct snd_soc_dai dai;
  unsigned int f = formats[hegel_draw_int (tc, 0, 6)];
  unsigned int c = clocks[hegel_draw_int (tc, 0, 4)];
  unsigned int inv = (unsigned int) hegel_draw_int (tc, 0, 4) << 8;    /* inversion bits */
  int ok_fmt = f == SND_SOC_DAIFMT_I2S || f == SND_SOC_DAIFMT_DSP_A;
  int ok_clk = c == SND_SOC_DAIFMT_BP_FP || c == SND_SOC_DAIFMT_BC_FC;
  int prior_master = hegel_draw_int (tc, 0, 1), rc;

  memset (&adata, 0, sizeof adata);
  adata.master_mode = prior_master;
  dai.drvdata = &adata;
  rc = acp5x_i2s_set_fmt (&dai, f | c | inv);
  if (!ok_fmt) {
    HEGEL_ASSERT (rc == -EINVAL, "format %u accepted", f);
    return;
  }
  HEGEL_ASSERT (adata.tdm_mode == (f == SND_SOC_DAIFMT_DSP_A), "tdm_mode %d for format %u",
                adata.tdm_mode, f);
  HEGEL_ASSERT ((rc == 0) == ok_clk, "clocking 0x%x: rc %d, master_mode left at %d", c, rc,
                adata.master_mode);
  if (rc == 0)
    HEGEL_ASSERT (adata.master_mode == (c == SND_SOC_DAIFMT_BP_FP), "master_mode %d for 0x%x",
                  adata.master_mode, c);
}

int main (void)
{
  int rc = 0;
  run = 1;
  rc |= hegel_run_test_result_n (test_hwparams, 1000);
  run = 2;
  rc |= hegel_run_test_result_n (test_hwparams, 500);
  run = 3;
  rc |= hegel_run_test_result_n (test_hwparams, 500);
  rc |= hegel_run_test_result_n (test_set_fmt, 500);
  return rc;
}
