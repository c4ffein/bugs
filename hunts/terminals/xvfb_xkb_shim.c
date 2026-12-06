/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* Only for an Xvfb unpacked outside /usr (ref_debian.fetch.sh).
**
** The X server compiles its keymap at startup by running xkbcomp, and looks
** for it in one directory fixed at build time (/usr/bin): -xkbdir moves the
** keymap data, nothing moves the compiler.  The directory is a global
** variable of the server, XkbBinDirectory, and the server exports it; this
** library, preloaded into Xvfb, points it at $HEGEL_XKB_BINDIR before
** main() runs.  In any other program it finds no such variable and does
** nothing. */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdlib.h>

__attribute__ ((constructor)) static void set_xkb_bindir (void) {
  const char ** var = dlsym (RTLD_DEFAULT, "XkbBinDirectory");
  const char *  dir = getenv ("HEGEL_XKB_BINDIR");

  if (var != NULL && dir != NULL && *dir != '\0')
    *var = dir;
}
