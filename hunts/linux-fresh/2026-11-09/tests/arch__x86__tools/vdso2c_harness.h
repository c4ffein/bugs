/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared harness for arch/x86/tools/vdso2c.c: the tool is #included with
** main renamed and exit() caught (fail() calls exit(1)); go() runs on an
** in-memory vDSO-like image built from a model (vdso2c_build.h, included
** for ELF64 and ELF32), its output captured with open_memstream. */
#ifndef VDSO2C_HARNESS_H
#define VDSO2C_HARNESS_H

/* everything vdso2c.c includes, before exit() is redefined */
#include <inttypes.h>
#include <stdint.h>
#include <unistd.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <err.h>
#include <setjmp.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <tools/le_byteshift.h>
#include <linux/elf.h>
#include <linux/types.h>
#include <linux/kernel.h>

static jmp_buf vd_jmp;
static int vd_failed;
__attribute__((noreturn)) static void vd_exit (int code)
{
  (void) code;
  vd_failed = 1;
  longjmp (vd_jmp, 1);
}

#define exit(c) vd_exit (c)
#define main vdso2c_main
#include <vdso2c.c>
#undef main
#undef exit

#include "hegel_c.h"

#define VD_NREQ ((int) NSYMS)
#define VD_MAX_SYMS 14
#define VD_MAX_EXT 64

struct vd_symdef {
  int req;                /* index into required_syms[], or -1 */
  char name[24];
  int64_t value;          /* as the signed type of the ELF width */
};

struct vd_model {
  int bits;               /* 64 or 32 */
  size_t slen;            /* stripped image */
  unsigned char *stripped;
  size_t load;            /* PT_LOAD filesz == memsz */
  int ndyn;               /* dynamic entries before DT_NULL */
  int64_t dyn[6];
  int nafter;             /* entries after DT_NULL (ignored by the tool) */
  int64_t after[2];
  int nsym;               /* symbols 1..nsym */
  struct vd_symdef s[VD_MAX_SYMS + 1];
  bool alt;
  uint32_t alt_off, alt_size;
  bool ext;
  size_t ext_len;
  unsigned char ext_bytes[VD_MAX_EXT];
  bool ext_forced;        /* use ext_off_v / ext_size_v as the header says */
  uint64_t ext_off_v, ext_size_v;
  const char *name;       /* image name; NULL = raw .so output */
  /* defects (test_vdso2c_reject) */
  int defect;
};

enum {
  VD_OK = 0, VD_NOT_DYN, VD_NO_LOAD, VD_TWO_LOADS, VD_LOAD_OFFSET, VD_MEMSZ, VD_SHORT_STRIPPED,
  VD_NO_DYNAMIC, VD_DYN_REL, VD_NO_SYMTAB, VD_DUP_SYM, VD_NDEFECTS
};

/* where things landed in the raw image */
struct vd_layout {
  size_t len, phoff, dynoff, symoff, stroff, shstroff, extoff, shoff;
  unsigned shnum, sec_symtab, sec_strtab, sec_shstr, sec_ext, sec_alt;
};

static size_t vd_al8 (size_t x) { return (x + 7) & ~(size_t) 7; }

#define VB 64
#include "vdso2c_build.h"
#undef VB
#define VB 32
#include "vdso2c_build.h"
#undef VB

static unsigned char *vd_build (hegel_testcase *tc, const struct vd_model *m, struct vd_layout *l)
{
  return m->bits == 64 ? vd_build64 (tc, m, l) : vd_build32 (tc, m, l);
}

