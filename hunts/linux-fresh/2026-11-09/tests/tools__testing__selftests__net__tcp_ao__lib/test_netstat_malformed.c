/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Robustness of netstat_read_type (lib/proc.c) on netstat-format text
** that is off by one detail.  The function's own answer to bad input is
** test_error ("Unexpected netstat format", "fscanf(...)"), which exits;
** here exit is trapped, so a run either parses or reports -- it must not
** write or read outside its buffers (ASan) or do undefined pointer
** arithmetic (UBSan).  Mutations of a valid one- or two-type file:
**   0  the values line names a longer type than the names line
**      ("Ip: ..." / "IpExt: ...").  Suspect: fscanf("%[^ :]") stores the
**      values line's type into header_name, a strndup() of the names
**      line's type, before the ':' check -- a heap overflow.
**   1  a type with no counters ("Ip:\nIp:\n").  Suspect: with no space in
**      the line, strchr(line, ' ') + 1 is NULL + 1.
**   2  one value missing, 3 a non-numeric value, 4 the final newline
**      missing, 5 the values line missing: all must end in test_error. */
#include "ao_harness.h"
#include "proc.c"
#include "ao_netstat_gen.h"

AO_KCONFIG_ALL_PRESENT

static char buf[16384];

static void test_netstat_malformed (hegel_testcase *tc)
{
  struct ao_netstat m;
  int uniq = 0;
  ao_draw_netstat (tc, &m, &uniq, false, NULL);
  int victim = hegel_draw_int (tc, 0, m.ntypes - 1);
  int mut = hegel_draw_int (tc, 0, 5);
  /* everything before the victim type, well formed */
  struct ao_netstat pre = m;
  pre.ntypes = victim;
  size_t o = ao_fmt_netstat (buf, sizeof buf, &pre);
  const struct ao_type *t = &m.t[victim];
  char vname[40];
  snprintf (vname, sizeof vname, "%s%s", t->name, mut == 0 ? "Extended" : "");
  int nnames = mut == 1 ? 0 : t->n;
  int nvals = mut == 1 ? 0 : mut == 2 ? t->n - 1 : t->n;

  o += (size_t) snprintf (buf + o, sizeof buf - o, "%s:", t->name);
  for (int j = 0; j < nnames; j++)
    o += (size_t) snprintf (buf + o, sizeof buf - o, " %s", t->cname[j]);
  o += (size_t) snprintf (buf + o, sizeof buf - o, "\n");
  if (mut != 5) {
    o += (size_t) snprintf (buf + o, sizeof buf - o, "%s:", vname);
    for (int j = 0; j < nvals; j++) {
      if (mut == 3 && j == nvals - 1)
        o += (size_t) snprintf (buf + o, sizeof buf - o, " x%" PRIu64, t->val[j]);
      else
        o += (size_t) snprintf (buf + o, sizeof buf - o, " %" PRIu64, t->val[j]);
    }
    if (mut != 4)
      o += (size_t) snprintf (buf + o, sizeof buf - o, "\n");
  }
  hegel_note (tc, buf);

  struct netstat *volatile ns = NULL;
  bool reported = false;
  AO_TRY {
    ns = ao_parse_netstat (NULL, buf, o);
    AO_DISARM ();
  } else {
    reported = true;
  }
  if (mut >= 2)
    HEGEL_ASSERT (reported, "mutation %d parsed without test_error", mut);
  if (!reported)
    netstat_free (ns);
}

int main (void)
{
  hegel_run_test_n (test_netstat_malformed, 1000);
  return 0;
}
