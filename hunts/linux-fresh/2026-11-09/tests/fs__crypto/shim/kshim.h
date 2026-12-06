/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * kshim.h — the one userspace stand-in for every kernel header that
 * fs/crypto/{fname,policy,hooks,crypto}.c and lib/base64.c pull in.
 * Every shim/<path>.h is a one-line include of this file (or of the real
 * kernel header, for the few that are self-contained: base64.h, the fscrypt
 * UAPI and include/linux/fscrypt.h).
 *
 * Written from the kernel's documented semantics; no kernel code copied.
 * A WARN_ON or BUG reached while a test runs fails the test case.
 */
#ifndef KSHIM_H
#define KSHIM_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <limits.h>
#include <sys/types.h>
/* No <sys/stat.h>: with _GNU_SOURCE it reaches <linux/stat.h> -> <linux/types.h>,
 * which is this shim, half-defined at that point. */

#include "hegel_c.h"

#ifndef S_IFMT
#define S_IFMT 00170000
#define S_IFLNK 0120000
#define S_IFREG 0100000
#define S_IFDIR 0040000
#define S_IFCHR 0020000
#define S_ISLNK(m) (((m) & S_IFMT) == S_IFLNK)
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#endif

/* ---- types ---- */
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
typedef uint8_t __u8;
typedef uint16_t __u16;
typedef uint32_t __u32;
typedef uint64_t __u64;
typedef int8_t __s8;
typedef int16_t __s16;
typedef int32_t __s32;
typedef int64_t __s64;
typedef uint16_t __le16;
typedef uint32_t __le32;
typedef uint64_t __le64;
typedef uint16_t __be16;
typedef uint32_t __be32;
typedef uint64_t __be64;
typedef unsigned int gfp_t;
typedef u64 sector_t;
typedef unsigned short umode_t;

/* ---- attributes / compiler ---- */
#define __user
#define __force
#define __iomem
#define __init
#define __exit
#define __cold
#define __must_check
#define __randomize_layout
#define __printf(a, b)
#define __packed __attribute__((packed))
#define __aligned(x) __attribute__((aligned(x)))
#define __maybe_unused __attribute__((unused))
#define likely(x) __builtin_expect(!!(x), 1)
#define unlikely(x) __builtin_expect(!!(x), 0)
#define __diag_push(...) extern int kshim_unused_decl
#define __diag_pop(...) extern int kshim_unused_decl
#define __diag_ignore(...) extern int kshim_unused_decl
#define EXPORT_SYMBOL(x) extern int kshim_unused_decl
#define EXPORT_SYMBOL_GPL(x) extern int kshim_unused_decl
#define MODULE_PARM_DESC(a, b) extern int kshim_unused_decl
#define module_param(n, t, p) extern int kshim_unused_decl
#define late_initcall(fn) extern int kshim_unused_decl
#define BUILD_BUG_ON(c) ((void)sizeof(char[1 - 2 * !!(c)]))

#define READ_ONCE(x) (*(volatile __typeof__(x) *)&(x))
#define WRITE_ONCE(x, v) (*(volatile __typeof__(x) *)&(x) = (v))
#define smp_load_acquire(p) __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define smp_store_release(p, v) __atomic_store_n((p), (v), __ATOMIC_RELEASE)
#define cmpxchg_release(p, o, n) ({ \
	__typeof__(*(p)) __kshim_old = (o); \
	__atomic_compare_exchange_n((p), &__kshim_old, (__typeof__(*(p)))(n), 0, \
				    __ATOMIC_RELEASE, __ATOMIC_RELAXED); \
	__kshim_old; })

