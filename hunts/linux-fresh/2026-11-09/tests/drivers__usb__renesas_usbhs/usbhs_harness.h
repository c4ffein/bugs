/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Test harness for drivers/usb/renesas_usbhs: compiles the kernel's own
** pipe.c and fifo.c into the test (by #include, so their static helpers
** are reachable), and replaces the controller with a register model:
**
**   - a plain 16-bit register file, with PIPECFG/PIPEBUF/PIPEMAXP/PIPEPERI
**     banked by PIPESEL (as the hardware does);
**   - DCPCTR / PIPEnCTR modelled per pipe: PID (with the manual's
**     transition rules checked), the data toggle (SQCLR/SQSET -> SQMON),
**     ACLRM, and BSTS (buffer accessible, switchable by the test);
**   - the CFIFO port: a TX packet assembler (a packet ends when maxp bytes
**     were written or BVAL is set; BCLR drops it) and an RX packet the
**     test loads (DTLN = its length, 32-bit reads pop little-endian);
**   - usbhs_mod_* stand-ins: one current module, host or gadget.
**
** One translation unit per test binary: include this once. */
#ifndef USBHS_HARNESS_H
#define USBHS_HARNESS_H

#include <kshim.h>

#include "pipe.c"
#include "fifo.c"

int kshim_dev_err_count;
struct work_struct *kshim_last_work;

/* ------------------------------------------------------------------ */
/* module stand-ins                                                    */

static struct usbhs_mod h_mod;
static int h_is_host;

int usbhs_mod_is_host (struct usbhs_priv *priv) { (void)priv; return h_is_host; }
struct usbhs_mod *usbhs_mod_get_current (struct usbhs_priv *priv) { (void)priv; return &h_mod; }
void usbhs_irq_callback_update (struct usbhs_priv *priv, struct usbhs_mod *mod)
{
  (void)priv; (void)mod;
}
void usbhs_xxxsts_clear (struct usbhs_priv *priv, u16 sts_reg, u16 bit)
{
  (void)priv; (void)sts_reg; (void)bit;
}

/* ------------------------------------------------------------------ */
/* register model                                                      */

#define H_IOMEM_SIZE 0x400
static char h_iomem[H_IOMEM_SIZE];
static u16  h_reg[H_IOMEM_SIZE / 2];
static u16  h_bank_cfg[16], h_bank_buf[16], h_bank_maxp[16], h_bank_peri[16];

struct h_hwpipe {
  u8 pid;
  u8 seq;
  u8 aclrm;
  int illegal;          /* PID transitions the manual forbids */
  int aclrm_pulses;
};
static struct h_hwpipe h_hp[16];

static int h_bsts_busy;   /* when set, every PIPEnCTR/DCPCTR reads BSTS = 0 */
static int h_frdy_off;    /* when set, CFIFOCTR reads FRDY = 0 */

/* TX side of CFIFO */
#define H_STREAM_MAX (1 << 16)
#define H_PKT_MAX    16384
static int h_tx_maxp;
static int h_tx_n;                         /* bytes in the packet being assembled */
static int h_tx_session;                   /* bytes since the last CFIFOSEL write */
static int h_tx_overflow;                  /* a selection wrote more than maxp bytes */
static u8  h_tx_stream[H_STREAM_MAX];
static int h_tx_stream_n;
static int h_tx_pkt_len[H_PKT_MAX];
static int h_tx_pkt_seq[H_PKT_MAX];
static int h_tx_npkts;
static int h_bclr_count;

/* RX side of CFIFO */
static u8  h_rx_data[4096];
static int h_rx_len, h_rx_pos, h_rx_loaded;
static int h_rx_cleared;                   /* the loaded packet was dropped by BCLR */

/* transaction counter writes */
static int h_last_trn_reg = -1, h_last_trn_val = -1;
static int h_trn_writes, h_tre_writes;

static int h_reg_is_ctr (u32 reg, int *pipe)
{
  if (reg == DCPCTR) { *pipe = 0; return 1; }
  if (reg >= PIPEnCTR && reg < PIPEnCTR + 15 * 2 && !((reg - PIPEnCTR) & 1)) {
    *pipe = (int)(reg - PIPEnCTR) / 2 + 1;
    return 1;
  }
  return 0;
}

static int h_reg_is_trn (u32 reg)
{
  switch (reg) {
  case PIPE1TRN: case PIPE2TRN: case PIPE3TRN: case PIPE4TRN: case PIPE5TRN:
  case PIPE9TRN: case PIPEATRN: case PIPEBTRN: case PIPECTRN: case PIPEDTRN:
  case PIPEETRN: case PIPEFTRN:
    return 1;
  }
  return 0;
}

