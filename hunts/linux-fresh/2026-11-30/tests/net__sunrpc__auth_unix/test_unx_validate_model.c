/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/sunrpc/auth_unix.c  unx_validate() (through unix_credops.crvalidate)
** Property:  for any reply, unx_validate agrees with a byte-wise reading of
**            the verifier: 0 exactly when two words are present, the flavor is
**            AUTH_NONE, AUTH_SYS or AUTH_SHORT, the body length is at most 400
**            and the padded body is present; -EIO otherwise.  On 0 the stream
**            points past the verifier and au_verfsize, au_rslack and au_ralign
**            all equal the number of words the verifier occupied.  On -EIO the
**            three estimates are unchanged.
** Contract:  net/sunrpc/auth.c:765 kernel-doc of rpcauth_checkverf ("%0:
**            Verifier is valid. @xdr now points past the verifier. %-EIO:
**            Verifier is corrupted or message ended early"); RFC 5531 section
**            8.2 (opaque_auth body<400>) and appendix A (the AUTH_SYS reply
**            verifier is AUTH_NONE or AUTH_SHORT); include/linux/sunrpc/auth.h:76
**            ("size of reply verifier"); users of the estimates:
**            net/sunrpc/clnt.c:1390 rpc_prepare_reply_pages (au_ralign words
**            precede the upper-layer header) and :1932 call_allocate
**            (au_rslack words of reply buffer for the verifier)
** Inputs:    untrusted: the verifier comes off the wire from the server.  A
**            reply of 3 + n words (rpc_decode_header consumes xid, direction
**            and reply status first, and rejects lengths that are not a
**            multiple of 4), all in the head kvec, in an exact-size heap
**            block.  Flavor: the three accepted ones, AUTH_GSS, a byte-swapped
**            1, or any u32.  Length: edges around 0, 4, 400 and 2^31..2^32, or
**            0..440.  Words present: the words needed give or take a few, or a
**            verifier cut inside its first two words.
** Would catch: a missing or off-by-one bound on the length; rounding the
**            body down instead of up; comparing the flavor in host order; an
**            estimate that forgets the two header words; accepting a body cut
**            short; a read past the end of the reply (ASan)
** Artifact risk: the xdr_stream is the linear model in shim/linux/sunrpc/xdr.h
**            (a reply longer than the head kvec, continuing in pages, is not
**            modelled).  unix_auth is static and shared by every AUTH_UNIX
**            client; each case starts from a fresh copy only in fork mode. */

#include "common.h"

#define REPLY_PREFIX_WORDS 3   /* xid, REPLY, MSG_ACCEPTED */
#define MAX_BODY 440           /* a little past RPC_MAX_AUTH_SIZE */

static void prop_validate_model (hegel_testcase *tc)
{
  static const u32 edge_size[] = {
    0u, 1u, 2u, 3u, 4u, 5u, 8u, 396u, 397u, 399u, 400u, 401u, 404u,
    0x7fffffffu, 0x80000000u, 0xfffffffcu, 0xfffffffdu, 0xffffffffu,
  };
  struct unx_env env;
  struct xdr_buf xb;
  struct xdr_stream xdr;
  struct rpc_cred *rc;
  struct cred *c;
  u32 flavor, size;
  size_t verf_words, total_words, total, off, i;
  unsigned int verf0, rslack0, ralign0;
  size_t avail, padded, consumed;
  int model_ret, ret;
  __be32 *p;
  u8 *reply;
  char note[160];

  unx_env_init (&env);

  /* the verifier, field by field */
  switch (hegel_draw_int (tc, 0, 5)) {
  case 0: flavor = 0; break;                                     /* AUTH_NONE */
  case 1: flavor = 1; break;                                     /* AUTH_SYS */
  case 2: flavor = 2; break;                                     /* AUTH_SHORT */
  case 3: flavor = 6; break;                                     /* RPCSEC_GSS */
  case 4: flavor = 0x01000000u; break;                           /* 1, byte-swapped */
  default: flavor = (u32) hegel_draw_u64 (tc, 0, 0xffffffffull); break;
  }
  if (hegel_draw_bool (tc))
    size = edge_size[hegel_draw_int (tc, 0, (int) (sizeof (edge_size) / sizeof (edge_size[0])) - 1)];
  else
    size = (u32) hegel_draw_int (tc, 0, MAX_BODY);

  /* how much of it arrived */
  if (hegel_draw_int (tc, 0, 9) == 0) {
    verf_words = (size_t) hegel_draw_int (tc, 0, 1);            /* cut in the header */
  } else {
    int need = (int) (((size > MAX_BODY ? MAX_BODY : size) + 3) / 4);
    int body = need + hegel_draw_int (tc, -2, 3);

    verf_words = 2 + (size_t) (body < 0 ? 0 : body);
  }
  total_words = REPLY_PREFIX_WORDS + verf_words;
  total = total_words << 2;

  snprintf (note, sizeof (note), "verifier flavor %#x, length %u, %zu of its words present",
            (unsigned int) flavor, (unsigned int) size, verf_words);
  hegel_note (tc, note);

  reply = malloc (total);
  if (reply == NULL)
    abort ();
  memset (reply, 0xEE, total);
  off = unx_put32 (reply, 0, 0x12345678u);     /* xid */
  off = unx_put32 (reply, off, 1);             /* REPLY */
  off = unx_put32 (reply, off, 0);             /* MSG_ACCEPTED */
  if (verf_words >= 1)
    off = unx_put32 (reply, off, flavor);
  if (verf_words >= 2)
    off = unx_put32 (reply, off, size);

  /* the model: read the same bytes one at a time */
  avail = total - (REPLY_PREFIX_WORDS << 2);
  padded = 0;
  consumed = 0;
  model_ret = 0;
  if (avail < 8) {
    model_ret = -EIO;
  } else {
    const u8 *v = reply + (REPLY_PREFIX_WORDS << 2);
    u32 mflavor = unx_get32 (v);
    u32 msize = unx_get32 (v + 4);

    if (mflavor != 0 && mflavor != 1 && mflavor != 2)
      model_ret = -EIO;
    else if (msize > 400)
      model_ret = -EIO;
    else {
      padded = msize;
      while (padded % 4 != 0)
        padded++;
      if (avail - 8 < padded)
        model_ret = -EIO;
      else
        consumed = 8 + padded;
    }
  }

  /* call_decode () + the start of rpc_decode_header () */
  c = unx_gen_cred (tc, 0, 2, false, NULL);
  rc = unx_env_lookup (&env, c, 0);
  HEGEL_ASSERT (rc != NULL && !IS_ERR (rc), "lookup_cred failed without an allocation failure");
  env.rqst.rq_cred = rc;

  xdr_buf_init (&xb, reply, total);
  xb.len = (unsigned int) total;
  xdr_init_decode (&xdr, &xb, (__be32 *) reply, &env.rqst);
  p = xdr_inline_decode (&xdr, REPLY_PREFIX_WORDS * sizeof (*p));
  HEGEL_ASSERT (p == (__be32 *) reply, "harness: the reply prefix did not decode");

  verf0 = env.auth->au_verfsize;
  rslack0 = env.auth->au_rslack;
  ralign0 = env.auth->au_ralign;

  ret = rc->cr_ops->crvalidate (&env.task, &xdr);

  HEGEL_ASSERT_EQ (ret, model_ret, "unx_validate against the byte-wise model (%s)", note);
  if (ret == 0) {
    size_t pos = (size_t) ((u8 *) xdr.p - reply);

    HEGEL_ASSERT_EQ (pos, (REPLY_PREFIX_WORDS << 2) + consumed,
                     "stream position after an accepted verifier (%s)", note);
    HEGEL_ASSERT_EQ (xdr.nwords, total_words - REPLY_PREFIX_WORDS - (consumed >> 2),
                     "words left in the stream after an accepted verifier");
    HEGEL_ASSERT_EQ (env.auth->au_verfsize, consumed >> 2,
                     "au_verfsize against the words the verifier occupied (%s)", note);
    HEGEL_ASSERT_EQ (env.auth->au_ralign, consumed >> 2,
                     "au_ralign against the words the verifier occupied (%s)", note);
    HEGEL_ASSERT_EQ (env.auth->au_rslack, consumed >> 2,
                     "au_rslack against the words the verifier occupied (%s)", note);
  } else {
    HEGEL_ASSERT_EQ (env.auth->au_verfsize, verf0, "a rejected verifier changed au_verfsize");
    HEGEL_ASSERT_EQ (env.auth->au_rslack, rslack0, "a rejected verifier changed au_rslack");
    HEGEL_ASSERT_EQ (env.auth->au_ralign, ralign0, "a rejected verifier changed au_ralign");
  }
  /* The reply itself is read-only to the validator. */
  for (i = off; i < total; i++)
    HEGEL_ASSERT (reply[i] == 0xEE, "unx_validate wrote to the reply at byte %zu", i);

  rc->cr_ops->crdestroy (rc);
  free (reply);
  unx_env_fini (&env);
  unx_cred_free_groups (c);
}

int main (void)
{
  hegel_run_test_n (prop_validate_model, 3000);
  return 0;
}
