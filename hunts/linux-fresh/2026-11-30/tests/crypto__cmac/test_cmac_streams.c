/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    crypto/cmac.c  crypto_cmac_digest_init(), _update(), _finup()
** Property:  several messages hashed on ONE keyed tfm, their calls
**            interleaved in any order and each desc moved to a new address
**            between calls, each get the digest they would get alone (the
**            model's CMAC); and hashing never changes the tfm context that
**            setkey filled.
** Contract:  include/crypto/hash.h, struct shash_alg @descsize ("Size of the
**            operational state for the message digest"): all per-message
**            state is the desc context, the tfm is shared by every desc on
**            it.  crypto/shash.c:218-220 and 267-269: an algorithm without
**            ->export / ->import (cmac sets neither) has its state exported
**            and imported by memcpy of the desc context, so that state must
**            mean the same at another address.
** Inputs:    block size 8 or 16; one key of 1..32 bytes; 2..4 messages of
**            0..~6 blocks (boundary lengths half of the time); at every step
**            a drawn unfinished message makes its next legal call (an
**            ->update of drawn length, or its ->finup), after an optional
**            move of its desc.
** Would catch: finup or update xoring into the stored subkeys instead of the
**            chaining value (the first message is right, the next one on the
**            same tfm is not); chaining state kept in the tfm context, so
**            interleaved messages mix; a pointer into the desc saved in the
**            state; a message's result depending on what was hashed before.
** Artifact risk: the driver stands in for crypto/shash.c (see common.h);
**            the desc move is a memcpy of ->descsize bytes as cmac_create
**            set it, which is the core state crypto_shash_export copies
**            (the core's own partial-block buffer is not modelled: the
**            driver never buffers). */

#include "common.h"

#define MAX_STREAMS 4

static void test_streams (hegel_testcase *tc)
{
  struct cmac_env e;
  struct h_stream s[MAX_STREAMS];
  u8              got[MAX_STREAMS][16];
  unsigned int    bs     = hegel_draw_bool (tc) ? 16 : 8;
  unsigned int    keylen = (unsigned int) hegel_draw_int (tc, 1, 32);
  u8             *key    = h_draw_buf (tc, keylen);
  int             n      = hegel_draw_int (tc, 2, MAX_STREAMS);
  const u8       *msg[MAX_STREAMS] = { NULL };
  size_t          len[MAX_STREAMS] = { 0 };
  size_t          ctxsize;
  u8             *ctx_before;
  char            note[96];
  int             i, live, err;

  for (i = 0; i < n; i++) {
    len[i] = h_draw_len (tc, bs, 6);
    msg[i] = h_draw_buf (tc, len[i]);
  }
  snprintf (note, sizeof note, "bs=%u keylen=%u streams=%d len0=%zu len1=%zu",
            bs, keylen, n, len[0], len[1]);
  hegel_note (tc, note);

  h_env_open (&e, bs, toy_setkey, toy_encrypt);
  err = e.alg->setkey (e.tfm, key, keylen);
  HEGEL_ASSERT (err == 0, "setkey returned %d", err);

  ctxsize    = e.alg->base.cra_ctxsize;
  ctx_before = hegel_alloc (tc, ctxsize ? ctxsize : 1);
  memcpy (ctx_before, h_tfm_ctx (&e), ctxsize);

  for (i = 0; i < n; i++)
    h_stream_begin (&e, &s[i], msg[i], len[i]);

  live = n;
  while (live > 0) {
    /* the k-th unfinished stream makes the next call */
    int k = hegel_draw_int (tc, 0, live - 1);

    for (i = 0; i < n; i++) {
      if (s[i].done)
        continue;
      if (k-- == 0)
        break;
    }
    if (hegel_draw_bool (tc))
      s[i].d = h_desc_move (&e, s[i].d);
    h_stream_step (&e, tc, &s[i], got[i]);
    if (s[i].done)
      live--;
  }

  for (i = 0; i < n; i++) {
    u8 want[16];

    err = m_cmac (toy_setkey, toy_encrypt, bs, key, keylen, msg[i], len[i], want);
    if (err)
      hegel_health_fail ("the model could not key its cipher");
    HEGEL_ASSERT_BYTES_EQ (got[i], want, bs, "message %d of %d (len %zu, bs %u)",
                           i, n, len[i], bs);
  }

  HEGEL_ASSERT_BYTES_EQ (h_tfm_ctx (&e), ctx_before, ctxsize,
                         "hashing wrote to the tfm context (child pointer + subkeys)");

  h_env_close (&e);
  HEGEL_ASSERT_EQ (hk_slab.live, 0, "allocations left after the instance was freed");
}

int main (void)
{
  hegel_run_test_n (test_streams, 2000);
  return 0;
}
