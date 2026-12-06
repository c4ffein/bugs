/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/afs/addr_list.c  afs_parse_text_addrs()
** Property:  robustness on malformed text.  Whatever the bytes, the parser
**            stays inside text[0..len] (len bytes and the NUL both callers
**            put after them), returns either -EINVAL or one server with a
**            list that keeps its invariants and holds at least one address,
**            and in both cases leaves nothing allocated and no peer
**            reference behind once the result is put
** Contract:  the text is not trusted: fs/afs/addr_list.c:258-272 parses the
**            answer of the DNS upcall (a user-space helper's payload,
**            net/dns_resolver/dns_query.c:121; may hold any byte, NUL
**            included, is NUL-terminated by kmemdup_nul()), and
**            fs/afs/cell.c:181 parses what root wrote to /proc/fs/afs/cells
**            (strlen() bytes).  Error handling at addr_list.c:232-244: every
**            exit after the allocations puts the address list and the
**            server list
** Inputs:    1..6 non-empty elements joined by ONE delimiter, optional
**            trailing delimiter.  An element is a well-formed address, a
**            well-formed address with one byte overwritten, a truncated one
**            with junk appended, or junk (digits, hex, ".:+[] ,-/%", any
**            byte; NUL only on the DNS path).  Three ways to reach the two
**            delimiters: ',' given; ':' given and kept (a '.' in the text,
**            no ','); ':' given and turned into ',' (addr_list.c:103).
**            Elements never contain their delimiter outside a leading
**            "[...]" and are never empty: empty elements hang the counting
**            pass, which is test_parse_terminates.c's finding and would
**            mask everything here
** Would catch: a read past the text when "[" has no "]" (the extraction
**            pass looks for "]" where the counting pass did not: after a
**            "+port"); a port loop running off the end; an address list
**            overrun when the two passes count differently; a leaked list,
**            server or peer reference on one of the five error exits; a
**            success that carries no address
** Artifact risk: the text is NUL-terminated because both callers guarantee
**            it; without the NUL, in4_pton(p, q - p) with q == NULL
**            (addr_list.c:168,175) would read on, but no caller can do that.
**            ASan checks the bounds: the text is a heap block of len + 1. */
#include "hegel_c.h"
#include "common.h"

#define NSEG     6
#define SEG_MAX  (T_TOK_MAX + 8)

static const char   junk_chars[] = "0123456789abcdefABCDEFxg.:+[] ,-/%";

/* One junk byte.  Bytes in `banned` (the delimiter) become '.'. */
static
int
gen_junk_char (
hegel_testcase *            tc,
int                         allow_nul,
const char *                banned)
{
  int                 kind = hegel_draw_int (tc, 0, 11);
  int                 c;

  if (kind == 10)
    c = allow_nul ? 0 : '0';
  else if (kind == 11)
    c = hegel_draw_int (tc, 1, 255);
  else
    c = junk_chars[hegel_draw_int (tc, 0, (int) sizeof (junk_chars) - 2)];
  if (c > 0 && c < 0x80 && strchr (banned, c) != NULL)
    c = '.';
  return (c);
}

/* One element into seg[], never empty, never holding a banned byte except
** inside the brackets of a well-formed "[IPv6]" it starts with.  Returns its
** length. */
static
int
gen_segment (
hegel_testcase *            tc,
char *                      seg,
int                         bare_v6,
int                         allow_nul,
const char *                banned)
{
  struct t_tok        tok;
  int                 kind = hegel_draw_int (tc, 0, 3);
  int                 len;
  int                 i;

  if (kind == 0) {                            /* junk */
    len = hegel_draw_int (tc, 1, 10);
    for (i = 0; i < len; i ++)
      seg[i] = (char) gen_junk_char (tc, allow_nul, banned);
    return (len);
  }
  t_gen_tok (tc, &tok, -1, bare_v6, AFS_VL_PORT, NULL, 0, 0);
  len = t_fmt_tok (seg, &tok);
  if (kind == 2) {
    /* One byte overwritten.  In a ':' list a bracketed element keeps its
    ** '[' and gets no ']' before its own: either would put the "::" of an
    ** IPv6 address where the counting pass looks for delimiters, and two
    ** delimiters in a row are the hang this test stays away from. */
    int                 shield = (seg[0] == '[' && strchr (banned, ':') != NULL);

    i = hegel_draw_int (tc, shield ? 1 : 0, len - 1);
    seg[i] = (char) gen_junk_char (tc, allow_nul, shield ? ",:]" : banned);
  }
  else if (kind == 3) {                       /* cut short, junk appended */
    int                 extra = hegel_draw_int (tc, 0, 3);

    len = hegel_draw_int (tc, 1, len);
    for (i = 0; i < extra; i ++)
      seg[len ++] = (char) gen_junk_char (tc, allow_nul, banned);
  }
  return (len);
}

