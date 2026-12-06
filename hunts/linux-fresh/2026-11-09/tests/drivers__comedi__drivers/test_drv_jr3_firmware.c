/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* jr3_pci.c: jr3_download_firmware = jr3_check_firmware ("verify IDM file
** format") + jr3_write_firmware for each subdevice, on IDM images
** (hex words: { count, address, data[count] }* ffff) drawn as text.
** MMIO writes are captured by the kshim writel hook, not performed.
**
** Properties:
**  1. well-formed images round-trip: an image whose 24-bit records hold
**     an even word count and fit program memory (address + count/2 <=
**     0x4000) and whose 16-bit records (address bit 0x4000) stay below
**     0x8000 is written exactly as the format says — word pair 2j goes
**     to program_lo[address + j] / program_hi[address + j] of every
**     subdevice, in order, and nothing else is written;
**  2. robustness: for ANY image jr3_check_firmware accepts, every write
**     lands inside the program_lo[0x4000] / program_hi[0x8000] arrays of
**     a subdevice the board has (an accepted image must not make the
**     loader write the sensor registers or past the BAR). */
#include "hegel_c.h"
#include "drivers/comedi/drivers/jr3_pci.c"
#include "comedi_stubs.h"

#define MAX_WRITES 4096
struct wr { size_t off; u32 val; };
static struct wr writes[MAX_WRITES];
static unsigned int n_writes;
static bool overflow;
static char *mmio_base;

static void hook (volatile void *addr, u32 val, int width)
{
  if (n_writes >= MAX_WRITES) { overflow = true; return; }
  writes[n_writes].off = (size_t)((char *)addr - mmio_base);
  writes[n_writes].val = val;
  n_writes++;
}

struct rec { unsigned int count, addr; unsigned int *w; };

static void test_firmware (hegel_testcase *tc)
{
  if (!mmio_base)
    mmio_base = calloc (4, sizeof (struct jr3_block));
  HEGEL_ASSERT (sizeof (struct jr3_block) == 0x80000, "jr3_block layout differs in the shim");
  static struct comedi_device dev;
  memset (&dev, 0, sizeof dev);
  int b = hegel_draw_int (tc, 0, (int)ARRAY_SIZE (jr3_pci_boards) - 1);
  dev.board_ptr = &jr3_pci_boards[b];
  dev.n_subdevices = jr3_pci_boards[b].n_subdevs;
  dev.mmio = mmio_base;

  /* records */
  unsigned int nrec = (unsigned int)hegel_draw_int (tc, 0, 4);
  struct rec *recs = hegel_alloc (tc, (nrec ? nrec : 1) * sizeof *recs);
  bool canonical = true;
  for (unsigned int r = 0; r < nrec; r++) {
    hegel_start_span (tc, hegel_label ("jr3.record"));
    int kind = hegel_draw_int (tc, 0, 3);
    unsigned int addr, count;
    if (kind <= 1) {                         /* 24-bit program words */
      unsigned int pairs = (unsigned int)hegel_draw_int (tc, 0, 4);
      addr = (unsigned int)hegel_draw_int (tc, 0, 0x3fff);
      count = 2 * pairs + (hegel_draw_int (tc, 0, 7) == 0);  /* sometimes odd */
      if ((count & 1) || addr + count / 2 > 0x4000)
        canonical = false;
    } else if (kind == 2) {                  /* 16-bit data words */
      count = (unsigned int)hegel_draw_int (tc, 0, 6);
      addr = 0x4000 | (unsigned int)hegel_draw_int (tc, 0, 0x3fff);
      if (addr + count > 0x8000)
        canonical = false;
    } else {                                 /* any address */
      count = (unsigned int)hegel_draw_int (tc, 0, 6);
      addr = (unsigned int)hegel_draw_u64 (tc, 0, 0xffffffffu);
      canonical = false;
    }
    recs[r].count = count;
    recs[r].addr = addr;
    recs[r].w = hegel_alloc (tc, (count ? count : 1) * sizeof (unsigned int));
    for (unsigned int i = 0; i < count; i++)
      recs[r].w[i] = (unsigned int)hegel_draw_int (tc, 0, 0xffff);
    hegel_stop_span (tc, 0);
  }

  /* render as IDM text */
  size_t cap = 64 + 16 * (size_t)(3 + 4 * 9) * (nrec + 1);
  char *text = hegel_alloc (tc, cap);
  size_t len = 0;
  static const char *const seps[] = { " ", "\r\n", "\n", ", ", "\t" };
  int sep = hegel_draw_int (tc, 0, 4);
  bool upper = hegel_draw_bool (tc);
  for (unsigned int r = 0; r < nrec; r++) {
    len += (size_t)snprintf (text + len, cap - len, upper ? "%04X%s%04X%s" : "%x%s%x%s",
                             recs[r].count, seps[sep], recs[r].addr, seps[sep]);
    for (unsigned int i = 0; i < recs[r].count; i++)
      len += (size_t)snprintf (text + len, cap - len, upper ? "%04X%s" : "%x%s",
                               recs[r].w[i], seps[sep]);
  }
  len += (size_t)snprintf (text + len, cap - len, "ffff%s", seps[sep]);
  /* the loader gets exactly len bytes, no NUL: copy into a tight block */
  u8 *data = hegel_alloc (tc, len);
  memcpy (data, text, len);
  {
    char note[200];
    snprintf (note, sizeof note, "board %s, %u records, canonical=%d, image: %.120s",
              jr3_pci_boards[b].name, nrec, canonical, text);
    hegel_note (tc, note);
  }

  n_writes = 0;
  overflow = false;
  h10c_mmio_write_hook = hook;
  int ret = jr3_download_firmware (&dev, data, len, 0);
  h10c_mmio_write_hook = NULL;
  if (ret != 0)
    return;                                  /* rejected: nothing to check */

  /* property 2: every write inside a program array of an existing block */
  for (unsigned int i = 0; i < n_writes; i++) {
    size_t blk = writes[i].off / sizeof (struct jr3_block);
    size_t in = writes[i].off % sizeof (struct jr3_block);
    bool lo = in < offsetof (struct jr3_block, program_lo) + sizeof (((struct jr3_block *)0)->program_lo);
    bool hi = in >= offsetof (struct jr3_block, program_hi)
              && in < offsetof (struct jr3_block, program_hi)
                      + sizeof (((struct jr3_block *)0)->program_hi);
    HEGEL_ASSERT (writes[i].off < (size_t)dev.n_subdevices * sizeof (struct jr3_block)
                  && (lo || hi),
                  "accepted image wrote outside program memory: offset 0x%zx (block %zu, "
                  "+0x%zx)", writes[i].off, blk, in);
  }

  /* property 1: exact round trip for canonical images */
  if (!canonical)
    return;
  HEGEL_ASSERT (!overflow, "too many writes");
  unsigned int k = 0;
  for (int sd = 0; sd < dev.n_subdevices; sd++)
    for (unsigned int r = 0; r < nrec; r++) {
      if (recs[r].addr & 0x4000)
        continue;                            /* 16-bit data: not written */
      for (unsigned int j = 0; j < recs[r].count / 2; j++) {
        size_t base = (size_t)sd * sizeof (struct jr3_block);
        size_t lo_off = base + offsetof (struct jr3_block, program_lo)
                        + 4 * (size_t)(recs[r].addr + j);
        size_t hi_off = base + offsetof (struct jr3_block, program_hi)
                        + 4 * (size_t)(recs[r].addr + j);
        HEGEL_ASSERT (k + 1 < n_writes, "only %u writes, expected more (subdev %d rec %u)",
                      n_writes, sd, r);
        HEGEL_ASSERT (writes[k].off == lo_off && writes[k].val == (u16)recs[r].w[2 * j],
                      "write %u: offset 0x%zx val 0x%x, expected lo 0x%zx val 0x%x", k,
                      writes[k].off, writes[k].val, lo_off, recs[r].w[2 * j]);
        HEGEL_ASSERT (writes[k + 1].off == hi_off
                      && writes[k + 1].val == (u16)recs[r].w[2 * j + 1],
                      "write %u: offset 0x%zx val 0x%x, expected hi 0x%zx val 0x%x", k + 1,
                      writes[k + 1].off, writes[k + 1].val, hi_off, recs[r].w[2 * j + 1]);
        k += 2;
      }
    }
  HEGEL_ASSERT (k == n_writes, "%u writes, the image describes %u", n_writes, k);
}

int main (void)
{
  hegel_run_test_n (test_firmware, 1000);
  return 0;
}