/* ---- WARN / BUG: reached by valid input = a finding ---- */
static inline __attribute__((noreturn)) void kshim_bug(const char *where)
{
	char buf[256];
	snprintf(buf, sizeof(buf), "kernel BUG() reached at %s", where);
	hegel_fail_with_origin(where, buf);
	abort();
}
static inline void kshim_warn(const char *where, const char *cond)
{
	char buf[384];
	snprintf(buf, sizeof(buf), "kernel WARN_ON(%s) fired at %s", cond, where);
	hegel_fail_with_origin(where, buf);
}
#define KSHIM_WHERE __FILE__ ":" HEGEL__STR(__LINE__)
#define WARN_ON(c) ({ int __kw = !!(c); if (__kw) kshim_warn(KSHIM_WHERE, #c); __kw; })
#define WARN_ON_ONCE(c) WARN_ON(c)
#define WARN_ONCE(c, ...) WARN_ON(c)
#define VFS_WARN_ON_ONCE(c) do { if (c) kshim_warn(KSHIM_WHERE, #c); } while (0)
#define BUG() kshim_bug(KSHIM_WHERE)
#define BUG_ON(c) do { if (c) kshim_bug(KSHIM_WHERE); } while (0)
#define VM_BUG_ON_FOLIO(c, f) BUG_ON(c)

/* ---- printk & friends: silent ---- */
#define KERN_ERR "<3>"
#define KERN_WARNING "<4>"
#define KERN_INFO "<6>"
struct va_format {
	const char *fmt;
	va_list *va;
};
static inline int printk(const char *fmt, ...) { (void)fmt; return 0; }
#define pr_warn_once(...) do { } while (0)
#define pr_warn(...) do { } while (0)
#define pr_err(...) do { } while (0)
#define pr_info(...) do { } while (0)
#define DEFAULT_RATELIMIT_INTERVAL 0
#define DEFAULT_RATELIMIT_BURST 0
struct ratelimit_state { int dummy; };
#define DEFINE_RATELIMIT_STATE(name, i, b) struct ratelimit_state name = { 0 }
#define __ratelimit(rs) ((void)(rs), 0)

/* ---- math ---- */
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define min_t(t, a, b) ((t)(a) < (t)(b) ? (t)(a) : (t)(b))
#define max_t(t, a, b) ((t)(a) > (t)(b) ? (t)(a) : (t)(b))
#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define round_up(x, y) ((((x) - 1) | ((__typeof__(x))((y) - 1))) + 1)
#define IS_ALIGNED(x, a) (((x) & ((__typeof__(x))(a) - 1)) == 0)
#define BIT(n) (1UL << (n))
#ifndef U32_MAX
#define U32_MAX ((u32)~0U)
#endif
#define offsetofend(T, m) (offsetof(T, m) + sizeof(((T *)0)->m))
static inline int fls64(u64 x) { return x ? 64 - __builtin_clzll(x) : 0; }
#define cpu_to_le16(x) ((__le16)(x))
#define le16_to_cpu(x) ((u16)(x))
#define cpu_to_le32(x) ((__le32)(x))
#define le32_to_cpu(x) ((u32)(x))
#define cpu_to_le64(x) ((__le64)(x))
#define le64_to_cpu(x) ((u64)(x))

/* ---- errors ---- */
#define MAX_ERRNO 4095
static inline void *ERR_PTR(long e) { return (void *)e; }
static inline long PTR_ERR(const void *p) { return (long)p; }
static inline bool IS_ERR(const void *p)
{
	return (unsigned long)p >= (unsigned long)-MAX_ERRNO;
}
static inline bool IS_ERR_OR_NULL(const void *p) { return !p || IS_ERR(p); }

/* ---- memory ---- */
#define GFP_KERNEL 0x1u
#define GFP_NOFS 0x2u
#define GFP_NOWAIT 0x4u
static inline void *kmalloc(size_t n, gfp_t g) { (void)g; return malloc(n ? n : 1); }
static inline void *kzalloc(size_t n, gfp_t g) { (void)g; return calloc(1, n ? n : 1); }
static inline void kfree(const void *p) { free((void *)p); }
static inline void kfree_sensitive(const void *p) { free((void *)p); }
static inline void *kmemdup(const void *p, size_t n, gfp_t g)
{
	void *q = kmalloc(n, g);

	if (q)
		memcpy(q, p, n);
	return q;
}
#define kzalloc_obj(P, ...) calloc(1, sizeof(P))
static inline void kfree_link(void *p) { kfree(p); }
struct kmem_cache;
#define SLAB_RECLAIM_ACCOUNT 0
#define SLAB_PANIC 0
#define KMEM_CACHE(s, f) ((struct kmem_cache *)NULL)

static inline void *memchr_inv(const void *p, int c, size_t n)
{
	const u8 *s = p;
	size_t i;

	for (i = 0; i < n; i++)
		if (s[i] != (u8)c)
			return (void *)(s + i);
	return NULL;
}

