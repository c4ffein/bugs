/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* drivers/target/iscsi/iscsi_target_parameters.c, included by path, with
** the two transport hooks it references stubbed, and helpers that set up
** a target-side login exactly as iscsi_target_login.c / _nego.c do:
** default parameter list, keys to negotiate (non-iSER), optional target
** configuration through iscsi_change_param_value (the configfs path),
** decode of an initiator's Login request text in the operational phase,
** encode of the response into a MAX_KEY_VALUE_PAIRS buffer. */
#ifndef ISCSI_PARAMS_HARNESS_H
#define ISCSI_PARAMS_HARNESS_H

#include "hegel_c.h"
#include "shim/ishim.h"

#include "drivers/target/iscsi/iscsi_target_parameters.c"

int ishim_alloc_count, ishim_fail_alloc_at = -1;

void ishim_warn (const char *what, const char *file, int line)
{
  static char msg[256];
  snprintf (msg, sizeof msg, "kernel WARN(%s) at %s:%d", what, file, line);
  hegel_fail_with_origin ("kernel WARN", msg);
}

int rx_data (struct iscsit_conn *conn, struct kvec *iov, int iov_count, int data)
{
  (void) conn; (void) iov; (void) iov_count;
  return data;
}

int tx_data (struct iscsit_conn *conn, struct kvec *iov, int iov_count, int data)
{
  (void) conn; (void) iov; (void) iov_count;
  return data;
}

struct ip_login {
  struct iscsit_conn conn;
  struct iscsi_conn_ops ops;
  struct iscsi_param_list *pl;
};

static struct ip_login *ip_new_login (hegel_testcase *tc)
{
  struct ip_login *l = hegel_alloc (tc, sizeof *l);
  if (iscsi_create_default_params (&l->pl) != 0 || !l->pl)
    hegel_health_fail ("iscsi_create_default_params failed");
  iscsi_set_keys_to_negotiate (l->pl, false);
  l->conn.conn_ops = &l->ops;
  l->conn.param_list = l->pl;
  return l;
}

static void ip_free_login (struct ip_login *l)
{
  if (l->pl)
    iscsi_release_param_list (l->pl);
  l->pl = NULL;
}

static struct iscsi_param *ip_param (struct ip_login *l, const char *name)
{
  struct iscsi_param *p;
  list_for_each_entry (p, &l->pl->param_list, p_list)
    if (strcmp (p->name, name) == 0)
      return p;
  return NULL;
}

/* configure the target side as configfs does ("Key=Value", check_key) */
static int ip_configure (struct ip_login *l, const char *key, const char *value)
{
  char buf[512];
  snprintf (buf, sizeof buf, "%s=%s", key, value);
  return iscsi_change_param_value (buf, l->pl, 1);
}

/* Text buffer the way a Login PDU carries it: NUL-separated records. */
struct ip_text {
  char buf[MAX_KEY_VALUE_PAIRS + 1];
  u32 len;
};

static void ip_text_add (struct ip_text *t, const char *key, const char *value)
{
  int n = snprintf (t->buf + t->len, sizeof t->buf - t->len, "%s=%s", key, value);
  if (n < 0 || t->len + (u32) n + 1 > MAX_KEY_VALUE_PAIRS)
    hegel_health_fail ("test text buffer full");
  t->len += (u32) n + 1;
}

static int ip_decode (struct ip_login *l, const struct ip_text *t)
{
  /* the PDU payload is exactly t->len bytes: copy it to an exact-size
  ** heap block so ASan sees any read past it */
  char *pdu = malloc (t->len ? t->len : 1);
  memcpy (pdu, t->buf, t->len);
  int r = iscsi_decode_text_input (PHASE_OPERATIONAL | PHASE_DECLARATIVE,
                                   SENDER_INITIATOR | SENDER_RECEIVER, pdu, t->len, &l->conn);
  free (pdu);
  return r;
}

/* Walk an encoded response: NUL-terminated "key=value" records filling
** exactly len bytes.  Calls fn per record; returns false if malformed. */
static bool ip_walk (const char *buf, u32 len,
                     void (*fn) (const char *key, const char *value, void *ctx), void *ctx)
{
  u32 off = 0;
  while (off < len) {
    const char *rec = buf + off;
    size_t rl = strnlen (rec, len - off);
    if (rl == len - off)
      return false;  /* no terminating NUL inside len */
    const char *eq = memchr (rec, '=', rl);
    if (!eq)
      return false;
    char key[KEY_MAXLEN + 1];
    size_t kl = (size_t) (eq - rec);
    if (kl > KEY_MAXLEN)
      return false;
    memcpy (key, rec, kl);
    key[kl] = '\0';
    if (fn)
      fn (key, eq + 1, ctx);
    off += (u32) rl + 1;
  }
  return off == len;
}

#endif
