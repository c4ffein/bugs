/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* sgimc_init + probe_memory (arch/mips/sgi-ip22/ip22-mc.c), 64-bit non-IP28
** build (CONFIG_32BIT and CONFIG_SGI_IP28 unset), against the register
** effects its comments describe.
**
** Properties, for any initial MC register contents and IOC sysid:
**   - cpuctrl0: watchdog cleared, GIO and memory parity checking enabled,
**     R4KNOCHKPARR set, every other bit kept;
**   - cpuctrl1: low nibble (write buffer depth) = 0xd, other bits kept;
**   - cstat = gstat = 0, divider = 0x101;
**   - giopar: only the old GFX64 bit is kept; HPC64 | ONEBUS always; the
**     Indigo2 (rev < 2 / rev >= 2) and Indy additions per the code's comments;
**   - memory probe: bank b's 16-bit config is the high half of mconfig0 for
**     b = 0, low half for b = 1, the same for mconfig1 with b = 2, 3; a bank
**     with BVALID set whose base is >= SGIMC_SEG1_BADDR is memblock_add()ed,
**     in bank order, with base = (cfg & 0xff) << (rev >= 5 ? 24 : 22) and size
**     = ((cfg & 0x1f00) + 0x100) << (rev >= 5 ? 16 : 14); nothing else is.
**   - (sanity) each added size is a non-zero multiple of 256 << 14. */
#include <kshim.h>
#include "arch/mips/sgi-ip22/ip22-mc.c"

struct sgioc_regs  sim_ioc;
struct sgioc_regs *sgioc = &sim_ioc;
static struct sgimc_regs sim_mc;

static u32 draw_u32 (hegel_testcase *tc) { return (u32) hegel_draw_i64 (tc, 0, 0xffffffffLL); }

/* One bank half: draw valid bit and fields separately so each shrinks. */
static u32 draw_bank (hegel_testcase *tc)
{
  u32 base = (u32) hegel_draw_int (tc, 0, 0xff);
  u32 rmask = (u32) hegel_draw_int (tc, 0, 0x1f);
  u32 valid = hegel_draw_bool (tc) ? SGIMC_MCONFIG_BVALID : 0;
  u32 rest = hegel_draw_bool (tc) ? SGIMC_MCONFIG_SBANKS : 0;
  if (hegel_draw_bool (tc))
    rest |= 0x8000;
  return base | (rmask << 8) | valid | rest;
}

static void test_mc_init (hegel_testcase *tc)
{
  u32 c0, c1, g, sysid_mc, banks[4], want;
  int rev, fullhouse, boardrev, b, n = 0;
  char note[200];

  memset (&sim_mc, 0, sizeof sim_mc);
  kshim_nmemblock = 0;
  kshim_ioremap_target = &sim_mc;
  c0 = draw_u32 (tc);
  c1 = draw_u32 (tc);
  g = draw_u32 (tc);
  sysid_mc = draw_u32 (tc);
  for (b = 0; b < 4; b++)
    banks[b] = draw_bank (tc);
  sim_ioc.sysid = (u8) hegel_draw_int (tc, 0, 255);
  sim_mc.cpuctrl0 = c0;
  sim_mc.cpuctrl1 = c1;
  sim_mc.giopar = g;
  sim_mc.systemid = sysid_mc;
  sim_mc.mconfig0 = (banks[0] << 16) | banks[1];
  sim_mc.mconfig1 = (banks[2] << 16) | banks[3];
  sim_mc.cstat = 0xdead;
  sim_mc.gstat = 0xbeef;
  rev = (int) (sysid_mc & SGIMC_SYSID_MASKREV);
  fullhouse = sim_ioc.sysid & SGIOC_SYSID_FULLHOUSE;
  boardrev = SGIOC_SYSID_BOARDREV (sim_ioc.sysid);
  snprintf (note, sizeof note, "rev %d fullhouse %d boardrev %d banks %04x %04x %04x %04x", rev,
            fullhouse, boardrev, banks[0], banks[1], banks[2], banks[3]);
  hegel_note (tc, note);

  sgimc_init ();

  HEGEL_ASSERT (sgimc == &sim_mc, "sgimc not the ioremapped block");
  want = (c0 & ~SGIMC_CCTRL0_WDOG) | SGIMC_CCTRL0_EPERRGIO | SGIMC_CCTRL0_EPERRMEM
         | SGIMC_CCTRL0_R4KNOCHKPARR;
  HEGEL_ASSERT (sim_mc.cpuctrl0 == want, "cpuctrl0 %08x -> %08x, expected %08x", c0,
                sim_mc.cpuctrl0, want);
  want = (c1 & ~0xfu) | 0xd;
  HEGEL_ASSERT (sim_mc.cpuctrl1 == want, "cpuctrl1 %08x -> %08x, expected %08x", c1,
                sim_mc.cpuctrl1, want);
  HEGEL_ASSERT (sim_mc.cstat == 0 && sim_mc.gstat == 0, "error status not cleared");
  HEGEL_ASSERT (sim_mc.divider == 0x101, "divider %x", sim_mc.divider);

  want = (g & SGIMC_GIOPAR_GFX64) | SGIMC_GIOPAR_HPC64 | SGIMC_GIOPAR_ONEBUS;
  if (fullhouse) {
    if (boardrev < 2)
      want |= SGIMC_GIOPAR_HPC264 | SGIMC_GIOPAR_PLINEEXP0 | SGIMC_GIOPAR_MASTEREXP1
              | SGIMC_GIOPAR_RTIMEEXP0;
    else
      want |= SGIMC_GIOPAR_HPC264 | SGIMC_GIOPAR_PLINEEXP0 | SGIMC_GIOPAR_PLINEEXP1
              | SGIMC_GIOPAR_MASTEREISA;
  } else {
    want |= SGIMC_GIOPAR_EISA64 | SGIMC_GIOPAR_MASTEREISA;
  }
  HEGEL_ASSERT (sim_mc.giopar == want, "giopar %08x -> %08x, expected %08x", g, sim_mc.giopar,
                want);

  for (b = 0; b < 4; b++) {
    u32 cfg = banks[b];
    unsigned long addr, size;
    if (!(cfg & SGIMC_MCONFIG_BVALID))
      continue;
    addr = (unsigned long) (cfg & 0xff) << (rev >= 5 ? 24 : 22);
    size = (unsigned long) ((cfg & 0x1f00) + 0x100) << (rev >= 5 ? 16 : 14);
    if (addr < SGIMC_SEG1_BADDR)
      continue;
    HEGEL_ASSERT (n < kshim_nmemblock, "bank %d (cfg %04x) not added", b, cfg);
    HEGEL_ASSERT (kshim_memblock[n].base == addr && kshim_memblock[n].size == size,
                  "bank %d: added [%llx +%llx], expected [%lx +%lx]", b,
                  (unsigned long long) kshim_memblock[n].base,
                  (unsigned long long) kshim_memblock[n].size, addr, size);
    HEGEL_ASSERT (size != 0 && size % (256UL << 14) == 0, "bank %d: odd size %lx", b, size);
    n++;
  }
  HEGEL_ASSERT (kshim_nmemblock == n, "%d memblocks added, expected %d", kshim_nmemblock, n);
}

int main (void)
{
  return hegel_run_test_result_n (test_mc_init, 1000);
}