static int h_reg_is_tre (u32 reg)
{
  switch (reg) {
  case PIPE1TRE: case PIPE2TRE: case PIPE3TRE: case PIPE4TRE: case PIPE5TRE:
  case PIPE9TRE: case PIPEATRE: case PIPEBTRE: case PIPECTRE: case PIPEDTRE:
  case PIPEETRE: case PIPEFTRE:
    return 1;
  }
  return 0;
}

static u16 h_hp_read (int n)
{
  u16 v = h_hp[n].pid & PID_MASK;
  if (!h_bsts_busy) v |= BSTS;
  if (h_hp[n].seq) v |= SQMON;
  if (h_hp[n].aclrm) v |= ACLRM;
  return v;
}

static void h_hp_write (int n, u16 v)
{
  u8 np = v & PID_MASK, op = h_hp[n].pid;
  if (np != op) {
    /* "Pipe n Control Register" - PID: STALL(11) -> NAK must go through
    ** STALL(10); STALL -> BUF must go through NAK. */
    if ((op == PID_STALL11 && np == PID_NAK) ||
        ((op == PID_STALL10 || op == PID_STALL11) && np == PID_BUF))
      h_hp[n].illegal++;
  }
  h_hp[n].pid = np;
  if (v & SQCLR) h_hp[n].seq = 0;
  if (v & SQSET) h_hp[n].seq = 1;
  if ((v & ACLRM) && !h_hp[n].aclrm) h_hp[n].aclrm_pulses++;
  h_hp[n].aclrm = !!(v & ACLRM);
}

static int h_cur_cfifo_pipe (void) { return h_reg[CFIFOSEL / 2] & 0xF; }

static void h_tx_close (void)
{
  int cur = h_cur_cfifo_pipe ();
  if (h_tx_npkts < H_PKT_MAX) {
    h_tx_pkt_len[h_tx_npkts] = h_tx_n;
    h_tx_pkt_seq[h_tx_npkts] = h_hp[cur].seq;
  }
  h_tx_npkts++;
  h_hp[cur].seq ^= 1;     /* the hardware toggles DATA0/DATA1 per packet */
  h_tx_n = 0;
}

static void h_tx_byte (u8 b)
{
  if (h_tx_stream_n < H_STREAM_MAX) h_tx_stream[h_tx_stream_n] = b;
  h_tx_stream_n++;
  h_tx_n++;
  h_tx_session++;
  if (h_tx_maxp > 0 && h_tx_session > h_tx_maxp) h_tx_overflow++;
  if (h_tx_maxp > 0 && h_tx_n == h_tx_maxp) h_tx_close ();   /* buffer full: sent */
}

static u8 h_rx_byte (void)
{
  u8 b = 0;
  if (h_rx_loaded && h_rx_pos < h_rx_len) b = h_rx_data[h_rx_pos];
  h_rx_pos++;
  return b;
}

u16 usbhs_read (struct usbhs_priv *priv, u32 reg)
{
  int n;
  (void)priv;
  if (reg >= H_IOMEM_SIZE || (reg & 1)) {
    hegel_fail ("usbhs_read: register offset out of the map");
    return 0;
  }
  if (reg == CFIFOCTR) {
    u16 v = h_frdy_off ? 0 : FRDY;
    if (h_rx_loaded) v |= (u16)(h_rx_len & DTLN_MASK);
    return v;
  }
  if (h_reg_is_ctr (reg, &n)) return h_hp_read (n);
  switch (reg) {
  case PIPECFG:  return h_bank_cfg[h_reg[PIPESEL / 2] & 0xF];
  case PIPEBUF:  return h_bank_buf[h_reg[PIPESEL / 2] & 0xF];
  case PIPEMAXP: return h_bank_maxp[h_reg[PIPESEL / 2] & 0xF];
  case PIPEPERI: return h_bank_peri[h_reg[PIPESEL / 2] & 0xF];
  }
  return h_reg[reg / 2];
}

