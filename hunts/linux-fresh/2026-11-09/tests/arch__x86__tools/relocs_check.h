/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Compare the tool's emit_relocs output with the model's lists. */
#ifndef RELOCS_CHECK_H
#define RELOCS_CHECK_H
#include "relocs_harness.h"

/* Expected stream: for each list in order, an optional leading word, then
** the sorted entries.  lead[i] < 0 means "the list's count". */
static void rh_check_output (hegel_testcase *tc, const char *out, size_t outlen, int text,
                             int nlists, uint32_t **lists, size_t *counts, const long *lead)
{
  size_t total = 0;
  for (int i = 0; i < nlists; i++) total += counts[i] + 1;
  struct rh_out e;
  e.cap = 64 + total * 32;
  e.b = hegel_alloc (tc, e.cap);
  e.n = 0;
  if (text) {
    const char *h = ".section \".data.reloc\",\"a\"\n.balign 4\n";
    memcpy (e.b, h, strlen (h));
    e.n = strlen (h);
  }
  for (int i = 0; i < nlists; i++) {
    qsort (lists[i], counts[i], sizeof (uint32_t), cmp_u32);
    rh_out_word (&e, lead[i] < 0 ? (uint32_t) counts[i] : (uint32_t) lead[i], text);
    for (size_t j = 0; j < counts[i]; j++) rh_out_word (&e, lists[i][j], text);
  }
  size_t first = 0;
  while (first < e.n && first < outlen && (unsigned char) out[first] == e.b[first]) first++;
  char msg[160];
  snprintf (msg, sizeof msg, "output %zu bytes, model %zu bytes, first difference at %zu",
            outlen, e.n, first);
  hegel_note (tc, msg);
  HEGEL_ASSERT (outlen == e.n && memcmp (out, e.b, e.n) == 0,
                "relocation stream differs from the model (%zu vs %zu bytes, at byte %zu)",
                outlen, e.n, first);
}

#endif
