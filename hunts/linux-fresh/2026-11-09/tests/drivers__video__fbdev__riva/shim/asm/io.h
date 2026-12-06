/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for <asm/io.h>.  MMIO is plain memory (the tests
** malloc a 16 MB "BAR0", so ASan flags any register access that leaves
** it), except the VGA CRTC index/data pair at 0x3D4/0x3D5 of each head's
** PCIO window, which is emulated as an indexed register file so that a
** value written to CRxx reads back from CRxx, as on the hardware.  The
** attribute controller port 0x3C0 keeps a log of the bytes written. */
#ifndef RIVA_SHIM_ASM_IO_H
#define RIVA_SHIM_ASM_IO_H
#include <linux/kernel.h>

#define __iomem
#define mb()  __sync_synchronize ()
#define wmb() __sync_synchronize ()
#define rmb() __sync_synchronize ()

struct riva_vga_emul {
  const volatile u8 *pcio[2];     /* PCIO window of head 0 / head 1, NULL: none */
  u8 crtc_index[2];
  u8 crtc[2][256];
  u8 attr_log[16];                /* bytes written to 0x3C0, in order (head 0) */
  int attr_n;
};
static struct riva_vga_emul riva_vga;

static inline int riva_vga_port (const volatile void *addr, unsigned *port)
{
  int h;
  for (h = 0; h < 2; h++) {
    const volatile u8 *b = riva_vga.pcio[h];
    if (b && (const volatile u8 *) addr >= b && (const volatile u8 *) addr < b + 0x1000) {
      *port = (unsigned) ((const volatile u8 *) addr - b);
      return h;
    }
  }
  return -1;
}

static inline u8 readb (const volatile void *addr)
{
  unsigned port;
  int h = riva_vga_port (addr, &port);
  if (h >= 0 && port == 0x3D5)
    return riva_vga.crtc[h][riva_vga.crtc_index[h]];
  return *(const volatile u8 *) addr;
}

static inline void writeb (u8 v, volatile void *addr)
{
  unsigned port;
  int h = riva_vga_port (addr, &port);
  if (h >= 0 && port == 0x3D4)
    riva_vga.crtc_index[h] = v;
  else if (h >= 0 && port == 0x3D5)
    riva_vga.crtc[h][riva_vga.crtc_index[h]] = v;
  else if (h == 0 && port == 0x3C0 && riva_vga.attr_n < 16)
    riva_vga.attr_log[riva_vga.attr_n++] = v;
  *(volatile u8 *) addr = v;
}

static inline u8  __raw_readb (const volatile void *a) { return *(const volatile u8 *) a; }
static inline u16 __raw_readw (const volatile void *a) { return *(const volatile u16 *) a; }
static inline u32 __raw_readl (const volatile void *a) { return *(const volatile u32 *) a; }
static inline void __raw_writeb (u8 v, volatile void *a)  { *(volatile u8 *) a = v; }
static inline void __raw_writew (u16 v, volatile void *a) { *(volatile u16 *) a = v; }
static inline void __raw_writel (u32 v, volatile void *a) { *(volatile u32 *) a = v; }
#endif
