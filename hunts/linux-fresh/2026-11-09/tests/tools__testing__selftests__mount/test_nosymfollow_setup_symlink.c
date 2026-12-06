/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** setup_symlink (tools/testing/selftests/mount/nosymfollow-test.c) with
** creat(2), symlink(2) and close(2) faked; the process umask is drawn.
**
** creat(path, mode) == open(path, O_CREAT|O_WRONLY|O_TRUNC, mode): the second
** argument is a permission mode.  Properties:
**   - the data file is created with a mode that, after any common umask
**     (0..077), leaves its owner read and write permission;
**   - the symlink is LINK -> DATA, and the descriptor creat returned is the
**     one closed;
**   - a creat or symlink failure dies; success does not.
**
** Reading the code: setup_symlink calls creat(DATA, O_RDWR), i.e. mode 02
** (--------w-): an open flag where a mode belongs.  Expected red on the
** first property.  (Harmless where the selftest runs, as root in its user
** namespace, but the file mode is not what was meant.)
*/
#include "mount_prelude.h"

static mode_t mnt_umask;
static int mnt_creat_fail, mnt_symlink_fail;
static int mnt_creat_calls, mnt_symlink_calls, mnt_close_calls;
static mode_t mnt_creat_mode;
static char mnt_creat_path[64], mnt_sym_target[64], mnt_sym_path[64];
static int mnt_closed_fd = -1;

static int mnt_fake_creat (const char *path, mode_t mode)
{
  mnt_creat_calls++;
  snprintf (mnt_creat_path, sizeof mnt_creat_path, "%s", path);
  mnt_creat_mode = mode & ~mnt_umask;
  if (mnt_creat_fail) { errno = EACCES; return -1; }
  return 7;
}
static int mnt_fake_symlink (const char *target, const char *path)
{
  mnt_symlink_calls++;
  snprintf (mnt_sym_target, sizeof mnt_sym_target, "%s", target);
  snprintf (mnt_sym_path, sizeof mnt_sym_path, "%s", path);
  if (mnt_symlink_fail) { errno = EEXIST; return -1; }
  return 0;
}
static int mnt_fake_close (int fd)
{
  mnt_close_calls++;
  mnt_closed_fd = fd;
  return 0;
}
#define creat(p, m) mnt_fake_creat (p, m)
#define symlink(t, p) mnt_fake_symlink (t, p)
#define close(fd) mnt_fake_close (fd)
#include "tools/testing/selftests/mount/nosymfollow-test.c"
#undef creat
#undef symlink
#undef close
#include "mount_post.h"

static void test_setup_symlink (hegel_testcase *tc)
{
  int died;
  char note[96];

  mnt_umask = (mode_t) HEGEL_DRAW_INT (0, 077);
  mnt_creat_fail = HEGEL_DRAW_INT (0, 4) == 0;
  mnt_symlink_fail = HEGEL_DRAW_INT (0, 4) == 0;
  snprintf (note, sizeof note, "umask %03o creat_fail=%d symlink_fail=%d", (unsigned) mnt_umask,
            mnt_creat_fail, mnt_symlink_fail);
  hegel_note (tc, note);

  MNT_CATCH (died, setup_symlink ());

  HEGEL_ASSERT (mnt_creat_calls == 1 && !strcmp (mnt_creat_path, DATA), "creat not called on %s",
                DATA);
  if (mnt_creat_fail) {
    HEGEL_ASSERT (died, "creat failure did not die");
    return;
  }
  HEGEL_ASSERT ((mnt_creat_mode & 0600) == 0600,
                "data file created with mode %04o under umask %03o: owner cannot read+write",
                (unsigned) mnt_creat_mode, (unsigned) mnt_umask);
  HEGEL_ASSERT (mnt_symlink_calls == 1 && !strcmp (mnt_sym_target, DATA)
                && !strcmp (mnt_sym_path, LINK), "symlink %s -> %s, want %s -> %s",
                mnt_sym_path, mnt_sym_target, LINK, DATA);
  if (mnt_symlink_fail) {
    HEGEL_ASSERT (died, "symlink failure did not die");
    return;
  }
  HEGEL_ASSERT (!died, "setup_symlink died although every call succeeded");
  HEGEL_ASSERT (mnt_close_calls == 1 && mnt_closed_fd == 7, "closed fd %d (%d calls), want 7",
                mnt_closed_fd, mnt_close_calls);
}

int main (void)
{
  hegel_run_test_n (test_setup_symlink, 300);
  return 0;
}
