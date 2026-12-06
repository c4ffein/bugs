/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* relocs (64-bit) report modes against a model, on well-formed ELFs that
** also use extended section numbering (e_shnum = 0, e_shstrndx = SHN_XINDEX)
** and SHN_XINDEX symbols with a SHT_SYMTAB_SHNDX table, and symbols in
** SHN_COMMON or a reserved index:
**   --reloc-info: the header, then for each relocation of a section that
**     applies to an ALLOC non-NOTE section, exactly
**     "<applied section>\t<type name>\t<symbol>\t<symbol section>\n", where a
**     symbol without a name is named after its section, the section of an
**     SHN_XINDEX symbol is its SYMTAB_SHNDX entry, SHN_ABS/SHN_COMMON print
**     ABSOLUTE/COMMON and other out-of-range indices "<noname>";
**   --abs-syms: one line per SHN_ABS symbol (index and name);
**   --abs-relocs: one warning line per walked relocation against an SHN_ABS
**     symbol that is not S_ABS/S_REL whitelisted (none: no warning block).
** Expected green. */
#include "relocs_64.c"
#include "relocs_harness.h"

static const char *m_sec_name (const struct rh_model *m, unsigned shndx, char *buf)
{
  unsigned shnum = rh_shnum (m), first_rel = rh_first_rel (m);
  if (shndx < shnum) {
    if (shndx < 8) return rh_secnames[shndx];
    if (m->xindex && shndx == 8) return ".symtab_shndx";
    sprintf (buf, ".rela.%u", shndx - first_rel);
    return buf;
  }
  if (shndx == SHN_ABS) return "ABSOLUTE";
  if (shndx == SHN_COMMON) return "COMMON";
  return "<noname>";
}

static unsigned m_sym_index (const struct rh_sym *s)
{
  return s->raw_shndx == SHN_XINDEX ? s->xsec : s->raw_shndx;
}

static const char *m_sym_name (const struct rh_model *m, const struct rh_sym *s, char *buf)
{
  if (s->cls != NC_EMPTY && s->name[0]) return s->name;
  return m_sec_name (m, m_sym_index (s), buf);
}

static const char *m_type_name (unsigned t)
{
  switch (t) {
  case R_X86_64_NONE: return "R_X86_64_NONE";
  case R_X86_64_64: return "R_X86_64_64";
  case R_X86_64_PC32: return "R_X86_64_PC32";
  case R_X86_64_PLT32: return "R_X86_64_PLT32";
  case R_X86_64_GOTPCREL: return "R_X86_64_GOTPCREL";
  case R_X86_64_32: return "R_X86_64_32";
  case R_X86_64_32S: return "R_X86_64_32S";
  case R_X86_64_16: return "R_X86_64_16";
  case R_X86_64_PC64: return "R_X86_64_PC64";
  case 42: return "R_X86_64_REX_GOTPCRELX";
  default: return "unknown type rel type name";
  }
}

