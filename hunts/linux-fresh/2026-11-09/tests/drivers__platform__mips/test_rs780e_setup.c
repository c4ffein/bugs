/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* rs780e-acpi.c probe on a fake port space (shim/kshim.h emulates the SB700
** PM 0xCD6/0xCD7 and PM2 0xCD0/0xCD1 index/data pairs).  The ACPI I/O base
** is drawn (the DT gives 0x800, size 0x100); every register starts with
** drawn contents.  Against a model of what the comments say each step does:
**   1. PM 0x20..0x2f hold the 16-bit bases of PM1_EVT (+0), PM1_CNT (+4),
**      GPE0 (+0x10) and the ACPI end (+0x80), low byte first;
**   2. the read-modify-write steps set/clear exactly their bits and keep
**      every other bit; no other PM or PM2 register changes;
**   3. outside the index ports, every access stays inside the requested
**      region, PM1_CNT = SCI_EN, GPE0+4 gains GPM3/GPM9 enables, the
**      status words are written back (write-1-to-clear), nothing else moves;
**   4. decode enable (PM 0x0e) is written only after all eight base bytes,
**      and SCI generation (PM 0x10) only after decode enable. */
#include "hegel_c.h"
#include "rs780e-acpi.c"

static u8 init_pm[256], init_pm2[256];

static u32 rd (const u8 *a, unsigned long p, int n)
{
  u32 v = 0;
  for (int i = 0; i < n; i++) v |= (u32)a[p + i] << (8 * i);
  return v;
}

static int last_write (int bank, u8 reg)
{
  int idx = -1;
  for (int i = 0; i < kshim_pm_nlog && i < KSHIM_LOG_MAX; i++)
    if (kshim_pm_log[i].bank == bank && kshim_pm_log[i].reg == reg)
      idx = i;
  return idx;
}
static int first_write (int bank, u8 reg)
{
  for (int i = 0; i < kshim_pm_nlog && i < KSHIM_LOG_MAX; i++)
    if (kshim_pm_log[i].bank == bank && kshim_pm_log[i].reg == reg)
      return i;
  return -1;
}

