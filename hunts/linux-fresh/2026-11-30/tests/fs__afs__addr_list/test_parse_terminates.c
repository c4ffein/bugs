/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/afs/addr_list.c  afs_parse_text_addrs()
** Property:  the call returns for an address list with EMPTY elements (a
**            delimiter first, or two delimiters in a row); what it returns
**            is the list of the non-empty elements or -EINVAL, and nothing
**            stays allocated
** Contract:  the function reads the text twice.  The extraction pass skips
**            an empty element (addr_list.c:161-164, "if (*p == delim)
**            { p++; continue; }"), so empty elements are part of the
**            grammar it implements; the counting pass (addr_list.c:113-114)
**            has the same test with `continue` alone, and `continue` in a
**            do-while goes to "while (p < end)" with p unchanged.  Callers:
**            fs/afs/cell.c:181 (the address part of a line written to
**            /proc/fs/afs/cells or of the rootcell= parameter, delimiter
**            ':'), addr_list.c:271 (the DNS upcall's answer, delimiter ',')
** Inputs:    1..3 well-formed elements from a fixed menu (IPv4, [IPv4],
**            IPv4+port, [IPv6], [IPv6]+port, bare IPv6 with ','), 0..2
**            extra delimiters before each and 0..2 after the last;
**            NUL-terminated as both callers do; delimiter ',' or ':' (with
**            ':' the first element is IPv4: without a '.' in the text the
**            function switches to ',', addr_list.c:103).  A menu, not drawn
**            addresses: the property does not depend on address values
**            (test_parse_roundtrip.c covers those), and every replay of a
**            hang costs the whole timeout, so the case is kept to a dozen
**            draws
** Would catch: a pass over the text that does not advance on some byte (the
**            counting pass on a delimiter); the two passes disagreeing on
**            what an empty element is
** Artifact risk: a hang is seen as the 300 ms per-case timeout; an honest
**            case is a fork and a dozen draws (milliseconds, ASan
**            included).  On a machine slow enough to take 300 ms for that,
**            raise it with HEGEL_C_TIMEOUT_MS. */
#include "hegel_c.h"
#include "common.h"

#define NTOK 3

static const struct {
  const char *        text;
  struct t_addr       addr;                   /* with the port in effect */
} menu[] = {
  { "1.2.3.4",          { 0, { 1, 2, 3, 4 },      AFS_VL_PORT } },
  { "[10.0.0.1]",       { 0, { 10, 0, 0, 1 },     AFS_VL_PORT } },
  { "192.168.0.9+7001", { 0, { 192, 168, 0, 9 },  7001 } },
  { "[::1]",            { 1, { [15] = 1 },        AFS_VL_PORT } },
  { "[fd00::2]+7002",   { 1, { [0] = 0xfd, [15] = 2 }, 7002 } },
  { "fd00::3",          { 1, { [0] = 0xfd, [15] = 3 }, AFS_VL_PORT } },  /* bare: ',' lists only */
};

static
void
test_parse_terminates (
hegel_testcase *            tc)
{
  struct t_addr       model[NTOK];
  char                buf[NTOK * 24 + 8];
  struct afs_vlserver_list * vllist;
  char *              text;
  int                 colon;
  char                delim;
  int                 ntok;
  int                 nmodel = 0;
  int                 empty  = 0;             /* the text has an empty element */
  int                 trail;
  int                 n = 0;
  int                 i;
  int                 k;

  shim_reset ();
  colon = hegel_draw_bool (tc);
  delim = colon ? ':' : ',';
  ntok  = hegel_draw_int (tc, 1, NTOK);
  for (i = 0; i < ntok; i ++) {
    int                 lead = hegel_draw_int (tc, 0, 2);
    int                 pick = hegel_draw_int (tc, 0, colon ? ((i == 0) ? 2 : 4) : 5);

    if (i > 0)
      buf[n ++] = delim;                      /* the separator itself */
    for (k = 0; k < lead; k ++)
      buf[n ++] = delim;                      /* empty elements */
    empty |= (lead > 0);
    memcpy (buf + n, menu[pick].text, strlen (menu[pick].text));
    n += (int) strlen (menu[pick].text);
    t_model_add (model, &nmodel, ntok, &menu[pick].addr);
  }
  trail = hegel_draw_int (tc, 0, 2);          /* one trailing delimiter ends the last element */
  for (k = 0; k < trail; k ++)
    buf[n ++] = delim;
  empty |= (trail > 1);

  text = t_text_dup (buf, (size_t) n);
  t_note_text (tc, colon ? "text, delim ':'" : "text, delim ','", text, (size_t) n);

  vllist = afs_parse_text_addrs (&t_net, text, (size_t) n, delim, VL_SERVICE, AFS_VL_PORT);

  if (IS_ERR (vllist)) {
    HEGEL_ASSERT (empty, "a list without empty elements was rejected: %ld", PTR_ERR (vllist));
    HEGEL_ASSERT_EQ (PTR_ERR (vllist), (long) -EINVAL);
  }
  else {
    HEGEL_ASSERT (vllist != NULL && vllist->nr_servers == 1 &&
                  vllist->servers[0].server != NULL &&
                  vllist->servers[0].server->addresses != NULL,
                  "success without one server carrying an address list");
    t_check_alist (vllist->servers[0].server->addresses, model, nmodel, 1, "parsed list");
    afs_put_vlserverlist (&t_net, vllist);
  }
  t_assert_all_released ("after the parse");
  free (text);
}

int
main (void)
{
  hegel_run_options   opts = { .test_cases = 300, .timeout_ms = 300 };

  return (hegel_run_test_with (test_parse_terminates, &opts));
}
