/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* First CHAP step on the target (chap_main_loop with no CHAP state ->
** chap_server_open -> chap_check_algorithm, chap_gen_challenge):
**   1. algorithm choice: for "CHAP_A=<t1>,<t2>,..." with drawn tokens
**      (supported ids 5 MD5, 6 SHA1, 7 SHA256, 8 SHA3-256, unsupported
**      numbers, junk, empty), the chosen digest is the first token that is
**      a plain decimal supported id (MD5 skipped under FIPS); none -> the
**      login step fails (return 2) and no CHAP state is left behind;
**      a key other than CHAP_A fails the same way;
**   2. without NAF_USERID_SET and NAF_PASSWORD_SET the step fails;
**   3. on success (return 0) the reply is exactly
**      "CHAP_A=<id>\0CHAP_I=<n>\0CHAP_C=0x<2*digest_size hex digits>\0",
**      *out_len counts those bytes, CHAP_I is the portal group's identifier
**      (which then advances by one, mod 256), the challenge is
**      digest_size random bytes and the hex string encodes them. */
#include "iscsi_auth_harness.h"

static const char *const g_tok[] = {
  "5", "6", "7", "8", "1", "2", "4", "9", "0", "-5", "abc", "", "5x", "+6", "07", "99999999999999999999",
};

static int model_pick (const char *const *toks, int n, bool fips)
{
  for (int i = 0; i < n; i++) {
    const char *t = toks[i];
    long v;
    /* kernel kstrtol base 10: optional sign, digits, nothing else */
    if (kstrtol (t, 10, &v) != 0)
      continue;
    if (fips && v == CHAP_DIGEST_MD5)
      continue;
    if (v == 5 || v == 6 || v == 7 || v == 8)
      return (int) v;
  }
  return CHAP_DIGEST_UNKNOWN;
}

static void test_open (hegel_testcase *tc)
{
  g_tc = tc;
  fips_enabled = hegel_draw_int (tc, 0, 3) == 0;
  int n = hegel_draw_int (tc, 1, 5);
  const char *toks[5];
  char in[256];
  bool good_key = hegel_draw_int (tc, 0, 7) != 0;
  int len = snprintf (in, sizeof in, "%s=", good_key ? "CHAP_A" : "CHAP_X");
  for (int i = 0; i < n; i++) {
    toks[i] = g_tok[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (g_tok) - 1)];
    len += snprintf (in + len, sizeof in - (size_t) len, "%s%s", i ? "," : "", toks[i]);
  }
  int want = good_key ? model_pick (toks, n, fips_enabled) : CHAP_DIGEST_UNKNOWN;

  struct iscsi_portal_group tpg = { .tpg_chap_id = (u8) hegel_draw_int (tc, 0, 255) };
  u8 id0 = tpg.tpg_chap_id;
  struct iscsit_conn conn = { .tpg = &tpg };
  struct iscsi_node_auth *auth = calloc (1, sizeof *auth);
  bool creds = hegel_draw_int (tc, 0, 5) != 0;
  auth->naf_flags = creds ? (NAF_USERID_SET | NAF_PASSWORD_SET)
                          : (enum naf_flags_table) hegel_draw_int (tc, 0, 1);
  strcpy (auth->userid, "user");
  strcpy (auth->password, "secret-password");

  char note[300];
  snprintf (note, sizeof note, "in \"%s\" fips %d creds %d -> model %d", in, fips_enabled, creds, want);
  hegel_note (tc, note);

  char *out = calloc (1, MAX_KEY_VALUE_PAIRS);
  char *intext = malloc ((size_t) len + 1);
  memcpy (intext, in, (size_t) len + 1);
  int in_len = len, out_len = 0;
  u32 r = chap_main_loop (&conn, auth, intext, out, &in_len, &out_len);

  if (!creds || want == CHAP_DIGEST_UNKNOWN) {
    HEGEL_ASSERT (r == 2, "expected failure, chap_main_loop returned %u", r);
    HEGEL_ASSERT (conn.auth_protocol == NULL, "failed CHAP_A left CHAP state behind");
    goto out;
  }
  HEGEL_ASSERT (r == 0, "chap_main_loop returned %u for a supported CHAP_A", r);
  struct iscsi_chap *chap = conn.auth_protocol;
  HEGEL_ASSERT (chap && chap->digest_type == want, "digest %d chosen, model %d",
                chap ? chap->digest_type : -1, want);
  HEGEL_ASSERT (chap->challenge_len == chap->digest_size && chap->digest_size <= MAX_CHAP_CHALLENGE_LEN,
                "challenge_len %u digest_size %u", chap->challenge_len, chap->digest_size);
  HEGEL_ASSERT (tpg.tpg_chap_id == (u8) (id0 + 1), "tpg_chap_id did not advance");

  char expect[200];
  int el = snprintf (expect, sizeof expect, "CHAP_A=%d", want) + 1;
  el += snprintf (expect + el, sizeof expect - (size_t) el, "CHAP_I=%d", id0) + 1;
  el += snprintf (expect + el, sizeof expect - (size_t) el, "CHAP_C=0x");
  for (unsigned int i = 0; i < chap->challenge_len; i++)
    el += snprintf (expect + el, sizeof expect - (size_t) el, "%02x", chap->challenge[i]);
  el += 1;
  HEGEL_ASSERT (out_len == el, "reply length %d, expected %d", out_len, el);
  HEGEL_ASSERT (memcmp (out, expect, (size_t) el) == 0, "reply text differs from the expected records");
  free (conn.auth_protocol);
out:
  free (out);
  free (intext);
  free (auth);
  g_tc = NULL;
}

int main (void)
{
  hegel_run_test_n (test_open, 1000);
  return 0;
}