static void test_setup (hegel_testcase *tc)
{
  unsigned long len = (unsigned long)hegel_draw_int (tc, 0x80, 0x100);
  unsigned long start = (unsigned long)hegel_draw_int (tc, 0, (int)(KSHIM_NPORTS - len));
  /* The fake routes 0xCD0..0xCD7 to the PM index pairs: keep the ACPI
  ** block clear of them (it is at 0x800 on real boards). */
  hegel_assume (tc, start + len <= 0xCD0 || start >= 0xCD8);
  char buf[96];
  snprintf (buf, sizeof buf, "ACPI io base 0x%lx size 0x%lx", start, len);
  hegel_note (tc, buf);

  hegel_draw_bytes (tc, 256, 256, init_pm, 256);
  hegel_draw_bytes (tc, 256, 256, init_pm2, 256);
  memcpy (kshim_pm_regs, init_pm, 256);
  memcpy (kshim_pm2_regs, init_pm2, 256);
  static u8 init_ports[0x100];
  hegel_draw_bytes (tc, (int)len, (int)len, init_ports, (int)sizeof init_ports);
  memcpy (&kshim_ports[start], init_ports, len);
  static u8 before[KSHIM_NPORTS];
  memcpy (before, kshim_ports, sizeof before);

  struct resource res = { .start = start, .end = start + len - 1, .flags = IORESOURCE_IO };
  struct platform_device pdev = { .io_res = &res };
  int rc = rs780e_acpi_probe (&pdev);
  HEGEL_ASSERT (rc == 0, "probe returned %d", rc);
  HEGEL_ASSERT (kshim_port_oob == 0, "%d accesses past the port space", kshim_port_oob);

  /* 1 + 2: the PM bank. */
  u8 want_pm[256], want_pm2[256];
  memcpy (want_pm, init_pm, 256);
  memcpy (want_pm2, init_pm2, 256);
  unsigned long b = start;
  want_pm[0x20] = (u8)(b & 0xff);           want_pm[0x21] = (u8)((b >> 8) & 0xff);
  want_pm[0x22] = (u8)((b + 4) & 0xff);     want_pm[0x23] = (u8)(((b + 4) >> 8) & 0xff);
  want_pm[0x28] = (u8)((b + 0x10) & 0xff);  want_pm[0x29] = (u8)(((b + 0x10) >> 8) & 0xff);
  want_pm[0x2e] = (u8)((b + 0x80) & 0xff);  want_pm[0x2f] = (u8)(((b + 0x80) >> 8) & 0xff);
  want_pm[0x0e] = 1 << 3;
  want_pm[0x10] |= 1;
  want_pm[0x8d] &= (u8)~(1 << 1);
  want_pm[0x94] |= 1 << 3;
  want_pm[0x33] &= (u8)~(3 << 4);
  want_pm[0x3d] &= (u8)~(3 << 2);
  want_pm[0x37] &= (u8)~(1 << 6);
  want_pm[0x7c] |= 1 << 6;
  want_pm2[0xf6] |= (1 << 7) | (1 << 3);
  want_pm2[0xf8] |= (1 << 5) | (1 << 1);
  for (int r = 0; r < 256; r++) {
    HEGEL_ASSERT (kshim_pm_regs[r] == want_pm[r], "PM[0x%02x] = 0x%02x, expected 0x%02x (was 0x%02x)",
                  r, kshim_pm_regs[r], want_pm[r], init_pm[r]);
    HEGEL_ASSERT (kshim_pm2_regs[r] == want_pm2[r], "PM2[0x%02x] = 0x%02x, expected 0x%02x (was 0x%02x)",
                  r, kshim_pm2_regs[r], want_pm2[r], init_pm2[r]);
  }

  /* 3: the ACPI register block itself. */
  u16 evt0 = (u16)rd (before, b, 2);
  HEGEL_ASSERT (rd (kshim_ports, b, 2) == (u16)(evt0 | (1 << 8) | (1 << 15)),
                "PM1_EVT status 0x%04x, expected 0x%04x", rd (kshim_ports, b, 2),
                (u16)(evt0 | (1 << 8) | (1 << 15)));
  HEGEL_ASSERT (rd (kshim_ports, b + 4, 2) == 1, "PM1_CNT 0x%04x, expected SCI_EN",
                rd (kshim_ports, b + 4, 2));
  HEGEL_ASSERT (rd (kshim_ports, b + 0x10, 4) == rd (before, b + 0x10, 4),
                "GPE0 status changed: 0x%08x -> 0x%08x", rd (before, b + 0x10, 4),
                rd (kshim_ports, b + 0x10, 4));
  u32 gpe_en = rd (before, b + 0x14, 4) | (1u << 14) | (1u << 22);
  HEGEL_ASSERT (rd (kshim_ports, b + 0x14, 4) == gpe_en, "GPE0 enable 0x%08x, expected 0x%08x",
                rd (kshim_ports, b + 0x14, 4), gpe_en);
  for (unsigned long p = 0; p < KSHIM_NPORTS; p++) {
    int touched = (p >= b && p < b + 2) || (p >= b + 4 && p < b + 6)
               || (p >= b + 0x10 && p < b + 0x18);
    if (touched)
      continue;
    HEGEL_ASSERT (kshim_ports[p] == before[p], "port 0x%lx changed: 0x%02x -> 0x%02x%s",
                  p, before[p], kshim_ports[p],
                  (p >= start && p < start + len) ? "" : " (outside the requested region)");
  }

  /* 4: ordering. */
  int dec = first_write (1, 0x0e);
  HEGEL_ASSERT (dec >= 0, "decode enable never written");
  static const u8 bases[] = { 0x20, 0x21, 0x22, 0x23, 0x28, 0x29, 0x2e, 0x2f };
  for (int i = 0; i < 8; i++) {
    int w = last_write (1, bases[i]);
    HEGEL_ASSERT (w >= 0 && w < dec, "base register 0x%02x written at %d, decode enabled at %d",
                  bases[i], w, dec);
  }
  int sci = first_write (1, 0x10);
  HEGEL_ASSERT (sci > dec, "SCI generation (PM 0x10) at %d before decode enable at %d", sci, dec);
}

int main (void)
{
  return hegel_run_test_result_n (test_setup, 500);
}
