/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** The write_file / maybe_write_file property, shared by the two selftests
** that each carry their own copy of vmaybe_write_file (included after the
** selftest .c and mount_post.h).  Real files in a fresh mkdtemp directory.
**
** write_file(path, fmt, ...) formats into a 4096-byte buffer and writes it to
** an existing file; maybe_write_file does the same but returns quietly when
** the file does not exist (ENOENT).  Properties:
**   - output of 4096 bytes or more: die ("truncated"), file untouched;
**   - missing file: maybe_write_file returns without creating it,
**     write_file dies;
**   - otherwise no die and the file holds exactly the formatted bytes.
*/
#ifndef WRITE_FILE_PROP_H
#define WRITE_FILE_PROP_H

static void test_write_file (hegel_testcase *tc)
{
  char dir[] = "/tmp/hegel-mount-wf-XXXXXX";
  char path[sizeof dir + 8], note[160];
  int exists = HEGEL_DRAW_BOOL ();
  int enoent_ok = HEGEL_DRAW_BOOL ();
  int sizes = HEGEL_DRAW_INT (0, 2);
  int n = sizes == 0 ? HEGEL_DRAW_INT (0, 64)
        : sizes == 1 ? HEGEL_DRAW_INT (4080, 4100) : HEGEL_DRAW_INT (0, 9000);
  int fmt_kind = HEGEL_DRAW_INT (0, 2);
  int num = HEGEL_DRAW_INT ();
  char seed = (char) ('a' + HEGEL_DRAW_INT (0, 25));
  char *s = hegel_alloc (tc, (size_t) n + 1);
  char *want, *got;
  int want_len, died, fd, i, want_die;
  struct stat sb;
  ssize_t r;

  for (i = 0; i < n; i++)
    s[i] = (char) ('a' + (seed - 'a' + i) % 26);
  s[n] = '\0';

  if (fmt_kind == 0)
    want_len = snprintf (NULL, 0, "%s", s);
  else if (fmt_kind == 1)
    want_len = snprintf (NULL, 0, "0 %d 1", num);
  else
    want_len = snprintf (NULL, 0, "%s %d", s, num);
  want = hegel_alloc (tc, (size_t) want_len + 1);
  if (fmt_kind == 0)
    snprintf (want, (size_t) want_len + 1, "%s", s);
  else if (fmt_kind == 1)
    snprintf (want, (size_t) want_len + 1, "0 %d 1", num);
  else
    snprintf (want, (size_t) want_len + 1, "%s %d", s, num);

  snprintf (note, sizeof note, "exists=%d enoent_ok=%d fmt=%d output length=%d", exists,
            enoent_ok, fmt_kind, want_len);
  hegel_note (tc, note);

  if (!mkdtemp (dir))
    hegel_health_fail ("mkdtemp failed");
  snprintf (path, sizeof path, "%s/f", dir);
  if (exists) {
    fd = open (path, O_CREAT | O_WRONLY | O_TRUNC, 0600);
    if (fd < 0)
      hegel_health_fail ("cannot create the target file");
    close (fd);
  }

  if (enoent_ok) {
    if (fmt_kind == 0)      MNT_CATCH (died, maybe_write_file (path, "%s", s));
    else if (fmt_kind == 1) MNT_CATCH (died, maybe_write_file (path, "0 %d 1", num));
    else                    MNT_CATCH (died, maybe_write_file (path, "%s %d", s, num));
  } else {
    if (fmt_kind == 0)      MNT_CATCH (died, write_file (path, "%s", s));
    else if (fmt_kind == 1) MNT_CATCH (died, write_file (path, "0 %d 1", num));
    else                    MNT_CATCH (died, write_file (path, "%s %d", s, num));
  }

  /* Read back, then clean up before asserting. */
  got = hegel_alloc (tc, (size_t) want_len + 2);
  r = -1;
  if (stat (path, &sb) == 0) {
    fd = open (path, O_RDONLY);
    if (fd >= 0) {
      r = read (fd, got, (size_t) want_len + 1);
      close (fd);
    }
  }
  unlink (path);
  rmdir (dir);

  want_die = want_len >= 4096 || (!exists && !enoent_ok);
  HEGEL_ASSERT (died == want_die, "died=%d, want %d (length %d, exists %d, enoent_ok %d)", died,
                want_die, want_len, exists, enoent_ok);
  if (!exists) {
    HEGEL_ASSERT (r < 0, "a missing file was created");
    return;
  }
  if (want_die) {
    HEGEL_ASSERT (r == 0, "file has %zd bytes after a die before writing", r);
    return;
  }
  HEGEL_ASSERT (r == want_len, "file has %zd bytes, want %d", r, want_len);
  HEGEL_ASSERT (memcmp (got, want, (size_t) want_len) == 0, "file content differs");
}

#endif /* WRITE_FILE_PROP_H */
