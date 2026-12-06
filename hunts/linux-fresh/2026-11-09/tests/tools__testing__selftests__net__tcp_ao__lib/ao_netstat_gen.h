/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Generator of /proc/net/{netstat,snmp} and /proc/net/snmp6 text, and the
** driver loop netstat_read() runs over such a file, applied to an
** fmemopen'd buffer instead of /proc.  Include after lib/proc.c. */
#ifndef AO_NETSTAT_GEN_H
#define AO_NETSTAT_GEN_H

#define AO_MAX_TYPES 6
#define AO_MAX_CNT   12

struct ao_type {
  char name[16];
  int n;
  char cname[AO_MAX_CNT][24];
  uint64_t val[AO_MAX_CNT];
};

struct ao_netstat {
  int ntypes;
  struct ao_type t[AO_MAX_TYPES];
};

static const char *const ao_type_names[] = {
  "TcpExt", "IpExt", "MPTcpExt", "Ip", "Icmp", "IcmpMsg", "Tcp", "Udp", "UdpLite",
};

static void ao_draw_cname (hegel_testcase *tc, char *out, int uniq)
{
  static const char alpha[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
  int len = hegel_draw_int (tc, 1, 10);
  for (int i = 0; i < len; i++)
    out[i] = alpha[hegel_draw_int (tc, 0, (int) sizeof alpha - 2)];
  snprintf (out + len, 24 - (size_t) len, "%d", uniq);   /* unique across the file set */
}

/* Types with distinct names within one file (two files drawn separately
** may share a type name, which netstat_read_type then extends), each with
** 1..AO_MAX_CNT counters whose names are unique across files (*uniq); Tcp
** may get the signed MaxConn counter first. */
static void ao_draw_netstat (hegel_testcase *tc, struct ao_netstat *m, int *uniq,
                             bool maxconn_ok, const struct ao_netstat *exclude)
{
  bool used[sizeof ao_type_names / sizeof ao_type_names[0]] = { false };
  int nfree = (int) (sizeof ao_type_names / sizeof ao_type_names[0]);
  if (exclude)                              /* type names this file must not reuse */
    for (int i = 0; i < exclude->ntypes; i++)
      for (int k = 0; k < (int) (sizeof ao_type_names / sizeof ao_type_names[0]); k++)
        if (!strcmp (exclude->t[i].name, ao_type_names[k]) && !used[k]) {
          used[k] = true;
          nfree--;
        }
  m->ntypes = hegel_draw_int (tc, 1, nfree < AO_MAX_TYPES ? nfree : AO_MAX_TYPES);
  for (int i = 0; i < m->ntypes; i++) {
    struct ao_type *t = &m->t[i];
    const int nt = (int) (sizeof ao_type_names / sizeof ao_type_names[0]);
    int k = hegel_draw_int (tc, 0, nt - 1);
    while (used[k])                         /* nt > AO_MAX_TYPES: always ends */
      k = (k + 1) % nt;
    used[k] = true;
    snprintf (t->name, sizeof t->name, "%s", ao_type_names[k]);
    t->n = hegel_draw_int (tc, 1, AO_MAX_CNT);
    for (int j = 0; j < t->n; j++) {
      if (maxconn_ok && !strcmp (t->name, "Tcp") && j == 0 && hegel_draw_int (tc, 0, 1)) {
        strcpy (t->cname[j], "MaxConn");
        t->val[j] = (uint64_t) (int64_t) hegel_draw_int (tc, -1, 100);
      } else {
        ao_draw_cname (tc, t->cname[j], (*uniq)++);
        t->val[j] = hegel_draw_u64 (tc, 0, UINT64_MAX);
      }
    }
  }
}

static size_t ao_fmt_netstat (char *out, size_t cap, const struct ao_netstat *m)
{
  size_t o = 0;
  for (int i = 0; i < m->ntypes; i++) {
    const struct ao_type *t = &m->t[i];
    o += (size_t) snprintf (out + o, cap - o, "%s:", t->name);
    for (int j = 0; j < t->n; j++)
      o += (size_t) snprintf (out + o, cap - o, " %s", t->cname[j]);
    o += (size_t) snprintf (out + o, cap - o, "\n%s:", t->name);
    for (int j = 0; j < t->n; j++) {
      if (!strcmp (t->cname[j], "MaxConn"))
        o += (size_t) snprintf (out + o, cap - o, " %" PRId64, (int64_t) t->val[j]);
      else
        o += (size_t) snprintf (out + o, cap - o, " %" PRIu64, t->val[j]);
    }
    o += (size_t) snprintf (out + o, cap - o, "\n");
  }
  return o;
}

/* netstat_read()'s loop for one netstat-format file */
static struct netstat *ao_parse_netstat (struct netstat *ret, const char *buf, size_t len)
{
  FILE *f = fmemopen ((void *) buf, len, "r");
  char *line = NULL;
  size_t sz = 0;
  if (!f)
    hegel_fail ("fmemopen");
  while (getline (&line, &sz, f) != -1)
    netstat_read_type (f, &ret, line);
  fclose (f);
  free (line);
  return ret;
}

/* netstat_read()'s snmp6 step */
static struct netstat *ao_parse_snmp6 (struct netstat *ret, const char *buf, size_t len)
{
  FILE *f = fmemopen ((void *) buf, len, "r");
  if (!f)
    hegel_fail ("fmemopen");
  snmp6_read (f, &ret);
  fclose (f);
  return ret;
}

#endif
