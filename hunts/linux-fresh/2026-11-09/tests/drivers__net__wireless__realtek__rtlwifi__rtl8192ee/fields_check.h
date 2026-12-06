/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* fields_check.h — "every descriptor setter owns its bits" checker.
**
** A descriptor layout is a group of setters void set(__le32 *desc, u32 v),
** each meant to write ONE field.  fc_measure() finds, for each setter, the
** bits it writes (its footprint) by running it with all-ones on a zeroed
** descriptor.  fc_check() then draws a sequence of (setter, value) writes
** onto a descriptor that starts with drawn garbage, applies it, and checks:
**   1. every field reads back the LAST value written to it (a later write
**      to another field must not change it: footprints must not overlap);
**   2. bits outside every written footprint keep their initial value.
** A failure shrinks to the two setters whose fields collide. */
#ifndef FIELDS_CHECK_H
#define FIELDS_CHECK_H

#define FC_MAX_DW     16
#define FC_MAX_FIELDS 64

struct fc_setter {
  const char *name;
  void (*fn)(__le32 *desc, u32 val);
  int dw;        /* measured: dword written */
  u32 mask;      /* measured: bits written in it */
  int multi;     /* measured: wrote more than one dword */
};

static void fc_measure(struct fc_setter *g, int n, int ndw)
{
  int i, k;

  for (i = 0; i < n; i++) {
    __le32 d[FC_MAX_DW];
    memset(d, 0, sizeof d);
    g[i].fn(d, 0xffffffffu);
    g[i].dw = -1;
    g[i].mask = 0;
    g[i].multi = 0;
    for (k = 0; k < ndw; k++) {
      if (!d[k]) continue;
      if (g[i].dw >= 0) { g[i].multi = 1; continue; }
      g[i].dw = k;
      g[i].mask = d[k];
    }
  }
}

static u32 fc_width_max(u32 mask)
{
  return mask >> __builtin_ctz(mask);
}

static void fc_check(hegel_testcase *tc, const struct fc_setter *g, int n, int ndw)
{
  __le32 d[FC_MAX_DW], orig[FC_MAX_DW];
  u32 val[FC_MAX_FIELDS];
  int written[FC_MAX_FIELDS];
  u32 touched[FC_MAX_DW];
  int nops, op, i, k;
  char note[160];

  memset(d, 0, sizeof d);
  hegel_draw_bytes(tc, ndw * 4, ndw * 4, (uint8_t *)d, ndw * 4);
  memcpy(orig, d, sizeof d);
  memset(written, 0, sizeof written);
  memset(touched, 0, sizeof touched);

  for (i = 0; i < n; i++)
    if (g[i].dw < 0 || g[i].multi) {
      snprintf(note, sizeof note, "setter %s: footprint dw=%d multi=%d", g[i].name, g[i].dw,
               g[i].multi);
      hegel_health_fail(note);
    }

  nops = hegel_draw_int(tc, 1, 12);
  for (op = 0; op < nops; op++) {
    u32 v;
    hegel_start_span(tc, HEGEL_SPAN_LIST_ELEMENT);
    i = hegel_draw_int(tc, 0, n - 1);
    v = (u32)hegel_draw_u64(tc, 0, fc_width_max(g[i].mask));
    hegel_stop_span(tc, 0);
    snprintf(note, sizeof note, "%s(desc, 0x%x)   [dword %d mask 0x%08x]", g[i].name, v,
             g[i].dw, g[i].mask);
    hegel_note(tc, note);
    g[i].fn(d, v);
    written[i] = 1;
    val[i] = v;
    touched[g[i].dw] |= g[i].mask;
  }

  for (i = 0; i < n; i++) {
    u32 got;
    if (!written[i]) continue;
    got = (d[g[i].dw] & g[i].mask) >> __builtin_ctz(g[i].mask);
    HEGEL_ASSERT(got == val[i],
                 "field %s reads 0x%x, last written 0x%x: another setter wrote its bits",
                 g[i].name, got, val[i]);
  }
  for (k = 0; k < ndw; k++)
    HEGEL_ASSERT((d[k] & ~touched[k]) == (orig[k] & ~touched[k]),
                 "dword %d: bits outside the written fields changed: 0x%08x -> 0x%08x", k,
                 orig[k] & ~touched[k], d[k] & ~touched[k]);
}

#endif /* FIELDS_CHECK_H */
