/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Model: the R4030 channel helpers of arch/mips/jazz/jazzdma.c
** (vdma_enable, vdma_disable, vdma_set_mode, vdma_set_addr,
** vdma_set_count, vdma_get_residue, vdma_get_enable) on a fake register
** file, against a model of the 8 channels' MODE / ENABLE / COUNT / ADDR
** registers.
**
** Per operation on channel c (0..7):
**   enable      ENABLE[c] |= TC_INTR | MEM_INTR | ADDR_INTR | CHNL_ENABLE
**   disable     ENABLE[c] &= ~CHNL_ENABLE
**   set_mode    MODE[c] = INTR_EN|WIDTH_16|ATIME_80 (SCSI) or
**               INTR_EN|WIDTH_8|ATIME_120 (floppy), unchanged otherwise;
**               DMA_MODE_READ clears CHNL_WRITE, DMA_MODE_WRITE sets it
**   set_addr    ADDR[c] = addr       set_count  COUNT[c] = count
**   get_residue == COUNT[c]          get_enable == ENABLE[c]
** and no other register (other channels, the translation-table
** registers) changes; no access falls outside the register block. */

#include "jazz_harness.h"

#define NCH 8

typedef struct {
  unsigned int mode[NCH], enable[NCH], count[NCH], addr[NCH];
} chan_model;

static unsigned int * reg (unsigned long base, int ch)
{
  return &jazz_regs[(base + ((unsigned long) ch << 5) - JAZZ_REG_BASE) / 4];
}

static void check_model (const chan_model * m, const unsigned int * before)
{
  /* everything outside the channel block equals its earlier value */
  for (unsigned long a = JAZZ_REG_BASE; a < JAZZ_REG_BASE + JAZZ_REG_SPAN; a += 4) {
    unsigned long off = a - JAZZ_REG_BASE;
    int in_block = off >= 0x100 && off < 0x200;
    if (!in_block)
      HEGEL_ASSERT (jazz_regs[off / 4] == before[off / 4],
                    "register 0x%lx changed (0x%x -> 0x%x)", a, before[off / 4],
                    jazz_regs[off / 4]);
  }
  for (int c = 0; c < NCH; c++) {
    HEGEL_ASSERT (*reg (JAZZ_R4030_CHNL_MODE, c) == m->mode[c], "MODE[%d] 0x%x, model 0x%x", c,
                  *reg (JAZZ_R4030_CHNL_MODE, c), m->mode[c]);
    HEGEL_ASSERT (*reg (JAZZ_R4030_CHNL_ENABLE, c) == m->enable[c],
                  "ENABLE[%d] 0x%x, model 0x%x", c, *reg (JAZZ_R4030_CHNL_ENABLE, c),
                  m->enable[c]);
    HEGEL_ASSERT (*reg (JAZZ_R4030_CHNL_COUNT, c) == m->count[c], "COUNT[%d] 0x%x, model 0x%x",
                  c, *reg (JAZZ_R4030_CHNL_COUNT, c), m->count[c]);
    HEGEL_ASSERT (*reg (JAZZ_R4030_CHNL_ADDR, c) == m->addr[c], "ADDR[%d] 0x%x, model 0x%x", c,
                  *reg (JAZZ_R4030_CHNL_ADDR, c), m->addr[c]);
  }
  HEGEL_ASSERT (jazz_bad_reg == 0, "%d register accesses outside the R4030 block", jazz_bad_reg);
}

static void test_channels (hegel_testcase * tc)
{
  h_reset_regs ();
  static unsigned int before[JAZZ_REG_SPAN / 4];
  chan_model m;
  /* random initial register contents */
  for (unsigned i = 0; i < JAZZ_REG_SPAN / 4; i++)
    jazz_regs[i] = 0;
  for (int c = 0; c < NCH; c++) {
    m.mode[c] = *reg (JAZZ_R4030_CHNL_MODE, c) = (unsigned) hegel_draw_int (tc, 0, 0xff);
    m.enable[c] = *reg (JAZZ_R4030_CHNL_ENABLE, c) = (unsigned) hegel_draw_int (tc, 0, 0x7ff);
    m.count[c] = *reg (JAZZ_R4030_CHNL_COUNT, c) = 0;
    m.addr[c] = *reg (JAZZ_R4030_CHNL_ADDR, c) = 0;
  }
  memcpy (before, jazz_regs, sizeof before);

  int ops = hegel_draw_int (tc, 1, 30);
  char msg[96];
  for (int k = 0; k < ops; k++) {
    int c = hegel_draw_int (tc, 0, NCH - 1);
    int op = hegel_draw_int (tc, 0, 6);
    snprintf (msg, sizeof msg, "op %d: kind %d on channel %d", k, op, c);
    hegel_note (tc, msg);
    switch (op) {
    case 0:
      vdma_enable (c);
      m.enable[c] |= R4030_TC_INTR | R4030_MEM_INTR | R4030_ADDR_INTR | R4030_CHNL_ENABLE;
      break;
    case 1:
      vdma_disable (c);
      m.enable[c] &= ~(unsigned) R4030_CHNL_ENABLE;
      break;
    case 2: {
      int mode;
      switch (hegel_draw_int (tc, 0, 2)) {
      case 0:  mode = DMA_MODE_READ; break;
      case 1:  mode = DMA_MODE_WRITE; break;
      default: mode = hegel_draw_int (tc, 0, 0xff); break;
      }
      vdma_set_mode (c, mode);
      if (c == JAZZ_SCSI_DMA)
        m.mode[c] = R4030_MODE_INTR_EN | R4030_MODE_WIDTH_16 | R4030_MODE_ATIME_80;
      else if (c == JAZZ_FLOPPY_DMA)
        m.mode[c] = R4030_MODE_INTR_EN | R4030_MODE_WIDTH_8 | R4030_MODE_ATIME_120;
      if (mode == DMA_MODE_READ)
        m.enable[c] &= ~(unsigned) R4030_CHNL_WRITE;
      else if (mode == DMA_MODE_WRITE)
        m.enable[c] |= R4030_CHNL_WRITE;
      break;
    }
    case 3: {
      long a = (long) hegel_draw_u64 (tc, 0, 0xffffffffUL);
      vdma_set_addr (c, a);
      m.addr[c] = (unsigned int) a;
      break;
    }
    case 4: {
      int n = hegel_draw_int (tc, INT_MIN, INT_MAX);
      vdma_set_count (c, n);
      m.count[c] = (unsigned int) n;
      break;
    }
    case 5:
      HEGEL_ASSERT ((unsigned int) vdma_get_residue (c) == m.count[c],
                    "vdma_get_residue (%d) != COUNT", c);
      break;
    default:
      HEGEL_ASSERT ((unsigned int) vdma_get_enable (c) == m.enable[c],
                    "vdma_get_enable (%d) != ENABLE", c);
      break;
    }
    check_model (&m, before);
  }
}

int main (void)
{
  hegel_run_test_n (test_channels, 500);
  return 0;
}
