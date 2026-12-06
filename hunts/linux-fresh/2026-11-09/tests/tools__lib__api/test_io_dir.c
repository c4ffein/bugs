/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* io_dir (tools/lib/api/io_dir.h): a getdents64 reader with a 4-entry
** (~1.1 KB) buffer.  Differential against the directory the test built:
**  - io_dir__readdir yields every created name exactly once, plus "." and
**    "..", then NULL; record walking must stay inside the bytes getdents64
**    returned (names up to NAME_MAX make records near the buffer size);
**  - io_dir__is_dir agrees with what was created (file vs directory);
**  - io_dir__rewinddir then a second pass yields the same set again. */
#include "h24_util.h"
#include "io_dir.h"

#define MAXN 48

static const char alpha[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-";

struct ent { char name[NAME_MAX + 1]; int is_dir; int seen; };

static int find (struct ent *e, int n, const char *name)
{
  for (int i = 0; i < n; i++)
    if (strcmp (e[i].name, name) == 0)
      return i;
  return -1;
}

static void one_pass (hegel_testcase *tc, struct io_dir *iod, struct ent *e, int n, int pass)
{
  struct io_dirent64 *d;
  int dots = 0, dotdots = 0, total = 0, i;

  for (i = 0; i < n; i++)
    e[i].seen = 0;
  while ((d = io_dir__readdir (iod)) != NULL) {
    HEGEL_ASSERT (total <= n + 2, "pass %d: more entries than exist (%d)", pass, total);
    total++;
    HEGEL_ASSERT (d->d_reclen > 0, "pass %d: zero d_reclen", pass);
    HEGEL_ASSERT (strnlen (d->d_name, NAME_MAX + 1) <= NAME_MAX,
                  "pass %d: d_name not terminated", pass);
    if (strcmp (d->d_name, ".") == 0) { dots++; continue; }
    if (strcmp (d->d_name, "..") == 0) { dotdots++; continue; }
    i = find (e, n, d->d_name);
    HEGEL_ASSERT (i >= 0, "pass %d: unknown entry '%.40s' (len %zu)", pass, d->d_name,
                  strlen (d->d_name));
    HEGEL_ASSERT (!e[i].seen, "pass %d: entry %d returned twice", pass, i);
    e[i].seen = 1;
    HEGEL_ASSERT (io_dir__is_dir (iod, d) == e[i].is_dir,
                  "pass %d: entry %d is_dir=%d, created as %s", pass, i,
                  io_dir__is_dir (iod, d), e[i].is_dir ? "dir" : "file");
  }
  HEGEL_ASSERT (dots == 1 && dotdots == 1, "pass %d: '.' x%d, '..' x%d", pass, dots, dotdots);
  for (i = 0; i < n; i++)
    HEGEL_ASSERT (e[i].seen, "pass %d: entry %d (len %zu) never returned", pass, i,
                  strlen (e[i].name));
}

static void test_io_dir (hegel_testcase *tc)
{
  int n = hegel_draw_int (tc, 0, MAXN);
  struct ent *e = hegel_alloc (tc, sizeof (*e) * (MAXN + 1));
  char dir[128], p[PATH_MAX], note[64];
  struct io_dir iod;
  int i, fd;

  h24_path (dir, sizeof dir, "d");
  h24_rmtree (dir);
  if (mkdir (dir, 0755)) { hegel_health_fail ("mkdir"); return; }

  for (i = 0; i < n; i++) {
    /* unique suffix "_<i>" keeps names distinct and never "." / ".." */
    char suffix[8];
    int sl = snprintf (suffix, sizeof suffix, "_%d", i);
    int len = hegel_draw_int (tc, 0, NAME_MAX - sl);
    int j;
    for (j = 0; j < len; j++)
      e[i].name[j] = alpha[hegel_draw_int (tc, 0, (int) sizeof alpha - 2)];
    memcpy (e[i].name + len, suffix, (size_t) sl + 1);
    e[i].is_dir = hegel_draw_bool (tc);
    snprintf (p, sizeof p, "%s/%s", dir, e[i].name);
    if (e[i].is_dir ? mkdir (p, 0755) : (close (open (p, O_CREAT | O_WRONLY, 0644)), 0)) {
      hegel_health_fail ("create entry");
      return;
    }
  }
  snprintf (note, sizeof note, "n=%d", n);
  hegel_note (tc, note);

  fd = open (dir, O_RDONLY | O_DIRECTORY);
  if (fd < 0) { hegel_health_fail ("open dir"); return; }
  io_dir__init (&iod, fd);
  one_pass (tc, &iod, e, n, 1);
  io_dir__rewinddir (&iod);
  one_pass (tc, &iod, e, n, 2);
  close (fd);
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_io_dir, 500);
}
