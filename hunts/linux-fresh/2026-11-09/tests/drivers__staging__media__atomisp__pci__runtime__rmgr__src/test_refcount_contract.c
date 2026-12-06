/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* ia_css_rmgr_refcount_retain_vbuf / _release_vbuf, the contract from
** rmgr_vbuf.c's comments:
**   - retain of a handle with count 0 moves it to a free handle_table slot
**     carrying the same vptr and size, with count 1
**   - retain of a counted handle increments its count in place
**   - release decrements; the last release clears vptr and size and sets
**     the caller's pointer to NULL; the slot becomes free again
**   - retain/release of NULL, of a NULL handle, and release of a count-0
**     handle are no-ops
** Several handles (drawn vptr/size) are retained and released in a drawn
** interleaving, with counts kept below 200 (see test_refcount_u8_wrap.c for
** the top of the u8 range).  Expected green. */
#include "rmgr_harness.h"

#define NH 6

static void test_refcount (hegel_testcase *tc)
{
  struct ia_css_rmgr_vbuf_handle src[NH];
  struct ia_css_rmgr_vbuf_handle *h[NH];
  int model[NH];

  rmgr_reset ();

  /* NULL arguments are rejected without effect */
  ia_css_rmgr_refcount_retain_vbuf (NULL);
  ia_css_rmgr_refcount_release_vbuf (NULL);
  {
    struct ia_css_rmgr_vbuf_handle *nh = NULL;
    ia_css_rmgr_refcount_retain_vbuf (&nh);
    ia_css_rmgr_refcount_release_vbuf (&nh);
    HEGEL_ASSERT (nh == NULL, "NULL handle changed");
  }
  HEGEL_ASSERT (table_slots_in_use () == 0, "NULL retain took a slot");

  int n = hegel_draw_int (tc, 1, NH);
  for (int i = 0; i < n; i++) {
    src[i].vptr = (ia_css_ptr)hegel_draw_u64 (tc, 0, UINT32_MAX);
    src[i].size = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
    src[i].count = 0;
    h[i] = &src[i];
    model[i] = 0;
    /* releasing a never-retained (count 0) handle is a no-op */
    struct ia_css_rmgr_vbuf_handle *tmp = &src[i];
    ia_css_rmgr_refcount_release_vbuf (&tmp);
    HEGEL_ASSERT (tmp == &src[i] && src[i].count == 0, "release of a count-0 handle acted");
  }

  int nops = hegel_draw_int (tc, 1, 300);
  for (int op = 0; op < nops; op++) {
    int i = hegel_draw_int (tc, 0, n - 1);
    bool retain = model[i] == 0 || (model[i] < 199 && HEGEL_DRAW_BOOL ());
    if (retain) {
      if (model[i] == 0) {
        /* (re)start from the caller's original descriptor */
        h[i] = &src[i];
        src[i].count = 0;
      }
      struct ia_css_rmgr_vbuf_handle *before = h[i];
      ia_css_rmgr_refcount_retain_vbuf (&h[i]);
      model[i]++;
      HEGEL_ASSERT (h[i] != NULL, "retain failed with %d slots in use", table_slots_in_use ());
      HEGEL_ASSERT (in_table (h[i]), "retained handle %d not in handle_table", i);
      if (model[i] == 1) {
        HEGEL_ASSERT (h[i] != before, "first retain did not move the handle");
        HEGEL_ASSERT (src[i].count == 0, "first retain touched the caller's descriptor");
      } else {
        HEGEL_ASSERT (h[i] == before, "retain of a counted handle moved it");
      }
      HEGEL_ASSERT (h[i]->vptr == src[i].vptr, "handle %d vptr 0x%x, want 0x%x", i, h[i]->vptr,
                    src[i].vptr);
      HEGEL_ASSERT (h[i]->size == src[i].size, "handle %d size %u, want %u", i, h[i]->size,
                    src[i].size);
    } else {
      struct ia_css_rmgr_vbuf_handle *slot = h[i];
      ia_css_rmgr_refcount_release_vbuf (&h[i]);
      model[i]--;
      if (model[i] == 0) {
        HEGEL_ASSERT (h[i] == NULL, "last release left the caller's pointer set");
        HEGEL_ASSERT (slot->count == 0 && slot->vptr == 0 && slot->size == 0,
                      "last release did not clear the slot");
      } else {
        HEGEL_ASSERT (h[i] == slot, "non-final release moved the handle");
      }
    }
    int in_use = 0;
    for (int j = 0; j < n; j++) {
      if (model[j] == 0)
        continue;
      in_use++;
      HEGEL_ASSERT (h[j]->count == model[j], "handle %d count %u, model %d", j, h[j]->count,
                    model[j]);
      for (int k = 0; k < j; k++)
        HEGEL_ASSERT (model[k] == 0 || h[k] != h[j], "handles %d and %d share a slot", k, j);
    }
    HEGEL_ASSERT (table_slots_in_use () == in_use, "%d slots in use, model %d",
                  table_slots_in_use (), in_use);
  }
}

int main (void)
{
  hegel_run_test_n (test_refcount, 1000);
  return 0;
}
