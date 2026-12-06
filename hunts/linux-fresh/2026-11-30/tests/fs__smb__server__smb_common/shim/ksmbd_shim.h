/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Userspace stand-ins for the ksmbd-internal headers that
 * fs/smb/server/smb_common.c includes, so that the file compiles alone:
 * glob.h, server.h, connection.h, ksmbd_work.h, vfs_cache.h, vfs.h,
 * unicode.h, smb2pdu.h (server) and mgmt/{user_session,user_config,
 * tree_connect,share_config}.h, plus the few core-kernel declarations
 * (cred, dcache, rwsem, spinlock) the file uses.
 *
 * Modified for hegel-c (2026-11-30 fresh hunt): this is NOT kernel source.
 * Every struct is reduced to the members smb_common.c reads or writes, in
 * the upstream order and with the upstream types; members named shim_* are
 * test bookkeeping that upstream does not have.  Locks only count, so a
 * test can assert they are balanced.  The wire-format structures are not
 * here: they come from the real fs/smb/common/ headers.
 *
 * SPDX-FileCopyrightText: 2018 Samsung Electronics Co., Ltd.
 * SPDX-FileCopyrightText: 2016 Namjae Jeon <linkinjeon@kernel.org>
 * SPDX-FileCopyrightText: 2026 c4ffein
 */
#ifndef HEGEL_KSMBD_SHIM_H
#define HEGEL_KSMBD_SHIM_H

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include <linux/types.h>
#include <linux/kernel.h>
#include <linux/stddef.h>
#include <linux/build_bug.h>
#include <linux/overflow.h>
#include <linux/list.h>
#include <linux/ctype.h>

/*
 * The real headers below are opened by smb_common.c (a quoted include finds
 * them next to it) but must contribute nothing: their include guards are
 * taken here, and this file declares what smb_common.c needs from them.
 */
#define __KSMBD_GLOB_H			/* fs/smb/server/glob.h */
#define _SMB2PDU_H			/* fs/smb/server/smb2pdu.h */
#define __SERVER_H__			/* fs/smb/server/server.h */
#define __KSMBD_CONNECTION_H__		/* fs/smb/server/connection.h */
#define __KSMBD_WORK_H__		/* fs/smb/server/ksmbd_work.h */
#define __USER_SESSION_MANAGEMENT_H__	/* fs/smb/server/mgmt/user_session.h */
#define __USER_CONFIG_MANAGEMENT_H__	/* fs/smb/server/mgmt/user_config.h */
#define __TREE_CONNECT_MANAGEMENT_H__	/* fs/smb/server/mgmt/tree_connect.h */
#define __SHARE_CONFIG_MANAGEMENT_H__	/* fs/smb/server/mgmt/share_config.h */

/* ---- what tools/include lacks for the real fs/smb/common/ headers ---- */

#ifndef __struct_group
#define __struct_group(TAG, NAME, ATTRS, MEMBERS...) \
	union { \
		struct { MEMBERS } ATTRS; \
		struct TAG { MEMBERS } ATTRS NAME; \
	} ATTRS
#endif

/* include/linux/stddef.h */
#ifndef struct_group_attr
#define struct_group_attr(NAME, ATTRS, MEMBERS...) \
	__struct_group(/* no tag */, NAME, ATTRS, MEMBERS)
#endif

#ifndef DECLARE_FLEX_ARRAY
#define DECLARE_FLEX_ARRAY(TYPE, NAME) \
	struct { \
		struct { } __empty_ ## NAME; \
		TYPE NAME[]; \
	}
#endif

#ifndef __counted_by
#define __counted_by(m)
#endif
#ifndef __counted_by_le
#define __counted_by_le(m)
#endif
#ifndef __counted_by_be
#define __counted_by_be(m)
#endif

/* include/linux/byteorder/generic.h; fs/smb/common/smbglob.h uses it */
static inline void be32_add_cpu(__be32 *var, u32 val)
{
	*var = cpu_to_be32(be32_to_cpu(*var) + val);
}

