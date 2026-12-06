/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/raid/xor/xor-core.c  xor_gen(), xor_init(),
**            calibrate_xor_blocks(), the generic arch_xor_init(); through
**            them xor_impl.h's __DO_XOR_BLOCKS and the four generic
**            templates (8regs, 8regs_prefetch, 32regs, 32regs_prefetch)
** Property:  in each state the core can leave the dispatch in (the temporary
**            default after xor_init(), and each of the four templates chosen
**            by calibration), xor_gen (dest, srcs, n, bytes) leaves
**            dest[i] == old dest[i] ^ srcs[0][i] ^ ... ^ srcs[n-1][i] for
**            every i < bytes, changes no source buffer and no pointer of
**            srcs[], and touches no byte outside the buffers
** Contract:  xor-core.c:19-33 kernel-doc ("Performs bit-wise XOR operation
**            into @dest for each of the @src_cnt vectors in @srcs for a
**            length of @bytes bytes"); fs/btrfs/raid56.c:1417-1421 reads the
**            pointer array it passed as srcs after the call (kunmap_local);
**            lib/raid/xor/tests/xor_kunit.c checks the same reference, but
**            only for the one template the running CPU ends up with (never
**            the generic C ones on x86, where AVX is forced)
** Inputs:    src_cnt 1..33 (every remainder mod 4 around the 4-at-a-time
**            chunking; KUnit goes to 64); bytes a non-zero multiple of 512,
**            up to 32 KiB, or 64 KiB with at most 6 sources; dest and every
**            source 64-byte aligned and exactly `bytes` long, srcs[] exactly
**            src_cnt pointers (ASan sees one byte or one pointer too far);
**            dest never among the sources (the templates take __restrict
**            pointers; crypto/async_tx/async_xor.c:217-224 drops it)
** Would catch: a template XORing the wrong source in one of its 8 words; a
**            prefetch variant losing or repeating its last 64-byte line (the
**            once_more tail); __DO_XOR_BLOCKS reading srcs[src_cnt] or
**            skipping a source when src_cnt is not a multiple of 4; a write
**            past dest; calibration leaving a non-template in the static call
** Artifact risk: which template "wins" calibration is decided by the shim's
**            scripted clock, not by speed; buffer contents are pseudo-random
**            from a drawn seed (not shrunk byte by byte). */
#define XOR_TEST_GENERIC_IMPLS
#include "common.h"

/* States 0..3: calibrated, with the k-th measured template the fastest.
** State 4: xor_init () only (built in, before the calibration initcall: the
** window in which md may already be calling xor_gen ()). */
#define N_STATES         (XOR_TEST_NGENERIC + 1)
#define CASES_PER_STATE  400

static int state_ready;
static int current_state;

static void setup_state (int k)
{
  int j;

  xor_test_reset_generic ();
  if (xor_init () != 0)
    xor_shim_die ("xor_init() did not return 0");
  if (k < XOR_TEST_NGENERIC) {
    xor_shim_n_script = XOR_TEST_NGENERIC;
    for (j = 0; j < XOR_TEST_NGENERIC; j++)
      xor_shim_script[j] = (j == k) ? 1000000 : 4000000;      /* 1 ms against 4 ms */
    if (calibrate_xor_blocks () != 0)
      xor_shim_die ("calibrate_xor_blocks() did not return 0");
  }
  if (!xor_test_generic_selected ())
    xor_shim_die ("after init, xor_gen() dispatches to none of the registered templates");
  current_state = k;
  state_ready = 1;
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

static void test_xor_gen (hegel_testcase *tc)
{
  static const unsigned int edge_bytes[] = { 512, 4096, 16384, 32768, 65536 };
  unsigned int   bytes, src_cnt, j;
  u64            seed;
  unsigned char *dest, *ref, *scratch;
  void         **srcs, **srcs_before;
  size_t         off;
  char           note[200];
  const char    *name;

  xor_shim_in_case = 1;
  if (!state_ready)
    setup_state (current_state);
  name = xor_test_generic_selected ()->name;

  if (hegel_draw_bool (tc))
    bytes = edge_bytes[hegel_draw_int (tc, 0, 4)];
  else
    bytes = 512u * (unsigned int) hegel_draw_int (tc, 1, 64);
  src_cnt = (unsigned int) hegel_draw_int (tc, 1, bytes > 32768 ? 6 : 33);
  seed = hegel_draw_u64 (tc, 0, UINT64_MAX);

  /* What the code under test reads and writes: exact-size heap blocks. */
  dest = aligned_alloc (64, bytes);
  srcs = malloc (src_cnt * sizeof (*srcs));
  if (!dest || !srcs)
    xor_shim_die ("the host is out of memory (not a kernel finding)");
  /* What only the test reads: case memory. */
  srcs_before = hegel_alloc (tc, src_cnt * sizeof (*srcs_before));
  ref = hegel_alloc (tc, bytes);
  scratch = hegel_alloc (tc, bytes);

  fill (dest, bytes, seed, 0);
  for (j = 0; j < src_cnt; j++) {
    srcs[j] = aligned_alloc (64, bytes);
    if (!srcs[j])
      xor_shim_die ("the host is out of memory (not a kernel finding)");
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

  snprintf (note, sizeof (note), "state %d, xor_gen() -> %s: src_cnt=%u bytes=%u seed=%#llx",
            current_state, name, src_cnt, bytes, seed);
  hegel_note (tc, note);

  xor_gen (dest, srcs, src_cnt, bytes);

  HEGEL_ASSERT_BYTES_EQ (dest, ref, bytes, "template %s, src_cnt=%u bytes=%u",
                         name, src_cnt, bytes);
  for (j = 0; j < src_cnt; j++) {
    HEGEL_ASSERT (srcs[j] == srcs_before[j],
                  "template %s changed srcs[%u] (src_cnt=%u)", name, j, src_cnt);
    fill (scratch, bytes, seed, j + 1);
    HEGEL_ASSERT_BYTES_EQ (srcs[j], scratch, bytes,
                           "template %s wrote to source %u of %u (bytes=%u)",
                           name, j, src_cnt, bytes);
  }

  for (j = 0; j < src_cnt; j++)
    free (srcs[j]);
  free (srcs);
  free (dest);
}

int main (void)
{
  struct xor_block_template *chosen[N_STATES];
  int rc = 0;
  int k, j;

  for (k = 0; k < N_STATES; k++) {
    /* Done here, in the runner: every forked case inherits the state.  (A
    ** re-executed case reruns main up to its run and gets the same state.) */
    setup_state (k);
    chosen[k] = xor_test_generic_selected ();
    printf ("state %d (%s): xor_gen() dispatches to %s\n", k,
            k < XOR_TEST_NGENERIC ? "calibrated" : "xor_init() only", chosen[k]->name);
    fflush (stdout);
    rc |= hegel_run_test_result_n (test_xor_gen, CASES_PER_STATE);
  }

  /* "Registered implementations will be measured [...] and the fastest one
  ** is chosen" (xor-core.c:52-54): making each measurement in turn the
  ** fastest must select four different templates, the four that the generic
  ** arch_xor_init () registers. */
  for (k = 0; k < XOR_TEST_NGENERIC; k++)
    for (j = 0; j < k; j++)
      if (chosen[k] == chosen[j]) {
        fprintf (stderr, "FAIL: making measurement %d or measurement %d the fastest "
                 "selects the same template (%s)\n", j, k, chosen[k]->name);
        rc = 1;
      }
  return rc;
}
