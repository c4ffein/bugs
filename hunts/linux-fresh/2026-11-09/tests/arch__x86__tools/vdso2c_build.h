/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Image builder, included twice by vdso2c_harness.h with VB = 64 and 32.
** Raw image: [Ehdr][Phdr PT_LOAD, PT_DYNAMIC (, PT_LOAD)][dynamic][symtab]
** [strtab][shstrtab][__ex_table data][section headers]; sections:
** 0 null, 1 .text, 2 .dynamic, 3 .symtab, 4 .strtab, 5 .shstrtab
** (e_shstrndx), then .altinstructions / __ex_table when present. */
#define VD_CAT3(a, b) a##b
#define VD_CAT2(a, b) VD_CAT3 (a, b)
#define VD_E(x) VD_CAT2 (VD_CAT2 (Elf, VB), VD_CAT2 (_, x))
#define VD_FN(n) VD_CAT2 (n, VB)

static unsigned char *VD_FN (vd_build) (hegel_testcase *tc, const struct vd_model *m,
                                        struct vd_layout *l)
{
  int nph = m->defect == VD_TWO_LOADS ? 3 : 2;
  unsigned shnum = 6 + (m->alt ? 1 : 0) + (m->ext ? 1 : 0);
  /* strtab */
  char strtab[VD_MAX_SYMS * 48 + 2];
  unsigned st_name[VD_MAX_SYMS + 1];
  size_t sl = 1;
  strtab[0] = 0;
  for (int i = 1; i <= m->nsym; i++) {
    const char *nm = vd_sym_name (&m->s[i]);
    st_name[i] = (unsigned) sl;
    memcpy (strtab + sl, nm, strlen (nm) + 1);
    sl += strlen (nm) + 1;
  }
  int nsym = m->nsym + 1 + (m->defect == VD_DUP_SYM ? 1 : 0);
  static const char *secn[] = { "", ".text", ".dynamic", ".symtab", ".strtab", ".shstrtab",
                                ".altinstructions", "__ex_table" };
  char shs[128];
  unsigned shn[8];
  size_t shl = 1;
  shs[0] = 0;
  shn[0] = 0;
  for (int i = 1; i < 8; i++) {
    shn[i] = (unsigned) shl;
    memcpy (shs + shl, secn[i], strlen (secn[i]) + 1);
    shl += strlen (secn[i]) + 1;
  }
  int ndyn = m->ndyn + (m->defect == VD_DYN_REL ? 1 : 0) + 1 + m->nafter;

  size_t off = sizeof (VD_E (Ehdr));
  l->phoff = off;    off = vd_al8 (off + (size_t) nph * sizeof (VD_E (Phdr)));
  l->dynoff = off;   off = vd_al8 (off + (size_t) ndyn * sizeof (VD_E (Dyn)));
  l->symoff = off;   off = vd_al8 (off + (size_t) nsym * sizeof (VD_E (Sym)));
  l->stroff = off;   off = vd_al8 (off + sl);
  l->shstroff = off; off = vd_al8 (off + shl);
  l->extoff = off;   off = vd_al8 (off + m->ext_len);
  l->shoff = off;    off += shnum * sizeof (VD_E (Shdr));
  l->len = off;
  l->shnum = shnum;
  l->sec_symtab = 3;
  l->sec_strtab = 4;
  l->sec_shstr = 5;
  l->sec_alt = m->alt ? 6 : 0;
  l->sec_ext = m->ext ? 6 + (m->alt ? 1 : 0) : 0;

  unsigned char *b = hegel_alloc (tc, off);
  VD_E (Ehdr) *eh = (VD_E (Ehdr) *) b;
  memcpy (eh->e_ident, ELFMAG, SELFMAG);
  eh->e_ident[EI_CLASS] = VB == 64 ? ELFCLASS64 : ELFCLASS32;
  eh->e_ident[EI_DATA] = ELFDATA2LSB;
  eh->e_ident[EI_VERSION] = EV_CURRENT;
  eh->e_type = m->defect == VD_NOT_DYN ? ET_EXEC : ET_DYN;
  eh->e_machine = VB == 64 ? EM_X86_64 : EM_386;
  eh->e_version = EV_CURRENT;
  eh->e_phoff = l->phoff;
  eh->e_shoff = l->shoff;
  eh->e_ehsize = sizeof (VD_E (Ehdr));
  eh->e_phentsize = sizeof (VD_E (Phdr));
  eh->e_phnum = (uint16_t) nph;
  eh->e_shentsize = sizeof (VD_E (Shdr));
  eh->e_shnum = (uint16_t) shnum;
  eh->e_shstrndx = 5;