/* ---- user copies: plain memory in this harness ---- */
#define get_user(x, ptr) ({ (x) = *(ptr); 0; })
static inline unsigned long copy_from_user(void *to, const void *from, unsigned long n)
{
	memcpy(to, from, n);
	return 0;
}
static inline unsigned long copy_to_user(void *to, const void *from, unsigned long n)
{
	memcpy(to, from, n);
	return 0;
}

/* ---- locking: single-threaded harness ---- */
typedef struct { int dummy; } spinlock_t;
struct mutex { int dummy; };
struct rw_semaphore { int dummy; };
typedef struct { int refs; } refcount_t;
static inline void spin_lock(spinlock_t *l) { (void)l; }
static inline void spin_unlock(spinlock_t *l) { (void)l; }
static inline void down_read(struct rw_semaphore *s) { (void)s; }
static inline void up_read(struct rw_semaphore *s) { (void)s; }
static inline void down_write(struct rw_semaphore *s) { (void)s; }
static inline void up_write(struct rw_semaphore *s) { (void)s; }
static inline void rcu_read_lock(void) { }
static inline void rcu_read_unlock(void) { }
#define DEFINE_MUTEX(name) struct mutex name = { 0 }
#define guard(t) kshim_guard_##t
#define kshim_guard_mutex(m) ((void)(m))

/* ---- lists ---- */
struct list_head { struct list_head *next, *prev; };
struct hlist_node { struct hlist_node *next, **pprev; };
struct rcu_head { struct rcu_head *next; void (*func)(struct rcu_head *); };

/* ---- current task ---- */
struct task_struct { char comm[16]; int pid; };
static struct task_struct kshim_current_task __maybe_unused = { "hegel", 1 };
#define current (&kshim_current_task)

/* ---- random ---- */
static u64 kshim_rng_state = 0x9e3779b97f4a7c15ull;
static inline void get_random_bytes(void *buf, size_t n)
{
	u8 *p = buf;
	size_t i;

	for (i = 0; i < n; i++) {
		kshim_rng_state ^= kshim_rng_state << 13;
		kshim_rng_state ^= kshim_rng_state >> 7;
		kshim_rng_state ^= kshim_rng_state << 17;
		p[i] = (u8)kshim_rng_state;
	}
}

/* ---- crypto: sha256 (real, written for the harness), siphash (stand-in) ---- */
#define SHA256_DIGEST_SIZE 32
#define SHA512_DIGEST_SIZE 64
struct hmac_sha512_key { u8 opaque[256]; };
void sha256(const u8 *data, size_t len, u8 out[SHA256_DIGEST_SIZE]);

typedef struct { u64 key[2]; } siphash_key_t;
u64 siphash(const void *data, size_t len, const siphash_key_t *key);

/* ---- blk-crypto (CONFIG_FS_ENCRYPTION_INLINE_CRYPT is off) ---- */
#define BLK_CRYPTO_MAX_HW_WRAPPED_KEY_SIZE 128
#define BLK_CRYPTO_SW_SECRET_SIZE 32
enum blk_crypto_mode_num { BLK_ENCRYPTION_MODE_INVALID = 0 };
struct blk_crypto_key;
struct bio;

/* ---- crypto API flags ---- */
#define CRYPTO_ALG_ASYNC 0x80
#define CRYPTO_ALG_ALLOCATES_MEMORY 0x10000
#define CRYPTO_ALG_KERN_DRIVER_ONLY 0x1000
#define CRYPTO_TFM_REQ_MAY_BACKLOG 0x400
#define CRYPTO_TFM_REQ_MAY_SLEEP 0x200

/* ---- pages / folios / scatterlists ---- */
#ifndef PAGE_SIZE
#define PAGE_SIZE 4096UL
#endif
#define PAGE_SHIFT 12
#define SECTOR_SHIFT 9
struct address_space { struct inode *host; };
struct page {
	struct address_space *mapping;
	unsigned long private;
	u8 *data;			/* PAGE_SIZE bytes */
};
struct folio {
	struct page page;
	struct address_space *mapping;
	void *private;
	loff_t pos;
	bool locked;
};
#define page_private(p) ((p)->private)
#define set_page_private(p, v) ((p)->private = (unsigned long)(v))
static inline void *page_address(const struct page *p) { return p->data; }
static inline loff_t folio_pos(const struct folio *f) { return f->pos; }
static inline bool folio_test_large(const struct folio *f) { (void)f; return false; }
static inline bool folio_test_locked(const struct folio *f) { return f->locked; }

