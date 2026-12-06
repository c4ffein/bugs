/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** read_mnt_flags (tools/testing/selftests/mount/unprivileged-remount-test.c)
** turns statvfs()'s f_flag into the MS_* flags test_priv_mount_unpriv_remount
** passes back to mount(MS_REMOUNT|MS_BIND|flags) to check a remount keeps
** them.  statvfs is faked to return a drawn f_flag.
**
** Domain: every flag the kernel can report in f_flag (fs/statfs.c,
** flags_by_mnt + flags_by_sb; ST_VALID is consumed by libc): ST_RDONLY,
** NOSUID, NODEV, NOEXEC, SYNCHRONOUS, MANDLOCK, NOATIME, NODIRATIME,
** RELATIME, NOSYMFOLLOW.
**
** Properties:
**   1. for any subset of that domain, read_mnt_flags does not die and
**      returns exactly the matching MS_* flags (include/uapi/linux/mount.h);
**   2. a bit outside every flag the selftest knows makes it die
**      ("Unrecognized mount flags"), its documented behaviour.
**
** Reading the code: ST_NOSYMFOLLOW (0x2000, reported for a nosymfollow
** mount since v5.10) is not in the accepted mask, so a source mount with
** nosymfollow makes the selftest die instead of checking that remount keeps
** MS_NOSYMFOLLOW: expected red on property 1.
*/
#include "mount_prelude.h"

static unsigned long mnt_fake_fflag;
static int mnt_fake_statvfs (const char *path, struct statvfs *st)
{
  (void) path;
  memset (st, 0, sizeof *st);
  st->f_flag = mnt_fake_fflag;
  return 0;
}
#define statvfs(p, s) mnt_fake_statvfs (p, s)
#include "tools/testing/selftests/mount/unprivileged-remount-test.c"
#undef statvfs
#include "mount_post.h"

/* ST_* values from include/linux/statfs.h, MS_* from include/uapi/linux/mount.h. */
static const struct { const char *name; unsigned long st; int ms; } kflags[] = {
  { "RDONLY",      0x0001, 1 },
  { "NOSUID",      0x0002, 2 },
  { "NODEV",       0x0004, 4 },
  { "NOEXEC",      0x0008, 8 },
  { "SYNCHRONOUS", 0x0010, 16 },
  { "MANDLOCK",    0x0040, 64 },
  { "NOATIME",     0x0400, 1024 },
  { "NODIRATIME",  0x0800, 2048 },
  { "RELATIME",    0x1000, 1 << 21 },
  { "NOSYMFOLLOW", 0x2000, 256 },
};
#define NKFLAGS (int) (sizeof kflags / sizeof kflags[0])

static void test_kernel_flags_map (hegel_testcase *tc)
{
  unsigned long f = 0;
  int want = 0, got = 0, died, i;
  char note[256];
  size_t off = 0;

  for (i = 0; i < NKFLAGS; i++)
    if (HEGEL_DRAW_BOOL ()) {
      f |= kflags[i].st;
      want |= kflags[i].ms;
      off += (size_t) snprintf (note + off, sizeof note - off, "%s ", kflags[i].name);
    }
  if (off == 0)
    snprintf (note, sizeof note, "(no flags)");
  hegel_note (tc, note);

  mnt_fake_fflag = f;
  MNT_CATCH (died, got = read_mnt_flags ("/dev"));
  HEGEL_ASSERT (!died, "read_mnt_flags died on f_flag %#lx, a set the kernel can report", f);
  HEGEL_ASSERT (got == want, "f_flag %#lx -> %#x, want %#x", f, got, want);
}

static void test_unknown_bit_dies (hegel_testcase *tc)
{
  /* Bits the kernel never sets in f_flag and the selftest does not know. */
  static const unsigned long unknown[] = { 0x20, 0x80, 0x100, 0x200, 0x4000, 0x8000, 1ul << 20 };
  unsigned long f = 0;
  int died, i;

  for (i = 0; i < NKFLAGS; i++)
    if (kflags[i].st != 0x2000 && HEGEL_DRAW_BOOL ())
      f |= kflags[i].st;
  f |= unknown[HEGEL_DRAW_INT (0, (int) (sizeof unknown / sizeof unknown[0]) - 1)];

  mnt_fake_fflag = f;
  MNT_CATCH (died, (void) read_mnt_flags ("/dev"));
  HEGEL_ASSERT (died, "read_mnt_flags accepted unknown f_flag bits in %#lx", f);
}

int main (void)
{
  int r1 = hegel_run_test_result_n (test_kernel_flags_map, 500);
  int r2 = hegel_run_test_result_n (test_unknown_bit_dies, 300);
  return r1 || r2;
}
