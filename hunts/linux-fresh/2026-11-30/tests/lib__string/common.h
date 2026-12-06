/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Shared by every test of this module: compiles lib/string.c (and lib/ctype.c,
** whose _ctype table its tolower() reads) of Linux v7.4-rc2 into the test's
** own translation unit, with the sanitizers, and gives the tests their
** generators and exact-size buffers.
**
** How the kernel file is reached
**   lib/string.c defines strlen, memcpy, ... under their libc names.  Each
**   name is #defined to k_<name> around the #include, so the kernel's
**   functions are k_strlen, k_memcpy, ..., and libc (and the ASan
**   interceptors, and libhegel_c.a) keep their own.  After the #include the
**   macros are gone: in a test, strlen() is libc's and k_strlen() the kernel's.
**
**   memcmp is the exception.  lib/string.c says `#undef memcmp` right before
**   defining it, which removes any renaming macro.  So memcmp is redeclared
**   below with an assembler name, k_memcmp: the kernel's definition gets that
**   symbol, and so does every memcmp call in this translation unit (which is
**   what lib/string.c's own strstr / strnstr / bcmp must call).  Consequences
**   for the tests: call the kernel's memcmp through hunt_kmemcmp, and never
**   use libc memcmp or HEGEL_ASSERT_BYTES_EQ as an oracle (both would be the
**   function under test); hunt_first_diff is the naive byte loop to use.
**
** Configuration (HUNT_CONFIG, set by the test before including this file)
**   1  no CONFIG_HAVE_EFFICIENT_UNALIGNED_ACCESS, no CONFIG_DCACHE_WORD_ACCESS:
**      sized_strscpy() goes word-at-a-time only when src and dest are both
**      aligned; memcmp() is the byte loop.  (mips, sparc, parisc, ...)
**   2  CONFIG_HAVE_EFFICIENT_UNALIGNED_ACCESS only, generic word-at-a-time.h:
**      sized_strscpy() reads unaligned words up to the page end; memcmp()
**      compares words.  A 64-bit little-endian architecture configured this
**      way is loongarch.  THE DEFAULT.
**   3  as 2 plus CONFIG_DCACHE_WORD_ACCESS and CONFIG_ARCH_HAS_FAST_MULTIPLIER,
**      with arch/x86's word-at-a-time.h: what x86-64 builds (without KMSAN).
**      x86-64 has no __HAVE_ARCH_ version of memcmp, strlen, strcpy, strcat
**      or strcmp, and none of the str* functions below: the generic C is live.
**   No __HAVE_ARCH_* is defined in any of them, so every generic function is
**   compiled.  CONFIG_64BIT, little-endian, CONFIG_KMSAN off.
**
** Include order matters: libc, hegel_c.h and the ASan interface first (the
** tools/include headers define macros such as noinline, _U, _L, _P, min),
** then tools/include, then the configuration, then the kernel sources.
*/
#ifndef HUNT_LIB_STRING_COMMON_H
#define HUNT_LIB_STRING_COMMON_H

/* ---- 1. libc, hegel-c ---- */

#include <string.h>

/* The kernel's memcmp becomes the symbol k_memcmp (see above).  Declared
** before anything can have called memcmp in this translation unit. */
extern int memcmp (const void *, const void *, size_t) __asm__ ("k_memcmp");

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>
#include <sanitizer/asan_interface.h>

#include "hegel_c.h"

/* ---- 2. the kernel's userspace headers (tools/include), and the shims ---- */

#include <linux/kconfig.h>
#include <linux/types.h>
#include <linux/compiler.h>
#include <linux/kernel.h>
#include <linux/bug.h>          /* shim: BUG_ON / WARN_ON_ONCE fail the case */
#include <linux/bits.h>
#include <linux/bitops.h>
#include <linux/ctype.h>
#include <linux/errno.h>
#include <linux/limits.h>
#include <linux/export.h>
#include <linux/linkage.h>
#include <linux/stddef.h>
#include <linux/string.h>
#include <linux/unaligned.h>

/* ---- 3. configuration ---- */

#ifndef HUNT_CONFIG
#define HUNT_CONFIG 2
#endif

#define CONFIG_64BIT 1
#if HUNT_CONFIG >= 2
# define CONFIG_HAVE_EFFICIENT_UNALIGNED_ACCESS 1
#endif
#if HUNT_CONFIG == 3
# define CONFIG_DCACHE_WORD_ACCESS 1
# define CONFIG_ARCH_HAS_FAST_MULTIPLIER 1
#endif

/* glibc's <endian.h> defines __BIG_ENDIAN everywhere; lib/string.c and the
** generic word-at-a-time.h test it with #ifdef.  No libc header is read
** after this line. */
#undef __BIG_ENDIAN

#ifndef __visible
#define __visible
#endif

/* ---- 4. lib/string.c, renamed ---- */

int     k_strncasecmp (const char *s1, const char *s2, size_t len);
int     k_strcasecmp (const char *s1, const char *s2);
char *  k_strcpy (char *dest, const char *src);
ssize_t k_sized_strscpy (char *dest, const char *src, size_t count);
char *  k_stpcpy (char *__restrict__ dest, const char *__restrict__ src);
char *  k_strcat (char *dest, const char *src);
char *  k_strncat (char *dest, const char *src, size_t count);
size_t  k_strlcat (char *dest, const char *src, size_t count);
int     k_strcmp (const char *cs, const char *ct);
int     k_strncmp (const char *cs, const char *ct, size_t count);
char *  k_strchr (const char *s, int c);
char *  k_strchrnul (const char *s, int c);
char *  k_strnchrnul (const char *s, size_t count, int c);
char *  k_strrchr (const char *s, int c);
char *  k_strnchr (const char *s, size_t count, int c);
size_t  k_strlen (const char *s);
size_t  k_strnlen (const char *s, size_t count);
size_t  k_strspn (const char *s, const char *accept);
size_t  k_strcspn (const char *s, const char *reject);
char *  k_strpbrk (const char *cs, const char *ct);
char *  k_strsep (char **s, const char *ct);
void *  k_memset (void *s, int c, size_t count);
void *  k_memset16 (uint16_t *s, uint16_t v, size_t count);
void *  k_memset32 (uint32_t *s, uint32_t v, size_t count);
void *  k_memset64 (uint64_t *s, uint64_t v, size_t count);
void *  k_memcpy (void *dest, const void *src, size_t count);
void *  k_memmove (void *dest, const void *src, size_t count);
int     k_bcmp (const void *a, const void *b, size_t len);
void *  k_memscan (void *addr, int c, size_t size);
char *  k_strstr (const char *s1, const char *s2);
char *  k_strnstr (const char *s1, const char *s2, size_t len);
void *  k_memchr (const void *s, int c, size_t n);
void *  k_memchr_inv (const void *start, int c, size_t bytes);

#define strncasecmp   k_strncasecmp
#define strcasecmp    k_strcasecmp
#define strcpy        k_strcpy
#define sized_strscpy k_sized_strscpy
#define stpcpy        k_stpcpy
#define strcat        k_strcat
#define strncat       k_strncat
#define strlcat       k_strlcat
#define strcmp        k_strcmp
#define strncmp       k_strncmp
#define strchr        k_strchr
#define strchrnul     k_strchrnul
#define strnchrnul    k_strnchrnul
#define strrchr       k_strrchr
#define strnchr       k_strnchr
#define strlen        k_strlen
#define strnlen       k_strnlen
#define strspn        k_strspn
#define strcspn       k_strcspn
#define strpbrk       k_strpbrk
#define strsep        k_strsep
#define memset        k_memset
#define memset16      k_memset16
#define memset32      k_memset32
#define memset64      k_memset64
#define memcpy        k_memcpy
#define memmove       k_memmove
#define bcmp          k_bcmp
#define memscan       k_memscan
#define strstr        k_strstr
#define strnstr       k_strnstr
#define memchr        k_memchr
#define memchr_inv    k_memchr_inv

#include KSRC_CTYPE_C
#include KSRC_STRING_C

#undef strncasecmp
#undef strcasecmp
#undef strcpy
#undef sized_strscpy
#undef stpcpy
#undef strcat
#undef strncat
#undef strlcat
#undef strcmp
#undef strncmp
#undef strchr
#undef strchrnul
#undef strnchrnul
#undef strrchr
#undef strnchr
#undef strlen
#undef strnlen
#undef strspn
#undef strcspn
#undef strpbrk
#undef strsep
#undef memset
#undef memset16
#undef memset32
#undef memset64
#undef memcpy
#undef memmove
#undef bcmp
#undef memscan
#undef strstr
#undef strnstr
#undef memchr
#undef memchr_inv

/* The kernel's memcmp, called through a pointer the compiler cannot see
** through: no builtin folding, no inlining, whatever its symbol is. */
static int (*volatile hunt_kmemcmp) (const void *, const void *, size_t) = memcmp;

/* ---- 5. helpers for the tests (libc names are libc's again from here) ---- */

#define HUNT_NELEM(a) ((int) (sizeof (a) / sizeof ((a)[0])))

static int hunt_sign (long v)
{
  return (v > 0) - (v < 0);
}

/* Index of the first byte where a and b differ in their first n bytes, or -1.
** The naive loop: the oracle for every "these bytes are equal" check. */
static long hunt_first_diff (const void *a, const void *b, size_t n)
{
  const unsigned char *x = a, *y = b;

  for (size_t i = 0; i < n; i++)
    if (x[i] != y[i])
      return (long) i;
  return -1;
}

/* Offset of the first occurrence of needle[0..nl) in hay[0..hl), or -1; 0
** for the empty needle.  Every position tried, one character at a time. */
static long hunt_find (const char *hay, size_t hl, const char *needle, size_t nl)
{
  if (nl == 0)
    return 0;
  for (size_t i = 0; i + nl <= hl; i++) {
    size_t j = 0;
    while (j < nl && hay[i + j] == needle[j])
      j++;
    if (j == nl)
      return (long) i;
  }
  return -1;
}

/* A length in 0..cap, half of the time one around the word sizes the
** word-at-a-time paths switch on (8, 16) and their neighbours.  (Not named
** `max`: tools/include/linux/kernel.h has a macro of that name.) */
static size_t hunt_draw_len (hegel_testcase *tc, size_t cap)
{
  static const int edges[] = { 0, 1, 2, 7, 8, 9, 15, 16, 17, 23, 24, 25, 31, 32, 33 };

  if (hegel_draw_bool (tc)) {
    size_t n = (size_t) edges[hegel_draw_int (tc, 0, HUNT_NELEM (edges) - 1)];
    return n <= cap ? n : cap;
  }
  return hegel_draw_usize (tc, 0, cap);
}

/* Where a buffer starts inside its allocation: 1..16.  malloc returns
** 16-aligned memory, so this draws every alignment of the pointer handed to
** the kernel (16 = aligned, 8 = word-aligned, the rest unaligned). */
static size_t hunt_draw_off (hegel_testcase *tc)
{
  return (size_t) hegel_draw_int (tc, 1, 16);
}

/* The same, but word-aligned (8 or 16) half of the time: for sized_strscpy,
** whose word path needs src and dest aligned in one configuration. */
static size_t hunt_draw_off_aligned (hegel_testcase *tc)
{
  if (hegel_draw_bool (tc))
    return hegel_draw_bool (tc) ? 8 : 16;
  return hunt_draw_off (tc);
}

/* One non-NUL character.  The small alphabet makes matches likely (search
** functions) and holds what the comparison functions can get wrong: both
** cases of ASCII letters, the characters next to the letter ranges, and
** bytes >= 0x80 (negative as a plain char on x86), among them Latin-1
** letter pairs the kernel's tolower() folds (0xc0/0xe0, 0xc9/0xe9). */
static const unsigned char hunt_small_alphabet[] = {
  'a', 'b', 'A', 'B', 'z', 'Z', '@', '[', '`', '{', '/', ' ',
  0x7f, 0x80, 0xc0, 0xe0, 0xc9, 0xe9, 0xd7, 0xdf, 0xf7, 0xff
};

static unsigned char hunt_draw_char (hegel_testcase *tc, bool small_alphabet)
{
  if (small_alphabet)
    return hunt_small_alphabet[hegel_draw_int (tc, 0, HUNT_NELEM (hunt_small_alphabet) - 1)];
  return (unsigned char) hegel_draw_int (tc, 1, 255);
}

static void hunt_draw_chars (hegel_testcase *tc, char *s, size_t len, bool small_alphabet)
{
  for (size_t i = 0; i < len; i++)
    s[i] = (char) hunt_draw_char (tc, small_alphabet);
}

/* Two-letter strings: for substring searches, where matches and near
** matches must be common. */
static void hunt_draw_ab (hegel_testcase *tc, char *s, size_t len)
{
  for (size_t i = 0; i < len; i++)
    s[i] = hegel_draw_bool (tc) ? 'b' : 'a';
}

/* n arbitrary bytes into p (nothing drawn when n is 0). */
static void hunt_draw_raw (hegel_testcase *tc, void *p, size_t n)
{
  if (n == 0)
    return;
  memset (p, 0, n);
  hegel_draw_bytes (tc, (int) n, (int) n, (uint8_t *) p, (int) n);
}

/* An exact-size buffer: p points at n usable bytes that END where the
** allocation ends, so ASan reports the first byte read or written past them,
** also when n is 0.  off >= 1 bytes precede p inside the allocation; they
** hold HUNT_CANARY, and hunt_buf_free checks that none was overwritten. */
#define HUNT_CANARY 0xc3

typedef struct {
  unsigned char *base;
  char *         p;
  size_t         n;
  size_t         off;
} hunt_buf;

static hunt_buf hunt_buf_new (size_t n, size_t off)
{
  hunt_buf b;

  b.base = malloc (n + off);
  if (b.base == NULL)
    hegel_health_fail ("malloc failed");
  memset (b.base, HUNT_CANARY, off);
  b.p = (char *) b.base + off;
  b.n = n;
  b.off = off;
  return b;
}

static void hunt_buf_free (hunt_buf *b)
{
  for (size_t i = 0; i < b->off; i++)
    HEGEL_ASSERT (b->base[i] == HUNT_CANARY,
                  "byte %zu before the buffer was overwritten (buffer of %zu bytes at +%zu)",
                  b->off - i, b->n, b->off);
  free (b->base);
  b->base = NULL;
  b->p = NULL;
}

/* An exact-size NUL-terminated string of length len, characters drawn. */
static hunt_buf hunt_cstr_new (hegel_testcase *tc, size_t len, bool small_alphabet)
{
  hunt_buf b = hunt_buf_new (len + 1, hunt_draw_off (tc));

  hunt_draw_chars (tc, b.p, len, small_alphabet);
  b.p[len] = '\0';
  return b;
}

/* An exact-size copy of the C string s of length len. */
static hunt_buf hunt_cstr_copy (hegel_testcase *tc, const char *s, size_t len)
{
  hunt_buf b = hunt_buf_new (len + 1, hunt_draw_off (tc));

  for (size_t i = 0; i < len; i++)
    b.p[i] = s[i];
  b.p[len] = '\0';
  return b;
}

/* ---- sized_strscpy: its source buffer and its documented outcome ---- */

#define HUNT_DEST_FILL 0x5a     /* what dest holds before the call */
#define HUNT_SRC_TAIL  0xa5     /* what follows the source's terminator */

/* A source string for sized_strscpy.  The word-at-a-time paths read whole
** words and so up to 7 bytes past the terminator, by design (the kernel's
** read_word_at_a_time is exempt from KASAN, load_unaligned_zeropad is asm).
** So the string is followed by at least 8 bytes that are mapped, hold
** HUNT_SRC_TAIL, and are poisoned for ASan: the exempt word loads may read
** them, any instrumented access (the byte loop) is reported. */
typedef struct {
  unsigned char *base;
  char *         s;
  size_t         total;
  size_t         tail_off;
} hunt_src;

static hunt_src hunt_src_new (size_t len, size_t off)
{
  hunt_src r;

  r.total = (off + len + 1 + 8 + 7) & ~(size_t) 7;
  r.base = malloc (r.total);
  if (r.base == NULL)
    hegel_health_fail ("malloc failed");
  memset (r.base, HUNT_SRC_TAIL, r.total);
  r.s = (char *) r.base + off;
  r.s[len] = '\0';
  r.tail_off = off + len + 1;
  return r;
}

/* Call once the len characters are written. */
static void hunt_src_seal (hunt_src *r)
{
  ASAN_POISON_MEMORY_REGION (r->base + r->tail_off, r->total - r->tail_off);
}

static void hunt_src_free (hunt_src *r)
{
  ASAN_UNPOISON_MEMORY_REGION (r->base, r->total);
  free (r->base);
  r->base = NULL;
  r->s = NULL;
}

/* What include/linux/string.h:88 promises for sized_strscpy (dest, src,
** count) == ret, src of length len, dest holding HUNT_DEST_FILL before:
**   count == 0     -E2BIG (nothing can be written: dest has no bytes)
**   len < count    ret == len, dest is src including its terminator
**   len >= count   -E2BIG, dest is the first count-1 characters and a NUL
** and, from lib/string.c:139-143 (the word store is masked with
** zero_bytemask): what the word loads read past src's terminator is never
** stored, so a dest byte after the terminator is untouched or NUL. */
static void hunt_strscpy_verify (const char *dest, const char *src, size_t len,
                                 size_t count, ssize_t ret)
{
  long d;

  if (count == 0) {
    HEGEL_ASSERT_EQ (ret, -E2BIG, "count=0 len=%zu", len);
    return;
  }
  if (len < count) {
    HEGEL_ASSERT_EQ (ret, (ssize_t) len, "len=%zu count=%zu", len, count);
    d = hunt_first_diff (dest, src, len + 1);
    HEGEL_ASSERT (d < 0, "dest differs from src at byte %ld (len=%zu count=%zu)",
                  d, len, count);
    for (size_t i = len + 1; i < count; i++) {
      unsigned char t = (unsigned char) dest[i];
      HEGEL_ASSERT (t == HUNT_DEST_FILL || t == 0,
                    "dest[%zu] = 0x%02x after the terminator: neither untouched nor NUL "
                    "(len=%zu count=%zu)", i, t, len, count);
    }
  } else {
    HEGEL_ASSERT_EQ (ret, -E2BIG, "len=%zu count=%zu", len, count);
    d = hunt_first_diff (dest, src, count - 1);
    HEGEL_ASSERT (d < 0, "truncated dest differs from src at byte %ld (len=%zu count=%zu)",
                  d, len, count);
    HEGEL_ASSERT (dest[count - 1] == '\0',
                  "truncated dest is not NUL-terminated: dest[%zu] = 0x%02x (len=%zu)",
                  count - 1, (unsigned char) dest[count - 1], len);
  }
}

#endif /* HUNT_LIB_STRING_COMMON_H */
