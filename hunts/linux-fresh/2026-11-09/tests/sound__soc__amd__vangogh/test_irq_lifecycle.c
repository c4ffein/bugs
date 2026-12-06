/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* acp5x-pcm-dma.c: the interrupt handler, and the stream bookkeeping it
** relies on (open / hw_params / close and the adata stream slots).
**
** Run 1 (i2s_irq_handler), for any interrupt status and any set of open
** streams: each of the four threshold bits that is set and has a stream
** gets exactly one snd_pcm_period_elapsed on that stream and a write of
** that bit to ACP_EXTERNAL_INTR_STAT (write-1-to-clear); no other stream
** is signalled and no other bit is cleared; IRQ_HANDLED iff one was.
**
** Run 2 (lifecycle), any interleaving of open / hw_params / close on the
** three streams of the Steam Deck card (acp5x-mach.c): the NAU8821 link
** (SP playback + capture) and the CS35L41 / MAX98388 link (HS playback).
** As in acp5x-mach.c, a link's startup (at open) writes the card-wide
** acp5x_platform_info: SP for both directions on the NAU8821 link, HS
** playback on the amplifier link.  Properties after every step:
**   - a stream that went through hw_params uses its own link's instance;
**   - each adata slot holds a stream that is open (none dangling after a
**     close), and every stream past hw_params is still in its slot, so
**     its period interrupts reach it. */
#include "acp5x-pcm-dma.c"
#include "vg_fake.h"

static int run;
static u32 cleared_bits;

static void stat_hook (size_t off, u32 v)
{
  if (off == ACP_EXTERNAL_INTR_STAT - ACP5x_PHY_BASE_ADDRESS)
    cleared_bits |= v;
}

static void test_irq (hegel_testcase *tc)
{
  static const int bits[4] = { HS_TX_THRESHOLD, I2S_TX_THRESHOLD, HS_RX_THRESHOLD,
                               I2S_RX_THRESHOLD };
  struct i2s_dev_data adata;
  struct snd_pcm_substream ss[4];
  struct snd_pcm_substream **slot[4];
  u32 stat;
  int k, handled = 0;
  irqreturn_t ret;

  vg_mmio_open ();
  memset (&adata, 0, sizeof adata);
  memset (ss, 0, sizeof ss);
  adata.acp5x_base = acp_mmio.mem;
  slot[0] = &adata.play_stream;
  slot[1] = &adata.i2ssp_play_stream;
  slot[2] = &adata.capture_stream;
  slot[3] = &adata.i2ssp_capture_stream;
  for (k = 0; k < 4; k++)
    *slot[k] = hegel_draw_int (tc, 0, 1) ? &ss[k] : NULL;
  stat = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  vg_set_reg (ACP_EXTERNAL_INTR_STAT, stat);
  cleared_bits = 0;
  acp_mmio.write_hook = stat_hook;

  if (hegel_draw_int (tc, 0, 9) == 0) {
    HEGEL_ASSERT (i2s_irq_handler (0, NULL) == IRQ_NONE, "NULL dev_id handled");
    vg_mmio_close ();
    return;
  }
  ret = i2s_irq_handler (0, &adata);
  acp_mmio.write_hook = NULL;
  for (k = 0; k < 4; k++) {
    int fire = (stat >> bits[k] & 1) && *slot[k];
    handled |= fire;
    HEGEL_ASSERT (ss[k].periods_elapsed == fire, "stream %d signalled %d times (bit %d set %u)", k,
                  ss[k].periods_elapsed, bits[k], stat >> bits[k] & 1);
    HEGEL_ASSERT (!!(cleared_bits & BIT (bits[k])) == fire, "bit %d cleared %d, fired %d", bits[k],
                  !!(cleared_bits & BIT (bits[k])), fire);
  }
  HEGEL_ASSERT ((cleared_bits & ~(BIT (HS_TX_THRESHOLD) | BIT (I2S_TX_THRESHOLD)
                                  | BIT (HS_RX_THRESHOLD) | BIT (I2S_RX_THRESHOLD))) == 0,
                "cleared foreign status bits 0x%08x", cleared_bits);
  HEGEL_ASSERT (ret == (handled ? IRQ_HANDLED : IRQ_NONE), "returned %d, handled %d", ret, handled);
  vg_mmio_close ();
}

/* ---- lifecycle ---- */

enum { S_CLOSED, S_OPEN, S_PREPARED };
struct lstream {
  struct snd_pcm_runtime rt;
  struct snd_pcm_substream ss;
  int link, dir, state;
  u16 want_instance;
};

