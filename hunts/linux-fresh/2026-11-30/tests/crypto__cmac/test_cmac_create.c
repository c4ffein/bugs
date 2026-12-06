/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    crypto/cmac.c  cmac_create(), cmac_init_tfm(), cmac_exit_tfm()
** Property:  cmac_create either registers one well-formed instance and
**            returns 0, or returns the error of the step that failed and
**            leaves nothing behind (no allocation, no grabbed spawn, nothing
**            registered); it accepts exactly the 8- and 16-byte block
**            ciphers; a tfm's init/exit take and release exactly one child.
** Contract:  crypto/algboss.c:61 (the caller: `err = tmpl->create (tmpl,
**            param->tb)`, an instance exists afterwards only through
**            registration); crypto/shash.c:524-545 (shash_register_instance
**            does not free on failure; the creator frees with
**            shash_free_singlespawn_instance); include/crypto/algapi.h:246-251
**            (the mask from crypto_check_attr_type is what crypto_grab_*()
**            must get, with type 0); crypto/algapi.c:945-957 (instance names
**            are "tmpl(child)"); crypto/shash.c:396-428 (registration
**            rejects an alignmask, a digest over HASH_MAX_DIGESTSIZE,
**            ->export without ->import); cmac.c:183-190 (SP 800-38B defines
**            R_b for 64- and 128-bit blocks only).
** Inputs:    one scenario per case: success, or exactly one failing step
**            (attribute type check, kzalloc, the algorithm-name attribute,
**            the spawn grab, a block size other than 8/16 from 0..15, the
**            name too long or setname failing, registration), with the errno
**            drawn; child priority 0..10000, inherited-flags mask drawn.  On
**            success, crypto_spawn_cipher may then fail in init_tfm.
** Would catch: an error path that leaks the instance or leaves the child
**            algorithm grabbed; a double free on the registration failure
**            path (ASan); an error replaced by 0 or by another errno; a block
**            size the subkey code has no case for being accepted (setkey
**            would then leave K1 = CIPH_K(0) and K2 = 0); the user's
**            inherited-flags mask not reaching the child lookup; init_tfm
**            storing an ERR_PTR as the child.
** Artifact risk: every crypto-core call is a hook in shim/cmac_kapi.h that
**            follows the cited kernel function's success/failure contract;
**            the order in which cmac_create meets two failures is not
**            assumed (one failure per case). */

#include "common.h"

enum scenario {
  S_OK, S_ATTR, S_NOMEM, S_NAME_ATTR, S_GRAB, S_BAD_BLOCK, S_SETNAME, S_REGISTER, S_COUNT
};

static const int errnos[] = { -EINVAL, -ENOENT, -EAGAIN, -ENOMEM, -EINTR, -EBUSY, -EEXIST, -4095 };
#define N_ERRNOS ((int) (sizeof errnos / sizeof errnos[0]))

static int draw_errno (hegel_testcase *tc)
{
  return errnos[hegel_draw_int (tc, 0, N_ERRNOS - 1)];
}

