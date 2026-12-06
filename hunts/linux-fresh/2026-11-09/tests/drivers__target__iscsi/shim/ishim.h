/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-ins for what drivers/target/iscsi/iscsi_target_parameters.c
** and iscsi_target_auth.c need from the kernel: lists, allocation, string
** and number parsing with the KERNEL's semantics (simple_strtoul,
** kstrtoull/kstrtoul/kstrtol as lib/vsprintf.c and lib/kstrtox.c behave:
** no whitespace skipping, base 0 = 0x hex / leading-0 octal / decimal,
** simple_strtoull saturating at ULLONG_MAX on overflow, kstrto* accepting
** one trailing newline), hex helpers as lib/hexdump.c, and test hooks for
** randomness and the CHAP digests. */
#ifndef ISHIM_H
#define ISHIM_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <errno.h>
#include <sys/types.h>
#include <linux/types.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t  s32;
typedef int64_t  s64;
typedef unsigned int gfp_t;

#define GFP_KERNEL 0u
#define ____cacheline_aligned
#define __maybe_unused __attribute__ ((unused))
#define likely(x)   __builtin_expect (!!(x), 1)
#define unlikely(x) __builtin_expect (!!(x), 0)
#define EXPORT_SYMBOL(s)
#define EXPORT_SYMBOL_GPL(s)
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define BIT(nr) (1UL << (nr))
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define container_of(ptr, type, member) ((type *) ((char *) (ptr) - offsetof (type, member)))

#define pr_err(...)   ((void) 0)
#define pr_debug(...) ((void) 0)
#define pr_warn(...)  ((void) 0)

void ishim_warn (const char *what, const char *file, int line);
#define WARN_ON_ONCE(c) ({ int __iw = !!(c); if (__iw) ishim_warn (#c, __FILE__, __LINE__); __iw; })
#define WARN_ON(c) WARN_ON_ONCE (c)

/* ---- lists ---- */
struct list_head { struct list_head *next, *prev; };
static inline void INIT_LIST_HEAD (struct list_head *l) { l->next = l; l->prev = l; }
static inline void list_add_tail (struct list_head *n, struct list_head *h)
{
  n->prev = h->prev;
  n->next = h;
  h->prev->next = n;
  h->prev = n;
}
static inline void list_del (struct list_head *e)
{
  e->prev->next = e->next;
  e->next->prev = e->prev;
  e->next = (struct list_head *) 0x100;  /* LIST_POISON1-like */
  e->prev = (struct list_head *) 0x122;
}
static inline int list_empty (const struct list_head *h) { return h->next == h; }
#define list_entry(ptr, type, member) container_of (ptr, type, member)
#define list_for_each_entry(pos, head, member) \
  for (pos = list_entry ((head)->next, __typeof__ (*pos), member); \
       &pos->member != (head); \
       pos = list_entry (pos->member.next, __typeof__ (*pos), member))
#define list_for_each_entry_safe(pos, n, head, member) \
  for (pos = list_entry ((head)->next, __typeof__ (*pos), member), \
       n = list_entry (pos->member.next, __typeof__ (*pos), member); \
       &pos->member != (head); \
       pos = n, n = list_entry (n->member.next, __typeof__ (*n), member))

/* ---- allocation (fault injection: ishim_fail_alloc_at) ---- */
extern int ishim_alloc_count, ishim_fail_alloc_at;
static inline bool ishim_alloc_fails (void)
{
  return ishim_fail_alloc_at >= 0 && ishim_alloc_count++ == ishim_fail_alloc_at;
}
static inline void *kmalloc (size_t n, gfp_t g) { (void) g; return ishim_alloc_fails () ? NULL : malloc (n ? n : 1); }
static inline void *kzalloc (size_t n, gfp_t g) { (void) g; return ishim_alloc_fails () ? NULL : calloc (1, n ? n : 1); }
static inline void kfree (const void *p) { free ((void *) p); }
static inline void kfree_sensitive (const void *p) { free ((void *) p); }
#define kzalloc_obj(T, ...) ((T *) kzalloc (sizeof (T), GFP_KERNEL))
static inline char *kstrdup (const char *s, gfp_t g)
{
  if (!s)
    return NULL;
  size_t n = strlen (s) + 1;
  char *p = kmalloc (n, g);
  if (p)
    memcpy (p, s, n);
  return p;
}
static inline char *kmemdup_nul (const char *s, size_t len, gfp_t g)
{
  char *p = kmalloc (len + 1, g);
  if (p) {
    memcpy (p, s, len);
    p[len] = '\0';
  }
  return p;
}
static inline void __free_kfree_sensitive (void *pp) { kfree_sensitive (*(void **) pp); }
#define __free(f) __attribute__ ((cleanup (__free_##f)))

/* strscpy: copy at most size-1 chars, always NUL-terminate, -E2BIG on
** truncation (lib/string.c contract). */
static inline ssize_t strscpy (char *dst, const char *src, size_t size)
{
  if (size == 0)
    return -E2BIG;
  size_t n = strnlen (src, size);
  if (n == size) {
    memcpy (dst, src, size - 1);
    dst[size - 1] = '\0';
    return -E2BIG;
  }
  memcpy (dst, src, n + 1);
  return (ssize_t) n;
}

