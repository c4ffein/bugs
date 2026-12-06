/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for saa7164-bus.c, compiled straight from the kernel checkout.
**
** The device is simulated as plain memory: lmmio holds the four ring
** position registers (BARLocation 0, so byte offsets 16/20/24/28, words
** 4..7), and each ring is its own exact-size malloc of
** SAA_DEVICE_BUFFERBLOCKSIZE bytes, so ASan flags any access outside it.
**
** Ring positions follow the driver's convention: a position is in
** [0, RING], and RING is the same place as 0.  The "firmware" helpers here
** write a response into the get ring the way the driver itself reads it. */
#ifndef BUS_HARNESS_H
#define BUS_HARNESS_H

#include "saa_shim.h"
#include "saa7164-bus.c"

unsigned int saa_debug = 0xffffffffu;   /* exercise every dprintk's arguments */

const char * __asan_default_options (void) { return "detect_leaks=0"; }

static void (*mdelay_hook_fn) (void);
void saa_shim_mdelay_hook (void) { if (mdelay_hook_fn) mdelay_hook_fn (); }

#define RING      SAA_DEVICE_BUFFERBLOCKSIZE
#define HDR       ((u32) sizeof (struct tmComResInfo))   /* 11, packed */
#define MAXREQ    SAA_DEVICE_MAXREQUESTSIZE

#define REG_SWP 4
#define REG_SRP 5
#define REG_GWP 6
#define REG_GRP 7

static struct saa7164_dev * bh_dev;
static u32 * bh_regs;
static u8 * bh_setring;
static u8 * bh_getring;

/* loopback: the get side reads the set ring and the set side's positions,
** so whatever bus_set queues, bus_get must dequeue. */
static struct saa7164_dev * bh_make (int loopback)
{
  struct saa7164_dev * dev = calloc (1, sizeof (*dev));
  bh_regs = calloc (8, sizeof (u32));
  dev->lmmio = bh_regs;
  dev->bmmio = calloc (1, 16);
  snprintf (dev->name, sizeof dev->name, "saa7164[0]");
  dev->intfdesc.BARLocation = 0;
  dev->busdesc.CommandRing = 0;
  dev->busdesc.ResponseRing = 0;
  saa7164_bus_setup (dev);
  bh_setring = calloc (1, RING);
  bh_getring = calloc (1, RING);
  dev->bus.m_pdwSetRing = bh_setring;
  dev->bus.m_pdwGetRing = bh_getring;
  if (loopback) {
    dev->bus.m_pdwGetRing = bh_setring;
    dev->bus.m_dwGetWritePos = dev->bus.m_dwSetWritePos;
    dev->bus.m_dwGetReadPos = dev->bus.m_dwSetReadPos;
  }
  bh_dev = dev;
  return dev;
}

static void bh_free (void)
{
  free (bh_setring);
  free (bh_getring);
  free (bh_dev->bmmio);
  free (bh_regs);
  free (bh_dev);
}

static u32 bh_reg (int idx) { return bh_regs[idx]; }
static void bh_set_reg (int idx, u32 v) { bh_regs[idx] = v; }

/* bytes in flight between read position r and write position w */
static u32 bh_used (u32 r, u32 w)
{
  r %= RING;
  w %= RING;
  return (w + RING - r) % RING;
}

/* firmware side: write n bytes into ring at logical position pos (wrapping) */
static void bh_ring_put (u8 * ring, u32 pos, const void * src, u32 n)
{
  const u8 * s = src;
  for (u32 i = 0; i < n; i++)
    ring[(pos + i) % RING] = s[i];
}

static void bh_ring_take (const u8 * ring, u32 pos, void * dst, u32 n)
{
  u8 * d = dst;
  for (u32 i = 0; i < n; i++)
    d[i] = ring[(pos + i) % RING];
}

/* the driver's own position arithmetic: advance, wrap only past RING */
static u32 bh_advance (u32 pos, u32 n)
{
  u32 p = pos + n;
  if (p > RING)
    p -= RING;
  return p;
}

/* firmware places one response (header + payload) on the get ring at the
** current get write position and publishes the new write position. */
static void bh_fw_respond (const struct tmComResInfo * m, const u8 * payload, u32 n)
{
  u32 wp = bh_reg (REG_GWP);
  bh_ring_put (bh_getring, wp, m, HDR);
  bh_ring_put (bh_getring, wp + HDR, payload, n);
  bh_set_reg (REG_GWP, bh_advance (wp, HDR + n));
}

static void bh_draw_msg (hegel_testcase * tc, struct tmComResInfo * m, u16 size)
{
  memset (m, 0, sizeof (*m));
  m->id = (u8) hegel_draw_int (tc, 0, 255);
  m->flags = (u8) hegel_draw_int (tc, 0, 255);
  m->size = size;
  m->command = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  m->controlselector = (u16) hegel_draw_int (tc, 0, 0xffff);
  m->seqno = (u8) hegel_draw_int (tc, 0, 255);
}

static int bh_msg_eq (const struct tmComResInfo * a, const struct tmComResInfo * b)
{
  return a->id == b->id && a->flags == b->flags && a->size == b->size &&
         a->command == b->command && a->controlselector == b->controlselector &&
         a->seqno == b->seqno;
}

#endif /* BUS_HARNESS_H */
