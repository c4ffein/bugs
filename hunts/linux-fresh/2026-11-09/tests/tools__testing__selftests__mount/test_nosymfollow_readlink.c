/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** test_readlink (tools/testing/selftests/mount/nosymfollow-test.c) with
** readlink(2) faked to return a drawn link target, with readlink's real
** contract: it copies min(len, bufsiz) bytes and never NUL-terminates.
**
** Properties:
**   - target "/tmp/data" (what the selftest itself created): no die;
**   - any other target: die (the selftest reports the mismatch);
**   - whatever the target, nothing reads outside test_readlink's buffer
**     (ASan; its printf checks cover die()'s "'%s'" of that buffer).
**
** Reading the code: readlink gets sizeof(buf) (4096), so a 4096-byte or
** longer target fills buf with no terminator; strcmp stops early, but die()
** then prints buf with %s and reads past the stack buffer.  Latent (the
** selftest makes the link itself, 9 bytes), expected red? for long targets.
*/
#include "mount_prelude.h"

static const char *mnt_fake_target;
static size_t mnt_fake_target_len;
static ssize_t mnt_fake_readlink (const char *path, char *buf, size_t bufsiz)
{
  size_t n = mnt_fake_target_len < bufsiz ? mnt_fake_target_len : bufsiz;
  (void) path;
  memcpy (buf, mnt_fake_target, n);
  return (ssize_t) n;
}
#define readlink(p, b, n) mnt_fake_readlink (p, b, n)
#include "tools/testing/selftests/mount/nosymfollow-test.c"
#undef readlink
#include "mount_post.h"

static void test_readlink_any_target (hegel_testcase *tc)
{
  int kind = HEGEL_DRAW_INT (0, 3);
  int n, died, i;
  char *t, note[96];

  switch (kind) {
  case 0: /* exactly the expected target */
    n = (int) strlen (DATA);
    t = hegel_alloc (tc, (size_t) n + 1);
    memcpy (t, DATA, (size_t) n);
    break;
  case 1: /* expected target plus a tail */
    n = (int) strlen (DATA) + HEGEL_DRAW_INT (1, 5000);
    t = hegel_alloc (tc, (size_t) n + 1);
    memcpy (t, DATA, strlen (DATA));
    for (i = (int) strlen (DATA); i < n; i++)
      t[i] = 'x';
    break;
  case 2: /* around the buffer size */
    n = HEGEL_DRAW_INT (4090, 4200);
    t = hegel_alloc (tc, (size_t) n + 1);
    for (i = 0; i < n; i++)
      t[i] = (char) ('a' + i % 26);
    break;
  default: /* short arbitrary, NUL-free */
    n = HEGEL_DRAW_INT (0, 64);
    t = hegel_alloc (tc, (size_t) n + 1);
    for (i = 0; i < n; i++)
      t[i] = (char) HEGEL_DRAW_INT (1, 255);
    break;
  }
  snprintf (note, sizeof note, "link target kind %d, %d bytes", kind, n);
  hegel_note (tc, note);

  mnt_fake_target = t;
  mnt_fake_target_len = (size_t) n;
  MNT_CATCH (died, test_readlink ());
  if (n == (int) strlen (DATA) && !memcmp (t, DATA, (size_t) n))
    HEGEL_ASSERT (!died, "test_readlink died on the expected target");
  else
    HEGEL_ASSERT (died, "test_readlink accepted target of %d bytes", n);
}

int main (void)
{
  hegel_run_test_n (test_readlink_any_target, 500);
  return 0;
}
