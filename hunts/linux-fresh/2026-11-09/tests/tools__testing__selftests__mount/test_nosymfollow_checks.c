/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** The verdict logic of tools/testing/selftests/mount/nosymfollow-test.c,
** with statfs(2), open(2) and close(2) faked:
**
** test_statfs(nosymfollow): dies iff ST_NOSYMFOLLOW (0x2000) in f_flags
**   disagrees with `nosymfollow`, whatever the other bits are.
** test_link_traversal(nosymfollow): opening the symlink must fail with
**   ELOOP on a nosymfollow mount and succeed otherwise; it dies iff the
**   drawn open() outcome disagrees, and closes the descriptor exactly when
**   open succeeded on a normal mount.
*/
#include "mount_prelude.h"

static long mnt_fake_fflags;
static int mnt_fake_statfs (const char *path, struct statfs *buf)
{
  (void) path;
  memset (buf, 0, sizeof *buf);
  buf->f_flags = mnt_fake_fflags;
  return 0;
}
static int mnt_open_ret, mnt_open_errno, mnt_close_calls, mnt_closed_fd;
static int mnt_fake_open (const char *path, int flags, ...)
{
  (void) path; (void) flags;
  if (mnt_open_ret < 0)
    errno = mnt_open_errno;
  return mnt_open_ret;
}
static int mnt_fake_close (int fd)
{
  mnt_close_calls++;
  mnt_closed_fd = fd;
  return 0;
}
#define statfs(p, b) mnt_fake_statfs (p, b)
#define open(...) mnt_fake_open (__VA_ARGS__)
#define close(fd) mnt_fake_close (fd)
#include "tools/testing/selftests/mount/nosymfollow-test.c"
#undef statfs
#undef open
#undef close
#include "mount_post.h"

static void test_statfs_verdict (hegel_testcase *tc)
{
  bool nosym = HEGEL_DRAW_BOOL ();
  long flags = (long) hegel_draw_u64 (tc, 0, 0xffff);
  int died, has = (flags & 0x2000) != 0;

  mnt_fake_fflags = flags;
  MNT_CATCH (died, test_statfs (nosym));
  HEGEL_ASSERT (died == (has != (int) nosym), "nosymfollow=%d f_flags=%#lx: died=%d", nosym,
                flags, died);
}

static void test_link_traversal_verdict (hegel_testcase *tc)
{
  static const int errs[] = { ELOOP, ENOENT, EACCES, ENOTDIR };
  bool nosym = HEGEL_DRAW_BOOL ();
  int ok = HEGEL_DRAW_BOOL ();
  int died, want_die;

  mnt_open_ret = ok ? HEGEL_DRAW_INT (0, 1000) : -1;
  mnt_open_errno = errs[HEGEL_DRAW_INT (0, 3)];
  mnt_close_calls = 0;
  mnt_closed_fd = -1;
  MNT_CATCH (died, test_link_traversal (nosym));
  if (nosym)
    want_die = !(mnt_open_ret == -1 && mnt_open_errno == ELOOP);
  else
    want_die = mnt_open_ret < 0;
  HEGEL_ASSERT (died == want_die, "nosymfollow=%d open=%d errno=%d: died=%d", nosym,
                mnt_open_ret, mnt_open_errno, died);
  if (!nosym && ok)
    HEGEL_ASSERT (mnt_close_calls == 1 && mnt_closed_fd == mnt_open_ret,
                  "closed %d (%d calls) after open returned %d", mnt_closed_fd, mnt_close_calls,
                  mnt_open_ret);
}

int main (void)
{
  int r1 = hegel_run_test_result_n (test_statfs_verdict, 300);
  int r2 = hegel_run_test_result_n (test_link_traversal_verdict, 300);
  return r1 || r2;
}
