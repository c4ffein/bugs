/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/ceph/osdmap.c  ceph_parse_crush_location(),
**            ceph_compare_crush_locs(), ceph_clear_crush_locs()
** Property:  (1) parsing "type:name|type:name|..." returns what a
**            token-by-token model returns (0, -EINVAL for a token without
**            ':' or with an empty side, -EEXIST for a repeated pair) and
**            leaves exactly the pairs before the failing token in the tree,
**            in (type, name) order; (2) one allocation per stored pair is
**            live afterwards and none after ceph_clear_crush_locs — the node
**            of a rejected duplicate is freed; (3) ceph_compare_crush_locs
**            is 0 exactly for equal sets, and antisymmetric.
** Contract:  osdmap.c:2944 comment ("a set of <bucket type name>':'<bucket
**            name> pairs separated by '|'"); caller net/ceph/ceph_common.c:477
**            (the crush_location= mount option: clears, parses, fails the
**            mount on an error) and ceph_compare_options, which shares a
**            client only if the location sets compare equal.
** Inputs:    the option string comes from userspace: well-formed lists over a
**            small vocabulary (so pairs repeat) and raw strings over
**            {a b r : | ~ 0xe9}, length 0..20; NUL-terminated, in a heap
**            buffer of exactly strlen + 1 bytes (strsep writes into it).
** Would catch: a read past the terminator on a trailing '|' or ':'; a leaked
**            node on -EEXIST; a comparison that calls {a:b} and {a:b, a:c}
**            equal; an ordering that breaks lookup.
** Artifact risk: none known.  strsep / strcmp are libc's here; their
**            contracts are the kernel's. */

#include "common.h"

#define LOC_MAX   32
#define LOC_STR   64

struct loc_pair {
  char type[LOC_STR];
  char name[LOC_STR];
};

struct loc_set {
  int             n;
  int             err;
  struct loc_pair p[LOC_MAX];
};

static int pair_cmp (const struct loc_pair *a, const struct loc_pair *b)
{
  int c = strcmp (a->type, b->type);

  return c != 0 ? c : strcmp (a->name, b->name);
}

/* The model: split on '|', then on the first ':'; stop at the first bad
** token; keep the pairs sorted. */
static void model_parse (const char *s, struct loc_set *out)
{
  const char *tok = s;

  out->n = 0;
  out->err = 0;
  for (;;) {
    const char     *bar = strchr (tok, '|');
    size_t          tlen = bar != NULL ? (size_t) (bar - tok) : strlen (tok);
    const char     *colon = memchr (tok, ':', tlen);
    struct loc_pair pr;
    size_t          type_len, name_len;
    int             i, at;

    if (colon == NULL) {
      out->err = -EINVAL;
      return;
    }
    type_len = (size_t) (colon - tok);
    name_len = tlen - type_len - 1;
    if (type_len == 0 || name_len == 0) {
      out->err = -EINVAL;
      return;
    }
    memset (&pr, 0, sizeof (pr));
    memcpy (pr.type, tok, type_len);
    memcpy (pr.name, colon + 1, name_len);

    at = out->n;
    for (i = 0; i < out->n; i++) {
      int c = pair_cmp (&pr, &out->p[i]);

      if (c == 0) {
        out->err = -EEXIST;
        return;
      }
      if (c < 0) {
        at = i;
        break;
      }
    }
    for (i = out->n; i > at; i--)
      out->p[i] = out->p[i - 1];
    out->p[at] = pr;
    out->n++;

    if (bar == NULL)
      return;
    tok = bar + 1;
  }
}

static void gen_loc_string (hegel_testcase *tc, char *buf)
{
  static const char *const types[] = { "host", "rack", "dc", "a", "b" };
  static const char *const names[] = { "x", "y", "foo1", "a:b", "host" };
  static const char        raw[] = { 'a', 'b', 'r', ':', '|', '~', (char) 0xe9 };
  size_t                   len = 0;
  int                      n, i;

  buf[0] = '\0';
  if (hegel_draw_bool (tc)) {
    n = hegel_draw_int (tc, 0, 5);
    for (i = 0; i < n; i++) {
      int ti = hegel_draw_int (tc, 0, 4);
      int ni = hegel_draw_int (tc, 0, 4);

      len += (size_t) snprintf (buf + len, LOC_STR - len, "%s%s:%s", i > 0 ? "|" : "", types[ti],
                                names[ni]);
    }
  } else {
    n = hegel_draw_int (tc, 0, 20);
    for (i = 0; i < n; i++)
      buf[len++] = raw[hegel_draw_int (tc, 0, 6)];
    buf[len] = '\0';
  }
}

/* Parse into a fresh tree with the kernel, check it against the model. */
static void parse_and_check (const char *s, struct rb_root *locs, struct loc_set *model)
{
  size_t          n = strlen (s) + 1;
  char           *heap = malloc (n);
  long            base = shim_live_allocs;
  struct rb_node *node;
  int             ret, i = 0;

  if (heap == NULL)
    hegel_health_fail ("out of memory");
  memcpy (heap, s, n);
  model_parse (s, model);

  ret = ceph_parse_crush_location (heap, locs);
  free (heap);

  HEGEL_ASSERT (ret == model->err, "ceph_parse_crush_location (\"%s\") = %d, model %d", s, ret,
                model->err);
  for (node = rb_first (locs); node != NULL; node = rb_next (node), i++) {
    struct crush_loc_node *loc = rb_entry (node, struct crush_loc_node, cl_node);

    HEGEL_ASSERT (i < model->n, "\"%s\": more than the model's %d pairs in the tree", s, model->n);
    HEGEL_ASSERT (strcmp (loc->cl_loc.cl_type_name, model->p[i].type) == 0 &&
                  strcmp (loc->cl_loc.cl_name, model->p[i].name) == 0,
                  "\"%s\": pair %d is '%s':'%s', model '%s':'%s'", s, i, loc->cl_loc.cl_type_name,
                  loc->cl_loc.cl_name, model->p[i].type, model->p[i].name);
  }
  HEGEL_ASSERT (i == model->n, "\"%s\": %d pairs in the tree, model %d", s, i, model->n);
  HEGEL_ASSERT (shim_live_allocs - base == model->n,
                "\"%s\" (ret %d): %ld allocations live for %d stored pairs", s, ret,
                shim_live_allocs - base, model->n);
}

static int sign (int v)
{
  return (v > 0) - (v < 0);
}

static void prop_crush_location (hegel_testcase *tc)
{
  struct rb_root  locs1 = RB_ROOT, locs2 = RB_ROOT;
  struct loc_set *m1 = hegel_alloc (tc, sizeof (*m1));
  struct loc_set *m2 = hegel_alloc (tc, sizeof (*m2));
  char            s1[LOC_STR], s2[LOC_STR];
  char            note[2 * LOC_STR + 32];
  long            base = shim_live_allocs;
  int             c12, c21, same, i;

  gen_loc_string (tc, s1);
  if (hegel_draw_int (tc, 0, 3) == 0)
    memcpy (s2, s1, sizeof (s2));
  else
    gen_loc_string (tc, s2);
  snprintf (note, sizeof (note), "locations: \"%s\" and \"%s\"", s1, s2);
  hegel_note (tc, note);

  parse_and_check (s1, &locs1, m1);
  parse_and_check (s2, &locs2, m2);

  same = m1->n == m2->n;
  for (i = 0; same && i < m1->n; i++)
    same = pair_cmp (&m1->p[i], &m2->p[i]) == 0;
  c12 = ceph_compare_crush_locs (&locs1, &locs2);
  c21 = ceph_compare_crush_locs (&locs2, &locs1);
  HEGEL_ASSERT ((c12 == 0) == (same != 0), "compare (\"%s\", \"%s\") = %d, the sets are %s", s1, s2,
                c12, same ? "equal" : "different");
  HEGEL_ASSERT (sign (c12) == -sign (c21), "compare is not antisymmetric: %d and %d", c12, c21);
  HEGEL_ASSERT (ceph_compare_crush_locs (&locs1, &locs1) == 0, "a set differs from itself");

  ceph_clear_crush_locs (&locs1);
  ceph_clear_crush_locs (&locs2);
  HEGEL_ASSERT (RB_EMPTY_ROOT (&locs1) && RB_EMPTY_ROOT (&locs2), "tree not empty after clear");
  HEGEL_ASSERT (shim_live_allocs == base, "%ld allocations leaked by parse + clear",
                shim_live_allocs - base);
}

int main (void)
{
  hegel_run_test_n (prop_crush_location, 3000);
  return 0;
}
