/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Operational-key negotiation (iscsi_decode_text_input as acceptor, then
** iscsi_encode_text_output) against the RFC 7143 result functions:
**   Boolean OR  (InitialR2T, DataPDUInOrder, DataSequenceInOrder),
**   Boolean AND (ImmediateData),
**   Minimum     (MaxBurstLength, FirstBurstLength, DefaultTime2Retain,
**                MaxOutstandingR2T, ErrorRecoveryLevel, MaxConnections),
**   Maximum     (DefaultTime2Wait),
**   List        (HeaderDigest, DataDigest: the first of the initiator's
**                values the target also lists; none -> negotiation fails).
** Target values are configured first (iscsi_change_param_value, as
** configfs), the initiator proposes a drawn subset in drawn order, all
** values valid.  After encode the integrity rules of RFC 7143 apply:
** FirstBurstLength <= MaxBurstLength, MaxOutstandingR2T = 1 when
** DataSequenceInOrder=Yes and ErrorRecoveryLevel > 0.  Properties: decode
** succeeds unless a digest list has no common value; every negotiated
** value equals the model; the response is well-formed NUL-separated
** key=value records within the buffer, answers each proposed key at most
** once, and carries the negotiated value for every key it answers. */
#include "iscsi_params_harness.h"

enum kfn { K_OR, K_AND, K_MIN, K_MAX, K_LIST };
struct key {
  const char *name;
  enum kfn fn;
  unsigned long lo, hi;
};
static const struct key g_keys[] = {
  { INITIALR2T, K_OR, 0, 0 },
  { IMMEDIATEDATA, K_AND, 0, 0 },
  { DATAPDUINORDER, K_OR, 0, 0 },
  { DATASEQUENCEINORDER, K_OR, 0, 0 },
  { MAXBURSTLENGTH, K_MIN, 512, 16777215 },
  { FIRSTBURSTLENGTH, K_MIN, 512, 16777215 },
  { DEFAULTTIME2WAIT, K_MAX, 0, 3600 },
  { DEFAULTTIME2RETAIN, K_MIN, 0, 3600 },
  { MAXOUTSTANDINGR2T, K_MIN, 1, 65535 },
  { ERRORRECOVERYLEVEL, K_MIN, 0, 2 },
  { MAXCONNECTIONS, K_MIN, 1, 65535 },
  { HEADERDIGEST, K_LIST, 0, 0 },
  { DATADIGEST, K_LIST, 0, 0 },
};
#define NKEYS ((int) ARRAY_SIZE (g_keys))
static const char *const g_lists[] = { "CRC32C,None", "None,CRC32C", "None", "CRC32C" };

struct model {
  char target[NKEYS][32];
  char proposed[NKEYS][32];
  bool is_proposed[NKEYS];
  char want[NKEYS][32];
  int answered[NKEYS];
  bool bad_answer;
};

static unsigned long draw_num (hegel_testcase *tc, const struct key *k)
{
  if (hegel_draw_int (tc, 0, 3) == 0)
    return hegel_draw_bool (tc) ? k->lo : k->hi;
  return (unsigned long) hegel_draw_u64 (tc, k->lo, k->hi);
}

static void draw_value (hegel_testcase *tc, const struct key *k, char *out)
{
  if (k->fn == K_OR || k->fn == K_AND)
    strcpy (out, hegel_draw_bool (tc) ? YES : NO);
  else if (k->fn == K_LIST)
    strcpy (out, g_lists[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (g_lists) - 1)]);
  else
    sprintf (out, "%lu", draw_num (tc, k));
}

/* RFC result of target value t and initiator proposal p; NULL if none */
static bool negotiate (const struct key *k, const char *t, const char *p, char *out)
{
  switch (k->fn) {
  case K_OR:  strcpy (out, (!strcmp (t, YES) || !strcmp (p, YES)) ? YES : NO); return true;
  case K_AND: strcpy (out, (!strcmp (t, YES) && !strcmp (p, YES)) ? YES : NO); return true;
  case K_MIN: { unsigned long a = strtoul (t, 0, 10), b = strtoul (p, 0, 10);
                sprintf (out, "%lu", a < b ? a : b); return true; }
  case K_MAX: { unsigned long a = strtoul (t, 0, 10), b = strtoul (p, 0, 10);
                sprintf (out, "%lu", a > b ? a : b); return true; }
  case K_LIST: {
    char pc[32];
    strcpy (pc, p);
    for (char *tok = strtok (pc, ","); tok; tok = strtok (NULL, ",")) {
      /* membership of tok in t's comma list */
      const char *s = t;
      while (*s) {
        size_t n = strcspn (s, ",");
        if (n == strlen (tok) && !strncmp (s, tok, n)) {
          strcpy (out, tok);
          return true;
        }
        s += n;
        if (*s == ',')
          s++;
      }
    }
    return false;
  }
  }
  return false;
}

static struct model *g_m;

static void on_record (const char *key, const char *value, void *ctx)
{
  struct ip_login *l = ctx;
  for (int i = 0; i < NKEYS; i++) {
    if (strcmp (key, g_keys[i].name) != 0)
      continue;
    g_m->answered[i]++;
    struct iscsi_param *p = ip_param (l, key);
    if (!p || strcmp (p->value, value) != 0)
      g_m->bad_answer = true;
  }
}

