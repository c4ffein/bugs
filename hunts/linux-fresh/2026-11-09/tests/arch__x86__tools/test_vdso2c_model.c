/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* vdso2c go64 / go32 against a model.  A well-formed vDSO-like image (ELF64
** or ELF32 ET_DYN, one PT_LOAD at 0 with filesz == memsz <= the stripped
** length, a PT_DYNAMIC with no relocation tag before DT_NULL -- relocation
** tags after DT_NULL must be ignored --, a symbol table holding some of
** required_syms[] once each with nonzero values (negative ones included) and
** other symbols, optional .altinstructions and __ex_table) is accepted and:
**   - with no image name, the output is exactly the stripped image;
**   - otherwise raw_data[] is the stripped length rounded up to 4096 and
**     holds the stripped bytes; .size is that length; .alt/.alt_len and
**     .extable_base/.extable_len and the extable[] bytes appear exactly when
**     those sections exist; there is one .sym_<name> = <signed value> line
**     per required symbol present and none for the absent ones; the image
**     struct and its initcall are named after the image.
** Expected green. */
#include "vdso2c_harness.h"

static void test_vdso2c_model (hegel_testcase *tc)
{
  struct vd_model *m = hegel_alloc (tc, sizeof *m);
  vd_draw (tc, m);
  struct vd_layout l;
  unsigned char *raw = vd_build (tc, m, &l);
  char msg[160];
  snprintf (msg, sizeof msg, "ELF%d stripped %zu load %zu syms %d dyn %d+%d alt %d ext %d (%zu) name %s",
            m->bits, m->slen, m->load, m->nsym, m->ndyn, m->nafter, m->alt, m->ext, m->ext_len,
            m->name ? m->name : "(none)");
  hegel_note (tc, msg);

  char *out;
  size_t outlen;
  int failed = vd_run (tc, m, raw, l.len, &out, &outlen);
  HEGEL_ASSERT (!failed, "well-formed image rejected");
  if (!m->name) {
    HEGEL_ASSERT (outlen == m->slen && memcmp (out, m->stripped, m->slen) == 0,
                  "raw output is %zu bytes, not the %zu stripped bytes", outlen, m->slen);
    free (out);
    return;
  }
  size_t mapping = (m->slen + 4095) / 4096 * 4096;
  unsigned long rd = 0;
  const char *p = strstr (out, "raw_data[");
  HEGEL_ASSERT (p && sscanf (p, "raw_data[%lu]", &rd) == 1, "no raw_data declaration");
  HEGEL_ASSERT (rd == mapping, "raw_data[%lu], want %zu", rd, mapping);
  p = strstr (p, "= {");
  HEGEL_ASSERT (p != NULL, "no raw_data initializer");
  unsigned char *bytes = hegel_alloc (tc, m->slen + 1);
  const char *end;
  size_t n = vd_parse_bytes (p + 3, bytes, m->slen + 1, &end);
  HEGEL_ASSERT (n == m->slen && memcmp (bytes, m->stripped, m->slen) == 0,
                "raw_data holds %zu bytes, want the %zu stripped bytes", n, m->slen);

  long long v;
  HEGEL_ASSERT (vd_field (out, "size", &v) && (size_t) v == mapping, ".size wrong or missing");
  bool has = vd_field (out, "alt", &v);
  HEGEL_ASSERT (has == m->alt, ".alt present %d, section present %d", has, m->alt);
  if (m->alt) {
    HEGEL_ASSERT (v == m->alt_off, ".alt = %lld, want %u", v, m->alt_off);
    HEGEL_ASSERT (vd_field (out, "alt_len", &v) && v == m->alt_size, ".alt_len wrong");
  }
  has = vd_field (out, "extable_base", &v);
  HEGEL_ASSERT (has == m->ext, ".extable_base present %d, section present %d", has, m->ext);
  if (m->ext) {
    HEGEL_ASSERT ((size_t) v == l.extoff, ".extable_base = %lld, want %zu", v, l.extoff);
    HEGEL_ASSERT (vd_field (out, "extable_len", &v) && (size_t) v == m->ext_len,
                  ".extable_len wrong");
    char decl[96];
    snprintf (decl, sizeof decl, "static const unsigned char extable[%zu] = {", m->ext_len);
    const char *q = strstr (out, decl);
    HEGEL_ASSERT (q != NULL, "no '%s'", decl);
    unsigned char eb[VD_MAX_EXT + 1];
    size_t en = vd_parse_bytes (q + strlen (decl), eb, sizeof eb, NULL);
    HEGEL_ASSERT (en == m->ext_len && memcmp (eb, m->ext_bytes, en) == 0,
                  "extable holds %zu bytes, want %zu", en, m->ext_len);
  }
  for (int k = 0; k < VD_NREQ; k++) {
    int def = 0;
    for (int i = 1; i <= m->nsym; i++) if (m->s[i].req == k) def = i;
    char field[80];
    snprintf (field, sizeof field, "sym_%s", required_syms[k].name);
    has = vd_field (out, field, &v);
    HEGEL_ASSERT (has == (def != 0), ".%s present %d, symbol defined %d", field, has, def != 0);
    if (def)
      HEGEL_ASSERT (v == m->s[def].value, ".%s = %lld, want %lld", field, v,
                    (long long) m->s[def].value);
  }
  char want[96];
  snprintf (want, sizeof want, "const struct vdso_image %s = {", m->name);
  HEGEL_ASSERT (strstr (out, want) != NULL, "no '%s'", want);
  snprintf (want, sizeof want, "subsys_initcall(init_%s);", m->name);
  HEGEL_ASSERT (strstr (out, want) != NULL, "no '%s'", want);
  free (out);
}

int main (void)
{
  hegel_run_test_n (test_vdso2c_model, 500);
  return 0;
}