static void test_lifecycle (hegel_testcase *tc)
{
  struct i2s_dev_data adata;
  struct snd_soc_component comp;
  struct snd_soc_pcm_runtime soc;
  struct snd_soc_card card;
  struct acp5x_platform_info pinfo;
  struct device dev;
  struct snd_pcm_hw_params p;
  struct lstream ls[3];
  int n = hegel_draw_int (tc, 1, 16), i, k;

  vg_mmio_open ();
  memset (&adata, 0, sizeof adata);
  memset (&dev, 0, sizeof dev);
  memset (&pinfo, 0, sizeof pinfo);
  adata.acp5x_base = acp_mmio.mem;
  dev.driver_data = &adata;
  comp.dev = &dev;
  card.drvdata = &pinfo;
  soc.card = &card;
  soc.component = &comp;
  soc.pcm = NULL;
  memset (ls, 0, sizeof ls);
  for (k = 0; k < 3; k++) {
    ls[k].link = k == 2;                       /* 0, 1: NAU8821 link; 2: amplifier link */
    ls[k].dir = k == 1 ? SNDRV_PCM_STREAM_CAPTURE : SNDRV_PCM_STREAM_PLAYBACK;
    ls[k].want_instance = ls[k].link ? I2S_HS_INSTANCE : I2S_SP_INSTANCE;
    ls[k].ss.stream = ls[k].dir;
    ls[k].ss.runtime = &ls[k].rt;
    ls[k].ss.soc_rtd = &soc;
    ls[k].rt.frame_bits = 32;
  }
  vg_params (&p, SNDRV_PCM_FORMAT_S16_LE, 48000, 16384);

  for (i = 0; i < n; i++) {
    struct lstream *s = &ls[hegel_draw_int (tc, 0, 2)];
    int op = hegel_draw_int (tc, 0, 2), rc;
    char note[64];
    if (op == 0 && s->state == S_CLOSED) {
      /* the link's startup (acp5x-mach.c), then the component's open */
      if (s->link == 0) {
        pinfo.play_i2s_instance = I2S_SP_INSTANCE;
        pinfo.cap_i2s_instance = I2S_SP_INSTANCE;
      } else {
        pinfo.play_i2s_instance = I2S_HS_INSTANCE;
      }
      rc = acp5x_dma_open (&comp, &s->ss);
      HEGEL_ASSERT (rc == 0, "open failed: %d", rc);
      s->state = S_OPEN;
      snprintf (note, sizeof note, "open stream %d", (int) (s - ls));
    } else if (op == 1 && s->state != S_CLOSED) {
      rc = acp5x_dma_hw_params (&comp, &s->ss, &p);
      HEGEL_ASSERT (rc == 0, "hw_params failed: %d", rc);
      s->state = S_PREPARED;
      snprintf (note, sizeof note, "hw_params stream %d", (int) (s - ls));
    } else if (op == 2 && s->state != S_CLOSED) {
      rc = acp5x_dma_close (&comp, &s->ss);
      HEGEL_ASSERT (rc == 0, "close failed: %d", rc);
      s->state = S_CLOSED;
      s->rt.private_data = NULL;
      snprintf (note, sizeof note, "close stream %d", (int) (s - ls));
    } else {
      continue;
    }
    hegel_note (tc, note);

    for (k = 0; k < 3; k++) {
      struct lstream *t = &ls[k];
      if (t->state == S_PREPARED) {
        struct i2s_stream_instance *rtd = t->rt.private_data;
        struct snd_pcm_substream *own =
          t->dir ? (rtd->i2s_instance == I2S_HS_INSTANCE ? adata.capture_stream
                                                         : adata.i2ssp_capture_stream)
                 : (rtd->i2s_instance == I2S_HS_INSTANCE ? adata.play_stream
                                                         : adata.i2ssp_play_stream);
        HEGEL_ASSERT (rtd->i2s_instance == t->want_instance,
                      "stream %d (link %d) programmed for instance %u, its link is %u", k, t->link,
                      rtd->i2s_instance, t->want_instance);
        HEGEL_ASSERT (own == &t->ss, "stream %d lost its adata slot: its interrupts are dropped",
                      k);
      }
    }
    {
      struct snd_pcm_substream *slots[4] = { adata.play_stream, adata.i2ssp_play_stream,
                                             adata.capture_stream, adata.i2ssp_capture_stream };
      int j;
      for (j = 0; j < 4; j++) {
        int ok = slots[j] == NULL;
        for (k = 0; k < 3; k++)
          if (slots[j] == &ls[k].ss && ls[k].state != S_CLOSED)
            ok = 1;
        HEGEL_ASSERT (ok, "adata slot %d points at a closed stream", j);
      }
    }
  }
  for (k = 0; k < 3; k++)
    if (ls[k].state != S_CLOSED)
      acp5x_dma_close (&comp, &ls[k].ss);
  vg_mmio_close ();
}

int main (void)
{
  int rc = 0;
  run = 1;
  rc |= hegel_run_test_result_n (test_irq, 1000);
  run = 2;
  rc |= hegel_run_test_result_n (test_lifecycle, 1000);
  return rc;
}