static int key_index (const char *name)
{
  for (int i = 0; i < NKEYS; i++)
    if (!strcmp (g_keys[i].name, name))
      return i;
  return -1;
}

static void test_negotiate (hegel_testcase *tc)
{
  struct ip_login *l = ip_new_login (tc);
  struct model *m = hegel_alloc (tc, sizeof *m);
  g_m = m;

  /* target configuration */
  for (int i = 0; i < NKEYS; i++) {
    struct iscsi_param *p = ip_param (l, g_keys[i].name);
    if (!p)
      hegel_health_fail ("default key missing");
    if (hegel_draw_bool (tc)) {
      draw_value (tc, &g_keys[i], m->target[i]);
      if (ip_configure (l, g_keys[i].name, m->target[i]) != 0) {
        char msg[96];
        snprintf (msg, sizeof msg, "target config %s=%s refused", g_keys[i].name, m->target[i]);
        hegel_health_fail (msg);
      }
    }
    snprintf (m->target[i], sizeof m->target[i], "%s", p->value);
  }

  /* initiator proposal */
  struct ip_text *t = hegel_alloc (tc, sizeof *t);
  int order[NKEYS];
  for (int i = 0; i < NKEYS; i++)
    order[i] = i;
  for (int i = NKEYS - 1; i > 0; i--) {
    int j = hegel_draw_int (tc, 0, i);
    int tmp = order[i]; order[i] = order[j]; order[j] = tmp;
  }
  bool expect_fail = false;
  char note[256];
  for (int n = 0; n < NKEYS; n++) {
    int i = order[n];
    if (!hegel_draw_bool (tc))
      continue;
    m->is_proposed[i] = true;
    draw_value (tc, &g_keys[i], m->proposed[i]);
    ip_text_add (t, g_keys[i].name, m->proposed[i]);
    if (!negotiate (&g_keys[i], m->target[i], m->proposed[i], m->want[i]))
      expect_fail = true;
    snprintf (note, sizeof note, "%s: target %s, initiator %s", g_keys[i].name, m->target[i],
              m->proposed[i]);
    hegel_note (tc, note);
  }

  int r = ip_decode (l, t);
  if (expect_fail) {
    HEGEL_ASSERT (r < 0, "digest lists without a common value negotiated (r=%d)", r);
    ip_free_login (l);
    return;
  }
  HEGEL_ASSERT (r == 0, "valid proposal refused: decode returned %d", r);
  for (int i = 0; i < NKEYS; i++) {
    if (!m->is_proposed[i])
      continue;
    struct iscsi_param *p = ip_param (l, g_keys[i].name);
    HEGEL_ASSERT (!strcmp (p->value, m->want[i]), "%s: target %s, initiator %s -> %s, RFC says %s",
                  g_keys[i].name, m->target[i], m->proposed[i], p->value, m->want[i]);
  }

  char *rsp = calloc (1, MAX_KEY_VALUE_PAIRS);
  u32 rsp_len = 0;
  r = iscsi_encode_text_output (PHASE_OPERATIONAL | PHASE_DECLARATIVE, SENDER_TARGET, rsp,
                                &rsp_len, MAX_KEY_VALUE_PAIRS, l->pl, false);
  HEGEL_ASSERT (r == 0, "encode of the response failed (%d)", r);
  HEGEL_ASSERT (rsp_len <= MAX_KEY_VALUE_PAIRS, "response length %u", rsp_len);
  HEGEL_ASSERT (ip_walk (rsp, rsp_len, on_record, l), "malformed response text");
  HEGEL_ASSERT (!m->bad_answer, "response carries a value different from the negotiated one");
  for (int i = 0; i < NKEYS; i++)
    HEGEL_ASSERT (m->answered[i] <= 1, "%s answered %d times", g_keys[i].name, m->answered[i]);

  /* integrity rules on the final values */
  int mbl = key_index (MAXBURSTLENGTH), fbl = key_index (FIRSTBURSTLENGTH);
  int dsio = key_index (DATASEQUENCEINORDER), erl = key_index (ERRORRECOVERYLEVEL);
  int r2t = key_index (MAXOUTSTANDINGR2T);
  unsigned long vm = strtoul (ip_param (l, MAXBURSTLENGTH)->value, 0, 10);
  unsigned long vf = strtoul (ip_param (l, FIRSTBURSTLENGTH)->value, 0, 10);
  (void) mbl; (void) fbl; (void) dsio; (void) erl; (void) r2t;
  if (m->is_proposed[fbl] || m->is_proposed[mbl])
    HEGEL_ASSERT (vf <= vm, "FirstBurstLength %lu > MaxBurstLength %lu after negotiation", vf, vm);
  if (m->is_proposed[r2t] && !strcmp (ip_param (l, DATASEQUENCEINORDER)->value, YES)
      && strtoul (ip_param (l, ERRORRECOVERYLEVEL)->value, 0, 10) > 0)
    HEGEL_ASSERT (!strcmp (ip_param (l, MAXOUTSTANDINGR2T)->value, "1"),
                  "MaxOutstandingR2T %s with DataSequenceInOrder=Yes, ERL>0",
                  ip_param (l, MAXOUTSTANDINGR2T)->value);
  free (rsp);
  ip_free_login (l);
}

int main (void)
{
  hegel_run_test_n (test_negotiate, 1000);
  return 0;
}
