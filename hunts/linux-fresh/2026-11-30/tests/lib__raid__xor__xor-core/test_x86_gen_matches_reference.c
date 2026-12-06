/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/raid/xor/xor-core.c in its x86-64 configuration
**            (CONFIG_XOR_BLOCKS_ARCH=y): xor_gen(), xor_init(),
**            calibrate_xor_blocks() with the real x86/xor_arch.h, and
**            through them x86/xor-sse.c (sse, prefetch64-sse), x86/xor-avx.c
**            and x86/xor-avx512.c
** Property:  for every template the x86 hook can make the core dispatch to
**            (SSE-only CPU: sse or prefetch64-sse, whichever calibration
**            measures faster; AVX: avx forced; AVX-512: avx512 forced, or
**            avx when the CPU prefers YMM), xor_gen (dest, srcs, n, bytes)
**            leaves dest[i] == old dest[i] ^ srcs[0][i] ^ ... ^ srcs[n-1][i]
**            for every i < bytes, changes no source and no pointer of
**            srcs[], touches no memory outside the buffers, and does its
**            SIMD work inside a kernel_fpu_begin/end section that it closes
** Contract:  xor-core.c:19-33 kernel-doc; lib/raid/xor/x86/xor_arch.h (which
**            template each CPU gets); lib/raid/xor/tests/xor_kunit.c holds
**            xor_gen() to the same byte-wise reference with a guard page
**            after each buffer, but a KUnit run only ever sees the one
**            template of the machine it runs on: on any CPU with AVX the two
**            SSE templates are never executed, and avx512 only where it is
**            forced
** Inputs:    src_cnt 1..33, bytes a non-zero multiple of 512 up to 32 KiB
**            (64 KiB with at most 6 sources); every buffer 64-byte aligned
**            (in fact 512), in its own mapping between two PROT_NONE pages,
**            flush against the page after it or the page before it (drawn):
**            the SIMD code is inline asm, which ASan does not instrument,
**            so an over- or under-run has to fault; srcs[] is a heap block
**            of exactly src_cnt pointers; dest never among the sources
** Would catch: an SSE/AVX/AVX-512 loop that reads or writes one line past
**            the end, drops a source in the 3/4/5-buffer variants, or uses
**            the wrong offset in one of its unrolled blocks; a pf64 variant
**            that differs from the plain one; a calibration that selects a
**            template the hook did not register
** Artifact risk: (1) The kernel's inline asm uses xmm/ymm/zmm registers
**            without clobber lists (fine inside kernel_fpu_begin/end in a
**            kernel built without SIMD).  Here it relies on the compiler not
**            keeping its own values in those registers inside the handlers:
**            true at -O1 for this integer-only code, and across the call
**            they are caller-saved.  A wrong result that disappears at -O0
**            would be this, not a kernel bug.  (2) The CPU the kernel "sees"
**            is the shim's table; states whose template needs AVX or
**            AVX-512F are skipped when the host lacks it.  (3) x86-64 only:
**            elsewhere the test compiles to a skip. */
#if defined (__x86_64__)

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

/* shim-x86: the system header first, then the kernel stand-ins. */
#include <linux/types.h>
#include "hegel_c.h"
#include <xor_shim.h>
#include <xor_x86_shim.h>

#define CONFIG_XOR_BLOCKS_ARCH 1
#define CONFIG_X86_64          1
#define XOR_TEST_X86_ARCH      1      /* shim/xor_arch.h forwards to x86/xor_arch.h */

/* The code under test, from the kernel checkout (-I$(KERNEL)/lib/raid/xor). */
#include "xor-core.c"

/* x86/xor_arch.h names the generic and the MMX templates in branches that
** x86-64 never takes.  The generic ones are compiled in; the MMX ones
** (X86_32 only) get stand-ins that fail if they are ever called. */
#include "xor-8regs.c"
#include "xor-32regs.c"
#include "xor-8regs-prefetch.c"
#include "xor-32regs-prefetch.c"

