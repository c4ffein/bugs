/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* attr_to_script (scripts.c) builds a " -F +..." fragment into a caller's
** char[256] with strcat, for every combination of five attribute bits.
**
** Properties:
**  - robustness/boundary: never writes past the buffer. The buffer is
**    over-allocated to 512 with a known guard byte right after a declared 256
**    window; the output + NUL must stay within the first 256 bytes (what the
**    three callers -- res_sample_browse, list_scripts, add_script_option's
**    struct -- actually provide). ASan also guards the real end.
**  - contract: a fragment appears iff its bit is set, in the source's fixed
**    order; with no bits set the result is "".
** Green expected: the five fragments total 67 bytes, well under 256. The test
** documents that headroom and watches for it shrinking under future edits. */
#include "perf_repro.h"
#include "hegel_c.h"

struct frag { uint64_t in_read, in_sample; const char *text; };

static void test_attr (hegel_testcase *tc)
{
  static const struct frag frags[] = {
    { PERF_FORMAT_GROUP, 0,                       " -F +metric" },
    { 0, PERF_SAMPLE_BRANCH_STACK,                " -F +brstackinsn --xed" },
    { 0, PERF_SAMPLE_REGS_INTR,                   " -F +iregs" },
    { 0, PERF_SAMPLE_REGS_USER,                   " -F +uregs" },
    { 0, PERF_SAMPLE_PHYS_ADDR,                   " -F +phys_addr" },
  };
  enum { NF = sizeof frags / sizeof frags[0] };

  /* 256-byte window the callers give, then a guard the write must not reach */
  char *big = hegel_alloc (tc, 512);
  char *buf = big;
  buf[256] = '\x7f';

  struct perf_event_attr_min attr = { 0, 0 };
  /* also fold in unrelated high bits to prove only the five matter */
  attr.read_format = hegel_draw_u64 (tc, 0, UINT64_MAX);
  attr.sample_type = hegel_draw_u64 (tc, 0, UINT64_MAX);

  char expect[256];
  expect[0] = 0;
  for (int i = 0; i < NF; i++)
    if ((attr.read_format & frags[i].in_read) || (attr.sample_type & frags[i].in_sample))
      strcat (expect, frags[i].text);

  char note[80];
  snprintf (note, sizeof note, "read=%016llx sample=%016llx",
            (unsigned long long) attr.read_format, (unsigned long long) attr.sample_type);
  hegel_note (tc, note);

  attr_to_script (buf, &attr);

  HEGEL_ASSERT (buf[256] == '\x7f', "attr_to_script wrote at/past byte 256");
  HEGEL_ASSERT (strlen (buf) < 256, "output length %zu reached the 256-byte window", strlen (buf));
  HEGEL_ASSERT (strcmp (buf, expect) == 0, "got '%s', expected '%s'", buf, expect);
}

int main (void)
{
  hegel_run_test_n (test_attr, 1000);
  return 0;
}
