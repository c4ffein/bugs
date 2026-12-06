/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* drivers/target/iscsi/iscsi_target_auth.c, included by path (its static
** helpers become callable), with test doubles for what lives elsewhere:
** the digests (a fixed, deterministic stand-in: these tests check CHAP's
** text handling, not the hash functions), randomness (drawn bytes), and
** the two iscsi_target_nego.c helpers, which these tests never reach. */
#ifndef ISCSI_AUTH_HARNESS_H
#define ISCSI_AUTH_HARNESS_H

#include "hegel_c.h"
#include "shim/ishim.h"

#include "drivers/target/iscsi/iscsi_target_auth.c"

int ishim_alloc_count, ishim_fail_alloc_at = -1;
bool fips_enabled;

void ishim_warn (const char *what, const char *file, int line)
{
  static char msg[256];
  snprintf (msg, sizeof msg, "kernel WARN(%s) at %s:%d", what, file, line);
  hegel_fail_with_origin ("kernel WARN", msg);
}

static void fake_digest (const u8 *data, size_t len, u8 *out, size_t n, u8 salt)
{
  u32 h = 2166136261u ^ salt;
  for (size_t i = 0; i < len; i++)
    h = (h ^ data[i]) * 16777619u;
  for (size_t i = 0; i < n; i++) {
    h = (h ^ (u32) i) * 16777619u;
    out[i] = (u8) (h >> 24);
  }
}
void md5 (const u8 *d, size_t l, u8 out[MD5_DIGEST_SIZE]) { fake_digest (d, l, out, MD5_DIGEST_SIZE, 5); }
void sha1 (const u8 *d, size_t l, u8 out[SHA1_DIGEST_SIZE]) { fake_digest (d, l, out, SHA1_DIGEST_SIZE, 6); }
void sha256 (const u8 *d, size_t l, u8 out[SHA256_DIGEST_SIZE]) { fake_digest (d, l, out, SHA256_DIGEST_SIZE, 7); }
void sha3_256 (const u8 *d, size_t l, u8 out[SHA3_256_DIGEST_SIZE]) { fake_digest (d, l, out, SHA3_256_DIGEST_SIZE, 8); }

static hegel_testcase *g_tc;
int get_random_bytes_wait (void *buf, size_t n)
{
  if (g_tc)
    hegel_draw_bytes (g_tc, (int) n, (int) n, buf, (int) n);
  else
    memset (buf, 0x5a, n);
  return 0;
}

void convert_null_to_semi (char *buf, int len)
{
  (void) buf; (void) len;
  hegel_health_fail ("convert_null_to_semi (iscsi_target_nego.c) is not part of these tests");
}

int extract_param (const char *in_buf, const char *pattern, unsigned int max_length,
                   char *out_buf, unsigned char *type)
{
  (void) in_buf; (void) pattern; (void) max_length; (void) out_buf; (void) type;
  hegel_health_fail ("extract_param (iscsi_target_nego.c) is not part of these tests");
  return -EINVAL;
}

#endif
