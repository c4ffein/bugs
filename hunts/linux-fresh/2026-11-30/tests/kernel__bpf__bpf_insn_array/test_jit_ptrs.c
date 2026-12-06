/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    kernel/bpf/bpf_insn_array.c  bpf_prog_update_insn_ptrs(),
**            bpf_insn_array_ready()
** Property:  JITing one (sub)program gives each live entry whose xlated_off
**            lies inside it jitted_off = offsets[xlated_off - subprog_start]
**            and the jump target image + that offset; entries of other
**            subprograms, deleted entries, xlated_off, orig_off and maps of
**            other types are left alone; offsets[] is read only below
**            prog->len; a NULL offsets or image is a no-op; a second pass
**            with the same arguments changes nothing.  ready() is 0 exactly
**            when every live entry has a jump target.
** Contract:  bpf_insn_array.c:273-278 ("offsets[xlated] offset should point
**            to the beginning of the jitted instruction");
**            include/uapi/linux/bpf.h:7910 ("jitted_off will be set to the
**            corresponding offset in the jitted image");
**            callers arch/x86/net/bpf_jit_comp.c:4987, arch/arm64/net/
**            bpf_jit_comp.c:2507, arch/riscv/net/bpf_jit_core.c:192 (one call
**            per subprogram, func[i]->aux->subprog_start set at
**            kernel/bpf/fixups.c:1411, used_maps shared at :1442);
**            kernel/bpf/syscall.c:2927 bpf_prog_mark_insn_arrays_ready()
**            fails the load when ready() does.
** Inputs:    1..16 entries over 1..48 instructions, optionally one removal
**            (so some entries are deleted), the program cut into 1..4
**            subprograms, each JITed or not; offsets strictly increasing in
**            an allocation of exactly prog->len entries; the insn array
**            listed among the program's maps next to an ordinary map
**            (allocated as a bare struct bpf_map, exact size).
** Would catch: `>` for `>=` against prog->len (ASan: read of offsets[len]);
**            a missing subprog_start subtraction (entries of later
**            subprograms get the wrong target or none); a deleted entry given
**            a target; a non-insn-array map cast and written (ASan); ready()
**            counting a deleted entry as missing.
** Artifact risk: ready() is also asked after a partial JIT, which the kernel
**            only reaches when a JIT skips the update; the expectation there
**            is the function's own definition (a live entry without target).
**            The x86 JIT passes len + 1 offsets; exactly len is the tightest
**            array the comment allows, chosen so ASan sees an over-read. */

#include "common.h"

#define MAX_ENTRIES   16
#define MAX_PROG_LEN  48
#define MAX_SUBPROGS  4

static void check_entries (struct bpf_map *map, const u32 *orig, const u32 *exp_x,
                           const u32 *exp_j, const long *exp_ip, const char *when, u32 sub)
{
  struct bpf_insn_array *ia = cast_insn_array (map);
  u32                 e;

  for (e = 0; e < map->max_entries; e++) {
    struct bpf_insn_array_value *v = ia_value (map, e);

    HEGEL_ASSERT (v != NULL, "lookup of entry %u failed", e);
    HEGEL_ASSERT_EQ (v->orig_off, orig[e], "entry %u, %s subprog %u", e, when, sub);
    HEGEL_ASSERT_EQ (v->xlated_off, exp_x[e], "entry %u, %s subprog %u", e, when, sub);
    HEGEL_ASSERT_EQ (v->jitted_off, exp_j[e], "entry %u (xlated_off %u), %s subprog %u", e,
                     exp_x[e], when, sub);
    HEGEL_ASSERT_EQ (ia->ips[e], exp_ip[e], "entry %u (xlated_off %u), %s subprog %u", e,
                     exp_x[e], when, sub);
  }
}

static void test_jit (hegel_testcase *tc)
{
  u32                 n = (u32) hegel_draw_int (tc, 1, MAX_ENTRIES);
  u32                 len = (u32) hegel_draw_int (tc, 1, MAX_PROG_LEN);
  bool                other_first = hegel_draw_bool (tc);
  bool                other_last = hegel_draw_bool (tc);
  u32                 used_cnt = 1 + (other_first ? 1 : 0) + (other_last ? 1 : 0);
  struct bpf_prog    *prog = prog_new (len);
  struct bpf_map     *map = ia_create (n);
  struct bpf_map     *other = calloc (1, sizeof (*other));
  struct bpf_map    **used = malloc (used_cnt * sizeof (*used));
  u32                *orig = hegel_alloc (tc, n * sizeof (u32));
  u32                *exp_x = hegel_alloc (tc, n * sizeof (u32));
  u32                *exp_j = hegel_alloc (tc, n * sizeof (u32));
  long               *exp_ip = hegel_alloc (tc, n * sizeof (long));
  bool               *has_target = hegel_alloc (tc, n * sizeof (bool));
  char               *images[MAX_SUBPROGS] = { NULL, NULL, NULL, NULL };
  char                note[128];
  u32                 cur_len = len;
  u32                 start = 0;
  u32                 n_sub;
  u32                 e;
  u32                 s;
  u32                 k = 0;
  int                 expect_ready;

  if (!other || !used)
    hegel_health_fail ("out of memory");

  /* An ordinary array map the program also uses; never to be touched. */
  other->map_type = BPF_MAP_TYPE_ARRAY;
  other->key_size = 4;
  other->value_size = 8;
  other->max_entries = 4096;
  if (other_first)
    used[k++] = other;
  used[k++] = map;
  if (other_last)
    used[k++] = other;

  prog_fill_plain (prog);
  for (e = 0; e < n; e++) {
    orig[e] = (u32) hegel_draw_int (tc, 0, (int) len - 1);
    HEGEL_ASSERT_EQ (ia_set_orig (map, e, orig[e]), 0L, "update of entry %u", e);
  }
  ia_freeze (map);
  HEGEL_ASSERT_EQ (bpf_insn_array_init (map, prog), 0, "frozen map, offsets below len %u", len);

  /* Dead code removal, as verifier_remove_insns(): leaves deleted entries. */
  if (len >= 2 && hegel_draw_bool (tc)) {
    u32                 off = (u32) hegel_draw_int (tc, 0, (int) len - 1);
    u32                 room = len - off;
    u32                 max_cnt = room < len - 1 ? room : len - 1;
    u32                 cnt = (u32) hegel_draw_int (tc, 1, (int) max_cnt);

    bpf_insn_array_adjust_after_remove (map, off, cnt);
    cur_len -= cnt;
  }

  /* The verifier's result is this property's input. */
  for (e = 0; e < n; e++) {
    exp_x[e] = ia_value (map, e)->xlated_off;
    HEGEL_ASSERT (exp_x[e] == IA_DELETED || exp_x[e] < cur_len,
                  "entry %u: xlated_off %u is neither deleted nor below the program length %u", e,
                  exp_x[e], cur_len);
  }

  n_sub = (u32) hegel_draw_int (tc, 1, cur_len < MAX_SUBPROGS ? (int) cur_len : MAX_SUBPROGS);
  snprintf (note, sizeof (note), "entries=%u len=%u after_removal=%u subprogs=%u maps=%u", n, len,
            cur_len, n_sub, used_cnt);
  hegel_note (tc, note);

  for (s = 0; s < n_sub; s++) {
    u32                 remaining = cur_len - start;
    u32                 sub_len = remaining;
    bool                jit_it;
    struct bpf_prog    *sp;
    u32                *offsets;
    char               *image;
    void               *snap;
    u32                 acc;
    u32                 i;

    if (s + 1 < n_sub)                    /* leave one instruction for each later subprog */
      sub_len = (u32) hegel_draw_int (tc, 1, (int) (remaining - (n_sub - 1 - s)));
    jit_it = hegel_draw_int (tc, 0, 5) != 0;
    if (!jit_it) {
      start += sub_len;
      continue;
    }

    sp = prog_new (sub_len);
    prog_fill_plain (sp);
    sp->aux->used_maps = used;
    sp->aux->used_map_cnt = used_cnt;
    sp->aux->subprog_start = start;

    offsets = malloc ((size_t) sub_len * sizeof (u32));
    if (!offsets)
      hegel_health_fail ("out of memory");
    acc = (u32) hegel_draw_int (tc, 0, 64);           /* prologue */
    for (i = 0; i < sub_len; i++) {
      offsets[i] = acc;
      acc += (u32) hegel_draw_int (tc, 1, 15);        /* one jitted instruction */
    }
    image = malloc (acc);
    if (!image)
      hegel_health_fail ("out of memory");
    images[s] = image;

    snap = ia_snapshot (tc, map);
    bpf_prog_update_insn_ptrs (sp, NULL, image);
    ia_assert_unchanged (map, snap, "update with NULL offsets");
    bpf_prog_update_insn_ptrs (sp, offsets, NULL);
    ia_assert_unchanged (map, snap, "update with NULL image");

    bpf_prog_update_insn_ptrs (sp, offsets, image);

    for (e = 0; e < n; e++) {
      if (exp_x[e] == IA_DELETED || exp_x[e] < start || exp_x[e] - start >= sub_len)
        continue;
      exp_j[e] = offsets[exp_x[e] - start];
      exp_ip[e] = (long) (image + offsets[exp_x[e] - start]);
      has_target[e] = true;
    }
    check_entries (map, orig, exp_x, exp_j, exp_ip, "after JIT of", s);

    bpf_prog_update_insn_ptrs (sp, offsets, image);   /* an extra pass */
    check_entries (map, orig, exp_x, exp_j, exp_ip, "after a second pass on", s);

    HEGEL_ASSERT_EQ (other->max_entries, 4096u, "the ordinary map was written");
    HEGEL_ASSERT_EQ ((int) other->map_type, (int) BPF_MAP_TYPE_ARRAY,
                     "the ordinary map was written");

    free (offsets);
    prog_free (sp);
    start += sub_len;
  }

  expect_ready = 0;
  for (e = 0; e < n; e++)
    if (exp_x[e] != IA_DELETED && !has_target[e])
      expect_ready = -EFAULT;
  HEGEL_ASSERT_EQ (bpf_insn_array_ready (map), expect_ready,
                   "0 exactly when every live entry got a jump target");

  for (s = 0; s < MAX_SUBPROGS; s++)
    free (images[s]);
  free (used);
  free (other);
  ia_destroy (map);
  prog_free (prog);
}

int main (void)
{
  hegel_run_test_n (test_jit, 2000);
  return 0;
}
