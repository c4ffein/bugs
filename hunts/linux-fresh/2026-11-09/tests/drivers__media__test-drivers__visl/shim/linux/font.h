/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef KSHIM_LINUX_FONT_H
#define KSHIM_LINUX_FONT_H
#include <kshim.h>
struct font_desc { const char * name; unsigned int width, height; const void * data; };
extern int kshim_font_missing;     /* tests set it to make find_font fail */
static inline const struct font_desc * find_font (const char * name)
{
  static const unsigned char glyphs[16];
  static const struct font_desc vga = { "VGA8x16", 8, 16, glyphs };
  if (kshim_font_missing || strcmp (name, "VGA8x16") != 0)
    return NULL;
  return &vga;
}
#endif
