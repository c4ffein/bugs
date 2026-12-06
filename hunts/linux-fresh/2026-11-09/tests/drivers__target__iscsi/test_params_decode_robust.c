/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Robustness of the Login text path on arbitrary initiator payloads:
** iscsi_decode_text_input over a drawn byte string (built from fragments
** that look like keys, values, '=', ',' and NULs, plus raw bytes), in the
** security or operational phase, then iscsi_encode_text_output into a
** response buffer of drawn size (the real one is MAX_KEY_VALUE_PAIRS).
** Properties: no read or write outside the exact-size PDU copy or the
** response buffer (ASan), decode returns -1, 0 or 1 (1 only in the
** security phase), encode returns 0 or -1, and on success the response
** is well-formed NUL-terminated key=value records totalling *length bytes,
** never more than the buffer, and every NotUnderstood answer names a key
** of at most KEY_MAXLEN - 1 characters.  Allocation failures are injected
** at a drawn point (kmalloc/kzalloc return NULL) on some cases. */
#include "iscsi_params_harness.h"

static const char *const g_frag[] = {
  "MaxBurstLength", "FirstBurstLength", "HeaderDigest", "DataDigest", "InitialR2T",
  "ImmediateData", "MaxRecvDataSegmentLength", "ErrorRecoveryLevel", "SessionType",
  "TargetName", "InitiatorName", "AuthMethod", "CHAP_A", "IFMarkInt", "X-com.example",
  "Yes", "No", "None", "CRC32C", "Reject", "Irrelevant", "NotUnderstood", "Normal",
  "Discovery", "0", "1", "512", "65536", "4294967808", "0x200", "=", ",", "",
};

static int g_bad_key;
static void on_rec (const char *key, const char *value, void *ctx)
{
  (void) ctx;
  if (!strcmp (value, NOTUNDERSTOOD) && strlen (key) >= KEY_MAXLEN)
    g_bad_key = 1;
}

static void test_robust (hegel_testcase *tc)
{
  struct ip_login *l = ip_new_login (tc);
  struct ip_text *t = hegel_alloc (tc, sizeof *t);
  int pieces = hegel_draw_int (tc, 0, 40);
  for (int i = 0; i < pieces && t->len < 4000; i++) {
    int kind = hegel_draw_int (tc, 0, 5);
    if (kind == 0) {
      t->buf[t->len++] = '\0';
    } else if (kind == 1) {
      uint8_t raw[24];
      int n = hegel_draw_bytes (tc, 1, 24, raw, sizeof raw);
      memcpy (t->buf + t->len, raw, (size_t) n);
      t->len += (u32) n;
    } else if (kind == 2) {
      int n = hegel_draw_int (tc, 60, 300);  /* long key or value */
      memset (t->buf + t->len, 'A' + hegel_draw_int (tc, 0, 25), (size_t) n);
      t->len += (u32) n;
    } else {
      const char *f = g_frag[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (g_frag) - 1)];
      memcpy (t->buf + t->len, f, strlen (f));
      t->len += (u32) strlen (f);
    }
  }
  bool security = hegel_draw_bool (tc);
  u8 phase = security ? (PHASE_SECURITY | PHASE_DECLARATIVE) : (PHASE_OPERATIONAL | PHASE_DECLARATIVE);
  if (hegel_draw_int (tc, 0, 4) == 0)
    ishim_fail_alloc_at = hegel_draw_int (tc, 0, 40);
  ishim_alloc_count = 0;

  char note[96];
  snprintf (note, sizeof note, "payload %u bytes, %s phase, alloc fail at %d", t->len,
            security ? "security" : "operational", ishim_fail_alloc_at);
  hegel_note (tc, note);

  char *pdu = malloc (t->len ? t->len : 1);
  memcpy (pdu, t->buf, t->len);
  int r = iscsi_decode_text_input (phase, SENDER_INITIATOR | SENDER_RECEIVER, pdu, t->len, &l->conn);
  free (pdu);
  HEGEL_ASSERT (r == -1 || r == 0 || r == 1 || r == -ENOMEM, "decode returned %d", r);
  HEGEL_ASSERT (r != 1 || security, "decode reported an auth key outside the security phase");
  if (r != 0) {
    /* the login is dropped (or goes to CHAP) here: nego.c never encodes */
    ishim_fail_alloc_at = -1;
    ip_free_login (l);
    return;
  }

  u32 size = hegel_draw_bool (tc) ? MAX_KEY_VALUE_PAIRS : (u32) hegel_draw_int (tc, 0, 600);
  u32 start = size ? (u32) hegel_draw_int (tc, 0, (int) (size < 64 ? size : 64)) : 0;
  char *rsp = malloc (size ? size : 1);
  memset (rsp, 0, size ? size : 1);
  u32 len = start;
  int e = iscsi_encode_text_output (phase, SENDER_TARGET, rsp, &len, size, l->pl, hegel_draw_bool (tc));
  HEGEL_ASSERT (e == 0 || e == -1, "encode returned %d", e);
  if (e == 0) {
    HEGEL_ASSERT (len <= size, "encode wrote %u bytes into a %u-byte buffer", len, size);
    g_bad_key = 0;
    HEGEL_ASSERT (ip_walk (rsp + start, len - start, on_rec, NULL), "malformed response text");
    HEGEL_ASSERT (!g_bad_key, "NotUnderstood answer with a key of KEY_MAXLEN or more");
    HEGEL_ASSERT (list_empty (&l->pl->extra_response_list), "extra responses not released by encode");
  }
  free (rsp);
  ishim_fail_alloc_at = -1;
  ip_free_login (l);
}

int main (void)
{
  hegel_run_test_n (test_robust, 2000);
  return 0;
}
