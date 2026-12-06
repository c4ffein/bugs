/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    kernel/bpf/bpf_insn_array.c  bpf_insn_array_adjust(),
**            bpf_insn_array_adjust_after_remove()
** Property:  through any sequence of verifier patches and removals, each
**            entry's xlated_off is the current index of the instruction its
**            orig_off named, or (u32)-1 once that instruction was removed;
**            a removed entry stays removed; orig_off and jitted_off are not
**            touched.
** Contract:  include/uapi/linux/bpf.h:7907 ("the xlated_off will be adjusted
**            by the verifier to point to the index of the original
**            instruction in the xlated program. If the instruction is
**            deleted, it will be set to (u32)-1");
**            callers kernel/bpf/fixups.c:311 __bpf_patch_insn_data() (first =
**            off + 1 when the target stays on the first new instruction, off
**            when the original instruction ends up last, fixups.c:169-170, 237-243)
**            and fixups.c:577 verifier_remove_insns() (off, cnt);
**            selftests check_simple / check_deletions in
**            tools/testing/selftests/bpf/prog_tests/bpf_insn_array.c.
** Inputs:    1..16 entries over a program of 1..40 one-slot instructions,
**            then 0..12 operations: patch (off < len, 1..8 instructions,
**            either mode) or remove (off + cnt <= len, at least one
**            instruction left).  The calls are made as fixups.c makes them.
** Model:     the program as an array of tags: tag p for original instruction
**            p, -1 for an inserted one; a patch inserts tags, a removal
**            deletes them; an entry's expected xlated_off is found by linear
**            search for its tag.  No offset arithmetic shared with the kernel.
** Would catch: `<=` for `<` on either boundary; a shift by len instead of
**            len - 1; a deleted entry shifted by a later patch (it would wrap
**            to a small, live-looking offset); the removal window off by one.
** Artifact risk: a patch of length 1 is passed through although
**            adjust_insn_arrays() filters it (the function handles it itself:
**            `len <= 1`).  Length 0 is never passed: no caller can. */

#include "common.h"

#define MAX_ENTRIES   16
#define MAX_PROG_LEN  40
#define MAX_OPS       12
#define MAX_PATCH     8
#define TAG_CAP       (MAX_PROG_LEN + MAX_OPS * (MAX_PATCH - 1))
#define TAG_INSERTED  (-1)

struct model {
  int                 tag[TAG_CAP];
  u32                 len;
};

/* Replace the instruction at off by plen instructions.  keep_first: the
** original stays first and plen - 1 new ones follow it; otherwise plen - 1
** new ones come first and the original ends up last. */
static void model_patch (struct model *m, u32 off, u32 plen, bool keep_first)
{
  u32                 at = keep_first ? off + 1 : off;    /* where the new ones go */
  u32                 add = plen - 1;
  u32                 i;

  for (i = m->len; i > at; i--)
    m->tag[i - 1 + add] = m->tag[i - 1];
  for (i = 0; i < add; i++)
    m->tag[at + i] = TAG_INSERTED;
  m->len += add;
}

static void model_remove (struct model *m, u32 off, u32 cnt)
{
  u32                 i;

  for (i = off + cnt; i < m->len; i++)
    m->tag[i - cnt] = m->tag[i];
  m->len -= cnt;
}

static u32 model_find (const struct model *m, u32 orig)
{
  u32                 i;

  for (i = 0; i < m->len; i++)
    if (m->tag[i] == (int) orig)
      return i;
  return IA_DELETED;
}

static void check_against_model (struct bpf_map *map, const struct model *m, const u32 *orig,
                                 int step)
{
  u32                 e;

  for (e = 0; e < map->max_entries; e++) {
    struct bpf_insn_array_value *v = ia_value (map, e);

    HEGEL_ASSERT (v != NULL, "lookup of entry %u failed", e);
    HEGEL_ASSERT_EQ (v->xlated_off, model_find (m, orig[e]),
                     "entry %u (orig_off %u) after operation %d", e, orig[e], step);
    HEGEL_ASSERT_EQ (v->orig_off, orig[e], "entry %u after operation %d", e, step);
    HEGEL_ASSERT_EQ (v->jitted_off, 0u, "entry %u after operation %d", e, step);
  }
}

static void test_adjust (hegel_testcase *tc)
{
  u32                 n = (u32) hegel_draw_int (tc, 1, MAX_ENTRIES);
  u32                 len = (u32) hegel_draw_int (tc, 1, MAX_PROG_LEN);
  int                 n_ops = hegel_draw_int (tc, 0, MAX_OPS);
  struct bpf_prog    *prog = prog_new (len);
  struct bpf_map     *map = ia_create (n);
  u32                *orig = hegel_alloc (tc, n * sizeof (u32));
  struct model       *m = hegel_alloc (tc, sizeof (*m));
  char                note[96];
  u32                 e;
  int                 step;

  prog_fill_plain (prog);
  for (e = 0; e < n; e++) {
    orig[e] = (u32) hegel_draw_int (tc, 0, (int) len - 1);
    HEGEL_ASSERT_EQ (ia_set_orig (map, e, orig[e]), 0L, "update of entry %u", e);
  }
  ia_freeze (map);
  HEGEL_ASSERT_EQ (bpf_insn_array_init (map, prog), 0, "frozen map, offsets below len %u", len);

  m->len = len;
  for (e = 0; e < len; e++)
    m->tag[e] = (int) e;
  check_against_model (map, m, orig, 0);

  for (step = 1; step <= n_ops; step++) {
    bool                patch = m->len < 2 || hegel_draw_bool (tc);

    if (patch) {
      u32                 off = (u32) hegel_draw_int (tc, 0, (int) m->len - 1);
      u32                 plen = (u32) hegel_draw_int (tc, 1, MAX_PATCH);
      bool                keep_first = hegel_draw_bool (tc);

      snprintf (note, sizeof (note), "op %d: patch off=%u len=%u %s (prog len %u)", step, off,
                plen, keep_first ? "target stays first" : "target moves last", m->len);
      hegel_note (tc, note);
      /* __bpf_patch_insn_data(): first = mode == BPF_PATCH_MOVE_TARGET ? off : off + 1 */
      bpf_insn_array_adjust (map, keep_first ? off + 1 : off, plen);
      model_patch (m, off, plen, keep_first);
    } else {
      u32                 off = (u32) hegel_draw_int (tc, 0, (int) m->len - 1);
      u32                 room = m->len - off;                    /* off + cnt <= len */
      u32                 max_cnt = room < m->len - 1 ? room : m->len - 1;
      u32                 cnt = (u32) hegel_draw_int (tc, 1, (int) max_cnt);

      snprintf (note, sizeof (note), "op %d: remove off=%u cnt=%u (prog len %u)", step, off, cnt,
                m->len);
      hegel_note (tc, note);
      bpf_insn_array_adjust_after_remove (map, off, cnt);
      model_remove (m, off, cnt);
    }
    check_against_model (map, m, orig, step);
  }

  ia_destroy (map);
  prog_free (prog);
}

int main (void)
{
  hegel_run_test_n (test_adjust, 3000);
  return 0;
}
