/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared harness for arch/x86/tools/relocs.c.  Include it right after
** relocs_64.c or relocs_32.c (which define ELF_BITS, Elf_* and include
** relocs.c): it catches die() with a longjmp, runs process_{64,32} on an
** in-memory image (fmemopen) with stdout captured (open_memstream), and
** builds that image from a model the tests draw.
**
** The model ELF (section indices):
**   0 null, 1 .text (ALLOC|EXEC), 2 .data (ALLOC|WRITE), 3 .note (NOTE, ALLOC),
**   4 .comment (not ALLOC), 5 .symtab (link 6), 6 .strtab, 7 .shstrtab,
**   [8 .symtab_shndx when xindex], then the relocation sections (link 5,
**   info = the section they apply to).
** Symbol names come from classes whose relocs.c regex verdict is known by
** construction (names chosen so they match, or certainly do not match, the
** tool's sym_regex_kernel / sym_regex_realmode patterns). */
#ifndef RELOCS_HARNESS_H
#define RELOCS_HARNESS_H

#include <setjmp.h>
#include "hegel_c.h"

#if ELF_BITS == 64
# define RH_R_INFO(s, t)  ELF64_R_INFO ((s), (t))
# define RH_ST_INFO(b, t) ELF64_ST_INFO ((b), (t))
#else
# define RH_R_INFO(s, t)  ELF32_R_INFO ((s), (t))
# define RH_ST_INFO(b, t) ELF32_ST_INFO ((b), (t))
#endif

/* ---- die() ---- */
static jmp_buf rh_die_jmp;
static int rh_died;
static char rh_die_msg[256];

void die (char *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  vsnprintf (rh_die_msg, sizeof rh_die_msg, fmt, ap);
  va_end (ap);
  rh_died = 1;
  longjmp (rh_die_jmp, 1);
}

/* Run process() on img; *out gets what it printed.  Returns 1 if it died. */
static int rh_run (hegel_testcase *tc, const unsigned char *img, size_t len, int real, int text,
                   int abs_syms, int abs_relocs, int info, char **out, size_t *outlen)
{
  static char *buf;
  static size_t blen;
  FILE *in = fmemopen ((void *) img, len, "r");
  if (!in) hegel_health_fail ("fmemopen failed");
  buf = NULL;
  blen = 0;
  FILE *mem = open_memstream (&buf, &blen);
  if (!mem) hegel_health_fail ("open_memstream failed");
  FILE *saved = stdout;
  rh_died = 0;
  rh_die_msg[0] = 0;
  stdout = mem;
  if (setjmp (rh_die_jmp) == 0)
    process (in, real, text, abs_syms, abs_relocs, info);
  fflush (mem);
  stdout = saved;
  fclose (mem);
  fclose (in);
  if (rh_died) {
    char msg[300];
    snprintf (msg, sizeof msg, "relocs died: %s", rh_die_msg);
    hegel_note (tc, msg);
  }
  *out = buf;
  *outlen = blen;
  return rh_died;
}

/* ---- the model ---- */
enum { NC_PLAIN, NC_ABS, NC_REL, NC_PA, NC_SEG, NC_EMPTY, NC_COUNT };

#define RH_MAX_SYMS   10
#define RH_MAX_RELSEC 3
#define RH_MAX_RELS   8
#define RH_SEC_TEXT    1
#define RH_SEC_DATA    2
#define RH_SEC_NOTE    3
#define RH_SEC_COMMENT 4
#define RH_SEC_SYMTAB  5
#define RH_SEC_STRTAB  6
#define RH_SEC_SHSTR   7

struct rh_sym {
  int cls;
  char name[32];
  unsigned raw_shndx;     /* what st_shndx holds */
  unsigned xsec;          /* the SYMTAB_SHNDX entry when raw_shndx == SHN_XINDEX */
  Elf_Addr value;
  unsigned char info;
};
struct rh_rel { unsigned sym; unsigned type; Elf_Addr offset; };
struct rh_relsec { unsigned applies; int n; struct rh_rel r[RH_MAX_RELS]; };
struct rh_model {
  int realmode;           /* name pools for --realmode (32-bit only) */
  int nsyms;              /* symbols 1..nsyms (0 is the null symbol) */
  struct rh_sym s[RH_MAX_SYMS + 1];
  int nrs;
  struct rh_relsec rs[RH_MAX_RELSEC];
  bool ext_shnum, ext_shstrndx, xindex;
};

static const char *rh_secnames[] = {
  "", ".text", ".data", ".note", ".comment", ".symtab", ".strtab", ".shstrtab",
};

static unsigned rh_shnum (const struct rh_model *m) { return 8 + (m->xindex ? 1 : 0) + m->nrs; }
static unsigned rh_first_rel (const struct rh_model *m) { return 8 + (m->xindex ? 1 : 0); }

/* Names per class: kernel-mode pools, then realmode pools. */
static void rh_pick_name (hegel_testcase *tc, struct rh_sym *s, int realmode)
{
  static const char *k_abs[] = { "__crc_foo", "VDSO_bar", "__kcfi_typeid_x", "xen_elfnote_a_offset" };
  static const char *k_rel[] = { "_end", "jiffies", "__init_begin", "__start___param", "__end_rodata" };
  static const char *k_plain[] = { "jiffies2", "x_end", "__crc", "VDS", "__init_middle" };
  static const char *r_pa[] = { "pa_foo", "pa_", "pa_trampoline" };
  static const char *r_seg[] = { "real_mode_seg" };
  static const char *r_plain[] = { "real_mode_seg2", "xpa_", "p_a" };
  int c;
  if (!realmode) {
    c = hegel_draw_int (tc, 0, 3);
    s->cls = c == 0 ? NC_PLAIN : c == 1 ? NC_ABS : c == 2 ? NC_REL : NC_EMPTY;
  } else {
    c = hegel_draw_int (tc, 0, 3);
    s->cls = c == 0 ? NC_PLAIN : c == 1 ? NC_PA : c == 2 ? NC_SEG : NC_EMPTY;
  }
  switch (s->cls) {
  case NC_ABS: strcpy (s->name, k_abs[hegel_draw_int (tc, 0, 3)]); break;
  case NC_REL: strcpy (s->name, k_rel[hegel_draw_int (tc, 0, 4)]); break;
  case NC_PA:  strcpy (s->name, r_pa[hegel_draw_int (tc, 0, 2)]); break;
  case NC_SEG: strcpy (s->name, r_seg[0]); break;
  case NC_EMPTY: s->name[0] = 0; break;
  default:
    if (hegel_draw_int (tc, 0, 2) == 0)
      strcpy (s->name, realmode ? r_plain[hegel_draw_int (tc, 0, 2)]
                                : k_plain[hegel_draw_int (tc, 0, 4)]);
    else
      snprintf (s->name, sizeof s->name, "s%d", hegel_draw_int (tc, 0, 99999));
  }
}

/* Regex verdicts, per the classes (realmode has no S_ABS pattern; there
** S_REL and S_LIN are both "^pa_", S_SEG "^real_mode_seg$"). */
static bool m_abs (const struct rh_model *m, const struct rh_sym *s)
{ return !m->realmode && s->cls == NC_ABS; }
static bool m_rel (const struct rh_model *m, const struct rh_sym *s)
{ return m->realmode ? s->cls == NC_PA : s->cls == NC_REL; }
static bool m_seg (const struct rh_model *m, const struct rh_sym *s)
{ return m->realmode && s->cls == NC_SEG; }
static bool m_lin (const struct rh_model *m, const struct rh_sym *s)
{ return m->realmode && s->cls == NC_PA; }

/* Draw the symbols; shndx_mode 0 = UNDEF/ABS/.text/.data only, 1 = also
** COMMON, a reserved index, and SHN_XINDEX (needs m->xindex). */
static void rh_draw_syms (hegel_testcase *tc, struct rh_model *m, int shndx_mode)
{
  m->nsyms = hegel_draw_int (tc, 1, RH_MAX_SYMS);
  for (int i = 1; i <= m->nsyms; i++) {
    struct rh_sym *s = &m->s[i];
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    rh_pick_name (tc, s, m->realmode);
    int k = hegel_draw_int (tc, 0, shndx_mode ? 6 : 3);
    s->xsec = 0;
    switch (k) {
    case 0: s->raw_shndx = SHN_UNDEF; break;
    case 1: s->raw_shndx = SHN_ABS; break;
    case 2: s->raw_shndx = RH_SEC_TEXT; break;
    case 3: s->raw_shndx = RH_SEC_DATA; break;
    case 4: s->raw_shndx = SHN_COMMON; break;
    case 5: s->raw_shndx = 0xff20; break;     /* SHN_LOPROC range: no name */
    default:
      if (m->xindex) {
        s->raw_shndx = SHN_XINDEX;
        s->xsec = (unsigned) hegel_draw_int (tc, 0, 7);
      } else {
        s->raw_shndx = RH_SEC_TEXT;
      }
    }
    s->value = (Elf_Addr) hegel_draw_u64 (tc, 0, (Elf_Addr) -1);
    s->info = RH_ST_INFO (hegel_draw_int (tc, 0, 2), hegel_draw_int (tc, 0, 6));
    hegel_stop_span (tc, 0);
  }
}

static Elf_Addr rh_draw_offset (hegel_testcase *tc)
{
#if ELF_BITS == 64
  switch (hegel_draw_int (tc, 0, 4)) {
  case 0: return hegel_draw_u64 (tc, 0, 0xffff);
  case 1: return 0xffffffff80000000ULL + hegel_draw_u64 (tc, 0, 0x7fffffffULL);
  case 2: return 0x7fffffffULL - hegel_draw_u64 (tc, 0, 2) + hegel_draw_u64 (tc, 0, 2);
  case 3: return 0xffffffff80000000ULL - hegel_draw_u64 (tc, 0, 2) + hegel_draw_u64 (tc, 0, 1);
  default: return hegel_draw_u64 (tc, 0, UINT64_MAX);
  }
#else
  return (Elf_Addr) hegel_draw_u64 (tc, 0, UINT32_MAX);
#endif
}

/* Relocation types the tool knows, plus a few it does not. */
static unsigned rh_draw_type (hegel_testcase *tc)
{
#if ELF_BITS == 64
  static const unsigned t[] = {
    R_X86_64_NONE, R_X86_64_PC32, R_X86_64_PLT32, 42 /* REX_GOTPCRELX */, R_X86_64_PC64,
    R_X86_64_64, R_X86_64_32, R_X86_64_32S,
    R_X86_64_64, R_X86_64_32, R_X86_64_32S,
    R_X86_64_GOTPCREL, R_X86_64_16, 30, 50,
  };
  int n = (int) (sizeof t / sizeof t[0]);
  int i = hegel_draw_int (tc, 0, n - 1);
  return t[i];
#else
  static const unsigned t[] = {
    R_386_NONE, R_386_PC32, R_386_PC16, R_386_PC8, R_386_PLT32,
    R_386_32, R_386_32, R_386_16, R_386_16, R_386_32,
    R_386_GOT32, R_386_8, 40,
  };
  int n = (int) (sizeof t / sizeof t[0]);
  int i = hegel_draw_int (tc, 0, n - 1);
  return t[i];
#endif
}

static void rh_draw_rels (hegel_testcase *tc, struct rh_model *m, int max_secs)
{
  m->nrs = hegel_draw_int (tc, 1, max_secs);
  for (int k = 0; k < m->nrs; k++) {
    struct rh_relsec *rs = &m->rs[k];
    int a = hegel_draw_int (tc, 0, 5);
    rs->applies = a <= 2 ? RH_SEC_TEXT : a == 3 ? RH_SEC_DATA : a == 4 ? RH_SEC_NOTE : RH_SEC_COMMENT;
    rs->n = hegel_draw_int (tc, 0, RH_MAX_RELS);
    hegel_start_span (tc, HEGEL_SPAN_LIST);
    for (int j = 0; j < rs->n; j++) {
      hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
      rs->r[j].sym = (unsigned) hegel_draw_int (tc, 0, m->nsyms);
      rs->r[j].type = rh_draw_type (tc);
      rs->r[j].offset = rh_draw_offset (tc);
      hegel_stop_span (tc, 0);
    }
    hegel_stop_span (tc, 0);
  }
}

/* ---- the image ---- */
struct rh_image {
  unsigned char *buf;
  size_t len;
  size_t shoff;           /* where the section headers start */
  size_t symoff;          /* where .symtab's data starts */
  size_t reloff[RH_MAX_RELSEC];
};

static size_t rh_align8 (size_t x) { return (x + 7) & ~(size_t) 7; }

static void rh_build (hegel_testcase *tc, const struct rh_model *m, struct rh_image *im)
{
  unsigned shnum = rh_shnum (m), first_rel = rh_first_rel (m);
  /* string tables */
  char strtab[RH_MAX_SYMS * 32 + 2];
  unsigned st_name[RH_MAX_SYMS + 1];
  size_t strlen_ = 1;
  strtab[0] = 0;
  for (int i = 1; i <= m->nsyms; i++) {
    const struct rh_sym *s = &m->s[i];
    if (s->cls == NC_EMPTY) { st_name[i] = 0; continue; }
    st_name[i] = (unsigned) strlen_;
    memcpy (strtab + strlen_, s->name, strlen (s->name) + 1);
    strlen_ += strlen (s->name) + 1;
  }
  char shstr[256];
  unsigned sh_name[8 + 1 + RH_MAX_RELSEC];
  size_t shlen = 1;
  shstr[0] = 0;
  for (unsigned i = 0; i < shnum; i++) {
    char nm[32];
    if (i == 0) { sh_name[0] = 0; continue; }
    if (i < 8) snprintf (nm, sizeof nm, "%s", rh_secnames[i]);
    else if (m->xindex && i == 8) snprintf (nm, sizeof nm, ".symtab_shndx");
    else snprintf (nm, sizeof nm, ".rel%s.%u", ELF_BITS == 64 ? "a" : "", i - first_rel);
    sh_name[i] = (unsigned) shlen;
    memcpy (shstr + shlen, nm, strlen (nm) + 1);
    shlen += strlen (nm) + 1;
  }
  size_t nsym = (size_t) m->nsyms + 1;
  size_t off = rh_align8 (sizeof (Elf_Ehdr));
  size_t o_sym = off;               off = rh_align8 (off + nsym * sizeof (Elf_Sym));
  size_t o_str = off;               off = rh_align8 (off + strlen_);
  size_t o_shs = off;               off = rh_align8 (off + shlen);
  size_t o_x = off;                 if (m->xindex) off = rh_align8 (off + nsym * 4);
  size_t o_rel[RH_MAX_RELSEC];
  for (int k = 0; k < m->nrs; k++) {
    o_rel[k] = off;
    off = rh_align8 (off + (size_t) m->rs[k].n * sizeof (Elf_Rel));
  }
  size_t o_sh = off;
  off += shnum * sizeof (Elf_Shdr);

  unsigned char *b = hegel_alloc (tc, off);
  Elf_Ehdr *eh = (Elf_Ehdr *) b;
  memcpy (eh->e_ident, ELFMAG, SELFMAG);
  eh->e_ident[EI_CLASS] = ELF_CLASS;
  eh->e_ident[EI_DATA] = ELFDATA2LSB;
  eh->e_ident[EI_VERSION] = EV_CURRENT;
  eh->e_type = ET_EXEC;
  eh->e_machine = ELF_MACHINE;
  eh->e_version = EV_CURRENT;
  eh->e_shoff = o_sh;
  eh->e_ehsize = sizeof (Elf_Ehdr);
  eh->e_phentsize = sizeof (Elf_Phdr);
  eh->e_shentsize = sizeof (Elf_Shdr);
  eh->e_shnum = m->ext_shnum ? 0 : shnum;
  eh->e_shstrndx = m->ext_shstrndx ? SHN_XINDEX : RH_SEC_SHSTR;

  Elf_Sym *sym = (Elf_Sym *) (b + o_sym);
  uint32_t *xs = (uint32_t *) (b + o_x);
  for (int i = 1; i <= m->nsyms; i++) {
    const struct rh_sym *s = &m->s[i];
    sym[i].st_name = st_name[i];
    sym[i].st_info = s->info;
    sym[i].st_shndx = (uint16_t) s->raw_shndx;
    sym[i].st_value = s->value;
    sym[i].st_size = (unsigned) i * 8;
    if (m->xindex) xs[i] = s->raw_shndx == SHN_XINDEX ? s->xsec : 0;
  }
  memcpy (b + o_str, strtab, strlen_);
  memcpy (b + o_shs, shstr, shlen);
  for (int k = 0; k < m->nrs; k++) {
    Elf_Rel *r = (Elf_Rel *) (b + o_rel[k]);
    for (int j = 0; j < m->rs[k].n; j++) {
      r[j].r_offset = m->rs[k].r[j].offset;
      r[j].r_info = RH_R_INFO (m->rs[k].r[j].sym, m->rs[k].r[j].type);
#if ELF_BITS == 64
      r[j].r_addend = -4;
#endif
    }
  }
  Elf_Shdr *sh = (Elf_Shdr *) (b + o_sh);
  for (unsigned i = 0; i < shnum; i++) sh[i].sh_name = sh_name[i];
  if (m->ext_shnum) sh[0].sh_size = shnum;
  if (m->ext_shstrndx) sh[0].sh_link = RH_SEC_SHSTR;
  sh[1].sh_type = SHT_PROGBITS; sh[1].sh_flags = SHF_ALLOC | SHF_EXECINSTR;
  sh[1].sh_addr = 0xffffffff81000000ULL & (Elf_Addr) -1;
  sh[2].sh_type = SHT_PROGBITS; sh[2].sh_flags = SHF_ALLOC | SHF_WRITE;
  sh[3].sh_type = SHT_NOTE;     sh[3].sh_flags = SHF_ALLOC;
  sh[4].sh_type = SHT_PROGBITS; sh[4].sh_flags = 0;
  sh[5].sh_type = SHT_SYMTAB; sh[5].sh_offset = o_sym; sh[5].sh_size = nsym * sizeof (Elf_Sym);
  sh[5].sh_link = RH_SEC_STRTAB; sh[5].sh_info = 1; sh[5].sh_entsize = sizeof (Elf_Sym);
  sh[6].sh_type = SHT_STRTAB; sh[6].sh_offset = o_str; sh[6].sh_size = strlen_;
  sh[7].sh_type = SHT_STRTAB; sh[7].sh_offset = o_shs; sh[7].sh_size = shlen;
  if (m->xindex) {
    sh[8].sh_type = SHT_SYMTAB_SHNDX; sh[8].sh_offset = o_x; sh[8].sh_size = nsym * 4;
    sh[8].sh_link = RH_SEC_SYMTAB; sh[8].sh_entsize = 4;
  }
  for (int k = 0; k < m->nrs; k++) {
    Elf_Shdr *rs = &sh[first_rel + k];
    rs->sh_type = SHT_REL_TYPE;
    rs->sh_flags = SHF_INFO_LINK;
    rs->sh_offset = o_rel[k];
    rs->sh_size = (size_t) m->rs[k].n * sizeof (Elf_Rel);
    rs->sh_link = RH_SEC_SYMTAB;
    rs->sh_info = m->rs[k].applies;
    rs->sh_entsize = sizeof (Elf_Rel);
  }
  im->buf = b;
  im->len = off;
  im->shoff = o_sh;
  im->symoff = o_sym;
  for (int k = 0; k < m->nrs; k++) im->reloff[k] = o_rel[k];
}

/* Is relocation section k processed by walk_relocs (applies to an ALLOC,
** non-NOTE section)? */
static bool rh_walked (const struct rh_relsec *rs)
{
  return rs->applies == RH_SEC_TEXT || rs->applies == RH_SEC_DATA;
}

static int cmp_u32 (const void *a, const void *b)
{
  uint32_t x = *(const uint32_t *) a, y = *(const uint32_t *) b;
  return x < y ? -1 : x > y;
}

/* Expected output as a byte string: binary u32 LE words, or ".long" text. */
struct rh_out { unsigned char *b; size_t n, cap; };
static void rh_out_word (struct rh_out *o, uint32_t v, int text)
{
  char t[32];
  if (text) {
    int k = snprintf (t, sizeof t, "\t.long 0x%08" PRIx32 "\n", v);
    memcpy (o->b + o->n, t, (size_t) k);
    o->n += (size_t) k;
  } else {
    o->b[o->n++] = v & 0xff; o->b[o->n++] = (v >> 8) & 0xff;
    o->b[o->n++] = (v >> 16) & 0xff; o->b[o->n++] = (v >> 24) & 0xff;
  }
}

static void rh_note_model (hegel_testcase *tc, const struct rh_model *m)
{
  char msg[200];
  for (int i = 1; i <= m->nsyms; i++) {
    const struct rh_sym *s = &m->s[i];
    snprintf (msg, sizeof msg, "sym %d '%s' cls %d shndx 0x%x xsec %u", i, s->name, s->cls,
              s->raw_shndx, s->xsec);
    hegel_note (tc, msg);
  }
  for (int k = 0; k < m->nrs; k++)
    for (int j = 0; j < m->rs[k].n; j++) {
      snprintf (msg, sizeof msg, "relsec %d (applies %u) rel %d: sym %u type %u off 0x%llx", k,
                m->rs[k].applies, j, m->rs[k].r[j].sym, m->rs[k].r[j].type,
                (unsigned long long) m->rs[k].r[j].offset);
      hegel_note (tc, msg);
    }
}

#endif /* RELOCS_HARNESS_H */
