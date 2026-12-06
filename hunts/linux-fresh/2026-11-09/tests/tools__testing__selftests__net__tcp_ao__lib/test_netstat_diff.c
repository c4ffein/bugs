/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* netstat_print_diff (lib/proc.c) on two snapshots of the same file shape.
** The function walks both lists in step, prints "type name: old => new"
** for every counter whose value changed, and prints "0 => new" for a
** counter of b whose name is not the next one of a (a counter that
** appeared).  Properties:
**   values: same counters, some values changed, Tcp's MaxConn possibly
**     among them.  Exactly the changed counters are printed, with their
**     old and new values; MaxConn (signed, RFC 2012; the parser reads it
**     with PRId64 for that reason) is printed as a signed number.
**     Suspect: __netstat_print_diff tests nsb->header_name (the type,
**     "Tcp") against "MaxConn" instead of the counter's name, so MaxConn
**     -1 is printed as 18446744073709551615.
**   added: b has extra counters inserted anywhere in a type, values
**     otherwise unchanged.  Each extra counter is printed as "0 => v", the
**     rest not at all, no read outside either counters array (ASan).
**     Suspect: once j reaches nsa->counters_nr (an extra counter after a's
**     last one), the loop still reads nsa->counters[j].name, one past the
**     end of a's array. */
#include "ao_harness.h"
#include "proc.c"
#include "ao_netstat_gen.h"

AO_KCONFIG_ALL_PRESENT

static char bufa[16384], bufb[16384];

static void fmt_val (char *out, size_t cap, const char *name, uint64_t v)
{
  if (!strcmp (name, "MaxConn"))
    snprintf (out, cap, "%" PRId64, (int64_t) v);
  else
    snprintf (out, cap, "%" PRIu64, v);
}

static void check_diff (hegel_testcase *tc, bool add)
{
  struct ao_netstat a, b;
  int uniq = 0;
  bool added[AO_MAX_TYPES][AO_MAX_CNT] = { { false } };
  uint64_t oldv[AO_MAX_TYPES][AO_MAX_CNT];
  ao_draw_netstat (tc, &a, &uniq, !add, NULL);
  b = a;
  for (int i = 0; i < b.ntypes; i++) {
    struct ao_type *t = &b.t[i];
    for (int j = 0; j < t->n; j++) {
      oldv[i][j] = t->val[j];
      if (!add && hegel_draw_int (tc, 0, 2) == 0) {
        if (!strcmp (t->cname[j], "MaxConn"))
          t->val[j] = (uint64_t) (int64_t) hegel_draw_int (tc, -1, 100);
        else
          t->val[j] = hegel_draw_u64 (tc, 0, UINT64_MAX);
      }
    }
    int nins = add ? hegel_draw_int (tc, 0, 2) : 0;
    for (int k = 0; k < nins && t->n < AO_MAX_CNT; k++) {
      int p = hegel_draw_int (tc, 0, t->n);       /* t->n: after the last one */
      memmove (&t->cname[p + 1], &t->cname[p], (size_t) (t->n - p) * sizeof t->cname[0]);
      memmove (&t->val[p + 1], &t->val[p], (size_t) (t->n - p) * sizeof t->val[0]);
      memmove (&oldv[i][p + 1], &oldv[i][p], (size_t) (t->n - p) * sizeof oldv[0][0]);
      memmove (&added[i][p + 1], &added[i][p], (size_t) (t->n - p) * sizeof added[0][0]);
      ao_draw_cname (tc, t->cname[p], uniq++);
      t->val[p] = hegel_draw_u64 (tc, 1, UINT64_MAX);
      added[i][p] = true;
      oldv[i][p] = 0;
      t->n++;
    }
  }
  size_t la = ao_fmt_netstat (bufa, sizeof bufa, &a);
  size_t lb = ao_fmt_netstat (bufb, sizeof bufb, &b);
  hegel_note (tc, bufa);
  hegel_note (tc, bufb);

  struct netstat *nsa = NULL, *nsb = NULL;
  AO_TRY {
    nsa = ao_parse_netstat (NULL, bufa, la);
    nsb = ao_parse_netstat (NULL, bufb, lb);
    ao_msgs_reset ();
    netstat_print_diff (nsa, nsb);
    AO_DISARM ();
  } else {
    HEGEL_ASSERT (0, "test_error on a valid pair of snapshots: %s", ao_msgs);
  }
  hegel_note (tc, ao_msgs);

  for (int i = 0; i < b.ntypes; i++) {
    const struct ao_type *t = &b.t[i];
    for (int j = 0; j < t->n; j++) {
      char want[128], o[32], n[32], key[40];
      fmt_val (o, sizeof o, t->cname[j], oldv[i][j]);
      fmt_val (n, sizeof n, t->cname[j], t->val[j]);
      snprintf (want, sizeof want, "%s: %s => %s", t->cname[j], o, n);
      snprintf (key, sizeof key, " %s: ", t->cname[j]);
      bool changed = added[i][j] || oldv[i][j] != t->val[j];
      if (changed)
        HEGEL_ASSERT (strstr (ao_msgs, want), "%s: expected \"%s\" in the diff", t->name, want);
      else
        HEGEL_ASSERT (!strstr (ao_msgs, key), "%s: unchanged %s printed", t->name, t->cname[j]);
    }
  }
  netstat_free (nsa);
  netstat_free (nsb);
}

static void test_netstat_diff_values (hegel_testcase *tc) { check_diff (tc, false); }
static void test_netstat_diff_added (hegel_testcase *tc) { check_diff (tc, true); }

int main (void)
{
  hegel_suite *s = hegel_suite_new ();
  hegel_suite_add (s, "netstat_diff_values", test_netstat_diff_values);
  hegel_suite_add (s, "netstat_diff_added", test_netstat_diff_added);
  int rc = hegel_suite_run (s);
  hegel_suite_free (s);
  return rc;
}