static void test_create (hegel_testcase *tc)
{
  struct rtattr        *tb[2] = { NULL, NULL };
  int                   sc    = hegel_draw_int (tc, 0, S_COUNT - 1);
  unsigned int          bs    = hegel_draw_bool (tc) ? 16 : 8;
  int                   prio  = hegel_draw_int (tc, 0, 10000);
  u32                   mask  = 0;
  int                   want  = 0;
  int                   err;
  char                  note[96];
  char                  want_name[CRYPTO_MAX_ALG_NAME + 8];
  char                  want_driver[CRYPTO_MAX_ALG_NAME + 8];
  struct shash_instance *inst;
  struct shash_alg      *alg;

  if (hegel_draw_bool (tc)) mask |= CRYPTO_ALG_ASYNC;
  if (hegel_draw_bool (tc)) mask |= CRYPTO_ALG_NEED_FALLBACK;
  if (hegel_draw_bool (tc)) mask |= CRYPTO_ALG_ALLOCATES_MEMORY;

  if (sc == S_BAD_BLOCK) {
    /* 0..15 without 8: what a cipher can register (MAX_CIPHER_BLOCKSIZE 16) */
    bs = (unsigned int) hegel_draw_int (tc, 0, 14);
    if (bs >= 8)
      bs++;
  }

  h_hooks_reset (bs);
  hk.child_alg.cra_priority = prio;
  hk.attr_mask              = mask;

  switch (sc) {
  case S_OK:
    break;
  case S_ATTR:
    hk.attr_err = want = draw_errno (tc);
    break;
  case S_NOMEM:
    hk_slab.fail_at = 0;        /* cmac_create allocates once */
    want = -ENOMEM;
    break;
  case S_NAME_ATTR:
    /* crypto_attr_alg_name: -ENOENT without the attribute, -EINVAL malformed */
    want = hegel_draw_bool (tc) ? -ENOENT : -EINVAL;
    hk.child_name = ERR_PTR (want);
    break;
  case S_GRAB:
    hk.grab_err = want = draw_errno (tc);
    break;
  case S_BAD_BLOCK:
    want = -EINVAL;
    break;
  case S_SETNAME:
    if (hegel_draw_bool (tc)) {
      /* "cmac(" + name + ")" must fit in CRYPTO_MAX_ALG_NAME with its NUL:
      ** a child name of 122..127 characters does not. */
      int n = hegel_draw_int (tc, 122, CRYPTO_MAX_ALG_NAME - 1);

      memset (hk.child_alg.cra_name, 'a', (size_t) n);
      hk.child_alg.cra_name[n] = '\0';
      want = -ENAMETOOLONG;
    } else {
      hk.setname_err = want = draw_errno (tc);
    }
    break;
  case S_REGISTER:
    hk.register_err = want = draw_errno (tc);
    break;
  default:
    hegel_health_fail ("unknown scenario");
  }

  snprintf (note, sizeof note, "scenario=%d bs=%u prio=%d mask=%#x want=%d",
            sc, bs, prio, (unsigned int) mask, want);
  hegel_note (tc, note);

  err = cmac_create (&crypto_cmac_tmpl, tb);

  HEGEL_ASSERT_EQ (err, want, "scenario %d, child block size %u", sc, bs);

  if (want != 0) {
    HEGEL_ASSERT (hk.registered == NULL, "scenario %d failed with %d but an instance "
                  "is registered", sc, err);
    HEGEL_ASSERT_EQ (hk_slab.live, 0, "instance leaked on the error path of scenario %d", sc);
    HEGEL_ASSERT_EQ (hk.spawns_live, 0, "child algorithm still grabbed after scenario %d", sc);
    HEGEL_ASSERT_LE (hk.inst_frees, 1, "instance freed twice in scenario %d", sc);
    return;
  }

  /* ---- success: one registered instance, owned by the crypto core ---- */
  inst = hk.registered;
  HEGEL_ASSERT (inst != NULL, "cmac_create returned 0 without registering an instance");
  alg = &inst->alg;
  HEGEL_ASSERT_EQ (hk.register_calls, 1);
  HEGEL_ASSERT_EQ (hk.inst_frees, 0, "a registered instance was freed by its creator");
  HEGEL_ASSERT_EQ (hk_slab.live, 1);
  HEGEL_ASSERT_EQ (hk.spawns_live, 1);

  /* what it asked the core for */
  HEGEL_ASSERT_EQ (hk.seen_attr_type, (u32) CRYPTO_ALG_TYPE_SHASH,
                   "cmac registers a shash, so it must be asked for as one");
  HEGEL_ASSERT_EQ (hk.seen_grab_type, 0u);
  HEGEL_ASSERT_EQ (hk.seen_grab_mask, mask,
                   "the inherited-flags mask must reach crypto_grab_cipher");

  /* what it registered */
  snprintf (want_name, sizeof want_name, "cmac(%s)", hk.child_alg.cra_name);
  snprintf (want_driver, sizeof want_driver, "cmac(%s)", hk.child_alg.cra_driver_name);
  HEGEL_ASSERT_STR_EQ (alg->base.cra_name, want_name);
  HEGEL_ASSERT_STR_EQ (alg->base.cra_driver_name, want_driver);
  HEGEL_ASSERT_EQ (alg->base.cra_blocksize, bs);
  HEGEL_ASSERT_EQ (alg->digestsize, bs, "a CMAC tag is one cipher block");
  HEGEL_ASSERT_EQ (alg->base.cra_priority, prio,
                   "cmac(X) ranks as X does, so a faster X gives the preferred cmac");
  HEGEL_ASSERT_EQ (alg->base.cra_alignmask, 0u, "shash registration rejects an alignmask");
  HEGEL_ASSERT_LE (alg->digestsize, (unsigned int) HASH_MAX_DIGESTSIZE);
  HEGEL_ASSERT ((alg->export == NULL) == (alg->import == NULL),
                "->export and ->import must come together");
  HEGEL_ASSERT (alg->init != NULL && alg->update != NULL && alg->finup != NULL &&
                alg->setkey != NULL && alg->init_tfm != NULL && alg->exit_tfm != NULL,
                "a callback the shash core will call is missing");
  HEGEL_ASSERT (inst->free != NULL, "the core frees an instance through inst->free");

  /* ---- a tfm on it: init_tfm takes one child, exit_tfm gives it back ---- */
  {
    struct crypto_cipher  child;
    struct crypto_shash  *tfm = calloc (1, sizeof *tfm + alg->base.cra_ctxsize);
    int                   spawn_err = hegel_draw_bool (tc) ? draw_errno (tc) : 0;

    if (tfm == NULL)
      hegel_health_fail ("out of memory allocating the tfm");
    memset (&child, 0, sizeof child);
    child.blocksize        = bs;
    tfm->base.__crt_alg    = &alg->base;
    hk.spawn_cipher        = &child;
    hk.spawn_tfm_err       = spawn_err;

    err = alg->init_tfm (tfm);
    HEGEL_ASSERT_EQ (err, spawn_err, "init_tfm must hand back crypto_spawn_cipher's error");
    if (spawn_err == 0) {
      HEGEL_ASSERT_EQ (hk.ciphers_live, 1);
      alg->exit_tfm (tfm);
      HEGEL_ASSERT_EQ (hk.ciphers_live, 0, "exit_tfm did not free the child");
      HEGEL_ASSERT (hk.last_freed_cipher == &child,
                    "exit_tfm freed something other than the child init_tfm got");
    } else {
      /* crypto/api.c: a failed ->init_tfm means no exit is called */
      HEGEL_ASSERT_EQ (hk.ciphers_live, 0);
    }
    free (tfm);
  }

  /* ---- the core drops the instance ---- */
  inst->free (inst);
  HEGEL_ASSERT_EQ (hk_slab.live, 0, "inst->free left an allocation");
  HEGEL_ASSERT_EQ (hk.spawns_live, 0, "inst->free left the child algorithm grabbed");
}

int main (void)
{
  hegel_run_test_n (test_create, 3000);
  return 0;
}
