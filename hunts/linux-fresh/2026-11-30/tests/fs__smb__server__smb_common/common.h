/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared by every test of fs/smb/server/smb_common.c: includes the kernel
** file itself (so its static functions are reachable and it is built with
** the sanitizers), then defines the functions it calls into other ksmbd
** files as recording stubs.
**
** Include order matters: system headers and hegel_c.h first (none of them
** pulls in <ctype.h>, which would clash with the kernel's ctype macros),
** then tools/include and shim/ksmbd_shim.h, then the kernel sources.
**
** The Makefile passes the two kernel paths:
**   KERNEL_CTYPE_C      $(KERNEL)/lib/ctype.c        (the kernel's _ctype[]:
**                       toupper () treats 0xe0..0xfe as Latin-1 lowercase,
**                       unlike the C locale's; smb_common.c depends on it)
**   KSMBD_SMB_COMMON_C  $(KERNEL)/fs/smb/server/smb_common.c */

#ifndef FS_SMB_SERVER_SMB_COMMON_TEST_H
#define FS_SMB_SERVER_SMB_COMMON_TEST_H

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"
#include "ksmbd_shim.h"

#include KERNEL_CTYPE_C
#include KSMBD_SMB_COMMON_C

/* ---- objects the kernel file refers to ---- */

struct ksmbd_server_config server_conf;
struct user_namespace init_user_ns;
struct task_struct init_task;

/* ---- stub state, reset at the start of every test case ---- */

struct shim_state {
  /* kzalloc */
  long kzalloc_calls;
  long kzalloc_fail_at;           /* 0: never; n: the n-th call returns NULL */
  long kzalloc_live;
  /* WARN_ON */
  long warn_count;
  bool warn_is_failure;           /* default true: a WARN on valid input fails the case */
  /* functions of smb2pdu.c / smb2misc.c / ksmbd_work.c */
  int check_message_calls;
  int check_message_ret;
  int init_smb311_calls;
  int handle_negotiate_calls;
  int handle_negotiate_ret;
  unsigned handle_negotiate_dialect;   /* conn->dialect when it was called */
  int handle_negotiate_lock_depth;     /* conn lock depth when it was called */
  int init_neg_rsp_calls;
  int pin_calls;
  int pin_ret;
  int pin_len;
  void * pin_ib;
  /* match_pattern, as an oracle over the two names it is asked about */
  int match_dot;
  int match_dotdot;
  long match_calls;
  /* ksmbd_vfs_fill_dentry_attrs */
  long fill_calls;
  struct dentry * fill_fail_dentry;    /* fails for this dentry ... */
  int fill_fail_err;                   /* ... with this error */
  /* dcache */
  long dget_calls;
  long dput_calls;
  /* smbConvertToUTF16 */
  int conv_calls;
  const __le16 * conv_target;
  const struct nls_table * conv_cp;
  int conv_srclen;
  int conv_mapchars;
  char conv_src[64];                   /* the NUL-terminated source it was given */
  size_t conv_src_len;
  bool conv_src_unterminated;          /* no NUL within sizeof conv_src - 1 bytes */
  /* creds */
  long cred_alloc_calls;               /* prepare_kernel_cred + groups_alloc, in call order */
  long cred_alloc_fail_at;             /* 0: never; n: the n-th of those returns NULL */
  long live_creds;
  long live_groups;
  const struct cred * current_cred;
};

static struct shim_state shim;

/* A stand-in for conn->local_nls: smb_common.c only passes it on. */
static char shim_nls_object;
#define SHIM_NLS ((struct nls_table *) &shim_nls_object)

static void
shim_reset (void)
{
  memset (&shim, 0, sizeof (shim));
  shim.warn_is_failure = true;
  /* server.c:469-470, the defaults before ksmbd.mountd configures anything */
  server_conf.min_protocol = SMB21_PROT;
  server_conf.max_protocol = SMB311_PROT;
}

/* ---- stubs: base ---- */

void *
ksmbd_shim_kzalloc (size_t size)
{
  void * p;

  shim.kzalloc_calls++;
  if (shim.kzalloc_fail_at && shim.kzalloc_calls == shim.kzalloc_fail_at)
    return NULL;
  p = calloc (1, size);
  if (p)
    shim.kzalloc_live++;
  return p;
}

static void
shim_kfree (void * p)
{
  if (!p)
    return;
  shim.kzalloc_live--;
  free (p);
}

void
ksmbd_shim_warn (const char * cond, const char * file, int line)
{
  char msg[256];

  shim.warn_count++;
  if (!shim.warn_is_failure)
    return;
  snprintf (msg, sizeof (msg), "WARN_ON(%s) fired at %s:%d", cond, file, line);
  hegel_fail (msg);
}

void
ksmbd_conn_lock (struct ksmbd_conn * conn)
{
  conn->shim_lock_depth++;
  conn->shim_lock_acquired++;
}

void
ksmbd_conn_unlock (struct ksmbd_conn * conn)
{
  conn->shim_lock_depth--;
}

/* ---- stubs: the SMB2 side of negotiate ---- */

int
ksmbd_smb2_check_message (struct ksmbd_work * work)
{
  shim.check_message_calls++;
  return shim.check_message_ret;
}

int
init_smb3_11_server (struct ksmbd_conn * conn)
{
  shim.init_smb311_calls++;
  return 0;
}

int
smb2_handle_negotiate (struct ksmbd_work * work)
{
  shim.handle_negotiate_calls++;
  shim.handle_negotiate_dialect = work->conn->dialect;
  shim.handle_negotiate_lock_depth = work->conn->shim_lock_depth;
  return shim.handle_negotiate_ret;
}

int
init_smb2_neg_rsp (struct ksmbd_work * work)
{
  shim.init_neg_rsp_calls++;
  return 0;
}

int
ksmbd_iov_pin_rsp (struct ksmbd_work * work, void * ib, int len)
{
  shim.pin_calls++;
  shim.pin_ib = ib;
  shim.pin_len = len;
  return shim.pin_ret;
}

/* ---- stubs: directory enumeration ---- */

/* misc.c:30 match_pattern returns non-zero on a match.  smb_common.c only
** asks about "." and ".."; a test sets the two answers (any pair is the
** answer of some real pattern: "*", ".", "..", "x"). */
int
match_pattern (const char * str, size_t len, const char * pattern)
{
  shim.match_calls++;
  if (len == 1 && str[0] == '.')
    return shim.match_dot;
  if (len == 2 && str[0] == '.' && str[1] == '.')
    return shim.match_dotdot;
  hegel_fail ("match_pattern stub asked about a name other than \".\" and \"..\"");
  return 0;
}

const struct mnt_idmap *
file_mnt_idmap (const struct file * file)
{
  return NULL;
}

struct dentry *
dget (struct dentry * dentry)
{
  shim.dget_calls++;
  if (dentry)
    dentry->shim_refs++;
  return dentry;
}

struct dentry *
dget_parent (struct dentry * dentry)
{
  shim.dget_calls++;
  dentry->shim_parent->shim_refs++;
  return dentry->shim_parent;
}

void
dput (struct dentry * dentry)
{
  shim.dput_calls++;
  if (!dentry)
    return;
  if (dentry->shim_refs <= 0)
    hegel_fail ("dput on a dentry with no reference left");
  dentry->shim_refs--;
}

int
ksmbd_vfs_fill_dentry_attrs (struct ksmbd_work * work, const struct mnt_idmap * idmap,
                             struct dentry * dentry, struct ksmbd_kstat * ksmbd_kstat)
{
  shim.fill_calls++;
  if (dentry->shim_refs <= 0)
    hegel_fail ("ksmbd_vfs_fill_dentry_attrs on a dentry with no reference held");
  if (shim.fill_fail_dentry && dentry == shim.fill_fail_dentry)
    return shim.fill_fail_err;
  return 0;
}

/* ---- stub: the UTF-16 converter ----
**
** Records the source string and writes what unicode.c:233 smb_strtoUTF16
** writes for single-byte input: one 16-bit unit per source byte, then a
** terminating zero unit; returns the number of units before it. */
int
smbConvertToUTF16 (__le16 * target, const char * source, int srclen,
                   const struct nls_table * cp, int mapchars)
{
  size_t cap = sizeof (shim.conv_src) - 1;
  size_t n, i;

  if (srclen >= 0 && (size_t) srclen < cap)
    cap = (size_t) srclen;
  n = strnlen (source, cap);
  shim.conv_calls++;
  shim.conv_target = target;
  shim.conv_cp = cp;
  shim.conv_srclen = srclen;
  shim.conv_mapchars = mapchars;
  shim.conv_src_unterminated = (n == sizeof (shim.conv_src) - 1);
  memcpy (shim.conv_src, source, n);
  shim.conv_src[n] = '\0';
  shim.conv_src_len = n;
  for (i = 0; i < n; i++)
    target[i] = cpu_to_le16 ((unsigned char) source[i]);
  target[n] = 0;
  return (int) n;
}

/* ---- stubs: creds, with the reference counting of kernel/cred.c ---- */

void
put_group_info (struct group_info * gi)
{
  if (!gi)
    return;
  if (gi->shim_usage <= 0)
    hegel_fail ("put_group_info on a group_info with no reference left");
  if (--gi->shim_usage == 0)
    {
      shim.live_groups--;
      free (gi);
    }
}

void
put_cred (const struct cred * cred)
{
  struct cred * c = (struct cred *) cred;

  if (!c)
    return;
  if (c->shim_usage <= 0)
    hegel_fail ("put_cred on a cred with no reference left");
  if (--c->shim_usage == 0)
    {
      put_group_info (c->group_info);
      shim.live_creds--;
      free (c);
    }
}

struct cred *
prepare_kernel_cred (struct task_struct * daemon)
{
  struct cred * c;

  shim.cred_alloc_calls++;
  if (shim.cred_alloc_fail_at && shim.cred_alloc_calls == shim.cred_alloc_fail_at)
    return NULL;
  c = calloc (1, sizeof (*c));
  if (!c)
    hegel_health_fail ("out of memory");
  c->shim_usage = 1;
  c->cap_effective.val = ~0ULL >> 23;        /* CAP_FULL_SET: bits 0..40 */
  shim.live_creds++;
  return c;
}

void
abort_creds (struct cred * new)
{
  put_cred (new);
}

struct group_info *
groups_alloc (int gidsetsize)
{
  struct group_info * gi;

  shim.cred_alloc_calls++;
  if (shim.cred_alloc_fail_at && shim.cred_alloc_calls == shim.cred_alloc_fail_at)
    return NULL;
  if (gidsetsize < 0)
    hegel_fail ("groups_alloc with a negative count");
  /* exactly gidsetsize slots, so ASan sees a write past the last one */
  gi = malloc (sizeof (*gi) + (size_t) gidsetsize * sizeof (kgid_t));
  if (!gi)
    hegel_health_fail ("out of memory");
  gi->shim_usage = 1;
  gi->ngroups = gidsetsize;
  shim.live_groups++;
  return gi;
}

static int
shim_gid_cmp (const void * a, const void * b)
{
  gid_t x = ((const kgid_t *) a)->val;
  gid_t y = ((const kgid_t *) b)->val;

  return (x > y) - (x < y);
}

void
groups_sort (struct group_info * gi)
{
  qsort (gi->gid, (size_t) gi->ngroups, sizeof (gi->gid[0]), shim_gid_cmp);
}

void
set_groups (struct cred * new, struct group_info * gi)
{
  put_group_info (new->group_info);
  gi->shim_usage++;
  new->group_info = gi;
}

const struct cred *
override_creds (const struct cred * override_cred)
{
  const struct cred * old = shim.current_cred;

  shim.current_cred = override_cred;
  return old;
}

const struct cred *
revert_creds (const struct cred * revert_cred)
{
  const struct cred * override_cred = shim.current_cred;

  shim.current_cred = revert_cred;
  return override_cred;
}

/* ---- request buffers and models shared by the negotiate tests ---- */

/* connection.c:698-699: the shortest PDU ksmbd_conn_handler_loop lets through
** for each protocol id. */
#define SHIM_SMB1_MIN_PDU (sizeof (struct smb_hdr) + 2)
#define SHIM_SMB2_MIN_PDU (sizeof (struct smb2_pdu))

/* A request buffer as ksmbd_conn_handler_loop builds it (connection.c:767-773):
** the 4-byte RFC 1002 header, pdu_size bytes of PDU, and one more byte set to
** zero ("1 for implied bcc[0]").  Exactly that many bytes, from malloc, so
** ASan reports any access beyond.  The PDU is zeroed; free () it. */
static uint8_t *
shim_alloc_request (size_t pdu_size)
{
  uint8_t * buf = malloc (pdu_size + 4 + 1);

  if (!buf)
    hegel_health_fail ("out of memory");
  memset (buf, 0, pdu_size + 4 + 1);
  buf[1] = (uint8_t) (pdu_size >> 16);
  buf[2] = (uint8_t) (pdu_size >> 8);
  buf[3] = (uint8_t) pdu_size;
  return buf;
}

static void
shim_put_le16 (uint8_t * p, unsigned v)
{
  p[0] = (uint8_t) v;
  p[1] = (uint8_t) (v >> 8);
}

static unsigned
shim_get_le16 (const uint8_t * p)
{
  return (unsigned) p[0] | ((unsigned) p[1] << 8);
}

static const uint8_t shim_smb1_magic[4] = { 0xff, 'S', 'M', 'B' };
static const uint8_t shim_smb2_magic[4] = { 0xfe, 'S', 'M', 'B' };
static const uint8_t shim_smb2_transform_magic[4] = { 0xfd, 'S', 'M', 'B' };

/* min_protocol and max_protocol are whatever ksmbd_lookup_protocol_idx
** returned for the two strings ksmbd.mountd sent (transport_ipc.c:377-386),
** each set on its own: any pair from SMB21_PROT (2) .. SMB311_PROT (6). */
static void
shim_draw_server_conf (hegel_testcase * tc)
{
  server_conf.min_protocol = (short) hegel_draw_int (tc, 2, 6);
  server_conf.max_protocol = (short) hegel_draw_int (tc, 2, 6);
}

/* Model, from MS-SMB2 2.2.3 (dialect revision numbers) and the protocol
** indices of smb_common.h: which SMB2 dialect ids ksmbd implements, and
** whether the configured [min, max] window admits one.  0x0202 (SMB 2.0.2)
** is not implemented; 0x02ff is not a dialect of an SMB2 NEGOTIATE. */
static int
model_smb2_dialect_idx (unsigned id)
{
  switch (id)
    {
    case 0x0210: return 2;
    case 0x0300: return 4;
    case 0x0302: return 5;
    case 0x0311: return 6;
    default:     return -1;
    }
}

static bool
model_conf_admits (int idx)
{
  return idx >= 0 && server_conf.min_protocol <= idx && idx <= server_conf.max_protocol;
}

/* MS-SMB2 3.3.5.4: the greatest dialect common to the client's list and the
** server.  One pass, keeping the best so far; 0xffff when none. */
static unsigned
model_best_smb2_dialect (const uint8_t * dialects_le, size_t count)
{
  unsigned best = 0xffff;
  int best_idx = -1;
  size_t i;

  for (i = 0; i < count; i++)
    {
      unsigned id = shim_get_le16 (dialects_le + 2 * i);
      int idx = model_smb2_dialect_idx (id);

      if (model_conf_admits (idx) && idx > best_idx)
        {
          best_idx = idx;
          best = id;
        }
    }
  return best;
}

#endif /* FS_SMB_SERVER_SMB_COMMON_TEST_H */
