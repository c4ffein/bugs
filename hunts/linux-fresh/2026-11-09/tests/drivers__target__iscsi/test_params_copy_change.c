/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Parameter-list management in iscsi_target_parameters.c:
**   1. iscsi_change_param_value("Key=Value", list, check_key=1) (the
**      configfs path) on a drawn key and value: it succeeds exactly when
**      the key exists and the value passes the key's type check, the value
**      is then stored verbatim, and a refused change leaves the old value;
**   2. iscsi_copy_param_list(dst, src, leading) after drawn changes: the
**      copy has, in order, every source parameter except the session-wide
**      ones when !leading (TargetName, InitiatorName, TargetPortalGroupTag
**      are always kept), with the same name, value and attributes and a
**      cleared negotiation state; the copy owns its strings (changing one
**      list leaves the other alone) and both lists release cleanly
**      (ASan: no double free, no use after free).  An allocation failure
**      injected at a drawn point makes the copy fail with -ENOMEM and leak
**      or free nothing twice. */
#include "iscsi_params_harness.h"

static const char *const g_names[] = {
  MAXBURSTLENGTH, FIRSTBURSTLENGTH, INITIALR2T, IMMEDIATEDATA, HEADERDIGEST, DATADIGEST,
  ERRORRECOVERYLEVEL, DEFAULTTIME2WAIT, TARGETALIAS, TARGETNAME, AUTHMETHOD, SESSIONTYPE,
  MAXCONNECTIONS, TARGETPORTALGROUPTAG, "NoSuchKey", "",
};
static const char *const g_values[] = {
  "Yes", "No", "512", "262144", "0", "3", "70000", "CRC32C,None", "None", "CHAP", "CHAP,None",
  "KRB5", "Bogus", "Normal", "Discovery", "iqn.2003-01.org.example:t1", "", "1,2",
};

/* type check the kernel applies (iscsi_check_value with state 0) */
static bool value_ok (struct iscsi_param *p, const char *v)
{
  if (!strcmp (v, REJECT) || !strcmp (v, NOTUNDERSTOOD))
    return false;
  if (!strcmp (v, IRRELEVANT))
    return true;
  if (strchr (v, ',') && !IS_TYPE_VALUE_LIST (p))
    return false;
  char buf[300];
  snprintf (buf, sizeof buf, "%s", v);
  for (char *tok = buf, *next; tok; tok = next) {
    next = strchr (tok, ',');
    if (next)
      *next++ = '\0';
    if (strlen (tok) > VALUE_MAXLEN)
      return false;
    if (IS_TYPE_BOOL_AND (p) || IS_TYPE_BOOL_OR (p)) {
      if (strcmp (tok, YES) && strcmp (tok, NO))
        return false;
    } else if (IS_TYPE_NUMBER (p)) {
      long long n = (int) simple_strtoul (tok, NULL, 0);
      long long lo = 0, hi = LLONG_MAX;
      if (IS_TYPERANGE_0_TO_2 (p)) { lo = 0; hi = 2; }
      else if (IS_TYPERANGE_0_TO_3600 (p)) { lo = 0; hi = 3600; }
      else if (IS_TYPERANGE_0_TO_65535 (p)) { lo = 0; hi = 65535; }
      else if (IS_TYPERANGE_1_TO_65535 (p)) { lo = 1; hi = 65535; }
      else if (IS_TYPERANGE_512_TO_16777215 (p)) { lo = 512; hi = 16777215; }
      if (n < lo || n > hi)
        return false;
    } else if (IS_TYPERANGE_AUTH_PARAM (p)) {
      if (strcmp (tok, KRB5) && strcmp (tok, SPKM1) && strcmp (tok, SPKM2) && strcmp (tok, SRP)
          && strcmp (tok, CHAP) && strcmp (tok, NONE))
        return false;
    } else if (IS_TYPERANGE_DIGEST_PARAM (p)) {
      if (strcmp (tok, CRC32C) && strcmp (tok, NONE))
        return false;
    } else if (IS_TYPERANGE_SESSIONTYPE (p)) {
      if (strcmp (tok, DISCOVERY) && strcmp (tok, NORMAL))
        return false;
    }
  }
  return true;
}