/* Each x86 source includes x86/xor_arch.h, which has no include guard (in
** the kernel each is its own object and gets its own unused inline copy of
** arch_xor_init ()).  In this single translation unit the copies get
** distinct names; the one xor_init () calls is the one xor-core.c included. */
#define arch_xor_init xor_test_arch_xor_init_copy_avx
#include "x86/xor-avx.c"
#undef arch_xor_init
#define arch_xor_init xor_test_arch_xor_init_copy_sse
#include "x86/xor-sse.c"
#undef arch_xor_init
#define arch_xor_init xor_test_arch_xor_init_copy_avx512
#include "x86/xor-avx512.c"
#undef arch_xor_init

static void xor_test_mmx_never (void *dest, void **srcs, unsigned int src_cnt,
                                unsigned int bytes)
{
  xor_shim_die ("an MMX template was called: x86-64 never registers one");
}

struct xor_block_template xor_block_pII_mmx = {
  .name = "pII_mmx (stand-in)", .xor_gen = xor_test_mmx_never,
};
struct xor_block_template xor_block_p5_mmx = {
  .name = "p5_mmx (stand-in)", .xor_gen = xor_test_mmx_never,
};

/* ---- the CPUs the kernel is told it runs on ---- */

#define N_X86_TMPL 4

static struct xor_block_template *const x86_tmpl[N_X86_TMPL] = {
  &xor_block_sse, &xor_block_sse_pf64, &xor_block_avx, &xor_block_avx512,
};

struct cpu_state {
  const char *what;
  int         avx, avx512f, prefer_ymm;
  int         fastest;      /* which measurement is the fastest, if any is made */
};

static const struct cpu_state cpu_states[] = {
  { "SSE only, first measured template fastest", 0, 0, 0, 0 },
  { "SSE only, second measured template fastest", 0, 0, 0, 1 },
  { "AVX", 1, 0, 0, 0 },
  { "AVX-512F", 1, 1, 0, 0 },
  { "AVX-512F, prefers YMM", 1, 1, 1, 0 },
};

#define N_STATES         ((int) (sizeof (cpu_states) / sizeof (cpu_states[0])))
#define CASES_PER_STATE  500

static int state_ready;
static int current_state;

/* The x86 template xor_gen () currently dispatches to; NULL if none. */
static struct xor_block_template *x86_selected (void)
{
  int i;

  for (i = 0; i < N_X86_TMPL; i++)
    if (xor_shim_sc_xor_gen_impl == x86_tmpl[i]->xor_gen)
      return x86_tmpl[i];
  return NULL;
}

/* Boot the core on CPU k: xor_init (), then the calibration initcall (which
** returns at once when the hook forced a template). */
static void setup_state (int k)
{
  const struct cpu_state *s = &cpu_states[k];
  int i;

  template_list = NULL;
  forced_template = NULL;
  static_call_update (xor_gen_impl, NULL);
  xor_shim_clock_reset ();
  xor_shim_alloc_reset ();
  xor_shim_preempt_depth = 0;
  xor_test_fpu_depth = 0;
  for (i = 0; i < N_X86_TMPL; i++) {
    x86_tmpl[i]->next = NULL;
    x86_tmpl[i]->speed = 0;
  }

  xor_test_cpu_has[X86_FEATURE_MMX] = 1;
  xor_test_cpu_has[X86_FEATURE_XMM] = 1;
  xor_test_cpu_has[X86_FEATURE_AVX] = s->avx;
  xor_test_cpu_has[X86_FEATURE_AVX512F] = s->avx512f;
  xor_test_cpu_has[X86_FEATURE_PREFER_YMM] = s->prefer_ymm;

  if (xor_init () != 0)
    xor_shim_die ("xor_init() did not return 0");
  xor_shim_n_script = 2;
  xor_shim_script[0] = s->fastest == 0 ? 1000000 : 4000000;     /* 1 ms against 4 ms */
  xor_shim_script[1] = s->fastest == 1 ? 1000000 : 4000000;
  if (calibrate_xor_blocks () != 0)
    xor_shim_die ("calibrate_xor_blocks() did not return 0");
  if (!x86_selected ())
    xor_shim_die ("after init, xor_gen() dispatches to none of the x86 templates");
  if (xor_shim_live_allocs != 0 || xor_shim_preempt_depth != 0 || xor_test_fpu_depth != 0)
    xor_shim_die ("init left an allocation, a preempt_disable or an FPU section open");
  current_state = k;
  state_ready = 1;
}

/* ---- buffers between guard pages ---- */

