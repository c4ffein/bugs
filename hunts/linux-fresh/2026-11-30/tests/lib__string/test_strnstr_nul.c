/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  strnstr(), on a C string held in a larger array
**            (len = the array's size, the string shorter than that)
** Property:  the search stops at s1's NUL: strnstr (s1, s2, len) never
**            returns a position at or after s1 + strlen (s1), so bytes left
**            in the array after the terminator cannot produce a match.  With
**            hl = strlen (s1) < len the result is the first occurrence of s2
**            in s1[0..hl), or NULL
** Contract:  lib/string.c:753 kernel-doc: "Find the first substring in a
**            length-limited STRING", "@s1: The string to be searched",
**            "@len: the MAXIMUM number of characters to search".  Read as
**            the other strn* functions of the file are (strnlen, strnchr,
**            strncmp, strncasecmp, strnchrnul all stop at the NUL), and as:
**              - bpf_strnstr, kernel/bpf/helpers.c:4322-4339, documented with
**                the same two sentences, which stops at s1's NUL
**                (helpers.c:4268 `if (c1 == '\0') return -ENOENT;`);
**              - BSD strnstr(3), where the name comes from: "Characters that
**                appear after a '\0' character are not searched";
**              - the callers that pass sizeof (array) for an array holding a
**                C string: drivers/hwmon/mlxreg-fan.c:470 (data->label),
**                drivers/watchdog/mlx_wdt.c:229, drivers/block/rnbd/
**                rnbd-srv.c:622 (dev_search_path), drivers/staging/greybus/
**                audio_topology.c:362 (kcontrol->id.name),
**                drivers/gpu/drm/amd/amdgpu/amdgpu_ras_eeprom.c:208
**                (vbios_pn).  strscpy() does not clear the tail of its
**                destination (include/linux/string.h:102), so such an array
**                may hold an older, longer string after the NUL.
** Inputs:    an array of 1..48 bytes: a C string of length hl (0..size-1)
**            over a two-letter alphabet, its NUL, then leftover non-NUL
**            bytes that half of the time contain s2; s2 of 1..6 characters;
**            len = the array's size (as the callers pass) or anything from
**            hl + 1 up to it.  Every access the kernel makes is inside the
**            array: this is about the answer, not about memory
** Would catch: strnstr ("ab\0cd", "cd", 5) returning s1 + 3 — a "found"
**            for a token that is not in the string
** Artifact risk: EXPECTED RED, and a judgement call.  lib/string.c:766-771
**            never looks for s1's NUL, so the failure is certain; whether it
**            is a bug depends on reading "length-limited string" as "a
**            string, searched over at most len characters" (above) and not
**            as "len bytes of memory", which is what the callers on raw
**            buffers need and what test_strnstr_buffer.c checks.  Both
**            readings agree whenever s1 has no NUL in its first len bytes,
**            so stopping at the NUL would break none of the raw-buffer
**            callers found.  A related consequence, not tested here: with
**            len larger than the allocation holding the C string (len taken
**            from the needle, e.g. sound/soc/codecs/wcd9335.c:2577), the
**            memcmp calls read past the terminator */
#include "common.h"

static void prop_strnstr_nul (hegel_testcase *tc)
{
  size_t   size = (size_t) hegel_draw_int (tc, 1, 48);
  size_t   hl = hegel_draw_usize (tc, 0, size - 1);
  size_t   nl = (size_t) hegel_draw_int (tc, 1, 6);
  hunt_buf arr = hunt_buf_new (size, hunt_draw_off (tc));
  char *   tmp = hegel_alloc (tc, 8);
  size_t   stale = size - hl - 1;       /* bytes after the NUL */
  size_t   len;
  long     want, got;
  char *   r;
  char     note[160];

  hunt_draw_ab (tc, tmp, nl);
  hunt_buf needle = hunt_cstr_copy (tc, tmp, nl);

  hunt_draw_ab (tc, arr.p, hl);
  arr.p[hl] = '\0';
  hunt_draw_ab (tc, arr.p + hl + 1, stale);
  if (stale >= nl && hegel_draw_bool (tc)) {
    /* the leftover bytes contain the needle */
    size_t at = hegel_draw_usize (tc, 0, stale - nl);
    for (size_t i = 0; i < nl; i++)
      arr.p[hl + 1 + at + i] = needle.p[i];
  }
  len = hegel_draw_bool (tc) ? size : hegel_draw_usize (tc, hl + 1, size);

  want = hunt_find (arr.p, hl, needle.p, nl);
  snprintf (note, sizeof (note),
            "array of %zu bytes holding a %zu-character string, len=%zu, strlen (s2)=%zu, "
            "first occurrence inside the string at %ld (-1: none)", size, hl, len, nl, want);
  hegel_note (tc, note);

  r = k_strnstr (arr.p, needle.p, len);
  got = r ? (long) (r - arr.p) : -1;
  HEGEL_ASSERT (got == want,
                "strnstr returned offset %ld in a string of length %zu (len=%zu); the first "
                "occurrence inside the string is at %ld (-1: none, NULL expected)",
                got, hl, len, want);

  hunt_buf_free (&arr);
  hunt_buf_free (&needle);
}

int main (void)
{
  hegel_run_test_n (prop_strnstr_nul, 2000);
  return 0;
}
