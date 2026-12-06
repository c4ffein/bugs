/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: redirect fopen("/proc/mounts", ...) of the included libapi code to
** a mount table the test generated.  Include after <stdio.h> and before the
** kernel .c; other paths go to the real fopen. */
#ifndef H24_MOUNTS_H
#define H24_MOUNTS_H

#include <stdio.h>
#include <string.h>

static char *h24_mounts_buf;
static size_t h24_mounts_len;
static int h24_mounts_opens;

static FILE *h24_fopen (const char *path, const char *mode)
{
  if (strcmp (path, "/proc/mounts") == 0) {
    h24_mounts_opens++;
    if (h24_mounts_len == 0)
      return fopen ("/dev/null", "r");
    return fmemopen (h24_mounts_buf, h24_mounts_len, "r");
  }
  return fopen (path, mode);
}

#define fopen(path, mode) h24_fopen (path, mode)

#endif /* H24_MOUNTS_H */