void usbhs_write (struct usbhs_priv *priv, u32 reg, u16 v)
{
  int n;
  (void)priv;
  if (reg >= H_IOMEM_SIZE || (reg & 1)) {
    hegel_fail ("usbhs_write: register offset out of the map");
    return;
  }
  if (reg == CFIFOCTR) {
    if (v & BCLR) {
      h_bclr_count++;
      h_tx_n = 0;
      if (h_rx_loaded) { h_rx_loaded = 0; h_rx_cleared = 1; }
    }
    if (v & BVAL) h_tx_close ();
    return;
  }
  if (reg == CFIFOSEL) h_tx_session = 0;
  if (h_reg_is_ctr (reg, &n)) { h_hp_write (n, v); return; }
  switch (reg) {
  case PIPECFG:  h_bank_cfg[h_reg[PIPESEL / 2] & 0xF] = v; return;
  case PIPEBUF:  h_bank_buf[h_reg[PIPESEL / 2] & 0xF] = v; return;
  case PIPEMAXP: h_bank_maxp[h_reg[PIPESEL / 2] & 0xF] = v; return;
  case PIPEPERI: h_bank_peri[h_reg[PIPESEL / 2] & 0xF] = v; return;
  }
  if (h_reg_is_trn (reg)) { h_trn_writes++; h_last_trn_reg = (int)reg; h_last_trn_val = v; }
  if (h_reg_is_tre (reg)) h_tre_writes++;
  h_reg[reg / 2] = v;
}

void usbhs_bset (struct usbhs_priv *priv, u32 reg, u16 mask, u16 data)
{
  /* same read-modify-write as common.c's usbhs_bset */
  u16 val = usbhs_read (priv, reg);
  val &= ~mask;
  val |= data & mask;
  usbhs_write (priv, reg, val);
}

static long h_port_off (void __iomem *addr)
{
  long off = (long)((char *)addr - h_iomem);
  if (off < CFIFO || off > CFIFO + 3) {
    hegel_fail ("FIFO access outside the CFIFO port");
    return -1;
  }
  return off;
}

void iowrite32_rep (void __iomem *addr, const void *buf, unsigned long count)
{
  const u8 *p = buf;
  unsigned long i;
  if (h_port_off (addr) != CFIFO) hegel_fail ("32-bit FIFO write not at the port base");
  for (i = 0; i < count * 4; i++) h_tx_byte (p[i]);
}

void iowrite8 (u8 v, void __iomem *addr)
{
  (void)h_port_off (addr);
  h_tx_byte (v);
}

void ioread32_rep (void __iomem *addr, void *buf, unsigned long count)
{
  u8 *p = buf;
  unsigned long i;
  if (h_port_off (addr) != CFIFO) hegel_fail ("32-bit FIFO read not at the port base");
  for (i = 0; i < count * 4; i++) p[i] = h_rx_byte ();
}

u32 ioread32 (void __iomem *addr)
{
  u32 v = 0;
  int i;
  if (h_port_off (addr) != CFIFO) hegel_fail ("32-bit FIFO read not at the port base");
  for (i = 0; i < 4; i++) v |= (u32)h_rx_byte () << (8 * i);
  return v;
}

static void h_rx_load (const u8 *data, int len)
{
  memcpy (h_rx_data, data, (size_t)len);
  h_rx_len = len;
  h_rx_pos = 0;
  h_rx_loaded = 1;
  h_rx_cleared = 0;
}

/* ------------------------------------------------------------------ */
/* controller setup                                                    */

static struct usbhs_priv h_priv;
static struct platform_device h_pdev;
static struct renesas_usbhs_driver_pipe_config h_cfg[16];
static int h_npipes;

static int h_dma_map (struct device *dev, struct usbhs_pkt *pkt, int map)
{
  (void)dev; (void)pkt; (void)map;
  return -1;
}

static void h_reset_model (void)
{
  memset (h_reg, 0, sizeof h_reg);
  memset (h_bank_cfg, 0, sizeof h_bank_cfg);
  memset (h_bank_buf, 0, sizeof h_bank_buf);
  memset (h_bank_maxp, 0, sizeof h_bank_maxp);
  memset (h_bank_peri, 0, sizeof h_bank_peri);
  memset (h_hp, 0, sizeof h_hp);
  h_bsts_busy = h_frdy_off = 0;
  h_tx_maxp = h_tx_n = h_tx_session = h_tx_overflow = 0;
  h_tx_stream_n = h_tx_npkts = h_bclr_count = 0;
  h_rx_len = h_rx_pos = h_rx_loaded = h_rx_cleared = 0;
  h_last_trn_reg = h_last_trn_val = -1;
  h_trn_writes = h_tre_writes = 0;
  memset (&h_mod, 0, sizeof h_mod);
  memset (&h_priv, 0, sizeof h_priv);
  memset (&h_pdev, 0, sizeof h_pdev);
  kshim_dev_err_count = 0;
  kshim_last_work = NULL;
}