  VD_E (Phdr) *ph = (VD_E (Phdr) *) (b + l->phoff);
  ph[0].p_type = m->defect == VD_NO_LOAD ? PT_NOTE : PT_LOAD;
  ph[0].p_offset = m->defect == VD_LOAD_OFFSET ? 0x1000 : 0;
  ph[0].p_vaddr = 0;
  ph[0].p_filesz = m->load;
  ph[0].p_memsz = m->load + (m->defect == VD_MEMSZ ? 0x10 : 0);
  ph[0].p_flags = PF_R | PF_X;
  ph[1].p_type = m->defect == VD_NO_DYNAMIC ? PT_NOTE : PT_DYNAMIC;
  ph[1].p_offset = l->dynoff;
  ph[1].p_vaddr = l->dynoff;
  ph[1].p_filesz = ph[1].p_memsz = (size_t) ndyn * sizeof (VD_E (Dyn));
  if (nph == 3) ph[2] = ph[0];

  VD_E (Dyn) *dy = (VD_E (Dyn) *) (b + l->dynoff);
  int di = 0;
  for (int i = 0; i < m->ndyn; i++) dy[di++].d_tag = m->dyn[i];
  if (m->defect == VD_DYN_REL) dy[di++].d_tag = DT_TEXTREL;
  dy[di++].d_tag = DT_NULL;
  for (int i = 0; i < m->nafter; i++) dy[di++].d_tag = m->after[i];

  VD_E (Sym) *sy = (VD_E (Sym) *) (b + l->symoff);
  for (int i = 1; i <= m->nsym; i++) {
    sy[i].st_name = st_name[i];
    sy[i].st_value = (VD_E (Addr)) (uint64_t) m->s[i].value;
    sy[i].st_shndx = 1;
    sy[i].st_info = (STB_GLOBAL << 4) | STT_FUNC;
  }
  if (m->defect == VD_DUP_SYM) {
    /* the first required symbol, again */
    int first = 0;
    for (int i = 1; i <= m->nsym; i++) if (m->s[i].req >= 0) { first = i; break; }
    sy[nsym - 1] = sy[first];
    sy[nsym - 1].st_value = 0x40;
  }
  memcpy (b + l->stroff, strtab, sl);
  memcpy (b + l->shstroff, shs, shl);
  memcpy (b + l->extoff, m->ext_bytes, m->ext_len);

  VD_E (Shdr) *sh = (VD_E (Shdr) *) (b + l->shoff);
  for (unsigned i = 0; i < 6; i++) sh[i].sh_name = shn[i];
  sh[1].sh_type = SHT_PROGBITS; sh[1].sh_offset = 0; sh[1].sh_size = m->load;
  sh[2].sh_type = SHT_DYNAMIC; sh[2].sh_offset = l->dynoff;
  sh[2].sh_size = (size_t) ndyn * sizeof (VD_E (Dyn)); sh[2].sh_entsize = sizeof (VD_E (Dyn));
  sh[3].sh_type = m->defect == VD_NO_SYMTAB ? SHT_PROGBITS : SHT_SYMTAB;
  sh[3].sh_offset = l->symoff; sh[3].sh_size = (size_t) nsym * sizeof (VD_E (Sym));
  sh[3].sh_link = 4; sh[3].sh_entsize = sizeof (VD_E (Sym));
  sh[4].sh_type = SHT_STRTAB; sh[4].sh_offset = l->stroff; sh[4].sh_size = sl;
  sh[5].sh_type = SHT_STRTAB; sh[5].sh_offset = l->shstroff; sh[5].sh_size = shl;
  if (m->alt) {
    sh[l->sec_alt].sh_name = shn[6];
    sh[l->sec_alt].sh_type = SHT_PROGBITS;
    sh[l->sec_alt].sh_offset = m->alt_off;
    sh[l->sec_alt].sh_size = m->alt_size;
  }
  if (m->ext) {
    sh[l->sec_ext].sh_name = shn[7];
    sh[l->sec_ext].sh_type = SHT_PROGBITS;
    sh[l->sec_ext].sh_offset = m->ext_forced ? (VD_E (Off)) m->ext_off_v : l->extoff;
    sh[l->sec_ext].sh_size = m->ext_forced ? (VD_E (Off)) m->ext_size_v : m->ext_len;
  }
  return b;
}

#undef VD_CAT3
#undef VD_CAT2
#undef VD_E
#undef VD_FN
