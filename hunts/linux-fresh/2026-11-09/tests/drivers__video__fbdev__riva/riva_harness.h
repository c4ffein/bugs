/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared harness for the rivafb tests: pulls riva_hw.c and nv_driver.c
** straight from the kernel checkout (include-the-.c, so the static
** helpers are reachable), and builds a fake card around them: a 16 MB
** BAR0 in plain memory (the size rivafb ioremaps for MMIO), the NV3
** PRAMIN as its own 32 KB mapping, and pointers set the way
** rivafb_probe() + riva_common_setup() set them.
**
** Generators here only draw; everything they build is freed by
** riva_fake_close() or lives in the test case's memory. */
#ifndef RIVA_HARNESS_H
#define RIVA_HARNESS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include "hegel_c.h"

#include "riva_hw.c"
#include "nv_driver.c"

#define RIVA_BAR0_SIZE       0x01000000u   /* MMIO BAR of every NV3..NV30 board */
#define RIVA_NV3_PRAMIN_SIZE 0x00008000u   /* rivafb_probe(): ioremap(.., 0x8000) */

struct riva_fake {
  u8 *bar0;
  u8 *pramin3;                  /* NV3 only */
  struct riva_par par;
  struct pci_dev pdev;
};

/* ---- chip identity, as rivafb_probe() derives it ---- */

struct riva_family { unsigned dev_hi; U032 arch; };
static const struct riva_family riva_families[] = {
  { 0x0010, NV_ARCH_03 },
  { 0x0020, NV_ARCH_04 },
  { 0x0100, NV_ARCH_10 }, { 0x0110, NV_ARCH_10 }, { 0x0150, NV_ARCH_10 },
  { 0x0170, NV_ARCH_10 }, { 0x0180, NV_ARCH_10 }, { 0x01A0, NV_ARCH_10 },
  { 0x01F0, NV_ARCH_10 },
  { 0x0200, NV_ARCH_20 }, { 0x0250, NV_ARCH_20 }, { 0x0280, NV_ARCH_20 },
  { 0x0300, NV_ARCH_30 }, { 0x0310, NV_ARCH_30 }, { 0x0320, NV_ARCH_30 },
  { 0x0330, NV_ARCH_30 }, { 0x0340, NV_ARCH_30 },
};
#define RIVA_N_FAMILIES ((int) (sizeof riva_families / sizeof riva_families[0]))

/* Draw a supported chipset ((vendor << 16) | device) and its arch. */
static unsigned riva_draw_chipset (hegel_testcase *tc, U032 *arch)
{
  int fam = hegel_draw_int (tc, 0, RIVA_N_FAMILIES - 1);
  unsigned dev = riva_families[fam].dev_hi | (unsigned) hegel_draw_int (tc, 0, 15);
  unsigned vendor = PCI_VENDOR_ID_NVIDIA;
  if (riva_families[fam].arch == NV_ARCH_03 && hegel_draw_int (tc, 0, 1))
    vendor = PCI_VENDOR_ID_NVIDIA_SGS;
  *arch = riva_families[fam].arch;
  return (vendor << 16) | dev;
}

static const char *riva_arch_name (U032 arch)
{
  switch (arch) {
  case NV_ARCH_03: return "NV3";
  case NV_ARCH_04: return "NV4";
  case NV_ARCH_10: return "NV10";
  case NV_ARCH_20: return "NV20";
  case NV_ARCH_30: return "NV30";
  default:         return "?";
  }
}

/* ---- register file ---- */

static void riva_wr32 (struct riva_fake *f, u32 off, u32 v) { memcpy (f->bar0 + off, &v, 4); }
static u32  riva_rd32 (struct riva_fake *f, u32 off) { u32 v; memcpy (&v, f->bar0 + off, 4); return v; }
static void riva_wr8  (struct riva_fake *f, u32 off, u8 v)  { f->bar0[off] = v; }

