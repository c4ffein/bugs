/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Lookups of net/xfrm/xfrm_algo.c against a model over its own tables,
** with a drawn set of crypto names the (fake) crypto API provides:
**   1. by name (aalg/ealg/calg, name or compat alias; aead with icv bits)
**      and by SADB id (aalg/ealg/calg): the result is NULL or an entry that
**      matches the query; with probe it is the first matching entry when
**      the crypto API has it, and that entry is then marked available;
**      without probe only an already-available first match is returned;
**      an unknown name or NULL name returns NULL;
**   2. by index: _byidx(i) is &list[i] below the entry count, NULL from it
**      on (including huge indices);
**   3. after xfrm_probe_algs, each entry's available bit equals whether
**      the crypto API has its name, and the pfkey counts equal the number
**      of available, pfkey-supported entries. */
#include "xfrm_algo_harness.h"

static bool name_matches (const struct xfrm_algo_desc *e, const char *name)
{
  return name && (strcmp (name, e->name) == 0 || (e->compat && strcmp (name, e->compat) == 0));
}

static void test_lookup (hegel_testcase *tc)
{
  xa_reset ();
  xa_draw_present (tc);
  int kind = hegel_draw_int (tc, 0, XA_NKINDS - 1);
  int n;
  struct xfrm_algo_desc *l = xa_list (kind, &n);
  int probe = hegel_draw_bool (tc);
  /* some entries already available from an earlier probe */
  for (int i = 0; i < n; i++)
    if (hegel_draw_int (tc, 0, 3) == 0 && xa_has (kind, l[i].name))
      l[i].available = 1;

  int by = kind == XA_AEAD ? 0 : hegel_draw_int (tc, 0, 1);  /* 0 name, 1 id */
  int pick = hegel_draw_int (tc, -1, n - 1);                  /* -1: a name not in the table */
  const char *name = NULL;
  int icv = 0, id = 0;
  if (by == 0) {
    if (pick < 0)
      name = hegel_draw_bool (tc) ? NULL : "no-such-alg(x)";
    else
      name = (l[pick].compat && hegel_draw_bool (tc)) ? l[pick].compat : l[pick].name;
    if (kind == XA_AEAD)
      icv = pick >= 0 && hegel_draw_bool (tc) ? l[pick].uinfo.aead.icv_truncbits
                                              : hegel_draw_int (tc, 0, 256);
  } else {
    id = pick >= 0 ? l[pick].desc.sadb_alg_id : hegel_draw_int (tc, 0, 255);
  }

  if (by == 1)
    probe = 1;  /* the by-id lookups always probe */

  /* model: first match, then availability */
  int first = -1;
  for (int i = 0; i < n && first < 0; i++) {
    bool m = by == 1 ? l[i].desc.sadb_alg_id == id
           : kind == XA_AEAD ? (name && strcmp (name, l[i].name) == 0
                                && l[i].uinfo.aead.icv_truncbits == icv)
           : name_matches (&l[i], name);
    if (m)
      first = i;
  }
  struct xfrm_algo_desc *want = NULL;
  if (first >= 0 && (l[first].available || (probe && xa_has (kind, l[first].name))))
    want = &l[first];

  char note[160];
  snprintf (note, sizeof note, "kind %d by %s query %s/%d icv %d probe %d -> model %s", kind,
            by ? "id" : "name", name ? name : "(null)", id, icv, probe,
            want ? want->name : "NULL");
  hegel_note (tc, note);

  struct xfrm_algo_desc *got;
  if (by == 1) {
    got = kind == XA_AHASH ? xfrm_aalg_get_byid (id)
        : kind == XA_SKCIPHER ? xfrm_ealg_get_byid (id) : xfrm_calg_get_byid (id);
  } else if (kind == XA_AEAD) {
    got = xfrm_aead_get_byname (name, icv, probe);
  } else {
    got = kind == XA_AHASH ? xfrm_aalg_get_byname (name, probe)
        : kind == XA_SKCIPHER ? xfrm_ealg_get_byname (name, probe)
                              : xfrm_calg_get_byname (name, probe);
  }
  HEGEL_ASSERT (got == want, "lookup returned %s, model %s",
                got ? got->name : "NULL", want ? want->name : "NULL");
  if (got)
    HEGEL_ASSERT (got->available, "%s returned but not marked available", got->name);
}

static void test_byidx (hegel_testcase *tc)
{
  bool enc = hegel_draw_bool (tc);
  unsigned int idx = hegel_draw_bool (tc) ? (unsigned int) hegel_draw_int (tc, 0, 40)
                                          : (unsigned int) hegel_draw_u64 (tc, 0, UINT32_MAX);
  int n = enc ? ealg_entries () : aalg_entries ();
  struct xfrm_algo_desc *got = enc ? xfrm_ealg_get_byidx (idx) : xfrm_aalg_get_byidx (idx);
  if (idx < (unsigned int) n)
    HEGEL_ASSERT (got == (enc ? &ealg_list[idx] : &aalg_list[idx]), "byidx(%u) wrong entry", idx);
  else
    HEGEL_ASSERT (got == NULL, "byidx(%u) beyond %d entries returned %p", idx, n, (void *) got);
}

static void test_probe_counts (hegel_testcase *tc)
{
  xa_reset ();
  xa_draw_present (tc);
  /* stale available bits from an earlier probe must be overwritten */
  for (int k = 0; k < XA_NKINDS; k++) {
    int n;
    struct xfrm_algo_desc *l = xa_list (k, &n);
    for (int i = 0; i < n; i++)
      l[i].available = hegel_draw_bool (tc);
  }
  xfrm_probe_algs ();
  int want_auth = 0, want_enc = 0;
  for (int k = XA_AHASH; k <= XA_ACOMP; k++) {
    int n;
    struct xfrm_algo_desc *l = xa_list (k, &n);
    for (int i = 0; i < n; i++) {
      int has = xa_has (k, l[i].name);
      HEGEL_ASSERT (l[i].available == has, "after probe, %s available %d, crypto has %d",
                    l[i].name, l[i].available, has);
      if (has && l[i].pfkey_supported) {
        if (k == XA_AHASH) want_auth++;
        if (k == XA_SKCIPHER) want_enc++;
      }
    }
  }
  HEGEL_ASSERT (xfrm_count_pfkey_auth_supported () == want_auth, "auth count %d, expected %d",
                xfrm_count_pfkey_auth_supported (), want_auth);
  HEGEL_ASSERT (xfrm_count_pfkey_enc_supported () == want_enc, "enc count %d, expected %d",
                xfrm_count_pfkey_enc_supported (), want_enc);
}

int main (void)
{
  hegel_run_test_n (test_lookup, 2000);
  hegel_run_test_n (test_byidx, 500);
  hegel_run_test_n (test_probe_counts, 500);
  return 0;
}