static void test_change (hegel_testcase *tc)
{
  struct ip_login *l = ip_new_login (tc);
  /* configuration happens on lists in state 0 (before negotiation) */
  struct iscsi_param *q;
  list_for_each_entry (q, &l->pl->param_list, p_list)
    q->state = 0;
  int steps = hegel_draw_int (tc, 1, 8);
  for (int s = 0; s < steps; s++) {
    const char *name = g_names[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (g_names) - 1)];
    const char *value = g_values[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (g_values) - 1)];
    struct iscsi_param *p = ip_param (l, name);
    char old[300] = "";
    if (p)
      snprintf (old, sizeof old, "%s", p->value);
    bool want = p && value_ok (p, value);
    char note[160];
    snprintf (note, sizeof note, "change %s=%s (model %s)", name, value, want ? "ok" : "refuse");
    hegel_note (tc, note);
    int r = ip_configure (l, name, value);
    HEGEL_ASSERT ((r == 0) == want, "change %s=%s returned %d, model %s", name, value, r,
                  want ? "accepts" : "refuses");
    if (p && r == 0)
      HEGEL_ASSERT (!strcmp (p->value, value), "%s stored \"%s\", asked \"%s\"", name, p->value,
                    value);
    if (p && r != 0)
      HEGEL_ASSERT (!strcmp (p->value, old), "refused change altered %s: \"%s\" -> \"%s\"", name,
                    old, p->value);
  }
  ip_free_login (l);
}

static void test_copy (hegel_testcase *tc)
{
  struct ip_login *l = ip_new_login (tc);
  int steps = hegel_draw_int (tc, 0, 6);
  for (int s = 0; s < steps; s++) {
    const char *name = g_names[hegel_draw_int (tc, 0, 13)];
    const char *value = g_values[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (g_values) - 1)];
    ip_configure (l, name, value);
  }
  int leading = hegel_draw_bool (tc);
  bool inject = hegel_draw_int (tc, 0, 3) == 0;
  ishim_alloc_count = 0;
  ishim_fail_alloc_at = inject ? hegel_draw_int (tc, 0, 120) : -1;
  struct iscsi_param_list *dst = NULL;
  int r = iscsi_copy_param_list (&dst, l->pl, leading);
  bool failed_alloc = ishim_fail_alloc_at >= 0 && ishim_alloc_count > ishim_fail_alloc_at;
  ishim_fail_alloc_at = -1;
  if (failed_alloc) {
    HEGEL_ASSERT (r == -ENOMEM, "copy with a failed allocation returned %d", r);
    ip_free_login (l);
    return;
  }
  HEGEL_ASSERT (r == 0 && dst, "copy failed: %d", r);

  struct iscsi_param *sp, *dp = list_entry (dst->param_list.next, struct iscsi_param, p_list);
  list_for_each_entry (sp, &l->pl->param_list, p_list) {
    bool keep = leading || !(sp->scope & SCOPE_SESSION_WIDE) || !strcmp (sp->name, TARGETNAME)
                || !strcmp (sp->name, INITIATORNAME) || !strcmp (sp->name, TARGETPORTALGROUPTAG);
    if (!keep)
      continue;
    HEGEL_ASSERT (&dp->p_list != &dst->param_list, "copy is missing %s", sp->name);
    HEGEL_ASSERT (!strcmp (dp->name, sp->name), "copy has %s where %s was expected", dp->name,
                  sp->name);
    HEGEL_ASSERT (!strcmp (dp->value, sp->value), "%s copied as \"%s\", source \"%s\"", sp->name,
                  dp->value, sp->value);
    HEGEL_ASSERT (dp->name != sp->name && dp->value != sp->value, "%s strings shared", sp->name);
    HEGEL_ASSERT (dp->phase == sp->phase && dp->scope == sp->scope && dp->sender == sp->sender
                  && dp->type == sp->type && dp->type_range == sp->type_range && dp->use == sp->use,
                  "%s attributes differ in the copy", sp->name);
    HEGEL_ASSERT (dp->state == 0, "%s copied with state 0x%x", sp->name, dp->state);
    dp = list_entry (dp->p_list.next, struct iscsi_param, p_list);
  }
  HEGEL_ASSERT (&dp->p_list == &dst->param_list, "copy has extra parameter %s", dp->name);

  /* independence: change the copy, the source keeps its value */
  struct iscsi_param *src_mbl = ip_param (l, MAXBURSTLENGTH);
  char before[64];
  snprintf (before, sizeof before, "%s", src_mbl->value);
  char kv[] = "MaxBurstLength=4096";
  iscsi_change_param_value (kv, dst, 1);
  HEGEL_ASSERT (!strcmp (src_mbl->value, before) || !leading,
                "changing the copy changed the source: %s -> %s", before, src_mbl->value);
  iscsi_release_param_list (dst);
  ip_free_login (l);
}

int main (void)
{
  hegel_run_test_n (test_change, 1000);
  hegel_run_test_n (test_copy, 1000);
  return 0;
}