struct guarded {
  unsigned char *map;       /* guard page, data pages, guard page */
  size_t         map_len;
  size_t         data_len;  /* the data pages */
  unsigned char *buf;       /* the buffer handed to xor_gen () */
};

static void guarded_alloc (struct guarded *g, size_t bytes, int at_end)
{
  size_t page = (size_t) sysconf (_SC_PAGESIZE);

  g->data_len = (bytes + page - 1) / page * page;
  g->map_len = g->data_len + 2 * page;
  g->map = mmap (NULL, g->map_len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (g->map == MAP_FAILED)
    xor_shim_die ("mmap failed on the host (not a kernel finding)");
  if (mprotect (g->map, page, PROT_NONE) != 0
      || mprotect (g->map + page + g->data_len, page, PROT_NONE) != 0)
    xor_shim_die ("mprotect failed on the host (not a kernel finding)");
  g->buf = g->map + page + (at_end ? g->data_len - bytes : 0);
}

static void guarded_free (struct guarded *g)
{
  munmap (g->map, g->map_len);
}

/* Pseudo-random content for buffer `idx` of a case: 8 bytes at a time (n is
** a multiple of 512). */
static void fill (unsigned char *p, size_t n, u64 seed, unsigned int idx)
{
  u64    s = seed + 0x9e3779b97f4a7c15ULL * (u64) (idx + 1);
  size_t i;

  for (i = 0; i < n; i += 8) {
    u64 z = xor_shim_splitmix (&s);

    memcpy (p + i, &z, 8);
  }
}

/* Where buffer `idx` sits in its mapping: flush against the guard page after
** it (1) or the one before it (0). */
static int at_end (int placement, u64 seed, unsigned int idx)
{
  if (placement == 0)
    return 1;
  if (placement == 1)
    return 0;
  return (int) ((seed >> (idx % 64)) & 1);
}

static void test_xor_gen_x86 (hegel_testcase *tc)
{
  static const unsigned int edge_bytes[] = { 512, 4096, 16384, 32768, 65536 };
  unsigned int    bytes, src_cnt, j;
  int             placement;
  u64             seed;
  struct guarded  gd, *gs;
  unsigned char  *dest, *ref, *scratch, *canary;
  void          **srcs, **srcs_before;
  size_t          off, page = (size_t) sysconf (_SC_PAGESIZE);
  unsigned long   fpu_sections_before;
  char            note[200];
  const char     *name;

  xor_shim_in_case = 1;
  if (!state_ready)
    setup_state (current_state);
  name = x86_selected ()->name;

  if (hegel_draw_bool (tc))
    bytes = edge_bytes[hegel_draw_int (tc, 0, 4)];
  else
    bytes = 512u * (unsigned int) hegel_draw_int (tc, 1, 64);
  src_cnt = (unsigned int) hegel_draw_int (tc, 1, bytes > 32768 ? 6 : 33);
  placement = hegel_draw_int (tc, 0, 2);
  seed = hegel_draw_u64 (tc, 0, UINT64_MAX);

  srcs = malloc (src_cnt * sizeof (*srcs));
  if (!srcs)
    xor_shim_die ("the host is out of memory (not a kernel finding)");
  gs = hegel_alloc (tc, src_cnt * sizeof (*gs));
  srcs_before = hegel_alloc (tc, src_cnt * sizeof (*srcs_before));
  ref = hegel_alloc (tc, bytes);
  scratch = hegel_alloc (tc, bytes);

  /* dest: the data pages around the buffer carry a canary, so a write that
  ** misses the buffer without reaching a guard page is seen too. */
  guarded_alloc (&gd, bytes, at_end (placement, seed, 0));
  dest = gd.buf;
  canary = gd.map + page;
  memset (canary, 0xa5, gd.data_len);
  fill (dest, bytes, seed, 0);

  for (j = 0; j < src_cnt; j++) {
    guarded_alloc (&gs[j], bytes, at_end (placement, seed, j + 1));
    srcs[j] = gs[j].buf;
    fill (srcs[j], bytes, seed, j + 1);
    srcs_before[j] = srcs[j];
  }

  /* The reference: one byte at a time, one source at a time. */
  for (off = 0; off < bytes; off++) {
    unsigned char r = dest[off];

    for (j = 0; j < src_cnt; j++)
      r ^= ((const unsigned char *) srcs[j])[off];
    ref[off] = r;
  }

  snprintf (note, sizeof (note),
            "CPU state %d, xor_gen() -> %s: src_cnt=%u bytes=%u placement=%d seed=%#llx",
            current_state, name, src_cnt, bytes, placement, seed);
  hegel_note (tc, note);

  fpu_sections_before = xor_test_fpu_sections;
  xor_gen (dest, srcs, src_cnt, bytes);

  HEGEL_ASSERT_EQ (xor_test_fpu_depth, 0, "kernel_fpu_begin/end not balanced (%s)", name);
  /* Every x86 template is SIMD: it may only run between kernel_fpu_begin ()
  ** and kernel_fpu_end ().  A template that dropped both would leave the
  ** depth at 0 and still XOR correctly here. */
  HEGEL_ASSERT_GT (xor_test_fpu_sections, fpu_sections_before,
                   "template %s ran without opening a kernel_fpu_begin/end section", name);
  HEGEL_ASSERT_BYTES_EQ (dest, ref, bytes, "template %s, src_cnt=%u bytes=%u",
                         name, src_cnt, bytes);
  for (off = 0; off < gd.data_len; off++) {
    if (canary + off >= dest && canary + off < dest + bytes)
      continue;
    HEGEL_ASSERT (canary[off] == 0xa5,
                  "template %s wrote %zd byte(s) away from the start of dest (bytes=%u)",
                  name, (ssize_t) (canary + off - dest), bytes);
  }
  for (j = 0; j < src_cnt; j++) {
    HEGEL_ASSERT (srcs[j] == srcs_before[j],
                  "template %s changed srcs[%u] (src_cnt=%u)", name, j, src_cnt);
    fill (scratch, bytes, seed, j + 1);
    HEGEL_ASSERT_BYTES_EQ (srcs[j], scratch, bytes,
                           "template %s wrote to source %u of %u (bytes=%u)",
                           name, j, src_cnt, bytes);
  }

  for (j = 0; j < src_cnt; j++)
    guarded_free (&gs[j]);
  guarded_free (&gd);
  free (srcs);
}

int main (void)
{
  struct xor_block_template *chosen[sizeof (cpu_states) / sizeof (cpu_states[0])];
  struct xor_block_template *tested[sizeof (cpu_states) / sizeof (cpu_states[0])];
  int n_tested = 0;
  int host_avx, host_avx512f;
  int rc = 0;
  int k, j;

  __builtin_cpu_init ();
  host_avx = __builtin_cpu_supports ("avx") != 0;
  host_avx512f = __builtin_cpu_supports ("avx512f") != 0;

  for (k = 0; k < N_STATES; k++) {
    int seen = 0;

    /* Done here, in the runner: every forked case inherits the state.  (A
    ** re-executed case reruns main up to its run and gets the same state.) */
    setup_state (k);
    chosen[k] = x86_selected ();
    for (j = 0; j < n_tested; j++)
      if (tested[j] == chosen[k])
        seen = 1;

    printf ("CPU state %d (%s): xor_gen() dispatches to %s", k, cpu_states[k].what,
            chosen[k]->name);
    if (seen) {
      printf (": template already tested\n");
      fflush (stdout);
      continue;
    }
    if (chosen[k] == &xor_block_avx && !host_avx) {
      printf (": SKIPPED, the host CPU has no AVX\n");
      fflush (stdout);
      continue;
    }
    if (chosen[k] == &xor_block_avx512 && !host_avx512f) {
      printf (": SKIPPED, the host CPU has no AVX-512F\n");
      fflush (stdout);
      continue;
    }
    printf ("\n");
    fflush (stdout);

    tested[n_tested++] = chosen[k];
    rc |= hegel_run_test_result_n (test_xor_gen_x86, CASES_PER_STATE);
  }

  /* "the fastest one is chosen" (xor-core.c:52-54): an SSE-only CPU has two
  ** registered templates; making either measurement the fastest must select
  ** two different ones. */
  if (chosen[0] == chosen[1]) {
    fprintf (stderr, "FAIL: either measurement being the fastest selects %s\n",
             chosen[0]->name);
    rc = 1;
  }
  return rc;
}

#else /* !__x86_64__ */

#include <stdio.h>

int main (void)
{
  printf ("SKIPPED: the x86 XOR templates are x86-64 inline assembly\n");
  return 0;
}

#endif