struct scatterlist {
	u8 *buf;
	unsigned int length;
};
static inline void sg_init_one(struct scatterlist *sg, const void *buf, unsigned int len)
{
	sg->buf = (u8 *)buf;
	sg->length = len;
}
static inline void sg_init_table(struct scatterlist *sg, unsigned int n)
{
	memset(sg, 0, sizeof(*sg) * n);
}
static inline void sg_set_page(struct scatterlist *sg, struct page *page,
			       unsigned int len, unsigned int offs)
{
	if (offs + len > PAGE_SIZE)
		kshim_bug("sg_set_page: range past the page");
	sg->buf = page->data + offs;
	sg->length = len;
}

/* mempool of pages */
typedef struct { int min_nr; } mempool_t;
static inline mempool_t *mempool_create_page_pool(int n, int order)
{
	mempool_t *m = calloc(1, sizeof(*m));

	(void)order;
	if (m)
		m->min_nr = n;
	return m;
}
static inline void *mempool_alloc(mempool_t *pool, gfp_t g)
{
	struct page *p;

	(void)pool; (void)g;
	p = calloc(1, sizeof(*p));
	if (!p)
		return NULL;
	p->data = calloc(1, PAGE_SIZE);
	return p;
}
static inline void mempool_free(void *elem, mempool_t *pool)
{
	struct page *p = elem;

	(void)pool;
	if (p) {
		free(p->data);
		free(p);
	}
}

/* ---- skcipher: a toy, invertible, length-preserving cipher ----
 * Behaves like the CTS/XTS/HCTR2 modes fscrypt uses in the properties that
 * matter here: it needs cryptlen >= 16 (-EINVAL otherwise, as CTS does),
 * every output byte depends on the key, the IV and all preceding input, and
 * it refuses to read or write past its scatterlists.  NOT real encryption. */
struct crypto_sync_skcipher {
	u8 key[32];
};
struct skcipher_request {
	unsigned int cryptlen;
	u8 *iv;
	struct scatterlist *src;
	struct scatterlist *dst;
	struct crypto_sync_skcipher *tfm;
};
#define SYNC_SKCIPHER_REQUEST_ON_STACK(name, t) \
	struct skcipher_request __##name##_desc = { .tfm = (t) }; \
	struct skcipher_request *name = &__##name##_desc
static inline void skcipher_request_set_callback(struct skcipher_request *req, u32 flags,
						 void *cb, void *data)
{
	(void)req; (void)flags; (void)cb; (void)data;
}
static inline void skcipher_request_set_crypt(struct skcipher_request *req,
					      struct scatterlist *src,
					      struct scatterlist *dst,
					      unsigned int cryptlen, void *iv)
{
	req->src = src;
	req->dst = dst;
	req->cryptlen = cryptlen;
	req->iv = iv;
}
int kshim_toy_crypt(struct skcipher_request *req, bool enc);
static inline int crypto_skcipher_encrypt(struct skcipher_request *req)
{
	return kshim_toy_crypt(req, true);
}
static inline int crypto_skcipher_decrypt(struct skcipher_request *req)
{
	return kshim_toy_crypt(req, false);
}

/* ---- VFS ---- */
struct qstr {
	u32 hash;
	u32 len;
	const unsigned char *name;
};
#define QSTR_INIT(n, l) { .len = (l), .name = (const unsigned char *)(n) }

static inline bool name_is_dot_dotdot(const void *namep, size_t len)
{
	const char *name = namep;

	return len && name[0] == '.' && (len == 1 || (len == 2 && name[1] == '.'));
}

