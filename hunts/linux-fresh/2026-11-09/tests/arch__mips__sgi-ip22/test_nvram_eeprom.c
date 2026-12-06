/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* ip22_eeprom_read / ip22_nvram_read (arch/mips/sgi-ip22/ip22-nvram.c).
**
** The control register the code bit-bangs is simulated as a 93CS56
** Microwire EEPROM (128 x 16, the part named in the code's comment):
**   - CS (EEPROM_CSEL) low resets the chip; with CS high, each rising edge of
**     EEPROM_ECLK samples DI (EEPROM_DATO); leading zeros before the start bit
**     are ignored;
**   - after the start bit, 2 opcode bits and 8 address bits (A7 is don't-care
**     for 128 words) are shifted in; READ (opcode 10) drives a dummy 0, then
**     D15..D0, one per following rising edge, on DO (seen as EEPROM_DATI);
**   - the protect-register pin (EEPROM_EPROT, PRE) high at the start bit would
**     select the protect register instead of the array.
** Properties:
**   P1 ip22_eeprom_read(ctrl, reg) == word[reg & 0x7f] for reg in [0, 255];
**   P2 a read only ever issues the READ opcode (never write/erase/enable),
**      with PRE low;
**   P3 control-register bits other than the five EEPROM lines are preserved,
**      and CS is low afterwards;
**   P4 ip22_nvram_read on Indy (not fullhouse) returns the big-endian pair of
**      battery-backed RAM bytes 2*reg and 2*reg + 1 (low byte of each slot);
**      on Indigo2 it reads the EEPROM behind hpc3c0->eeprom. */
#include <kshim.h>
#include "arch/mips/sgi-ip22/ip22-nvram.c"

struct sgioc_regs  sim_ioc;
struct hpc3_regs   sim_hpc3_0;
struct sgioc_regs *sgioc  = &sim_ioc;
struct hpc3_regs  *hpc3c0 = &sim_hpc3_0;

/* ---- the simulated EEPROM ---- */
enum { EE_IDLE, EE_CMD, EE_READ, EE_OTHER };
static struct {
  volatile void *reg;                  /* the control register it sits behind */
  u32 latch;                           /* last value written by the CPU */
  u16 mem[128];
  u16 protect;
  int state, nbits, bitpos, dout, pre_at_start;
  unsigned shift;
  u16 word;
  int bad_opcodes, reads_started, pre_reads;
} ee;

static void ee_edge (int di, int pre)
{
  switch (ee.state) {
  case EE_IDLE:
    if (di) {                          /* start bit */
      ee.state = EE_CMD;
      ee.nbits = 0;
      ee.shift = 0;
      ee.pre_at_start = pre;
    }
    break;
  case EE_CMD:
    ee.shift = (ee.shift << 1) | (unsigned) di;
    if (++ee.nbits == 10) {
      unsigned op = ee.shift >> 8, addr = ee.shift & 0xff;
      if (op == 2) {
        ee.state = EE_READ;
        ee.reads_started++;
        if (ee.pre_at_start)
          ee.pre_reads++;
        ee.word = ee.pre_at_start ? ee.protect : ee.mem[addr & 0x7f];
        ee.bitpos = 16;
        ee.dout = 0;                   /* dummy bit */
      } else {
        ee.state = EE_OTHER;
        ee.bad_opcodes++;
      }
    }
    break;
  case EE_READ:
    if (ee.bitpos > 0) {
      ee.bitpos--;
      ee.dout = (ee.word >> ee.bitpos) & 1;
    } else {
      ee.dout = 0;
    }
    break;
  default:
    break;
  }
}

static u32 ee_readl (const volatile void *addr)
{
  if (addr != ee.reg)
    return *(const volatile u32 *) addr;
  return (ee.latch & ~(u32) EEPROM_DATI) | (ee.dout ? EEPROM_DATI : 0);
}

static void ee_writel (u32 v, volatile void *addr)
{
  u32 old;
  if (addr != ee.reg) {
    *(volatile u32 *) addr = v;
    return;
  }
  old = ee.latch;
  ee.latch = v;
  if (!(v & EEPROM_CSEL)) {            /* CS low: reset */
    ee.state = EE_IDLE;
    ee.dout = 0;
    return;
  }
  if (!(old & EEPROM_ECLK) && (v & EEPROM_ECLK))
    ee_edge ((v & EEPROM_DATO) != 0, (v & EEPROM_EPROT) != 0);
}

static void ee_setup (hegel_testcase *tc, volatile void *reg)
{
  int i, fill;
  memset (&ee, 0, sizeof ee);
  ee.reg = reg;
  fill = hegel_draw_int (tc, 0, 2);    /* 0: random, 1: all zero, 2: all ones */
  for (i = 0; i < 128; i++)
    ee.mem[i] = fill == 1 ? 0 : fill == 2 ? 0xffff : (u16) hegel_draw_int (tc, 0, 0xffff);
  ee.protect = (u16) hegel_draw_int (tc, 0, 0xffff);
  kshim_readl_hook = ee_readl;
  kshim_writel_hook = ee_writel;
}

static void test_eeprom_read (hegel_testcase *tc)
{
  unsigned int ctrl;
  u32 other;
  int reg, nreads, k;
  char note[96];

  ee_setup (tc, &ctrl);
  /* Bits above the five EEPROM lines belong to other functions. */
  other = (u32) hegel_draw_i64 (tc, 0, 0xffffffffLL) & ~0x1fu;
  ctrl = other | ((u32) hegel_draw_int (tc, 0, 0x1f) & ~(u32) EEPROM_CSEL);
  ee.latch = ctrl;
  nreads = hegel_draw_int (tc, 1, 3);
  for (k = 0; k < nreads; k++) {
    unsigned short got;
    reg = hegel_draw_int (tc, 0, 255);
    snprintf (note, sizeof note, "read %d: reg %d (word %04x)", k, reg, ee.mem[reg & 0x7f]);
    hegel_note (tc, note);
    got = ip22_eeprom_read (&ctrl, reg);
    HEGEL_ASSERT (got == ee.mem[reg & 0x7f], "reg %d: read %04x, stored %04x", reg, got,
                  ee.mem[reg & 0x7f]);
    HEGEL_ASSERT (ee.bad_opcodes == 0, "reg %d: a non-READ opcode was issued", reg);
    HEGEL_ASSERT (ee.pre_reads == 0, "reg %d: read the protect register (PRE high)", reg);
    HEGEL_ASSERT (ee.reads_started == k + 1, "reg %d: %d READ commands seen, expected %d", reg,
                  ee.reads_started, k + 1);
    HEGEL_ASSERT ((ee.latch & ~0x1fu) == other, "other control bits %08x -> %08x", other,
                  ee.latch & ~0x1fu);
    HEGEL_ASSERT (!(ee.latch & EEPROM_CSEL), "chip select left high");
  }
}

static void test_nvram_read (hegel_testcase *tc)
{
  int fullhouse, reg;
  unsigned short got, want;
  char note[96];

  memset (&sim_hpc3_0, 0, sizeof sim_hpc3_0);
  fullhouse = hegel_draw_bool (tc);
  sim_ioc.sysid = (u8) ((hegel_draw_int (tc, 0, 127) << 1) | fullhouse);
  if (fullhouse) {
    ee_setup (tc, &sim_hpc3_0.eeprom);
    ee.latch = sim_hpc3_0.eeprom;
    reg = hegel_draw_int (tc, 0, 127);
    want = ee.mem[reg];
  } else {
    int n = (int) ARRAY_SIZE (sim_hpc3_0.bbram), i;
    kshim_readl_hook = NULL;
    kshim_writel_hook = NULL;
    reg = hegel_draw_int (tc, 0, n / 2 - 1);
    /* Upper bits of each 32-bit bbram slot are junk the code must mask. */
    for (i = 2 * reg; i <= 2 * reg + 1; i++)
      sim_hpc3_0.bbram[i] = (u32) hegel_draw_i64 (tc, 0, 0xffffffffLL);
    want = (unsigned short) (((sim_hpc3_0.bbram[2 * reg] & 0xff) << 8)
                             | (sim_hpc3_0.bbram[2 * reg + 1] & 0xff));
  }
  snprintf (note, sizeof note, "fullhouse %d reg %d want %04x", fullhouse, reg, want);
  hegel_note (tc, note);
  got = ip22_nvram_read (reg);
  HEGEL_ASSERT (got == want, "ip22_nvram_read(%d) = %04x, expected %04x", reg, got, want);
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_eeprom_read, 300);
  rc |= hegel_run_test_result_n (test_nvram_read, 300);
  return rc;
}
