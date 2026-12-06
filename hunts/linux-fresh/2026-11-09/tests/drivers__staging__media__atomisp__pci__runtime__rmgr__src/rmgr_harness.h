/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for the atomisp resource manager (runtime/rmgr/src): compiles
** rmgr_vbuf.c and rmgr.c straight from the kernel checkout (so their static
** state — handle_table and the three pools — is visible here), and defines
** the shims: an hmm allocator that tracks every live ISP buffer, a counted
** kvmalloc with failure injection, and BUG() as a test failure. */
#ifndef RMGR_HARNESS_H
#define RMGR_HARNESS_H

#include "hegel_c.h"
#include <stdio.h>
#include <stdlib.h>

#include "rmgr_vbuf.c"
#include "rmgr.c"

/* ---- shim state ---- */

#define SHIM_MAX_HMM 8192

struct shim_hmm_buf {
  ia_css_ptr vptr;
  size_t size;
  bool live;
};

static struct shim_hmm_buf shim_hmm[SHIM_MAX_HMM];
static int shim_hmm_n;           /* entries used in shim_hmm[] */
static ia_css_ptr shim_hmm_next; /* next address handed out */
static bool shim_hmm_fail;       /* when set, hmm_alloc fails (returns 0) */
static int shim_hmm_null_frees;  /* hmm_free(0) calls (harmless in the kernel) */
static long shim_kv_live;        /* kvmalloc'd blocks not yet kvfree'd */
static int shim_kv_calls;        /* kvmalloc calls so far */
static int shim_kv_fail_at = -1; /* kvmalloc call index that fails, -1 = none */

ia_css_ptr hmm_alloc (size_t bytes)
{
  if (shim_hmm_fail)
    return 0;
  if (shim_hmm_n >= SHIM_MAX_HMM) {
    hegel_health_fail ("shim hmm table full: test drew too many allocations");
    abort ();
  }
  ia_css_ptr v = shim_hmm_next;
  shim_hmm_next += 0x1000;
  shim_hmm[shim_hmm_n].vptr = v;
  shim_hmm[shim_hmm_n].size = bytes;
  shim_hmm[shim_hmm_n].live = true;
  shim_hmm_n++;
  return v;
}

void hmm_free (ia_css_ptr ptr)
{
  if (ptr == 0) {
    /* the real hmm_free finds no buffer object at 0 and returns */
    shim_hmm_null_frees++;
    return;
  }
  for (int i = 0; i < shim_hmm_n; i++) {
    if (shim_hmm[i].vptr == ptr) {
      if (!shim_hmm[i].live)
        hegel_fail_with_origin ("shim: hmm_free of a freed buffer", "double hmm_free");
      shim_hmm[i].live = false;
      return;
    }
  }
  hegel_fail_with_origin ("shim: hmm_free of unknown address", "hmm_free of a never-allocated vptr");
}

void *shim_kvmalloc (size_t n, int flags)
{
  (void)flags;
  int idx = shim_kv_calls++;
  if (idx == shim_kv_fail_at)
    return NULL;
  void *p = malloc (n ? n : 1);
  if (p)
    shim_kv_live++;
  return p;
}

void shim_kvfree (void *p)
{
  if (!p)
    return;
  shim_kv_live--;
  free (p);
}

void shim_bug (const char *file, int line, const char *what)
{
  static char origin[512];
  snprintf (origin, sizeof (origin), "BUG at %s:%d", file, line);
  hegel_fail_with_origin (origin, what);
  abort ();
}

/* ---- helpers ---- */

static bool shim_hmm_is_live (ia_css_ptr v)
{
  if (v == 0)
    return false;
  for (int i = 0; i < shim_hmm_n; i++)
    if (shim_hmm[i].vptr == v)
      return shim_hmm[i].live;
  return false;
}

static int shim_hmm_live_count (void)
{
  int n = 0;
  for (int i = 0; i < shim_hmm_n; i++)
    n += shim_hmm[i].live;
  return n;
}