#define S_DEAD (1 << 4)
#define S_ENCRYPTED (1 << 14)
#define S_CASEFOLD (1 << 15)
#define IS_DEADDIR(inode) ((inode)->i_flags & S_DEAD)
#define IS_ENCRYPTED(inode) ((inode)->i_flags & S_ENCRYPTED)
#define IS_CASEFOLDED(inode) ((inode)->i_flags & S_CASEFOLD)
#define ATTR_SIZE (1 << 3)
#define RENAME_EXCHANGE (1 << 1)
#define FS_CASEFOLD_FL 0x40000000
#define LOOKUP_RCU BIT(8)
#define DCACHE_OP_REVALIDATE BIT(2)
#define DCACHE_NOKEY_NAME BIT(25)
#ifndef NAME_MAX
#define NAME_MAX 255
#endif

struct inode;
struct dentry;
struct delayed_call {
	void (*fn)(void *);
	void *arg;
};
#define DEFINE_DELAYED_CALL(name) struct delayed_call name = { NULL, NULL }
static inline void set_delayed_call(struct delayed_call *c, void (*fn)(void *), void *arg)
{
	c->fn = fn;
	c->arg = arg;
}
static inline void do_delayed_call(struct delayed_call *c)
{
	if (c->fn)
		c->fn(c->arg);
}
static inline void clear_delayed_call(struct delayed_call *c) { c->fn = NULL; }

struct inode_operations {
	const char *(*get_link)(struct dentry *, struct inode *, struct delayed_call *);
};
struct fscrypt_operations;
struct super_block {
	const struct fscrypt_operations *s_cop;
	loff_t s_maxbytes;
	unsigned long s_blocksize;
	unsigned char s_blocksize_bits;
	char s_id[32];
};
struct inode {
	umode_t i_mode;
	unsigned int i_flags;
	u64 i_ino;
	u8 i_blkbits;
	loff_t i_size;
	struct super_block *i_sb;
	const struct inode_operations *i_op;
	char *i_link;
};
struct dentry_operations {
	int (*d_revalidate)(struct inode *, const struct qstr *, struct dentry *, unsigned int);
};
struct dentry {
	unsigned int d_flags;
	spinlock_t d_lock;
	const struct dentry_operations *d_op;
	struct qstr d_name;
	struct dentry *d_parent;
	struct inode *d_inode;
};
static inline struct inode *d_inode(const struct dentry *d) { return d->d_inode; }
static inline struct inode *d_inode_rcu(const struct dentry *d) { return d->d_inode; }
static inline struct dentry *dget_parent(struct dentry *d) { return d->d_parent; }
static inline void dput(struct dentry *d) { (void)d; }

struct mnt_idmap;
struct file {
	struct inode *f_inode;
	struct dentry *f_dentry;
};
static inline struct inode *file_inode(const struct file *f) { return f->f_inode; }
static inline struct dentry *file_dentry(const struct file *f) { return f->f_dentry; }
static inline struct mnt_idmap *file_mnt_idmap(const struct file *f) { (void)f; return NULL; }
static inline bool inode_owner_or_capable(struct mnt_idmap *m, const struct inode *i)
{
	(void)m; (void)i;
	return true;
}
static inline int mnt_want_write_file(struct file *f) { (void)f; return 0; }
static inline void mnt_drop_write_file(struct file *f) { (void)f; }
static inline void inode_lock(struct inode *i) { (void)i; }
static inline void inode_unlock(struct inode *i) { (void)i; }

struct iattr { unsigned int ia_valid; };
struct kstat { loff_t size; };
struct path { struct dentry *dentry; };
struct block_device;

/* fs_context */
enum fs_value_type {
	fs_value_is_undefined,
	fs_value_is_flag,
	fs_value_is_string,
	fs_value_is_blob,
	fs_value_is_filename,
	fs_value_is_file,
};
struct fs_parameter {
	const char *key;
	enum fs_value_type type;
	char *string;
};

/* seq_file: formats into a fixed buffer the tests read back */
struct seq_file {
	char buf[256];
	int len;
};
static inline void seq_printf(struct seq_file *m, const char *fmt, ...)
{
	va_list ap;
	int room = (int)sizeof(m->buf) - m->len;
	int n;

	if (room <= 0)
		return;
	va_start(ap, fmt);
	n = vsnprintf(m->buf + m->len, room, fmt, ap);
	va_end(ap);
	if (n > 0)
		m->len += n < room ? n : room - 1;
}

#endif /* KSHIM_H */
