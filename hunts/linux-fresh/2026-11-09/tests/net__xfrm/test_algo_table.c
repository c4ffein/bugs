/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contracts of the algorithm tables in net/xfrm/xfrm_algo.c, for a drawn
** entry e of a drawn table (everything available in the crypto API):
**   - e is reachable: by name and by its compat alias the lookup returns e
**     itself (no earlier entry shadows it); for aead, name + icv bits;
**   - a pfkey-supported auth/enc/comp entry has a non-zero SADB id and the
**     by-id lookup returns e itself (af_key resolves SADB ids that way, and
**     advertises e in SADB_REGISTER replies);
**   - descriptor sanity: minbits <= maxbits for pfkey-supported auth/enc/
**     aead entries, auth icv_truncbits <= icv_fullbits, aead icv in
**     {64, 96, 128}, encr blockbits a non-zero multiple of 8 and
**     ivlen * 8 <= blockbits when the cipher has an IV. */
#include "xfrm_algo_harness.h"

static void test_entry (hegel_testcase *tc)
{
  xa_reset ();
  xa_all_present ();
  int kind = hegel_draw_int (tc, 0, XA_NKINDS - 1);
  int n;
  struct xfrm_algo_desc *l = xa_list (kind, &n);
  int i = hegel_draw_int (tc, 0, n - 1);
  struct xfrm_algo_desc *e = &l[i];
  char note[128];
  snprintf (note, sizeof note, "table %d entry %d: %s (id %u)", kind, i, e->name,
            e->desc.sadb_alg_id);
  hegel_note (tc, note);

  struct xfrm_algo_desc *byname, *bycompat = NULL, *byid = NULL;
  switch (kind) {
  case XA_AEAD:
    byname = xfrm_aead_get_byname (e->name, e->uinfo.aead.icv_truncbits, 1);
    break;
  case XA_AHASH:
    byname = xfrm_aalg_get_byname (e->name, 1);
    if (e->compat) bycompat = xfrm_aalg_get_byname (e->compat, 1);
    byid = xfrm_aalg_get_byid (e->desc.sadb_alg_id);
    break;
  case XA_SKCIPHER:
    byname = xfrm_ealg_get_byname (e->name, 1);
    if (e->compat) bycompat = xfrm_ealg_get_byname (e->compat, 1);
    byid = xfrm_ealg_get_byid (e->desc.sadb_alg_id);
    break;
  default:
    byname = xfrm_calg_get_byname (e->name, 1);
    if (e->compat) bycompat = xfrm_calg_get_byname (e->compat, 1);
    byid = xfrm_calg_get_byid (e->desc.sadb_alg_id);
    break;
  }
  HEGEL_ASSERT (byname == e, "%s: lookup by name returns %s", e->name,
                byname ? byname->name : "NULL");
  if (e->compat)
    HEGEL_ASSERT (bycompat == e, "%s: lookup by compat %s returns %s", e->name, e->compat,
                  bycompat ? bycompat->name : "NULL");

  if (kind != XA_AEAD && e->pfkey_supported) {
    HEGEL_ASSERT (e->desc.sadb_alg_id != 0, "%s is pfkey-supported with SADB id 0", e->name);
    HEGEL_ASSERT (byid == e, "%s: SADB id %u resolves to %s", e->name, e->desc.sadb_alg_id,
                  byid ? byid->name : "NULL");
  }

  if (e->pfkey_supported && kind != XA_ACOMP)
    HEGEL_ASSERT (e->desc.sadb_alg_minbits <= e->desc.sadb_alg_maxbits,
                  "%s: minbits %u > maxbits %u", e->name, e->desc.sadb_alg_minbits,
                  e->desc.sadb_alg_maxbits);
  if (kind == XA_AHASH)
    HEGEL_ASSERT (e->uinfo.auth.icv_truncbits <= e->uinfo.auth.icv_fullbits,
                  "%s: icv_truncbits %u > icv_fullbits %u", e->name,
                  e->uinfo.auth.icv_truncbits, e->uinfo.auth.icv_fullbits);
  if (kind == XA_AEAD) {
    unsigned int icv = e->uinfo.aead.icv_truncbits;
    HEGEL_ASSERT (icv == 64 || icv == 96 || icv == 128, "%s: aead icv %u bits", e->name, icv);
  }
  if (kind == XA_SKCIPHER) {
    unsigned int bb = e->uinfo.encr.blockbits;
    HEGEL_ASSERT (bb != 0 && bb % 8 == 0, "%s: blockbits %u", e->name, bb);
    if (e->desc.sadb_alg_ivlen)
      HEGEL_ASSERT ((unsigned int) e->desc.sadb_alg_ivlen * 8 <= bb || e->uinfo.encr.geniv,
                    "%s: ivlen %u bytes > block %u bits", e->name, e->desc.sadb_alg_ivlen, bb);
  }
}

int main (void)
{
  hegel_run_test_n (test_entry, 500);
  return 0;
}