static int table_slots_in_use (void)
{
  int n = 0;
  for (int i = 0; i < NUM_HANDLES; i++)
    n += handle_table[i].count != 0;
  return n;
}

static bool in_table (const struct ia_css_rmgr_vbuf_handle *h)
{
  return h >= &handle_table[0] && h < &handle_table[NUM_HANDLES];
}

/* Put every piece of static state back to its boot value. */
static void rmgr_reset (void)
{
  memset (shim_hmm, 0, sizeof (shim_hmm));
  shim_hmm_n = 0;
  shim_hmm_next = 0x10000;
  shim_hmm_fail = false;
  shim_hmm_null_frees = 0;
  shim_kv_live = 0;
  shim_kv_calls = 0;
  shim_kv_fail_at = -1;
  memset (handle_table, 0, sizeof (handle_table));
  refpool = (struct ia_css_rmgr_vbuf_pool){ 0 };
  writepool = (struct ia_css_rmgr_vbuf_pool){ .copy_on_write = true };
  hmmbufferpool = (struct ia_css_rmgr_vbuf_pool){ .copy_on_write = true, .recycle = true,
                                                  .size = 32 };
}

static int pool_entries (const struct ia_css_rmgr_vbuf_pool *pool)
{
  int n = 0;
  if (!pool->handles)
    return 0;
  for (u32 i = 0; i < pool->size; i++)
    n += pool->handles[i] != NULL;
  return n;
}

/* ---- the hmm_buffer_pool model (how sh_css.c uses it) ----
**
** sh_css.c's ia_css_pipe_enqueue_buffer() acquires from hmm_buffer_pool with
** a fresh stack handle { vptr 0, count 0, size S }, keeps the returned handle
** in a buffer record while the buffer is queued, and later calls
** ia_css_rmgr_rel_vbuf() on it.  This model drives that pattern with up to
** max_live buffers in flight and n_sizes distinct sizes, and checks after
** every step:
**   - each live handle lives in handle_table, has count 1, the requested
**     size, and a live hmm buffer; live handles and their buffers are distinct
**   - each pool entry has count 1 and a live buffer not owned by a live handle
**   - no hmm buffer leaks: live hmm buffers == live handles + pool entries
**   - handle_table slots in use == live handles + pool entries
** and at the end (release everything, ia_css_rmgr_uninit) that no hmm buffer
** and no kvmalloc block is left. */

#define HMM_MODEL_MAX_LIVE 200

struct hmm_live {
  struct ia_css_rmgr_vbuf_handle *h;
  u32 size;
};

static void hmm_pool_check (struct hmm_live *live, int nlive)
{
  struct ia_css_rmgr_vbuf_pool *pool = hmm_buffer_pool;
  for (int i = 0; i < nlive; i++) {
    struct ia_css_rmgr_vbuf_handle *h = live[i].h;
    HEGEL_ASSERT (in_table (h), "live handle %d not in handle_table", i);
    HEGEL_ASSERT (h->count == 1, "live handle %d has count %u, want 1", i, h->count);
    HEGEL_ASSERT (h->size == live[i].size, "live handle %d size %u, requested %u", i, h->size,
                  live[i].size);
    HEGEL_ASSERT (shim_hmm_is_live (h->vptr), "live handle %d vptr 0x%x not a live buffer", i,
                  h->vptr);
    for (int j = 0; j < i; j++) {
      HEGEL_ASSERT (live[j].h != h, "live handles %d and %d are the same slot", j, i);
      HEGEL_ASSERT (live[j].h->vptr != h->vptr, "live handles %d and %d share vptr 0x%x", j, i,
                    h->vptr);
    }
  }
  int npool = 0;
  if (pool->handles) {
    for (u32 k = 0; k < pool->size; k++) {
      struct ia_css_rmgr_vbuf_handle *p = pool->handles[k];
      if (!p)
        continue;
      npool++;
      HEGEL_ASSERT (in_table (p), "pool entry %u not in handle_table", k);
      HEGEL_ASSERT (p->count == 1, "pool entry %u has count %u, want 1", k, p->count);
      HEGEL_ASSERT (shim_hmm_is_live (p->vptr), "pool entry %u vptr 0x%x not live", k, p->vptr);
      for (int i = 0; i < nlive; i++)
        HEGEL_ASSERT (live[i].h != p && live[i].h->vptr != p->vptr,
                      "pool entry %u aliases live handle %d", k, i);
    }
  }
  HEGEL_ASSERT (shim_hmm_live_count () == nlive + npool,
                "hmm buffers leaked: %d live buffers, %d live handles + %d pooled",
                shim_hmm_live_count (), nlive, npool);
  HEGEL_ASSERT (table_slots_in_use () == nlive + npool,
                "handle_table: %d slots in use, %d live handles + %d pooled",
                table_slots_in_use (), nlive, npool);
}

