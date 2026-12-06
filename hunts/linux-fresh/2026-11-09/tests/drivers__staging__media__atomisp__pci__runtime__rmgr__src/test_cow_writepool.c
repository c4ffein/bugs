/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* vbuf_write (copy_on_write, no recycling) against a reference-count model.
**
** The test holds a list of references; each is a handle pointer.  Ops:
**   new    - acquire from a fresh stack handle { 0, 0, size }: a new buffer
**   share  - ia_css_rmgr_refcount_retain_vbuf() on an existing reference
**   write  - ia_css_rmgr_acq_vbuf() on a reference: if the buffer is shared
**            (count > 1) the reference must move to a NEW buffer of the same
**            size and the old buffer keeps the other references; if it is
**            exclusive (count == 1) nothing changes
**   drop   - ia_css_rmgr_rel_vbuf(): the last reference frees the buffer
** Invariants after each op: every slot in use has count == number of
** references to it, a live buffer, and distinct slots have distinct buffers;
** live hmm buffers == slots in use (no leak, no early free).  At the end all
** references are dropped and no buffer may remain. */
#include "rmgr_harness.h"

#define MAX_REFS 64

static void cow_check (struct ia_css_rmgr_vbuf_handle **refs, int nrefs)
{
  int in_use = 0;
  for (int s = 0; s < NUM_HANDLES; s++) {
    struct ia_css_rmgr_vbuf_handle *slot = &handle_table[s];
    int want = 0;
    for (int r = 0; r < nrefs; r++)
      want += refs[r] == slot;
    HEGEL_ASSERT (slot->count == want, "slot %d: count %u, %d references", s, slot->count, want);
    if (!want)
      continue;
    in_use++;
    HEGEL_ASSERT (shim_hmm_is_live (slot->vptr), "slot %d: vptr 0x%x is not a live buffer", s,
                  slot->vptr);
    for (int t = 0; t < s; t++)
      HEGEL_ASSERT (handle_table[t].count == 0 || handle_table[t].vptr != slot->vptr,
                    "slots %d and %d share vptr 0x%x", t, s, slot->vptr);
  }
  HEGEL_ASSERT (shim_hmm_live_count () == in_use, "%d live hmm buffers for %d slots in use",
                shim_hmm_live_count (), in_use);
}

static void test_cow (hegel_testcase *tc)
{
  struct ia_css_rmgr_vbuf_handle *refs[MAX_REFS];
  int nrefs = 0;
  char msg[128];

  rmgr_reset ();
  HEGEL_ASSERT (ia_css_rmgr_init () == 0, "ia_css_rmgr_init failed");

  int nops = hegel_draw_int (tc, 1, 120);
  for (int op = 0; op < nops; op++) {
    int kind = nrefs == 0 ? 0 : hegel_draw_int (tc, 0, 3);
    if (kind == 1 && nrefs >= MAX_REFS)
      kind = 2;
    if (kind == 0 && nrefs >= MAX_REFS)
      kind = 3;
    switch (kind) {
    case 0: { /* new */
      u32 size = 64 * (u32)hegel_draw_int (tc, 1, 4);
      struct ia_css_rmgr_vbuf_handle p = { .vptr = 0, .count = 0, .size = size };
      struct ia_css_rmgr_vbuf_handle *h = &p;
      snprintf (msg, sizeof (msg), "new size %u", size);
      hegel_note (tc, msg);
      ia_css_rmgr_acq_vbuf (vbuf_write, &h);
      HEGEL_ASSERT (h && in_table (h), "new: handle not in handle_table");
      HEGEL_ASSERT (h->size == size, "new: size %u, want %u", h->size, size);
      HEGEL_ASSERT (h->count == 1, "new: count %u, want 1", h->count);
      refs[nrefs++] = h;
      break;
    }
    case 1: { /* share */
      int r = hegel_draw_int (tc, 0, nrefs - 1);
      struct ia_css_rmgr_vbuf_handle *h = refs[r];
      snprintf (msg, sizeof (msg), "share ref %d (count %u)", r, h->count);
      hegel_note (tc, msg);
      ia_css_rmgr_refcount_retain_vbuf (&h);
      HEGEL_ASSERT (h == refs[r], "retain of a counted handle moved it");
      refs[nrefs++] = h;
      break;
    }
    case 2: { /* write */
      int r = hegel_draw_int (tc, 0, nrefs - 1);
      struct ia_css_rmgr_vbuf_handle *old = refs[r];
      u8 old_count = old->count;
      u32 old_size = old->size;
      ia_css_ptr old_vptr = old->vptr;
      struct ia_css_rmgr_vbuf_handle *h = old;
      snprintf (msg, sizeof (msg), "write ref %d (count %u)", r, old_count);
      hegel_note (tc, msg);
      ia_css_rmgr_acq_vbuf (vbuf_write, &h);
      HEGEL_ASSERT (h != NULL, "write: acquire returned NULL");
      if (old_count == 1) {
        HEGEL_ASSERT (h == old && h->vptr == old_vptr && h->count == 1,
                      "write on an exclusive buffer changed it");
      } else {
        HEGEL_ASSERT (h != old, "write on a shared buffer kept the shared slot");
        HEGEL_ASSERT (h->vptr != old_vptr, "write on a shared buffer kept the shared buffer");
        HEGEL_ASSERT (h->size == old_size, "write: new size %u, old %u", h->size, old_size);
        HEGEL_ASSERT (h->count == 1, "write: new count %u", h->count);
        HEGEL_ASSERT (old->count == old_count - 1, "write: old count %u, want %u", old->count,
                      old_count - 1);
        HEGEL_ASSERT (old->vptr == old_vptr, "write: the other sharers lost their buffer");
      }
      refs[r] = h;
      break;
    }
    case 3: { /* drop */
      int r = hegel_draw_int (tc, 0, nrefs - 1);
      struct ia_css_rmgr_vbuf_handle *h = refs[r];
      snprintf (msg, sizeof (msg), "drop ref %d (count %u)", r, h->count);
      hegel_note (tc, msg);
      ia_css_rmgr_rel_vbuf (vbuf_write, &h);
      HEGEL_ASSERT (h == NULL, "release did not clear the caller's handle");
      refs[r] = refs[--nrefs];
      break;
    }
    }
    cow_check (refs, nrefs);
  }

  while (nrefs > 0) {
    struct ia_css_rmgr_vbuf_handle *h = refs[--nrefs];
    ia_css_rmgr_rel_vbuf (vbuf_write, &h);
    cow_check (refs, nrefs);
  }
  ia_css_rmgr_uninit ();
  HEGEL_ASSERT (shim_hmm_live_count () == 0, "%d buffers left", shim_hmm_live_count ());
  HEGEL_ASSERT (shim_kv_live == 0, "%ld kvmalloc blocks left", shim_kv_live);
}

int main (void)
{
  hegel_run_test_n (test_cow, 1000);
  return 0;
}
