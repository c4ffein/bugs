/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hpre_rsa_drop_leading_zeros and hpre_crt_para_get (hpre_crypto.c), against a model.
**  - drop_leading_zeros advances past exactly the leading 0x00 bytes (all of them for
**    an all-zero value, leaving len 0) and never reads past len.
**  - crt_para_get(para, para_sz, raw, raw_sz): -EINVAL iff the stripped length is 0 or
**    > para_sz; otherwise the stripped value lands right-aligned in para[0, para_sz)
**    and no byte of para outside its last `len` bytes, nor anything past para_sz, is
**    written. */
#include "hpre_harness.h"

static void
test_drop_zeros (hegel_testcase *tc)
{
  int len = HEGEL_DRAW_INT (0, 64);
  u8 *raw = malloc (len ? len : 1);       /* exact size: ASan catches an over-read */
  int nz = HEGEL_DRAW_INT (0, len);       /* leading zeros */
  for (int i = 0; i < len; i++)
    raw[i] = i < nz ? 0 : (u8) HEGEL_DRAW_INT (i == nz ? 1 : 0, 255);
  note_hex (tc, "raw", raw, len);

  const char *ptr = (const char *) raw;
  size_t l = len;
  hpre_rsa_drop_leading_zeros (&ptr, &l);

  HEGEL_ASSERT (ptr == (const char *) raw + nz, "advanced %td bytes, expected %d",
                ptr - (const char *) raw, nz);
  HEGEL_ASSERT (l == (size_t) (len - nz), "len %zu, expected %d", l, len - nz);
  free (raw);
}

static void
test_crt_para_get (hegel_testcase *tc)
{
  int para_sz = HEGEL_DRAW_INT (0, 64);
  int raw_sz = HEGEL_DRAW_INT (0, 80);
  int nz = HEGEL_DRAW_INT (0, raw_sz);
  u8 *raw = malloc (raw_sz ? raw_sz : 1);
  for (int i = 0; i < raw_sz; i++)
    raw[i] = i < nz ? 0 : (u8) HEGEL_DRAW_INT (i == nz ? 1 : 0, 255);
  int stripped = raw_sz - nz;

  enum { CANARY = 16 };
  u8 *para = malloc (para_sz + CANARY);
  memset (para, 0xEE, para_sz + CANARY);

  char msg[120];
  snprintf (msg, sizeof msg, "para_sz=%d raw_sz=%d leading_zeros=%d", para_sz, raw_sz, nz);
  hegel_note (tc, msg);

  int ret = hpre_crt_para_get ((char *) para, para_sz, (const char *) raw, raw_sz);

  int want_err = stripped == 0 || stripped > para_sz;
  HEGEL_ASSERT ((ret == -EINVAL) == want_err && (ret == 0) == !want_err,
                "returned %d, expected %s", ret, want_err ? "-EINVAL" : "0");
  for (int i = para_sz; i < para_sz + CANARY; i++)
    HEGEL_ASSERT (para[i] == 0xEE, "byte %d past para_sz written", i - para_sz);
  if (!want_err) {
    HEGEL_ASSERT (memcmp (para + para_sz - stripped, raw + nz, stripped) == 0,
                  "value not right-aligned in para");
    for (int i = 0; i < para_sz - stripped; i++)
      HEGEL_ASSERT (para[i] == 0xEE, "padding byte %d written (caller pre-zeroes it)", i);
  } else {
    for (int i = 0; i < para_sz; i++)
      HEGEL_ASSERT (para[i] == 0xEE, "para written on the error path");
  }
  free (para);
  free (raw);
}

int
main (void)
{
  hegel_suite *s = hegel_suite_new ();
  hegel_suite_add (s, "drop_leading_zeros", test_drop_zeros);
  hegel_suite_add (s, "crt_para_get", test_crt_para_get);
  int rc = hegel_suite_run (s);
  hegel_suite_free (s);
  return rc;
}