static
void
test_parse_robust (
hegel_testcase *            tc)
{
  char                buf[NSEG * (SEG_MAX + 1) + 8];
  struct afs_vlserver_list * vllist;
  char *              text;
  int                 mode;                   /* 0: ',' lists; 1: ':' lists */
  int                 nseg;
  char                sep;
  char                delim;
  int                 n = 0;
  int                 i;

  shim_reset ();
  mode = hegel_draw_int (tc, 0, 1);
  nseg = hegel_draw_int (tc, 1, NSEG);
  sep  = mode ? ':' : ',';

  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (i = 0; i < nseg; i ++) {
    if (i > 0)
      buf[n ++] = sep;
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    if (mode == 1 && i == 0) {                /* a plain IPv4: the '.' that keeps ':' (addr_list.c:103) */
      struct t_tok        tok;

      t_gen_tok (tc, &tok, 0, 0, AFS_VL_PORT, NULL, 0, 0);
      n += t_fmt_tok (buf + n, &tok);
    }
    else if (mode == 1)                       /* /proc path: strlen() bytes, so no NUL */
      n += gen_segment (tc, buf + n, 0, 0, ",:");
    else                                      /* DNS path: any byte */
      n += gen_segment (tc, buf + n, 1, 1, ",");
    hegel_stop_span (tc, 0);
  }
  hegel_stop_span (tc, 0);
  if (hegel_draw_bool (tc))
    buf[n ++] = sep;

  /* ',' lists may also be given with ':' when the function will turn it
  ** into ',' itself: the text has a ',' or has no '.'.  Not with a NUL in
  ** the text: ':' comes from cell.c, which passes strlen() bytes. */
  delim = sep;
  if (mode == 0 && hegel_draw_bool (tc) && memchr (buf, '\0', (size_t) n) == NULL &&
      (memchr (buf, ',', (size_t) n) != NULL || memchr (buf, '.', (size_t) n) == NULL))
    delim = ':';

  text = t_text_dup (buf, (size_t) n);
  t_note_text (tc, delim == ':' ? "text, delim ':'" : "text, delim ','", text, (size_t) n);

  vllist = afs_parse_text_addrs (&t_net, text, (size_t) n, delim, VL_SERVICE, AFS_VL_PORT);

  if (IS_ERR (vllist)) {
    HEGEL_ASSERT_EQ (PTR_ERR (vllist), (long) -EINVAL, "the only error a text can cause");
  }
  else {
    struct afs_addr_list * alist;

    HEGEL_ASSERT (vllist != NULL && vllist->nr_servers == 1 &&
                  vllist->servers[0].server != NULL &&
                  vllist->servers[0].server->addresses != NULL,
                  "success without one server carrying an address list");
    alist = vllist->servers[0].server->addresses;
    HEGEL_ASSERT_GE ((int) alist->nr_addrs, 1, "a text that parsed holds an address");
    HEGEL_ASSERT_LE ((unsigned int) alist->max_addrs, AFS_MAX_ADDRESSES);
    t_check_alist (alist, NULL, 0, 1, "parsed list");
    HEGEL_ASSERT_EQ (shim_peer_refs (), (long) alist->nr_addrs,
                     "peer references held against addresses listed");
    afs_put_vlserverlist (&t_net, vllist);
  }
  t_assert_all_released ("after the parse");
  free (text);
}

int
main (void)
{
  hegel_run_test_n (test_parse_robust, 3000);
  return (0);
}