/* A platform pipe table shaped like the real ones: pipe 0 is the DCP,
** the rest ISO / BULK / INT.  `force_bulk_at_trn` keeps BULK pipes on
** numbers that have a PIPEnTRN register (1-5, 9-F), as every table in
** common.c does. */
static void h_draw_pipe_configs (hegel_testcase *tc, int force_bulk_at_trn)
{
  int i;
  h_npipes = hegel_draw_bool (tc) ? 16 : 10;
  memset (h_cfg, 0, sizeof h_cfg);
  h_cfg[0].type = USB_ENDPOINT_XFER_CONTROL;
  h_cfg[0].bufsize = 64;
  h_cfg[0].bufnum = 0;
  for (i = 1; i < h_npipes; i++) {
    int t = hegel_draw_int (tc, 0, 2);
    int type = t == 0 ? USB_ENDPOINT_XFER_ISOC : t == 1 ? USB_ENDPOINT_XFER_BULK
                                                        : USB_ENDPOINT_XFER_INT;
    if (force_bulk_at_trn && type == USB_ENDPOINT_XFER_BULK && i >= 6 && i <= 8)
      type = USB_ENDPOINT_XFER_INT;
    h_cfg[i].type = (u8)type;
    h_cfg[i].bufsize = (u16)(64 * hegel_draw_int (tc, 1, 32));
    h_cfg[i].bufnum = (u8)hegel_draw_int (tc, 0, 255);
    h_cfg[i].double_buf = hegel_draw_bool (tc);
  }
}

/* Probe the pipe and FIFO layers on the model, as usbhs_probe +
** usbhs_mod_change would. */
static void h_setup (hegel_testcase *tc, int is_host, int byte_addr, int force_bulk_at_trn)
{
  h_reset_model ();
  h_is_host = is_host;
  h_draw_pipe_configs (tc, force_bulk_at_trn);
  h_priv.pdev = &h_pdev;
  h_priv.base = h_iomem;
  h_priv.dparam.pipe_configs = h_cfg;
  h_priv.dparam.pipe_size = h_npipes;
  h_priv.dparam.cfifo_byte_addr = byte_addr ? 1 : 0;
  h_priv.dparam.pio_dma_border = 64;
  h_priv.mod_info.curt = &h_mod;
  h_mod.priv = &h_priv;
  if (usbhs_pipe_probe (&h_priv) != 0) {
    hegel_health_fail ("usbhs_pipe_probe failed on a valid table");
    return;
  }
  usbhs_fifo_probe (&h_priv);
  usbhs_pipe_init (&h_priv, h_dma_map);
  usbhs_fifo_init (&h_priv);
  kshim_dev_err_count = 0;
}

static void h_teardown (void)
{
  usbhs_fifo_remove (&h_priv);
  usbhs_pipe_remove (&h_priv);
}

/* A max packet size that is legal for the pipe type. */
static int h_draw_maxp (hegel_testcase *tc, int type)
{
  static const int ctl[] = { 8, 16, 32, 64 };
  static const int blk[] = { 8, 16, 32, 64, 512 };
  switch (type) {
  case USB_ENDPOINT_XFER_CONTROL: return ctl[hegel_draw_int (tc, 0, 3)];
  case USB_ENDPOINT_XFER_BULK:    return blk[hegel_draw_int (tc, 0, 4)];
  default:                        return hegel_draw_int (tc, 1, 1024);
  }
}

/* Allocate a pipe of the type of h_cfg[ci].  `data_out_of_controller`
** chooses the direction: 1 = the controller sends (host OUT, gadget IN). */
static struct usbhs_pipe *h_alloc_pipe (int ci, int data_out_of_controller)
{
  int type = h_cfg[ci].type;
  if (type == USB_ENDPOINT_XFER_CONTROL) return usbhs_dcp_malloc (&h_priv);
  /* usbhsp_setup_pipecfg: IS_DIR_IN <=> !(is_host ^ dir_in) */
  int dir_in = h_is_host ? !data_out_of_controller : data_out_of_controller;
  return usbhs_pipe_malloc (&h_priv, type, dir_in);
}

/* done() bookkeeping */
#define H_MAX_PKTS 4
static struct usbhs_pkt h_pkts[H_MAX_PKTS];
static int h_done_order[H_MAX_PKTS * 2];
static int h_ndone;

static void h_done (struct usbhs_priv *priv, struct usbhs_pkt *pkt)
{
  (void)priv;
  if (h_ndone < H_MAX_PKTS * 2) h_done_order[h_ndone] = (int)(pkt - h_pkts);
  h_ndone++;
}

#endif