static void hmm_pool_model (hegel_testcase *tc, int max_live, int n_sizes)
{
  struct hmm_live live[HMM_MODEL_MAX_LIVE];
  int nlive = 0;
  char msg[160];

  if (max_live > HMM_MODEL_MAX_LIVE)
    max_live = HMM_MODEL_MAX_LIVE;
  rmgr_reset ();
  HEGEL_ASSERT (ia_css_rmgr_init () == 0, "ia_css_rmgr_init failed");

  int steps = hegel_draw_int (tc, 1, 24);
  for (int s = 0; s < steps; s++) {
    bool acquire = HEGEL_DRAW_BOOL ();
    int k = hegel_draw_int (tc, 1, 16);
    for (int r = 0; r < k; r++) {
      if (acquire && nlive < max_live) {
        u32 size = 64 * (u32)hegel_draw_int (tc, 1, n_sizes);
        struct ia_css_rmgr_vbuf_handle p = { .vptr = 0, .count = 0, .size = size };
        struct ia_css_rmgr_vbuf_handle *h = &p;
        snprintf (msg, sizeof (msg), "acquire size %u (live %d, pooled %d)", size, nlive,
                  pool_entries (hmm_buffer_pool));
        hegel_note (tc, msg);
        ia_css_rmgr_acq_vbuf (hmm_buffer_pool, &h);
        HEGEL_ASSERT (h != NULL, "acquire returned NULL with %d live", nlive);
        HEGEL_ASSERT (h != &p, "acquire left the caller's stack handle in place");
        HEGEL_ASSERT (h->vptr != 0, "acquire returned vptr 0");
        live[nlive].h = h;
        live[nlive].size = size;
        nlive++;
      } else if (!acquire && nlive > 0) {
        int i = hegel_draw_int (tc, 0, nlive - 1);
        struct ia_css_rmgr_vbuf_handle *h = live[i].h;
        snprintf (msg, sizeof (msg), "release #%d size %u (live %d, pooled %d)", i, live[i].size,
                  nlive, pool_entries (hmm_buffer_pool));
        hegel_note (tc, msg);
        ia_css_rmgr_rel_vbuf (hmm_buffer_pool, &h);
        HEGEL_ASSERT (h == NULL, "release did not clear the caller's handle");
        live[i] = live[--nlive];
      } else {
        break;
      }
      hmm_pool_check (live, nlive);
    }
  }

  while (nlive > 0) {
    struct ia_css_rmgr_vbuf_handle *h = live[--nlive].h;
    hegel_note (tc, "final release");
    ia_css_rmgr_rel_vbuf (hmm_buffer_pool, &h);
    hmm_pool_check (live, nlive);
  }
  ia_css_rmgr_uninit ();
  HEGEL_ASSERT (shim_hmm_live_count () == 0, "%d hmm buffers left after uninit",
                shim_hmm_live_count ());
  HEGEL_ASSERT (table_slots_in_use () == 0, "%d handle_table slots in use after uninit",
                table_slots_in_use ());
  HEGEL_ASSERT (shim_kv_live == 0, "%ld kvmalloc blocks left after uninit", shim_kv_live);
}

#endif /* RMGR_HARNESS_H */
