/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Byte-order helpers of the ECDH path (hpre_crypto.c).
**  - hpre_key_to_big_end(data, len) reverses data[0, len) in place, any len (odd, 0),
**    and touches nothing else; applying it twice is the identity.
**  - fill_curve_param(addr, digits, cur_sz, ndigits) writes the number held in
**    ndigits little-endian u64 digits as cur_sz big-endian bytes at addr, for every
**    cur_sz with (ndigits-1)*8 < cur_sz <= ndigits*8 (the shapes the driver uses:
**    24/32/48 bytes; 66 bytes for P-521), and writes nothing past addr + cur_sz. */
#include "hpre_harness.h"

static void
test_reverse (hegel_testcase *tc)
{
  int len = HEGEL_DRAW_INT (0, 80);
  u8 orig[96], buf[96];
  hegel_draw_bytes (tc, 96, 96, orig, 96);
  memcpy (buf, orig, 96);

  hpre_key_to_big_end (buf, len);
  for (int i = 0; i < len; i++)
    HEGEL_ASSERT (buf[i] == orig[len - 1 - i], "len %d: byte %d not reversed", len, i);
  for (int i = len; i < 96; i++)
    HEGEL_ASSERT (buf[i] == orig[i], "len %d: byte %d beyond len changed", len, i);
  hpre_key_to_big_end (buf, len);
  HEGEL_ASSERT (memcmp (buf, orig, 96) == 0, "len %d: reversing twice is not identity", len);
}

static void
test_fill_curve_param (hegel_testcase *tc)
{
  unsigned int ndigits = (unsigned int) HEGEL_DRAW_INT (1, 9);
  unsigned int cur_sz = (ndigits - 1) * 8 + (unsigned int) HEGEL_DRAW_INT (1, 8);
  u64 digits[9];
  for (unsigned int i = 0; i < ndigits; i++)
    digits[i] = HEGEL_DRAW_U64 ();

  enum { CANARY = 16 };
  u8 out[72 + CANARY], want[72];
  memset (out, 0xEE, sizeof out);
  model_be_from_digits (want, cur_sz, digits, ndigits);

  char msg[80];
  snprintf (msg, sizeof msg, "ndigits=%u cur_sz=%u", ndigits, cur_sz);
  hegel_note (tc, msg);

  fill_curve_param (out, digits, cur_sz, (u8) ndigits);

  note_hex (tc, "got ", out, cur_sz);
  note_hex (tc, "want", want, cur_sz);
  HEGEL_ASSERT (memcmp (out, want, cur_sz) == 0, "big-endian encoding differs");
  for (unsigned int i = cur_sz; i < cur_sz + CANARY; i++)
    HEGEL_ASSERT (out[i] == 0xEE, "byte %u past cur_sz written", i - cur_sz);
}

int
main (void)
{
  hegel_suite *s = hegel_suite_new ();
  hegel_suite_add (s, "key_to_big_end", test_reverse);
  hegel_suite_add (s, "fill_curve_param", test_fill_curve_param);
  int rc = hegel_suite_run (s);
  hegel_suite_free (s);
  return rc;
}
