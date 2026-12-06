/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* vdso2c extract() bounds: a well-formed image whose __ex_table header
** carries an arbitrary sh_offset / sh_size (in range, at the edges, or
** anywhere in the field's width).  Property: fail() exactly when the section
** is not inside the raw image (offset > raw_len or size > raw_len - offset),
** otherwise extable[] holds exactly those bytes; never an access outside the
** image.  extract() checks `offset + len > data_len` in unsigned long: for
** ELF64 the sum can wrap past 2^64 and the check passes: expected red (ASan
** out-of-bounds read).  ELF32 fields are 32-bit, so they cannot wrap there. */
#include "vdso2c_harness.h"

static void test_vdso2c_extract (hegel_testcase *tc)
{
  struct vd_model *m = hegel_alloc (tc, sizeof *m);
  vd_draw (tc, m);
  if (!m->name) m->name = "vdso_image_64";
  m->ext = true;
  m->ext_forced = true;
  struct vd_layout l;
  vd_build (tc, m, &l);           /* for the raw length */
  uint64_t width = m->bits == 64 ? UINT64_MAX : UINT32_MAX;
  int kind = hegel_draw_int (tc, 0, 3);
  uint64_t len = l.len;
  if (kind == 0) {                /* inside */
    m->ext_off_v = hegel_draw_u64 (tc, 0, len);
    m->ext_size_v = hegel_draw_u64 (tc, 0, len - m->ext_off_v);
  } else if (kind == 1) {         /* just past the end */
    m->ext_off_v = hegel_draw_u64 (tc, 0, len);
    m->ext_size_v = len - m->ext_off_v + hegel_draw_u64 (tc, 1, 8);
  } else if (kind == 2) {         /* a huge offset, small size */
    m->ext_off_v = width - hegel_draw_u64 (tc, 0, 64);
    m->ext_size_v = hegel_draw_u64 (tc, 0, 128);
  } else {                        /* anything */
    m->ext_off_v = hegel_draw_u64 (tc, 0, width);
    m->ext_size_v = hegel_draw_u64 (tc, 0, width);
  }
  unsigned char *raw = vd_build (tc, m, &l);
  bool inside = m->ext_off_v <= l.len && m->ext_size_v <= l.len - m->ext_off_v;
  char msg[128];
  snprintf (msg, sizeof msg, "ELF%d raw %zu: __ex_table offset 0x%llx size 0x%llx (inside %d)",
            m->bits, l.len, (unsigned long long) m->ext_off_v,
            (unsigned long long) m->ext_size_v, inside);
  hegel_note (tc, msg);
  char *out;
  size_t outlen;
  int failed = vd_run (tc, m, raw, l.len, &out, &outlen);
  HEGEL_ASSERT (failed == !inside, "section %s the image, fail() %s", inside ? "inside" : "outside",
                failed ? "reached" : "not reached");
  if (inside) {
    char decl[96];
    snprintf (decl, sizeof decl, "static const unsigned char extable[%llu] = {",
              (unsigned long long) m->ext_size_v);
    const char *q = strstr (out, decl);
    HEGEL_ASSERT (q != NULL, "no '%s'", decl);
    unsigned char *eb = hegel_alloc (tc, m->ext_size_v + 1);
    size_t en = vd_parse_bytes (q + strlen (decl), eb, m->ext_size_v + 1, NULL);
    HEGEL_ASSERT (en == m->ext_size_v && memcmp (eb, raw + m->ext_off_v, en) == 0,
                  "extable holds %zu bytes, not the section's %llu", en,
                  (unsigned long long) m->ext_size_v);
  }
  free (out);
}

int main (void)
{
  hegel_run_test_n (test_vdso2c_extract, 500);
  return 0;
}