/* include/linux/string.h: copy at most count - 1 bytes, always terminate */
static inline ssize_t strscpy(char *dest, const char *src, size_t count)
{
	size_t len;

	if (count == 0)
		return -E2BIG;
	len = strnlen(src, count);
	if (len == count) {
		memcpy(dest, src, count - 1);
		dest[count - 1] = '\0';
		return -E2BIG;
	}
	memcpy(dest, src, len + 1);
	return (ssize_t)len;
}

/* ---- forward declarations the real prototypes need at file scope ---- */

struct unicode_map;
struct timespec64;
struct nls_table;
struct mnt_idmap;
struct smb_version_values;
struct smb_version_ops;
struct smb_version_cmds;
struct ksmbd_conn;
struct ksmbd_work;
struct ksmbd_session;
struct ksmbd_user;
struct ksmbd_tree_connect;
struct ksmbd_share_config;
struct ksmbd_file;
struct ksmbd_inode;
struct ksmbd_dir_info;
struct ksmbd_kstat;

/* ---- glob.h ---- */

/* Arguments are type-checked but, as with debugging off, never evaluated. */
#define ksmbd_debug(type, fmt, ...)				\
	do {							\
		if (0)						\
			printf(fmt, ##__VA_ARGS__);		\
	} while (0)

#ifndef pr_err
#define pr_err(fmt, ...)	fprintf(stderr, "ksmbd: " fmt, ##__VA_ARGS__)
#endif

#define KSMBD_DEFAULT_GFP	GFP_KERNEL

/* kzalloc(n) is calloc(1, n) of exactly n bytes; defined in common.h */
void *ksmbd_shim_kzalloc(size_t size);
#define kzalloc(size, gfp)	ksmbd_shim_kzalloc(size)

/* WARN_ON keeps its value and reports to the test; defined in common.h */
void ksmbd_shim_warn(const char *cond, const char *file, int line);
#undef WARN_ON
#define WARN_ON(cond) ({						\
	int __ret_warn_on = !!(cond);					\
	if (__ret_warn_on)						\
		ksmbd_shim_warn(#cond, __FILE__, __LINE__);		\
	__ret_warn_on;							\
})

/* ---- locks: counters only ---- */

typedef struct {
	int	shim_held;
	long	shim_acquired;
} spinlock_t;

static inline void spin_lock(spinlock_t *lock)
{
	lock->shim_held++;
	lock->shim_acquired++;
}

static inline void spin_unlock(spinlock_t *lock)
{
	lock->shim_held--;
}

struct rw_semaphore {
	int	shim_readers;
	long	shim_acquired;
};

static inline void down_read(struct rw_semaphore *sem)
{
	sem->shim_readers++;
	sem->shim_acquired++;
}

static inline void up_read(struct rw_semaphore *sem)
{
	sem->shim_readers--;
}

static inline void ksmbd_shim_clear_bit(unsigned long nr, unsigned long *addr)
{
	addr[nr / (8 * sizeof(unsigned long))] &=
		~(1UL << (nr % (8 * sizeof(unsigned long))));
}
#define __clear_bit(nr, addr)	ksmbd_shim_clear_bit((nr), (addr))

/* ---- server.h ---- */

struct ksmbd_server_config {
	short			min_protocol;
	short			max_protocol;
};

extern struct ksmbd_server_config server_conf;

/* ---- connection.h ---- */

#define KSMBD_CMD_SEQ_WINDOW		8192

enum {
	KSMBD_SESS_NEW = 0,
	KSMBD_SESS_GOOD,
	KSMBD_SESS_EXITING,
	KSMBD_SESS_NEED_RECONNECT,
	KSMBD_SESS_NEED_NEGOTIATE,
	KSMBD_SESS_NEED_SETUP,
	KSMBD_SESS_RELEASING
};

