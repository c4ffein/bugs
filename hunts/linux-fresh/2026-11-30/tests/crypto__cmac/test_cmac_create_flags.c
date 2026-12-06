/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    crypto/cmac.c  cmac_create()  (cmac.c:200-201)
** Property:  the instance cmac_create registers carries every
**            CRYPTO_ALG_INHERITED_FLAGS bit its child cipher has: a
**            cmac(X) built on an X flagged CRYPTO_ALG_NEED_FALLBACK is
**            itself flagged CRYPTO_ALG_NEED_FALLBACK.
** Contract:  include/crypto/algapi.h:237-244: "these are the flags that
**            should always be set on the 'outer' algorithm if any 'inner'
**            algorithm has them set"; crypto/algapi.c:767-768:
**            crypto_grab_spawn() ors them into inst->alg.cra_flags when the
**            child is grabbed (cmac.c:177), which is how a template gets
**            them without code of its own.  Lookups with the flag in their
**            mask rely on it: drivers/crypto/tegra/tegra-se-aes.c:1755 asks
**            for its cmac fallback with crypto_alloc_shash (algname, 0,
**            CRYPTO_ALG_NEED_FALLBACK), i.e. "one that needs no fallback".
** Inputs:    block size 8 or 16; a child cipher with or without
**            CRYPTO_ALG_NEED_FALLBACK (the one inherited flag a single-block
**            cipher carries in tree: drivers/crypto/geode-aes.c:219-220);
**            a request mask that does not exclude that child.
** Would catch: cra_flags assigned after the grab instead of or-ed, which
**            drops what crypto_grab_spawn inherited.  From reading
**            cmac.c:200 (`inst->alg.base.cra_flags = CRYPTO_AHASH_ALG_BLOCK_ONLY
**            | CRYPTO_AHASH_ALG_FINAL_NONZERO;`, 23 lines after the grab)
**            this test is EXPECTED RED when the child needs a fallback.
** Artifact risk: crypto_grab_cipher is a hook (shim/cmac_kapi.h) that
**            reproduces the one line of crypto_grab_spawn that matters here;
**            shash_register_instance / crypto_register_instance are hooks
**            too, and the real ones do not restore inherited flags
**            (crypto/shash.c:422-478 only touches the type bits and
**            CRYPTO_ALG_REQ_VIRT; crypto/algapi.c:678-701 adds
**            CRYPTO_ALG_INSTANCE and CRYPTO_ALG_FIPS_INTERNAL), so the flags
**            seen at the registration hook are the ones the instance keeps. */

#include "common.h"

static void test_create_flags (hegel_testcase *tc)
{
  struct rtattr         *tb[2] = { NULL, NULL };
  unsigned int           bs    = hegel_draw_bool (tc) ? 16 : 8;
  int                    needs_fallback = hegel_draw_bool (tc);
  u32                    mask  = 0;
  u32                    want;
  struct shash_instance *inst;
  char                   note[96];
  int                    err;

  /* The mask names inherited flags the caller wants CLEAR.  A caller that
  ** excludes NEED_FALLBACK would not have been given this child. */
  if (!needs_fallback && hegel_draw_bool (tc))
    mask |= CRYPTO_ALG_NEED_FALLBACK;
  if (hegel_draw_bool (tc))
    mask |= CRYPTO_ALG_ASYNC;

  h_hooks_reset (bs);
  hk.attr_mask = mask;
  if (needs_fallback)
    hk.child_alg.cra_flags |= CRYPTO_ALG_NEED_FALLBACK;
  want = hk.child_alg.cra_flags & CRYPTO_ALG_INHERITED_FLAGS;

  snprintf (note, sizeof note, "bs=%u child cra_flags=%#x mask=%#x",
            bs, (unsigned int) hk.child_alg.cra_flags, (unsigned int) mask);
  hegel_note (tc, note);

  err = cmac_create (&crypto_cmac_tmpl, tb);
  HEGEL_ASSERT_EQ (err, 0, "cmac_create on a %u-byte block cipher", bs);
  inst = hk.registered;
  HEGEL_ASSERT (inst != NULL, "cmac_create returned 0 without registering an instance");

  HEGEL_ASSERT_EQ (inst->alg.base.cra_flags & want, want,
                   "inherited flags of the child missing on cmac(child): "
                   "instance cra_flags %#x, child cra_flags %#x",
                   (unsigned int) inst->alg.base.cra_flags,
                   (unsigned int) hk.child_alg.cra_flags);

  inst->free (inst);
  HEGEL_ASSERT_EQ (hk_slab.live, 0, "inst->free left an allocation");
}

int main (void)
{
  hegel_run_test_n (test_create_flags, 200);
  return 0;
}
