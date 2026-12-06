/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* acp5x_dma_hw_params -> config_acp5x_dma (acp5x-pcm-dma.c): the DMA page
** table and FIFO setup of a stream.
**
** The MMIO window is exactly the platform device's resource as
** pci-acp5x.c builds it (res[0] = ACP5x_REG_START .. ACP5x_REG_END), and
** the page tables live at ACP_SCRATCH_REG_0 + 0x000 / 0x100 / 0x200 /
** 0x300 (SP play, SP capture, HS play, HS capture).
**
** Properties, for any buffer the constraints allow (2..8 periods of
** 1..8 KB), any DMA address and either direction:
**   - hw_params returns 0, takes the instance from the card's platform
**     info and registers the substream in the matching adata slot;
**   - num_pages = buffer bytes rounded up to 4 KB pages; entry i holds the
**     low / high (bit 31 set) halves of dma_addr + i * 4 KB;
**   - the entries stay inside the stream's 0x100-byte window (the next
**     window's first entry is untouched) and inside the mapped resource
**     (ASan: the window is the resource's exact size);
**   - ATU group 1, DMA size, FIFO address / size, ring buffer address and
**     the interrupt control register get their documented values.
** Run 1: SP streams.  Run 2: HS streams (their tables start at
** ACP_SCRATCH_REG_0 + 0x200 = 0x1250200 = ACP5x_REG_END, the last byte of
** the resource). */
#include "acp5x-pcm-dma.c"
#include "vg_fake.h"

static int want_hs;

static void test_config_dma (hegel_testcase *tc)
{
  struct i2s_dev_data adata;
  struct i2s_stream_instance *rtd;
  struct snd_pcm_runtime rt;
  struct snd_pcm_substream ss;
  struct snd_soc_component comp;
  struct snd_soc_pcm_runtime soc;
  struct snd_soc_card card;
  struct acp5x_platform_info pinfo;
  struct device dev;
  struct snd_pcm_hw_params p;
  int dir = hegel_draw_int (tc, 0, 1);
  unsigned int period_bytes = (unsigned int) hegel_draw_int (tc, 1024, 8192);
  unsigned int periods = (unsigned int) hegel_draw_int (tc, 2, 8);
  unsigned int bytes = period_bytes * periods, npages, i;
  u64 dma = hegel_draw_u64 (tc, 0, UINT64_MAX - (1ull << 20));
  u32 base = (want_hs ? 0x200 : 0) + (dir ? 0x100 : 0);
  u32 next_entry = ACP_SCRATCH_REG_0 + base + 0x100;
  int rc;
  char note[128];

  if (hegel_draw_int (tc, 0, 1))
    dma &= ~(u64) (PAGE_SIZE - 1);
  vg_mmio_open ();
  memset (&adata, 0, sizeof adata);
  memset (&rt, 0, sizeof rt);
  memset (&ss, 0, sizeof ss);
  memset (&dev, 0, sizeof dev);
  adata.acp5x_base = acp_mmio.mem;
  dev.driver_data = &adata;
  comp.dev = &dev;
  pinfo.play_i2s_instance = want_hs ? I2S_HS_INSTANCE : I2S_SP_INSTANCE;
  pinfo.cap_i2s_instance = want_hs ? I2S_HS_INSTANCE : I2S_SP_INSTANCE;
  card.drvdata = &pinfo;
  soc.card = &card;
  soc.component = &comp;
  soc.pcm = NULL;
  ss.stream = dir;
  ss.runtime = &rt;
  ss.soc_rtd = &soc;
  rt.dma_addr = dma;
  rt.frame_bits = 32;

  rc = acp5x_dma_open (&comp, &ss);
  HEGEL_ASSERT (rc == 0, "open failed: %d", rc);
  rtd = rt.private_data;
  HEGEL_ASSERT (rtd && rtd->acp5x_base == acp_mmio.mem, "open did not set up the stream");
  if (vg_reg_in_window (next_entry))
    vg_set_reg (next_entry, 0x5EB71E11u);
  vg_params (&p, SNDRV_PCM_FORMAT_S16_LE, 48000, bytes);
  snprintf (note, sizeof note, "%s %s buffer %u bytes dma 0x%llx", want_hs ? "HS" : "SP",
            dir ? "capture" : "playback", bytes, (unsigned long long) dma);
  hegel_note (tc, note);

  rc = acp5x_dma_hw_params (&comp, &ss, &p);

  HEGEL_ASSERT (rc == 0, "hw_params failed: %d", rc);
  HEGEL_ASSERT (rtd->i2s_instance == (want_hs ? I2S_HS_INSTANCE : I2S_SP_INSTANCE),
                "instance %u", rtd->i2s_instance);
  {
    struct snd_pcm_substream *slot = dir ? (want_hs ? adata.capture_stream : adata.i2ssp_capture_stream)
                                         : (want_hs ? adata.play_stream : adata.i2ssp_play_stream);
    HEGEL_ASSERT (slot == &ss, "substream not registered in its adata slot");
  }
  npages = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;
  HEGEL_ASSERT (rtd->num_pages == npages, "num_pages %u for %u bytes", rtd->num_pages, bytes);
  HEGEL_ASSERT (npages * 8 <= 0x100, "%u page entries overflow the 0x100-byte table window",
                npages);
  for (i = 0; i < npages; i++) {
    u64 a = dma + (u64) i * PAGE_SIZE;
    u32 lo = vg_reg (ACP_SCRATCH_REG_0 + base + 8 * i);
    u32 hi = vg_reg (ACP_SCRATCH_REG_0 + base + 8 * i + 4);
    HEGEL_ASSERT (lo == (u32) a && hi == ((u32) (a >> 32) | 0x80000000u),
                  "page %u entry 0x%08x:%08x, want 0x%08x:%08x", i, hi, lo,
                  (u32) (a >> 32) | 0x80000000u, (u32) a);
  }
  if (vg_reg_in_window (next_entry))
    HEGEL_ASSERT (vg_reg (next_entry) == 0x5EB71E11u, "next stream's page table overwritten");
  HEGEL_ASSERT (vg_reg (ACPAXI2AXI_ATU_BASE_ADDR_GRP_1) == (ACP_SRAM_PTE_OFFSET | 0x80000000u)
                && vg_reg (ACPAXI2AXI_ATU_PAGE_SIZE_GRP_1) == PAGE_SIZE_4K_ENABLE, "ATU group 1");
  {
    u32 dsz, faddr, fsz, raddr, fifo_off, window;
    if (!dir) {
      dsz = want_hs ? ACP_HS_TX_DMA_SIZE : ACP_I2S_TX_DMA_SIZE;
      faddr = want_hs ? ACP_HS_TX_FIFOADDR : ACP_I2S_TX_FIFOADDR;
      fsz = want_hs ? ACP_HS_TX_FIFOSIZE : ACP_I2S_TX_FIFOSIZE;
      raddr = want_hs ? ACP_HS_TX_RINGBUFADDR : ACP_I2S_TX_RINGBUFADDR;
      fifo_off = want_hs ? HS_PB_FIFO_ADDR_OFFSET : SP_PB_FIFO_ADDR_OFFSET;
      window = want_hs ? I2S_HS_TX_MEM_WINDOW_START : I2S_SP_TX_MEM_WINDOW_START;
    } else {
      dsz = want_hs ? ACP_HS_RX_DMA_SIZE : ACP_I2S_RX_DMA_SIZE;
      faddr = want_hs ? ACP_HS_RX_FIFOADDR : ACP_I2S_RX_FIFOADDR;
      fsz = want_hs ? ACP_HS_RX_FIFOSIZE : ACP_I2S_RX_FIFOSIZE;
      raddr = want_hs ? ACP_HS_RX_RINGBUFADDR : ACP_I2S_RX_RINGBUFADDR;
      fifo_off = want_hs ? HS_CAPT_FIFO_ADDR_OFFSET : SP_CAPT_FIFO_ADDR_OFFSET;
      window = want_hs ? I2S_HS_RX_MEM_WINDOW_START : I2S_SP_RX_MEM_WINDOW_START;
    }
    HEGEL_ASSERT (vg_reg (dsz) == DMA_SIZE, "DMA size 0x%x", vg_reg (dsz));
    HEGEL_ASSERT (vg_reg (faddr) == ACP_SRAM_PTE_OFFSET + fifo_off, "FIFO address 0x%x",
                  vg_reg (faddr));
    HEGEL_ASSERT (vg_reg (fsz) == FIFO_SIZE, "FIFO size 0x%x", vg_reg (fsz));
    HEGEL_ASSERT (vg_reg (raddr) == window, "ring buffer address 0x%x", vg_reg (raddr));
    HEGEL_ASSERT (vg_reg (ACP_EXTERNAL_INTR_CNTL) == (BIT (I2S_RX_THRESHOLD) | BIT (HS_RX_THRESHOLD)
                                                      | BIT (I2S_TX_THRESHOLD)
                                                      | BIT (HS_TX_THRESHOLD)),
                  "interrupt control 0x%x", vg_reg (ACP_EXTERNAL_INTR_CNTL));
  }
  acp5x_dma_close (&comp, &ss);
  vg_mmio_close ();
}

int main (void)
{
  int rc = 0;
  want_hs = 0;
  rc |= hegel_run_test_result_n (test_config_dma, 500);
  want_hs = 1;
  rc |= hegel_run_test_result_n (test_config_dma, 300);
  return rc;
}