struct ksmbd_conn {
	struct smb_version_values	*vals;
	struct smb_version_ops		*ops;
	struct smb_version_cmds		*cmds;
	unsigned int			max_cmds;
	int				status;
	char				*request_buf;
	struct nls_table		*local_nls;
	unsigned int			outstanding_credits;
	spinlock_t			credits_lock;
	u64				seq_low;
	unsigned long			seq_bitmap[KSMBD_CMD_SEQ_WINDOW /
						   (8 * sizeof(unsigned long))];
	bool				need_neg;
	__u16				dialect;
	/* stand-in for srv_mutex: ksmbd_conn_lock/unlock count here */
	int				shim_lock_depth;
	long				shim_lock_acquired;
};

static inline bool ksmbd_conn_new(struct ksmbd_conn *conn)
{
	return conn->status == KSMBD_SESS_NEW;
}

static inline bool ksmbd_conn_need_negotiate(struct ksmbd_conn *conn)
{
	return conn->status == KSMBD_SESS_NEED_NEGOTIATE;
}

static inline void ksmbd_conn_set_exiting(struct ksmbd_conn *conn)
{
	conn->status = KSMBD_SESS_EXITING;
}

void ksmbd_conn_lock(struct ksmbd_conn *conn);
void ksmbd_conn_unlock(struct ksmbd_conn *conn);

/* ---- ksmbd_work.h ---- */

struct cred;

struct ksmbd_work {
	struct ksmbd_conn               *conn;
	struct ksmbd_session            *sess;
	struct ksmbd_tree_connect       *tcon;
	void                            *request_buf;
	void                            *response_buf;
	int                             next_smb2_rcv_hdr_off;
	const struct cred		*saved_cred;
	unsigned int                    response_sz;
	bool                            send_no_response:1;
};

static inline void *ksmbd_req_buf_next(struct ksmbd_work *work)
{
	return work->request_buf + work->next_smb2_rcv_hdr_off + 4;
}

int ksmbd_iov_pin_rsp(struct ksmbd_work *work, void *ib, int len);

/* ---- smb2pdu.h (server) ---- */

#define SMB2_MAX_CREDITS		8192

int init_smb3_11_server(struct ksmbd_conn *conn);
int init_smb2_neg_rsp(struct ksmbd_work *work);
int ksmbd_smb2_check_message(struct ksmbd_work *work);
int smb2_handle_negotiate(struct ksmbd_work *work);

/* ---- linux/fs.h, linux/dcache.h, linux/path.h, linux/stat.h ---- */

struct inode {
	int			shim_id;
};

struct dentry {
	long			shim_refs;
	struct dentry		*shim_parent;
};

struct path {
	struct dentry		*dentry;
};

struct file {
	struct path		f_path;
	struct inode		*f_inode;
};

struct kstat {
	int			shim_unused;
};

static inline struct inode *file_inode(const struct file *f)
{
	return f->f_inode;
}

const struct mnt_idmap *file_mnt_idmap(const struct file *file);
struct dentry *dget(struct dentry *dentry);
struct dentry *dget_parent(struct dentry *dentry);
void dput(struct dentry *dentry);

/* ---- vfs.h ---- */

struct ksmbd_dir_info {
	const char	*name;
	char		*wptr;
	char		*rptr;
	int		name_len;
	int		out_buf_len;
	int		num_scan;
	int		num_entry;
	int		data_count;
	int		last_entry_offset;
	bool		hide_dot_file;
	int		flags;
	int		last_entry_off_align;
};

struct ksmbd_kstat {
	struct kstat		*kstat;
	unsigned long long	create_time;
	__le32			file_attributes;
	bool			has_ads_stream;
};

int ksmbd_vfs_fill_dentry_attrs(struct ksmbd_work *work,
				const struct mnt_idmap *idmap,
				struct dentry *dentry,
				struct ksmbd_kstat *ksmbd_kstat);

/* ---- vfs_cache.h ---- */

struct stream {
	char *name;
};

struct ksmbd_inode {
	struct rw_semaphore		m_lock;
	struct list_head		m_fp_list;
};

