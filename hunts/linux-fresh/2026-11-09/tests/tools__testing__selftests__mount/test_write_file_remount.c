/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** write_file / maybe_write_file (vmaybe_write_file) of
** tools/testing/selftests/mount/unprivileged-remount-test.c, used to write
** /proc/self/{setgroups,uid_map,gid_map} when entering a user namespace.
** Property: see shim/write_file_prop.h (truncation at 4096 bytes dies, ENOENT
** is quiet only for maybe_write_file, otherwise the file holds exactly the
** formatted output).  The two selftests carry separate copies of this code;
** test_write_file_remount.c and test_write_file_nosymfollow.c run the same
** property on each.
*/
#include "mount_prelude.h"
#include "tools/testing/selftests/mount/unprivileged-remount-test.c"
#include "mount_post.h"
#include "write_file_prop.h"

int main (void)
{
  hegel_run_test_n (test_write_file, 500);
  return 0;
}