/* ---- integer parsing, kernel semantics ---- */
static inline int ishim_tolower (int c) { return c | 0x20; }
static inline int ishim_isdigit (int c) { return c >= '0' && c <= '9'; }
static inline int ishim_isxdigit (int c)
{
  return ishim_isdigit (c) || (ishim_tolower (c) >= 'a' && ishim_tolower (c) <= 'f');
}
static inline const char *ishim_fixup_radix (const char *s, unsigned int *base)
{
  if (*base == 0) {
    if (s[0] == '0') {
      if (ishim_tolower (s[1]) == 'x' && ishim_isxdigit (s[2]))
        *base = 16;
      else
        *base = 8;
    } else {
      *base = 10;
    }
  }
  if (*base == 16 && s[0] == '0' && ishim_tolower (s[1]) == 'x')
    s += 2;
  return s;
}
#define ISHIM_OVERFLOW (1u << 31)
static inline unsigned int ishim_parse_integer (const char *s, unsigned int base,
                                                unsigned long long *p)
{
  unsigned int rv, overflow = 0;
  unsigned long long res = 0;
  for (rv = 0; rv < INT_MAX; rv++, s++) {
    unsigned int c = (unsigned char) *s, lc = (unsigned int) ishim_tolower ((int) c), val;
    if (ishim_isdigit ((int) c))
      val = c - '0';
    else if ('a' <= lc && lc <= 'f')
      val = lc - 'a' + 10;
    else
      break;
    if (val >= base)
      break;
    if (__builtin_mul_overflow (res, base, &res) || __builtin_add_overflow (res, val, &res)) {
      res = ULLONG_MAX;
      overflow = ISHIM_OVERFLOW;
    }
  }
  *p = res;
  return rv | overflow;
}
static inline unsigned long long simple_strtoull (const char *cp, char **endp, unsigned int base)
{
  unsigned long long result = 0;
  cp = ishim_fixup_radix (cp, &base);
  unsigned int rv = ishim_parse_integer (cp, base, &result);
  cp += (rv & ~ISHIM_OVERFLOW);
  if (endp)
    *endp = (char *) cp;
  return result;
}
static inline unsigned long simple_strtoul (const char *cp, char **endp, unsigned int base)
{
  return (unsigned long) simple_strtoull (cp, endp, base);
}
static inline int ishim_kstrtoull_nosign (const char *s, unsigned int base,
                                          unsigned long long *res)
{
  unsigned long long r;
  s = ishim_fixup_radix (s, &base);
  unsigned int rv = ishim_parse_integer (s, base, &r);
  if (rv & ISHIM_OVERFLOW)
    return -ERANGE;
  if (rv == 0)
    return -EINVAL;
  s += rv;
  if (*s == '\n')
    s++;
  if (*s)
    return -EINVAL;
  *res = r;
  return 0;
}
static inline int kstrtoull (const char *s, unsigned int base, unsigned long long *res)
{
  if (s[0] == '+')
    s++;
  return ishim_kstrtoull_nosign (s, base, res);
}
static inline int kstrtoul (const char *s, unsigned int base, unsigned long *res)
{
  unsigned long long r;
  int rc = kstrtoull (s, base, &r);
  if (rc)
    return rc;
  *res = (unsigned long) r;
  return 0;
}
static inline int kstrtol (const char *s, unsigned int base, long *res)
{
  unsigned long long r;
  int rc;
  if (s[0] == '-') {
    rc = ishim_kstrtoull_nosign (s + 1, base, &r);
    if (rc)
      return rc;
    if ((long long) -r > 0)
      return -ERANGE;
    *res = (long) -r;
    return 0;
  }
  rc = kstrtoull (s, base, &r);
  if (rc)
    return rc;
  if ((long long) r < 0)
    return -ERANGE;
  *res = (long) r;
  return 0;
}

/* ---- hex (lib/hexdump.c contracts) ---- */
static inline int hex_to_bin (unsigned char ch)
{
  if (ch >= '0' && ch <= '9') return ch - '0';
  ch = (unsigned char) ishim_tolower (ch);
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  return -1;
}
static inline int hex2bin (u8 *dst, const char *src, size_t count)
{
  while (count--) {
    int hi = hex_to_bin ((unsigned char) *src++);
    if (hi < 0)
      return -EINVAL;
    int lo = hex_to_bin ((unsigned char) *src++);
    if (lo < 0)
      return -EINVAL;
    *dst++ = (u8) ((hi << 4) | lo);
  }
  return 0;
}
static inline char *bin2hex (char *dst, const void *src, size_t count)
{
  static const char hx[] = "0123456789abcdef";
  const unsigned char *s = src;
  while (count--) {
    *dst++ = hx[*s >> 4];
    *dst++ = hx[*s++ & 15];
  }
  return dst;
}

/* ---- crypto / randomness hooks (defined by the test harness) ---- */
#define MD5_DIGEST_SIZE      16
#define SHA1_DIGEST_SIZE     20
#define SHA256_DIGEST_SIZE   32
#define SHA3_256_DIGEST_SIZE 32
extern bool fips_enabled;
void md5 (const u8 *data, size_t len, u8 out[MD5_DIGEST_SIZE]);
void sha1 (const u8 *data, size_t len, u8 out[SHA1_DIGEST_SIZE]);
void sha256 (const u8 *data, size_t len, u8 out[SHA256_DIGEST_SIZE]);
void sha3_256 (const u8 *data, size_t len, u8 out[SHA3_256_DIGEST_SIZE]);
int get_random_bytes_wait (void *buf, size_t n);
static inline int crypto_memneq (const void *a, const void *b, size_t n) { return memcmp (a, b, n) != 0; }

#endif