struct ksmbd_file {
	struct file			*filp;
	struct ksmbd_inode		*f_ci;
	__le32				daccess;
	__le32				saccess;
	bool				attrib_only;
	struct stream			stream;
	struct list_head		node;
	int				dot_dotdot[2];
};

static inline bool ksmbd_stream_fd(struct ksmbd_file *fp)
{
	return fp->stream.name != NULL;
}

/* ---- unicode.h ---- */

int smbConvertToUTF16(__le16 *target, const char *source, int srclen,
		      const struct nls_table *cp, int mapchars);

/* ---- mgmt/user_config.h, user_session.h, share_config.h, tree_connect.h ---- */

struct ksmbd_user {
	unsigned int		uid;
	unsigned int		gid;
	int			ngroups;
	gid_t			*sgid;
};

static inline unsigned int user_uid(struct ksmbd_user *user)
{
	return user->uid;
}

static inline unsigned int user_gid(struct ksmbd_user *user)
{
	return user->gid;
}

struct ksmbd_session {
	struct ksmbd_user		*user;
};

struct ksmbd_share_config {
	unsigned short		force_uid;
	unsigned short		force_gid;
};

#define KSMBD_SHARE_INVALID_UID	((__u16)-1)
#define KSMBD_SHARE_INVALID_GID	((__u16)-1)

struct ksmbd_tree_connect {
	struct ksmbd_share_config	*share_conf;
};

/* ---- linux/cred.h, linux/uidgid.h, linux/capability.h ---- */

typedef struct {
	uid_t val;
} kuid_t;

typedef struct {
	gid_t val;
} kgid_t;

typedef struct {
	u64 val;
} kernel_cap_t;

struct user_namespace {
	int			shim_unused;
};

struct task_struct {
	int			shim_unused;
};

extern struct user_namespace init_user_ns;
extern struct task_struct init_task;

struct group_info {
	int		shim_usage;
	int		ngroups;
	kgid_t		gid[];
};

struct cred {
	int		shim_usage;
	kuid_t		fsuid;
	kgid_t		fsgid;
	kernel_cap_t	cap_effective;
	struct group_info *group_info;
};

#define GLOBAL_ROOT_UID		((kuid_t){ 0 })

/* init_user_ns maps every id to itself */
static inline kuid_t make_kuid(struct user_namespace *from, uid_t uid)
{
	return (kuid_t){ uid };
}

static inline kgid_t make_kgid(struct user_namespace *from, gid_t gid)
{
	return (kgid_t){ gid };
}

static inline bool uid_eq(kuid_t left, kuid_t right)
{
	return left.val == right.val;
}

/*
 * CAP_FS_SET: CAP_CHOWN(0) CAP_DAC_OVERRIDE(1) CAP_DAC_READ_SEARCH(2)
 * CAP_FOWNER(3) CAP_FSETID(4) CAP_MKNOD(27) CAP_LINUX_IMMUTABLE(9)
 * CAP_MAC_OVERRIDE(32)
 */
#define KSMBD_SHIM_CAP_FS_SET \
	((1ULL << 0) | (1ULL << 1) | (1ULL << 2) | (1ULL << 3) | \
	 (1ULL << 4) | (1ULL << 9) | (1ULL << 27) | (1ULL << 32))

static inline kernel_cap_t cap_drop_fs_set(const kernel_cap_t a)
{
	return (kernel_cap_t){ a.val & ~KSMBD_SHIM_CAP_FS_SET };
}

struct cred *prepare_kernel_cred(struct task_struct *daemon);
void abort_creds(struct cred *new);
const struct cred *override_creds(const struct cred *override_cred);
const struct cred *revert_creds(const struct cred *revert_cred);
void put_cred(const struct cred *cred);
struct group_info *groups_alloc(int gidsetsize);
void groups_sort(struct group_info *group_info);
void set_groups(struct cred *new, struct group_info *group_info);
void put_group_info(struct group_info *group_info);

#endif /* HEGEL_KSMBD_SHIM_H */
