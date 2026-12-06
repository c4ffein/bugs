/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared helpers for the tools/lib/api tests (H24): a per-run scratch
** directory under /tmp, file writing, recursive removal. */
#ifndef H24_API_UTIL_H
#define H24_API_UTIL_H

#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "hegel_c.h"

static char h24_base[64];

static void h24_base_init (void)
{
  strcpy (h24_base, "/tmp/h24-libapi-XXXXXX");
  if (!mkdtemp (h24_base)) {
    perror ("mkdtemp");
    exit (2);
  }
}

static int h24_rm_cb (const char *p, const struct stat *sb, int flag, struct FTW *ftw)
{
  (void) sb; (void) flag; (void) ftw;
  remove (p);
  return 0;
}

/* Remove a tree (no error if it does not exist). */
static void h24_rmtree (const char *path)
{
  nftw (path, h24_rm_cb, 16, FTW_DEPTH | FTW_PHYS);
}

/* "<base>/<name>" into out. */
static void h24_path (char *out, size_t n, const char *name)
{
  snprintf (out, n, "%s/%s", h24_base, name);
}

/* Create/truncate path and write exactly len bytes. */
static void h24_write_file (const char *path, const void *data, size_t len)
{
  int fd = open (path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  const char *p = data;
  size_t off = 0;

  if (fd < 0) {
    hegel_health_fail ("h24_write_file: open failed");
    return;
  }
  while (off < len) {
    ssize_t w = write (fd, p + off, len - off);
    if (w <= 0) {
      close (fd);
      hegel_health_fail ("h24_write_file: write failed");
      return;
    }
    off += (size_t) w;
  }
  close (fd);
}

/* Run fn n times in fork mode inside a fresh scratch dir, then clean up. */
static int h24_run (void (*fn) (hegel_testcase *), uint64_t n)
{
  int rc = hegel_run_test_result_n (fn, n);
  h24_rmtree (h24_base);
  return rc;
}

#endif /* H24_API_UTIL_H */