/* Draw a valid model (no defect). */
static void vd_draw (hegel_testcase *tc, struct vd_model *m)
{
  m->bits = HEGEL_DRAW_BOOL () ? 64 : 32;
  m->slen = (size_t) hegel_draw_int (tc, 1, 9000);
  m->stripped = hegel_alloc (tc, m->slen);
  hegel_draw_bytes (tc, (int) m->slen, (int) m->slen, m->stripped, (int) m->slen);
  m->load = m->slen - (size_t) hegel_draw_int (tc, 0, m->slen > 16 ? 16 : (int) m->slen - 1);
  static const int64_t safe[] = { DT_HASH, DT_STRTAB, DT_SYMTAB, DT_STRSZ, DT_SYMENT, DT_SONAME,
                                  30 /* DT_FLAGS */, 0x6ffffef5 /* DT_GNU_HASH */ };
  static const int64_t rel[] = { DT_REL, DT_RELSZ, DT_RELA, DT_RELENT, DT_TEXTREL };
  m->ndyn = hegel_draw_int (tc, 0, 6);
  for (int i = 0; i < m->ndyn; i++) m->dyn[i] = safe[hegel_draw_int (tc, 0, 7)];
  m->nafter = hegel_draw_int (tc, 0, 2);
  for (int i = 0; i < m->nafter; i++) m->after[i] = rel[hegel_draw_int (tc, 0, 4)];
  m->nsym = hegel_draw_int (tc, 0, VD_MAX_SYMS);
  bool used[64] = { false };
  for (int i = 1; i <= m->nsym; i++) {
    struct vd_symdef *s = &m->s[i];
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int k = hegel_draw_int (tc, -1, VD_NREQ - 1);
    if (k >= 0 && used[k]) k = -1;
    s->req = k;
    if (k >= 0) {
      used[k] = true;
      snprintf (s->name, sizeof s->name, "%s", "");
    } else {
      snprintf (s->name, sizeof s->name, "f%d", hegel_draw_int (tc, 0, 9999));
    }
    if (m->bits == 64) s->value = hegel_draw_i64 (tc, INT64_MIN, INT64_MAX);
    else s->value = hegel_draw_i64 (tc, INT32_MIN, INT32_MAX);
    if (s->value == 0) s->value = 1;
    hegel_stop_span (tc, 0);
  }
  m->alt = HEGEL_DRAW_BOOL ();
  m->alt_off = (uint32_t) hegel_draw_int (tc, 0, 100000);
  m->alt_size = (uint32_t) hegel_draw_int (tc, 0, 4096);
  m->ext = HEGEL_DRAW_BOOL ();
  m->ext_len = (size_t) hegel_draw_int (tc, 0, VD_MAX_EXT);
  hegel_draw_bytes (tc, (int) m->ext_len, (int) m->ext_len, m->ext_bytes, VD_MAX_EXT);
  m->name = hegel_draw_int (tc, 0, 7) == 0 ? NULL : (HEGEL_DRAW_BOOL () ? "vdso_image_64"
                                                                         : "vdso_image_x32");
}

static const char *vd_sym_name (const struct vd_symdef *s)
{
  return s->req >= 0 ? required_syms[s->req].name : s->name;
}

/* Run go(); returns 1 if fail() was reached.  *out is malloc'd. */
static int vd_run (hegel_testcase *tc, const struct vd_model *m, unsigned char *raw, size_t rawlen,
                   char **out, size_t *outlen)
{
  static char *buf;
  static size_t blen;
  buf = NULL;
  blen = 0;
  FILE *f = open_memstream (&buf, &blen);
  if (!f) hegel_health_fail ("open_memstream failed");
  vd_failed = 0;
  if (setjmp (vd_jmp) == 0)
    go (raw, rawlen, m->stripped, m->slen, f, m->name);
  fclose (f);
  if (vd_failed) hegel_note (tc, "vdso2c reached fail()");
  *out = buf;
  *outlen = blen;
  return vd_failed;
}

/* Parse a "{ 0xAB, 0xCD, ... }" byte list starting at p; returns count. */
static size_t vd_parse_bytes (const char *p, unsigned char *dst, size_t cap, const char **endp)
{
  size_t n = 0;
  for (;;) {
    while (*p == ' ' || *p == '\n' || *p == '\t') p++;
    if (p[0] != '0' || p[1] != 'x') break;
    char *e;
    unsigned long v = strtoul (p, &e, 16);
    if (n < cap) dst[n] = (unsigned char) v;
    n++;
    p = e;
    if (*p == ',') p++;
  }
  if (endp) *endp = p;
  return n;
}

/* The ".field = value," line's value, or false when absent. */
static bool vd_field (const char *out, const char *field, long long *v)
{
  char key[96];
  snprintf (key, sizeof key, "\t.%s = ", field);
  const char *p = strstr (out, key);
  if (!p) return false;
  *v = strtoll (p + strlen (key), NULL, 10);
  return true;
}

#endif /* VDSO2C_HARNESS_H */
