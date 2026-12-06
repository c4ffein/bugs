/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Validation of numerical key values in an initiator's Login request
** (iscsi_check_value -> iscsi_check_numerical_value, then the acceptor's
** min/max/declarative update), against RFC 7143 section 6 / 13:
** a numerical value is a decimal constant (or 0x hex constant) and must
** lie in the key's range (MaxBurstLength, FirstBurstLength,
** MaxRecvDataSegmentLength 512..2^24-1; DefaultTime2Wait/Retain 0..3600;
** MaxOutstandingR2T, MaxConnections 1..65535; ErrorRecoveryLevel 0..2).
** For a drawn key and a drawn value string — in range, out of range
** (including values above 2^32), or a valid number followed by junk —
** the property is: decode accepts exactly the well-formed in-range
** values, and whatever is accepted leaves a negotiated value string that
** is itself a well-formed in-range number.
** Suspected red (from reading): iscsi_check_numerical_value stores
** simple_strtoul's unsigned long in an int, so 2^32 + 512 checks as 512
** and is accepted, and it never looks at the end pointer, so "8192junk"
** is accepted too; the raw string is then kept as the negotiated value
** (and echoed back to the initiator). */
#include "iscsi_params_harness.h"

struct nkey { const char *name; unsigned long long lo, hi; };
static const struct nkey g_nkeys[] = {
  { MAXBURSTLENGTH, 512, 16777215 },
  { FIRSTBURSTLENGTH, 512, 16777215 },
  { MAXRECVDATASEGMENTLENGTH, 512, 16777215 },
  { DEFAULTTIME2WAIT, 0, 3600 },
  { DEFAULTTIME2RETAIN, 0, 3600 },
  { MAXOUTSTANDINGR2T, 1, 65535 },
  { MAXCONNECTIONS, 1, 65535 },
  { ERRORRECOVERYLEVEL, 0, 2 },
};

/* well-formed RFC numerical value: decimal without leading zeros, or
** 0x followed by hex digits; value returned through *v (saturating) */
static bool well_formed (const char *s, unsigned long long *v)
{
  unsigned long long r = 0;
  bool ovf = false;
  if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
    if (!s[2])
      return false;
    for (const char *p = s + 2; *p; p++) {
      int d = hex_to_bin ((unsigned char) *p);
      if (d < 0)
        return false;
      if (__builtin_mul_overflow (r, 16, &r) || __builtin_add_overflow (r, d, &r))
        ovf = true;
    }
  } else {
    if (!s[0] || (s[0] == '0' && s[1]))
      return false;
    for (const char *p = s; *p; p++) {
      if (*p < '0' || *p > '9')
        return false;
      if (__builtin_mul_overflow (r, 10, &r) || __builtin_add_overflow (r, (unsigned) (*p - '0'), &r))
        ovf = true;
    }
  }
  *v = ovf ? ULLONG_MAX : r;
  return true;
}

static void test_numeric (hegel_testcase *tc)
{
  struct ip_login *l = ip_new_login (tc);
  const struct nkey *k = &g_nkeys[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (g_nkeys) - 1)];

  char value[64];
  unsigned long long n;
  int shape = hegel_draw_int (tc, 0, 4);
  switch (shape) {
  case 0:  n = hegel_draw_u64 (tc, k->lo, k->hi); break;                       /* in range */
  case 1:  n = hegel_draw_u64 (tc, k->hi + 1, k->hi + 100000); break;          /* just above */
  case 2:  n = (hegel_draw_u64 (tc, 1, 3) << 32) + hegel_draw_u64 (tc, k->lo, k->hi); break;
  case 3:  n = hegel_draw_u64 (tc, k->lo, k->hi); break;                       /* + junk */
  default: n = hegel_draw_u64 (tc, 0, UINT64_MAX); break;
  }
  if (hegel_draw_int (tc, 0, 4) == 0)
    snprintf (value, sizeof value, "0x%llx", n);
  else
    snprintf (value, sizeof value, "%llu", n);
  if (shape == 3) {
    static const char *const junk[] = { "junk", " ", "k", ".5", "-1", "x" };
    strncat (value, junk[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (junk) - 1)],
             sizeof value - strlen (value) - 1);
  }

  unsigned long long v = 0;
  bool good = well_formed (value, &v) && v >= k->lo && v <= k->hi;
  char note[128];
  snprintf (note, sizeof note, "%s=%s (well-formed in range: %d)", k->name, value, good);
  hegel_note (tc, note);

  struct ip_text *t = hegel_alloc (tc, sizeof *t);
  ip_text_add (t, k->name, value);
  int r = ip_decode (l, t);
  if (good) {
    HEGEL_ASSERT (r == 0, "%s=%s is valid but was refused (%d)", k->name, value, r);
  } else {
    HEGEL_ASSERT (r < 0, "%s=%s is not a valid value in %llu..%llu but was accepted",
                  k->name, value, k->lo, k->hi);
  }
  if (r == 0) {
    struct iscsi_param *p = ip_param (l, k->name);
    unsigned long long nv = 0;
    HEGEL_ASSERT (p && well_formed (p->value, &nv) && nv >= k->lo && nv <= k->hi,
                  "negotiated %s=%s is not a well-formed value in range", k->name,
                  p ? p->value : "(missing)");
  }
  ip_free_login (l);
}

int main (void)
{
  hegel_run_test_n (test_numeric, 2000);
  return 0;
}
