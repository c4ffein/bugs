/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Included first by every test of tools/testing/selftests/mount: the system
** headers the selftests use (with _GNU_SOURCE, which the selftests define
** themselves, identically), hegel-c, and a hook that turns their die()
** (vfprintf + exit(EXIT_FAILURE)) into a longjmp the test can observe:
**
**   int died;
**   MNT_CATCH (died, write_file (path, "%s", s));
**
** The selftest's main() is renamed so the test can have its own.
** Interposition macros for libc calls (statvfs, readlink, ...) are defined
** per test, after this header and before the selftest .c.
*/
#ifndef MOUNT_PRELUDE_H
#define MOUNT_PRELUDE_H

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <sched.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <sys/vfs.h>
#include <sys/wait.h>
#include <unistd.h>

#include "hegel_c.h"

static jmp_buf mnt_exit_env;
static int mnt_exit_armed;
static int mnt_exit_code;

__attribute__((noreturn)) static void mnt_exit (int code)
{
  mnt_exit_code = code;
  if (!mnt_exit_armed) {
    fprintf (stderr, "mount test: exit(%d) outside MNT_CATCH\n", code);
    abort ();
  }
  longjmp (mnt_exit_env, 1);
}

#define MNT_CATCH(died, stmt)                    \
  do {                                           \
    mnt_exit_armed = 1;                          \
    if (setjmp (mnt_exit_env) == 0) {            \
      stmt;                                      \
      (died) = 0;                                \
    } else {                                     \
      (died) = 1;                                \
    }                                            \
    mnt_exit_armed = 0;                          \
  } while (0)

#define exit(c) mnt_exit (c)
#define main mnt_selftest_main

#endif /* MOUNT_PRELUDE_H */
