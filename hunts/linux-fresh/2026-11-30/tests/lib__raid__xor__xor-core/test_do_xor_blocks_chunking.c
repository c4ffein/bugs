/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/raid/xor/xor_impl.h  __DO_XOR_BLOCKS / DO_XOR_BLOCKS, the
**            macro that builds the xor_gen function xor-core.c's static call
**            dispatches to, out of four fixed-arity handlers (1 to 4 sources)
** Property:  the generated function hands every one of the src_cnt sources
**            to a handler exactly once, never anything that is not a source,
**            always with the caller's dest and the caller's bytes, and does
**            not read or write srcs[] outside its src_cnt entries
** Contract:  xor-core.c:19-33 (xor_gen() XORs "each of the @src_cnt vectors
**            in @srcs" into @dest): XOR being its own inverse, a source
**            handed over twice cancels out and one skipped is missing from
**            the parity; xor-8regs.c:96, xor-32regs.c:212 and the prefetch
**            and arch templates all instantiate the macro the same way
** Inputs:    src_cnt 1..1024 (half the cases 1..13, around the 4-source
**            chunks; md arrays and the KUnit test stay below 256); bytes any
**            non-zero multiple of 512 an unsigned int holds (the handlers
**            here record their arguments and touch no memory); srcs[] is a
**            heap block of exactly src_cnt pointers (ASan sees srcs[src_cnt])
** Would catch: a tail (src_cnt % 4 != 0) that passes srcs[src_off + 3]
**            anyway; src_off not advanced by this_cnt (sources repeated or
**            skipped); bytes truncated on the way to the handler; the wrong
**            handler arity for a chunk
** Artifact risk: none known.  The handlers are recording stand-ins, so this
**            checks the macro only; the real handlers are covered by
**            test_gen_matches_reference.c. */
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"
#include <xor_shim.h>

/* From the kernel checkout (-I$(KERNEL)/lib/raid/xor); its two includes,
** <linux/init.h> and <linux/minmax.h>, are shim headers. */
#include "xor_impl.h"

#define MAX_SRCS 1024

/* Fake buffers, 64 bytes apart: source j is slot j, dest is the slot after
** the last possible source.  Never dereferenced. */
static _Alignas (64) unsigned char arena[(MAX_SRCS + 1) * 64];

static struct {
  void          *dest;              /* what the generated function was given */
  unsigned long  bytes;
  unsigned int   src_cnt;
  unsigned int   seen[MAX_SRCS];    /* times source j reached a handler */
  unsigned long  handled;           /* sources handed over, in total */
  const char    *error;             /* first violation, if any */
} rec;

static void rec_error (const char *msg)
{
  if (!rec.error)
    rec.error = msg;
}

static void rec_call (unsigned long bytes, const unsigned long *p1)
{
  if ((const void *) p1 != rec.dest)
    rec_error ("a handler was given a destination that is not dest");
  if (bytes != rec.bytes)
    rec_error ("a handler was given a length that is not bytes");
}

static void rec_src (const unsigned long *p)
{
  uintptr_t a = (uintptr_t) p;
  uintptr_t base = (uintptr_t) arena;
  size_t    slot;

  rec.handled++;
  if (a < base || (a - base) % 64 != 0) {
    rec_error ("a handler was given a pointer that is not one of the sources");
    return;
  }
  slot = (a - base) / 64;
  if (slot >= rec.src_cnt) {
    rec_error ("a handler was given a pointer that is not one of the sources");
    return;
  }
  rec.seen[slot]++;
}

static void rec_2 (unsigned long bytes, unsigned long *p1, const unsigned long *p2)
{
  rec_call (bytes, p1);
  rec_src (p2);
}

static void rec_3 (unsigned long bytes, unsigned long *p1, const unsigned long *p2,
                   const unsigned long *p3)
{
  rec_call (bytes, p1);
  rec_src (p2);
  rec_src (p3);
}

static void rec_4 (unsigned long bytes, unsigned long *p1, const unsigned long *p2,
                   const unsigned long *p3, const unsigned long *p4)
{
  rec_call (bytes, p1);
  rec_src (p2);
  rec_src (p3);
  rec_src (p4);
}

static void rec_5 (unsigned long bytes, unsigned long *p1, const unsigned long *p2,
                   const unsigned long *p3, const unsigned long *p4, const unsigned long *p5)
{
  rec_call (bytes, p1);
  rec_src (p2);
  rec_src (p3);
  rec_src (p4);
  rec_src (p5);
}

/* Defines: static void xor_gen_rec (void *dest, void **srcs,
**                                   unsigned int src_cnt, unsigned int bytes) */
DO_XOR_BLOCKS (rec, rec_2, rec_3, rec_4, rec_5)

static void test_chunking (hegel_testcase *tc)
{
  unsigned int src_cnt, bytes, j;
  void       **srcs, **before;
  char         note[96];

  if (hegel_draw_bool (tc))
    src_cnt = (unsigned int) hegel_draw_int (tc, 1, 13);
  else
    src_cnt = (unsigned int) hegel_draw_int (tc, 1, MAX_SRCS);
  /* 512 * 8388607 == 0xfffffe00, the largest multiple of 512 in 32 bits */
  bytes = 512u * (unsigned int) hegel_draw_int (tc, 1, 8388607);

  srcs = malloc (src_cnt * sizeof (*srcs));
  if (!srcs)
    hegel_fail ("the host is out of memory (not a kernel finding)");
  before = hegel_alloc (tc, src_cnt * sizeof (*before));
  for (j = 0; j < src_cnt; j++)
    srcs[j] = before[j] = arena + 64 * (size_t) j;

  memset (&rec, 0, sizeof (rec));
  rec.dest = arena + 64 * (size_t) MAX_SRCS;
  rec.bytes = bytes;
  rec.src_cnt = src_cnt;

  snprintf (note, sizeof (note), "src_cnt=%u bytes=%u", src_cnt, bytes);
  hegel_note (tc, note);

  xor_gen_rec (rec.dest, srcs, src_cnt, bytes);

  HEGEL_ASSERT (rec.error == NULL, "%s (src_cnt=%u bytes=%u)",
                rec.error ? rec.error : "", src_cnt, bytes);
  HEGEL_ASSERT_EQ (rec.handled, (unsigned long) src_cnt, "sources handed to handlers");
  for (j = 0; j < src_cnt; j++) {
    HEGEL_ASSERT_EQ (rec.seen[j], 1u, "times source %u of %u reached a handler", j, src_cnt);
    HEGEL_ASSERT (srcs[j] == before[j], "srcs[%u] was changed (src_cnt=%u)", j, src_cnt);
  }

  free (srcs);
}

int main (void)
{
  hegel_run_test_n (test_chunking, 3000);
  return 0;
}