/* Allocate the fake card; registers start at zero.  The caller then pokes
** the strap / config registers it wants and calls riva_fake_setup(). */
static void riva_fake_open (struct riva_fake *f, U032 arch, unsigned chipset)
{
  memset (f, 0, sizeof *f);
  memset (&riva_vga, 0, sizeof riva_vga);
  memset (riva_fake_pci, 0, sizeof riva_fake_pci);
  f->bar0 = calloc (1, RIVA_BAR0_SIZE);
  if (!f->bar0) {
    hegel_health_fail ("calloc of the 16 MB fake BAR0 failed");
    return;
  }
  f->pdev.bus = &riva_fake_bus;
  f->par.pdev = &f->pdev;
  f->par.ctrl_base = f->bar0;
  f->par.riva.Architecture = arch;
  f->par.Chipset = chipset;
  f->par.FlatPanel = -1;        /* module defaults: autodetect */
  f->par.forceCRTC = -1;
  if (arch == NV_ARCH_03) {
    f->pramin3 = calloc (1, RIVA_NV3_PRAMIN_SIZE);
    f->par.riva.PRAMIN = (volatile U032 *) f->pramin3;
  } else {
    f->par.riva.PCRTC0 = (volatile U032 *) (f->bar0 + 0x00600000);
    f->par.riva.PRAMIN = (volatile U032 *) (f->bar0 + 0x00710000);
  }
}

/* The tail of rivafb_probe(): riva_common_setup(), the NV3 PCRTC alias,
** then register both heads' VGA windows with the CRTC emulation. */
static void riva_fake_setup (struct riva_fake *f)
{
  riva_common_setup (&f->par);
  if (f->par.riva.Architecture == NV_ARCH_03)
    f->par.riva.PCRTC = f->par.riva.PCRTC0 = f->par.riva.PGRAPH;
  riva_vga.pcio[0] = f->par.riva.PCIO0;
  riva_vga.pcio[1] = f->par.riva.PCIO0 + 0x2000;
}

static void riva_fake_close (struct riva_fake *f)
{
  free (f->bar0);
  free (f->pramin3);
  f->bar0 = f->pramin3 = NULL;
}

/* Draw the strap / configuration registers RivaGetConfig() and
** riva_get_memlen() read, with any value (they are hardware straps, so
** every bit pattern is a board someone could own). */
static void riva_draw_straps (hegel_testcase *tc, struct riva_fake *f)
{
  riva_wr32 (f, 0x00000000, (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu));  /* PMC boot 0 */
  riva_wr32 (f, 0x00100000, (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu));  /* PFB boot 0 */
  riva_wr32 (f, 0x00100200, (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu));  /* PFB cfg 0 */
  riva_wr32 (f, 0x00100204, (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu));  /* PFB cfg 1 */
  riva_wr32 (f, 0x0010020C, (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu));  /* PFB csr */
  riva_wr32 (f, 0x00101000, (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu));  /* PEXTDEV boot 0 */
  riva_wr8  (f, 0x000C03CC, (u8) hegel_draw_int (tc, 0, 255));          /* VGA misc out */
  /* the nForce host bridge functions read by nv10GetConfig / nForce paths */
  riva_fake_pci[1].cfg[0x7C / 4] = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  riva_fake_pci[1].cfg[0x84 / 4] = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  riva_fake_pci[3].cfg[0x6C / 4] = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
}

/* A plausible PLL register: M, N in 1..255, P in 0..4, giving a clock in
** [lo_khz, hi_khz] for the given crystal.  Returns the register value. */
static u32 riva_draw_pll (hegel_testcase *tc, unsigned crystal, unsigned lo_khz,
                          unsigned hi_khz)
{
  unsigned p = (unsigned) hegel_draw_int (tc, 0, 4);
  unsigned m = (unsigned) hegel_draw_int (tc, 1, 32);
  /* N range giving (N * crystal / M) >> P inside [lo, hi], roughly; the
  ** assume below makes it exact */
  uint64_t nlo = (((uint64_t) lo_khz << p) * m + crystal - 1) / crystal;
  uint64_t nhi = (((uint64_t) hi_khz << p) * m) / crystal + 1;
  unsigned n, clk;
  if (nlo < 1) nlo = 1;
  if (nhi > 255) nhi = 255;
  hegel_assume (tc, nlo <= nhi);
  n = (unsigned) hegel_draw_int (tc, (int) nlo, (int) nhi);
  clk = (n * crystal / m) >> p;
  hegel_assume (tc, clk >= lo_khz && clk <= hi_khz);
  return (p << 16) | (n << 8) | m;
}

#endif
