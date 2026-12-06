/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    kernel/bpf/bpf_insn_array.c  bpf_insn_array_init(),
**            bpf_insn_array_release(), bpf_insn_array_ready()
** Property:  init returns 0 exactly when the map is frozen, every orig_off is
**            the first slot of an instruction of the program being loaded,
**            and no other program holds the map.  After a 0 the map is in its
**            pre-verification state whatever a previous owner left in it
**            (xlated_off == orig_off, jitted_off == 0, no jump target, so
**            bpf_insn_array_ready() says -EFAULT).  A refused init changes no
**            byte of the map and does not take it: the next proper load of the
**            same map is accepted.
** Contract:  include/uapi/linux/bpf.h:7903 ("orig_off field should point to
**            an instruction inside the program being loaded");
**            bpf_insn_array.c:195-206 ("only one program using the map",
**            "any values left by a previous owner must be cleared here");
**            caller kernel/bpf/verifier.c:21189 claim_used_maps() ("A program
**            rejected before this point ... leaves the maps as it found
**            them") and :21786 release_insn_arrays() on a failed load;
**            selftests prog_tests/bpf_insn_array.c: unfrozen -> -EINVAL,
**            out-of-bounds or mid-instruction offset -> -EINVAL, second
**            program -> -EBUSY.
** Inputs:    1..24 entries; programs of 1..48 slots mixing one-slot
**            instructions and ld_imm64 pairs; offsets mostly valid, with
**            len-1 / len / len+1, second halves and any u32 drawn on purpose;
**            optionally a previous owner that was verified, patched and JITed
**            and then released the map or still holds it.
** Would catch: `off > prog->len` for `>=` (also an ASan read past insnsi);
**            the claim taken before the offsets are validated (map stuck
**            -EBUSY after a rejected load); an -EBUSY path that resets the
**            owner's offsets; a reset that forgets jitted_off or the jump
**            table (a stale target makes ready() accept an un-JITed map).
** Artifact risk: when the offsets are invalid AND the map is held, -EINVAL
**            and -EBUSY are both accepted (no source orders them).  The
**            "previous owner" leaves state through the kernel's own calls
**            (init, adjust, update_insn_ptrs, release), not by poking fields.
**            ips[] is read straight from struct bpf_insn_array. */

#include "common.h"

#define MAX_ENTRIES   24
#define MAX_PROG_LEN  48

/* The first slot of some instruction of prog. */
static u32 draw_valid_start (hegel_testcase *tc, const struct bpf_prog *prog, const bool *second)
{
  u32                 p = (u32) hegel_draw_int (tc, 0, (int) prog->len - 1);

  return second[p] ? p - 1 : p;
}

/* An orig_off as userspace may write it: usually right, sometimes not. */
static u32 draw_offset (hegel_testcase *tc, const struct bpf_prog *prog, const bool *second)
{
  switch (hegel_draw_int (tc, 0, 9)) {
  case 0:                                         /* around the end of the program */
    return prog->len - 1 + (u32) hegel_draw_int (tc, 0, 2);
  case 1:                                         /* anything */
    return (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  case 2:                                         /* any slot, second halves included */
    return (u32) hegel_draw_int (tc, 0, (int) prog->len - 1);
  default:
    return draw_valid_start (tc, prog, second);
  }
}

static void check_pristine (struct bpf_map *map, const u32 *orig, const char *when)
{
  struct bpf_insn_array *ia = cast_insn_array (map);
  u32                 e;

  for (e = 0; e < map->max_entries; e++) {
    struct bpf_insn_array_value *v = ia_value (map, e);

    HEGEL_ASSERT (v != NULL, "%s: lookup of entry %u failed", when, e);
    HEGEL_ASSERT_EQ (v->orig_off, orig[e], "%s: entry %u", when, e);
    HEGEL_ASSERT_EQ (v->xlated_off, orig[e], "%s: entry %u", when, e);
    HEGEL_ASSERT_EQ (v->jitted_off, 0u, "%s: entry %u", when, e);
    HEGEL_ASSERT_EQ (ia->ips[e], 0L, "%s: entry %u keeps a jump target", when, e);
  }
}

/* A load that got as far as the JIT: verified against p1, one patch applied,
** every instruction given a jitted address. */
static void previous_owner (hegel_testcase *tc, struct bpf_map *map, const struct bpf_prog *p1)
{
  u32                 plen = (u32) hegel_draw_int (tc, 1, 6);
  u32                 first = (u32) hegel_draw_int (tc, 0, (int) p1->len);
  u32                 cur_len = p1->len + plen - 1;
  struct bpf_prog    *jp = prog_new (cur_len);
  u32                *offsets = malloc ((size_t) cur_len * sizeof (u32));
  char               *image = malloc (16 + (size_t) cur_len * 4);
  u32                 i;

  if (!offsets || !image)
    hegel_health_fail ("out of memory");

  HEGEL_ASSERT_EQ (bpf_insn_array_init (map, p1), 0, "first owner, valid offsets, frozen map");
  bpf_insn_array_adjust (map, first, plen);

  prog_fill_plain (jp);
  jp->aux->used_maps = &map;
  jp->aux->used_map_cnt = 1;
  jp->aux->subprog_start = 0;
  for (i = 0; i < cur_len; i++)
    offsets[i] = 8 + 4 * i;
  bpf_prog_update_insn_ptrs (jp, offsets, image);
  HEGEL_ASSERT_EQ (bpf_insn_array_ready (map), 0, "every instruction of the first owner was JITed");

  free (offsets);
  free (image);
  prog_free (jp);
}

static void test_init (hegel_testcase *tc)
{
  u32                 n = (u32) hegel_draw_int (tc, 1, MAX_ENTRIES);
  bool                had_owner = hegel_draw_bool (tc);
  bool                owner_gone = had_owner ? hegel_draw_bool (tc) : true;
  bool                same_prog = had_owner ? hegel_draw_bool (tc) : false;
  bool                frozen = had_owner ? true : hegel_draw_int (tc, 0, 4) != 0;
  bool                busy = had_owner && !owner_gone;
  bool                valid = true;
  u32                 max_orig = 0;
  u32                 len1 = (u32) hegel_draw_int (tc, 1, MAX_PROG_LEN);
  struct bpf_prog    *p1 = prog_new (len1);
  bool               *sec1 = hegel_alloc (tc, len1 * sizeof (bool));
  struct bpf_prog    *p2 = p1;
  bool               *sec2 = sec1;
  u32                *orig = hegel_alloc (tc, n * sizeof (u32));
  struct bpf_map     *map;
  void               *snap;
  char                note[160];
  u32                 e;
  int                 r;

  gen_prog_insns (tc, p1, sec1);
  if (!same_prog) {
    u32                 len2 = (u32) hegel_draw_int (tc, 1, MAX_PROG_LEN);

    p2 = prog_new (len2);
    sec2 = hegel_alloc (tc, len2 * sizeof (bool));
    gen_prog_insns (tc, p2, sec2);
  }

  map = ia_create (n);
  for (e = 0; e < n; e++) {
    orig[e] = had_owner ? draw_valid_start (tc, p1, sec1) : draw_offset (tc, p2, sec2);
    HEGEL_ASSERT_EQ (ia_set_orig (map, e, orig[e]), 0L, "update of entry %u", e);
    if (orig[e] >= p2->len || sec2[orig[e]])
      valid = false;
    if (orig[e] > max_orig)
      max_orig = orig[e];
  }
  if (frozen)
    ia_freeze (map);

  snprintf (note, sizeof (note),
            "entries=%u prog_len=%u frozen=%d previous_owner=%d still_held=%d offsets_valid=%d",
            n, p2->len, frozen, had_owner, busy, valid);
  hegel_note (tc, note);

  if (had_owner) {
    previous_owner (tc, map, p1);
    if (owner_gone)
      bpf_insn_array_release (map);
  }

  snap = ia_snapshot (tc, map);
  r = bpf_insn_array_init (map, p2);

  if (!frozen)
    HEGEL_ASSERT_EQ (r, -EINVAL, "the map is not frozen");
  else if (valid && !busy)
    HEGEL_ASSERT_EQ (r, 0, "frozen, free, every offset starts an instruction");
  else if (valid && busy)
    HEGEL_ASSERT_EQ (r, -EBUSY, "another program holds the map");
  else if (!busy)
    HEGEL_ASSERT_EQ (r, -EINVAL, "an offset is outside the program or inside an ld_imm64");
  else
    HEGEL_ASSERT (r == -EINVAL || r == -EBUSY, "bad offsets on a held map: got %d", r);

  if (r != 0) {
    ia_assert_unchanged (map, snap, "refused init");

    /* The refusal must not have taken the map: freeze it if it was not, and
    ** load a program long enough for every offset.  It has to be accepted. */
    if (!busy && max_orig < 256) {
      struct bpf_prog    *p3 = prog_new (max_orig + 1);

      prog_fill_plain (p3);
      ia_freeze (map);
      HEGEL_ASSERT_EQ (bpf_insn_array_init (map, p3), 0, "a proper load after a refused one");
      check_pristine (map, orig, "load after a refused one");
      prog_free (p3);
    }
  } else {
    check_pristine (map, orig, "accepted init");
    HEGEL_ASSERT_EQ (bpf_insn_array_ready (map), -EFAULT, "no JIT has filled the jump table yet");

    /* Held now: a second program is refused and disturbs nothing. */
    snap = ia_snapshot (tc, map);
    HEGEL_ASSERT_EQ (bpf_insn_array_init (map, p2), -EBUSY, "second program on a held map");
    ia_assert_unchanged (map, snap, "init refused with -EBUSY");

    /* Released (a failed load): the map can be loaded again. */
    bpf_insn_array_release (map);
    HEGEL_ASSERT_EQ (bpf_insn_array_init (map, p2), 0, "load after release");
    check_pristine (map, orig, "load after release");
  }

  ia_destroy (map);
  if (p2 != p1)
    prog_free (p2);
  prog_free (p1);
}

int main (void)
{
  hegel_run_test_n (test_init, 2000);
  return 0;
}
