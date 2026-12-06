/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* chap_base64_decode (static in iscsi_target_auth.c; CHAP_R and CHAP_C
** with the 0b prefix):
**   1. round trip: the standard base64 encoding of drawn bytes (with or
**      without '=' padding) decodes to exactly those bytes;
**   2. bounds: on any string over the base64 alphabet plus '=' and junk,
**      the decoder writes at most floor(6 * n / 8) bytes for n characters
**      before the first '=' (the output buffer is exactly that big, ASan),
**      returns that count or a negative error, and never more than
**      digest_size bytes when chap_server_compute_hash's length guard
**      (r_len <= DIV_ROUND_UP(digest_size * 4, 3)) passes — the guard the
**      CHAP_R path relies on to fit the digest buffer. */
#include "iscsi_auth_harness.h"

static const char g_b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static size_t encode (const u8 *in, size_t n, char *out, bool pad)
{
  size_t o = 0;
  for (size_t i = 0; i < n; i += 3) {
    u32 v = (u32) in[i] << 16;
    if (i + 1 < n) v |= (u32) in[i + 1] << 8;
    if (i + 2 < n) v |= in[i + 2];
    out[o++] = g_b64[(v >> 18) & 63];
    out[o++] = g_b64[(v >> 12) & 63];
    if (i + 1 < n) out[o++] = g_b64[(v >> 6) & 63];
    else if (pad) out[o++] = '=';
    if (i + 2 < n) out[o++] = g_b64[v & 63];
    else if (pad) out[o++] = '=';
  }
  out[o] = '\0';
  return o;
}

static void test_roundtrip (hegel_testcase *tc)
{
  u8 in[96];
  int n = hegel_draw_bytes (tc, 0, 96, in, sizeof in);
  bool pad = hegel_draw_bool (tc);
  char *s = malloc (4 * ((size_t) n / 3 + 1) + 1);
  size_t sl = encode (in, (size_t) n, s, pad);
  u8 *out = malloc ((size_t) n ? (size_t) n : 1);
  int r = chap_base64_decode (out, s, sl);
  HEGEL_ASSERT (r == n, "decode of %d bytes (\"%s\") returned %d", n, s, r);
  HEGEL_ASSERT (r < 0 || memcmp (out, in, (size_t) n) == 0, "decoded bytes differ for \"%s\"", s);
  free (s);
  free (out);
}

static void test_bounds (hegel_testcase *tc)
{
  static const char extra[] = "=*-_ .\x80";
  char src[200];
  int n = hegel_draw_int (tc, 0, 199);
  for (int i = 0; i < n; i++)
    src[i] = hegel_draw_int (tc, 0, 9) == 0 ? extra[hegel_draw_int (tc, 0, (int) sizeof extra - 2)]
                                            : g_b64[hegel_draw_int (tc, 0, 63)];
  src[n] = '\0';
  size_t before_eq = strcspn (src, "=");
  size_t cap = before_eq * 6 / 8;
  u8 *dst = malloc (cap ? cap : 1);
  char *heap_src = malloc ((size_t) n + 1);
  memcpy (heap_src, src, (size_t) n + 1);
  int r = chap_base64_decode (dst, heap_src, (size_t) n);
  HEGEL_ASSERT (r < 0 || (size_t) r <= cap, "decoded %d bytes from %zu chars (cap %zu)", r,
                before_eq, cap);

  static const unsigned int digests[] = { MD5_DIGEST_SIZE, SHA1_DIGEST_SIZE, SHA256_DIGEST_SIZE };
  for (size_t d = 0; d < ARRAY_SIZE (digests); d++) {
    size_t r_len = (size_t) n;
    while (r_len > 0 && src[r_len - 1] == '=')
      r_len--;
    if (r_len <= DIV_ROUND_UP (digests[d] * 4, 3))
      HEGEL_ASSERT (r < 0 || (unsigned int) r <= digests[d],
                    "guard passed for digest %u but decode yields %d bytes", digests[d], r);
  }
  free (dst);
  free (heap_src);
}

int main (void)
{
  hegel_run_test_n (test_roundtrip, 1000);
  hegel_run_test_n (test_bounds, 2000);
  return 0;
}
