/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Round trip of lib/proc.c's /proc/net parsers.  Two netstat-format files
** (as /proc/net/netstat and /proc/net/snmp: "Type: name ...\nType: val
** ...\n" pairs, a type possibly appearing in both, Tcp's MaxConn signed)
** and one snmp6-format file ("Name<ws>value\n") are generated, then parsed
** with netstat_read()'s own sequence of netstat_read_type / snmp6_read
** calls over fmemopen'd buffers.  Property: netstat_get returns every
** generated counter's value (MaxConn as its two's-complement u64) with
** not_found false, an absent name gives 0 with not_found true, the input
** never reaches test_error, and netstat_free releases it all (ASan). */
#include "ao_harness.h"
#include "proc.c"
#include "ao_netstat_gen.h"

AO_KCONFIG_ALL_PRESENT

static char buf1[16384], buf2[16384], buf6[16384];

static void check_parse (hegel_testcase *tc, bool shared)
{
  struct ao_netstat a, b;
  int uniq = 0;
  ao_draw_netstat (tc, &a, &uniq, true, NULL);
  ao_draw_netstat (tc, &b, &uniq, false, shared ? NULL : &a);
  if (shared) {
    /* the second file extends one of the first file's types */
    int k = hegel_draw_int (tc, 0, a.ntypes - 1);
    bool present = false;
    for (int i = 0; i < b.ntypes; i++)
      present |= !strcmp (b.t[i].name, a.t[k].name);
    if (!present)
      snprintf (b.t[hegel_draw_int (tc, 0, b.ntypes - 1)].name, sizeof b.t[0].name, "%s",
                a.t[k].name);
  }
  int n6 = hegel_draw_int (tc, 0, 20);
  char names6[20][24];
  uint64_t vals6[20];
  size_t l6 = 0;
  for (int i = 0; i < n6; i++) {
    ao_draw_cname (tc, names6[i], uniq++);
    vals6[i] = hegel_draw_u64 (tc, 0, UINT64_MAX);
    l6 += (size_t) snprintf (buf6 + l6, sizeof buf6 - l6, "%-32s%s%" PRIu64 "\n", names6[i],
                             hegel_draw_int (tc, 0, 1) ? "\t" : " ", vals6[i]);
  }
  size_t l1 = ao_fmt_netstat (buf1, sizeof buf1, &a);
  size_t l2 = ao_fmt_netstat (buf2, sizeof buf2, &b);
  hegel_note (tc, buf1);
  hegel_note (tc, buf2);

  struct netstat *ns = NULL;
  AO_TRY {
    ns = ao_parse_netstat (ns, buf1, l1);
    ns = ao_parse_netstat (ns, buf2, l2);
    ns = ao_parse_snmp6 (ns, buf6, l6);
    AO_DISARM ();
  } else {
    HEGEL_ASSERT (0, "well-formed input hit test_error: %s", ao_msgs);
  }

  bool nf = true;
  for (int i = 0; i < a.ntypes + b.ntypes; i++) {
    const struct ao_type *t = i < a.ntypes ? &a.t[i] : &b.t[i - a.ntypes];
    for (int j = 0; j < t->n; j++) {
      uint64_t v = netstat_get (ns, t->cname[j], &nf);
      HEGEL_ASSERT (!nf, "%s: %s not found", t->name, t->cname[j]);
      HEGEL_ASSERT (v == t->val[j], "%s: %s = %" PRIu64 ", file says %" PRIu64, t->name,
                    t->cname[j], v, t->val[j]);
    }
  }
  for (int i = 0; i < n6; i++) {
    uint64_t v = netstat_get (ns, names6[i], &nf);
    HEGEL_ASSERT (!nf && v == vals6[i], "snmp6 %s = %" PRIu64 " (nf %d), file says %" PRIu64,
                  names6[i], v, nf, vals6[i]);
  }
  uint64_t v = netstat_get (ns, "NoSuchCounter_", &nf);
  HEGEL_ASSERT (nf && v == 0, "absent counter: %" PRIu64 ", not_found %d", v, nf);
  netstat_free (ns);
}

/* netstat and snmp with disjoint type names, as on a real kernel */
static void test_netstat_parse_disjoint (hegel_testcase *tc) { check_parse (tc, false); }

/* snmp extends a type netstat already had: netstat_read_type's lookup_get
** path that reuses an existing struct netstat.  Suspect: it then does
** `*dest = type`, making the reused (older, deeper) entry the list head
** and dropping every type created after it -- their counters are no
** longer found and leak. */
static void test_netstat_parse_shared_type (hegel_testcase *tc) { check_parse (tc, true); }

int main (void)
{
  hegel_suite *s = hegel_suite_new ();
  hegel_suite_add (s, "netstat_parse_disjoint", test_netstat_parse_disjoint);
  hegel_suite_add (s, "netstat_parse_shared_type", test_netstat_parse_shared_type);
  int rc = hegel_suite_run (s);
  hegel_suite_free (s);
  return rc;
}