static void test_relocs64_info (hegel_testcase *tc)
{
  struct rh_model *m = hegel_alloc (tc, sizeof *m);
  m->realmode = 0;
  m->ext_shnum = HEGEL_DRAW_BOOL ();
  m->ext_shstrndx = HEGEL_DRAW_BOOL ();
  m->xindex = HEGEL_DRAW_BOOL ();
  rh_draw_syms (tc, m, 1);
  rh_draw_rels (tc, m, RH_MAX_RELSEC);
  int mode = hegel_draw_int (tc, 0, 2);
  rh_note_model (tc, m);
  char msg[96];
  snprintf (msg, sizeof msg, "mode %d (0 reloc-info, 1 abs-syms, 2 abs-relocs) xindex %d ext %d/%d",
            mode, m->xindex, m->ext_shnum, m->ext_shstrndx);
  hegel_note (tc, msg);

  struct rh_image im;
  rh_build (tc, m, &im);
  char *out;
  size_t outlen;
  int died = rh_run (tc, im.buf, im.len, 0, 0, mode == 1, mode == 2, mode == 0, &out, &outlen);
  HEGEL_ASSERT (!died, "relocs died on a well-formed ELF: %s", rh_die_msg);

  if (mode == 0) {
    size_t cap = 256 + (size_t) RH_MAX_RELSEC * RH_MAX_RELS * 160;
    char *e = hegel_alloc (tc, cap);
    size_t n = (size_t) sprintf (e, "reloc section\treloc type\tsymbol\tsymbol section\n");
    for (int k = 0; k < m->nrs; k++) {
      if (!rh_walked (&m->rs[k])) continue;
      for (int j = 0; j < m->rs[k].n; j++) {
        const struct rh_rel *r = &m->rs[k].r[j];
        const struct rh_sym *s = &m->s[r->sym];
        char b1[32], b2[32], b3[32];
        n += (size_t) sprintf (e + n, "%s\t%s\t%s\t%s\n", m_sec_name (m, m->rs[k].applies, b1),
                               m_type_name (r->type), m_sym_name (m, s, b2),
                               m_sec_name (m, m_sym_index (s), b3));
      }
    }
    size_t first = 0;
    while (first < n && first < outlen && out[first] == e[first]) first++;
    snprintf (msg, sizeof msg, "first difference at byte %zu: tool '%.40s' model '%.40s'", first,
              out + (first < outlen ? first : outlen), e + first);
    hegel_note (tc, msg);
    HEGEL_ASSERT (outlen == n && memcmp (out, e, n) == 0, "--reloc-info differs from the model");
  } else if (mode == 1) {
    /* every line after the two header lines, up to the blank line */
    int want[RH_MAX_SYMS + 1], nwant = 0;
    for (int i = 0; i <= m->nsyms; i++) if (m->s[i].raw_shndx == SHN_ABS) want[nwant++] = i;
    char *p = strstr (out ? out : "", "Name\n");
    HEGEL_ASSERT (p != NULL, "no abs-syms header");
    p += 5;
    int got = 0;
    while (*p && *p != '\n') {
      char *eol = strchr (p, '\n');
      HEGEL_ASSERT (eol != NULL, "unterminated line");
      *eol = 0;
      int idx = -1;
      sscanf (p, "%d", &idx);
      const char *nm = strrchr (p, ' ');
      nm = nm ? nm + 1 : p;
      HEGEL_ASSERT (got < nwant && idx == want[got], "abs symbol line %d is index %d, want %d", got,
                    idx, got < nwant ? want[got] : -1);
      char b[32];
      const char *wn = m_sym_name (m, &m->s[idx], b);
      HEGEL_ASSERT (strcmp (nm, wn) == 0, "abs symbol %d named '%s', want '%s'", idx, nm, wn);
      got++;
      p = eol + 1;
    }
    HEGEL_ASSERT (got == nwant, "%d abs symbols printed, model %d", got, nwant);
  } else {
    int nwant = 0;
    const char *names[RH_MAX_RELSEC * RH_MAX_RELS];
    char nb[RH_MAX_RELSEC * RH_MAX_RELS][32];
    for (int k = 0; k < m->nrs; k++) {
      if (!rh_walked (&m->rs[k])) continue;
      for (int j = 0; j < m->rs[k].n; j++) {
        const struct rh_sym *s = &m->s[m->rs[k].r[j].sym];
        if (s->raw_shndx != SHN_ABS || m_abs (m, s) || m_rel (m, s)) continue;
        names[nwant] = m_sym_name (m, s, nb[nwant]);
        nwant++;
      }
    }
    const char *o = out ? out : "";
    if (nwant == 0) {
      HEGEL_ASSERT (outlen == 0, "warning block printed with nothing to warn about: '%.60s'", o);
    } else {
      const char *p = strstr (o, "Sym.Name\n");
      HEGEL_ASSERT (strncmp (o, "WARNING: Absolute relocations present\n", 38) == 0 && p,
                    "no warning header: '%.60s'", o);
      p += 9;
      for (int i = 0; i < nwant; i++) {
        const char *eol = strchr (p, '\n');
        HEGEL_ASSERT (eol != NULL, "missing warning line %d of %d", i, nwant);
        const char *q = eol;
        while (q > p && q[-1] != ' ') q--;
        HEGEL_ASSERT ((size_t) (eol - q) == strlen (names[i]) && !strncmp (q, names[i], eol - q),
                      "warning %d names '%.*s', want '%s'", i, (int) (eol - q), q, names[i]);
        p = eol + 1;
      }
      HEGEL_ASSERT (strcmp (p, "\n") == 0, "trailing output after the warnings: '%.60s'", p);
    }
  }
  free (out);
}

int main (void)
{
  hegel_run_test_n (test_relocs64_info, 1000);
  return 0;
}
