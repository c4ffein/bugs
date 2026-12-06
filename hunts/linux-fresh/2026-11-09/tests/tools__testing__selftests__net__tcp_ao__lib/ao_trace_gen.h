/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Generator of tcp trace-pipe lines in the TP_printk formats of
** include/trace/events/tcp.h (tcp_hash_event, tcp_ao_event,
** tcp_ao_event_sk, tcp_ao_event_sne), with trace options off as
** disable_trace_options leaves them: "<event>: net=... state=... ...".
** Include after lib/ftrace-tcp.c. */
#ifndef AO_TRACE_GEN_H
#define AO_TRACE_GEN_H

struct ao_event {
  enum trace_events type;
  uint64_t net;
  int family;
  union tcp_addr src, dst;
  unsigned int sport, dport;
  int l3index;
  int fin, syn, rst, psh, ack;
  unsigned int keyid, rnext, maclen, sne;
};

static const char *const ao_states[] = {
  "TCP_ESTABLISHED", "TCP_SYN_SENT", "TCP_SYN_RECV", "TCP_LISTEN", "TCP_CLOSE", "TCP_NEW_SYN_RECV",
};

static void ao_draw_addr (hegel_testcase *tc, int family, union tcp_addr *a)
{
  memset (a, 0, sizeof *a);
  if (family == AF_INET) {
    uint32_t v = (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX);
    memcpy (&a->a4, &v, 4);
  } else {
    for (int i = 0; i < 16; i++)
      a->a6.s6_addr[i] = hegel_draw_int (tc, 0, 3) ? 0 : (uint8_t) hegel_draw_int (tc, 0, 255);
  }
}

static void ao_draw_event (hegel_testcase *tc, struct ao_event *e, uint64_t net)
{
  memset (e, 0, sizeof *e);
  e->type = (enum trace_events) hegel_draw_int (tc, 0, __MAX_TRACE_EVENTS - 1);
  e->net = net;
  e->family = hegel_draw_int (tc, 0, 1) ? AF_INET6 : AF_INET;
  ao_draw_addr (tc, e->family, &e->src);
  ao_draw_addr (tc, e->family, &e->dst);
  e->sport = (unsigned int) hegel_draw_int (tc, 0, 65535);
  e->dport = (unsigned int) hegel_draw_int (tc, 0, 65535);
  e->l3index = hegel_draw_int (tc, 0, 4096);
  e->fin = hegel_draw_int (tc, 0, 1);
  e->syn = hegel_draw_int (tc, 0, 1);
  e->rst = hegel_draw_int (tc, 0, 1);
  e->psh = hegel_draw_int (tc, 0, 1);
  e->ack = hegel_draw_int (tc, 0, 1);
  e->keyid = (unsigned int) hegel_draw_int (tc, 0, 255);
  e->rnext = (unsigned int) hegel_draw_int (tc, 0, 255);
  e->maclen = (unsigned int) hegel_draw_int (tc, 0, 64);
  e->sne = (unsigned int) hegel_draw_u64 (tc, 0, INT32_MAX);
}

static void ao_fmt_addr (char *out, size_t cap, int family, const union tcp_addr *a,
                         unsigned int port)
{
  char ip[INET6_ADDRSTRLEN];
  inet_ntop (family, a, ip, sizeof ip);
  if (family == AF_INET)
    snprintf (out, cap, "%s:%u", ip, port);
  else
    snprintf (out, cap, "[%s]:%u", ip, port);
}

/* Returns the line length (no trailing newline; trace_pipe lines carry one,
** add_newline appends it). */
static int ao_fmt_event (char *out, size_t cap, const struct ao_event *e, int state,
                         bool add_newline)
{
  char s[64], d[64];
  int n;
  ao_fmt_addr (s, sizeof s, e->family, &e->src, e->sport);
  ao_fmt_addr (d, sizeof d, e->family, &e->dst, e->dport);
  const char *fam = e->family == AF_INET ? "AF_INET" : "AF_INET6";
  const char *name = trace_event_names[e->type];
  const char *st = ao_states[state];
  char flags[8];
  snprintf (flags, sizeof flags, "%c%c%c%c%c", e->fin ? 'F' : ' ', e->syn ? 'S' : ' ',
            e->rst ? 'R' : ' ', e->psh ? 'P' : ' ', e->ack ? '.' : ' ');
  switch (e->type) {
  case TCP_HASH_BAD_HEADER: case TCP_HASH_MD5_REQUIRED: case TCP_HASH_MD5_UNEXPECTED:
  case TCP_HASH_MD5_MISMATCH: case TCP_HASH_AO_REQUIRED:
    n = snprintf (out, cap, "%s: net=%" PRIu64 " state=%s family=%s src=%s dest=%s L3index=%d [%s]",
                  name, e->net, st, fam, s, d, e->l3index, flags);
    break;
  case TCP_AO_HANDSHAKE_FAILURE: case TCP_AO_WRONG_MACLEN: case TCP_AO_MISMATCH:
  case TCP_AO_KEY_NOT_FOUND: case TCP_AO_RNEXT_REQUEST:
    n = snprintf (out, cap, "%s: net=%" PRIu64 " state=%s family=%s src=%s dest=%s L3index=%d [%s]"
                  " keyid=%u rnext=%u maclen=%u", name, e->net, st, fam, s, d, e->l3index, flags,
                  e->keyid, e->rnext, e->maclen);
    break;
  case TCP_AO_SYNACK_NO_KEY:
    n = snprintf (out, cap, "%s: net=%" PRIu64 " state=%s family=%s src=%s dest=%s keyid=%u rnext=%u",
                  name, e->net, st, fam, s, d, e->keyid, e->rnext);
    break;
  default:
    n = snprintf (out, cap, "%s: net=%" PRIu64 " state=%s family=%s src=%s dest=%s sne=%u",
                  name, e->net, st, fam, s, d, e->sne);
    break;
  }
  if (add_newline && n > 0 && (size_t) n + 1 < cap) {
    out[n++] = '\n';
    out[n] = '\0';
  }
  return n;
}

#endif
