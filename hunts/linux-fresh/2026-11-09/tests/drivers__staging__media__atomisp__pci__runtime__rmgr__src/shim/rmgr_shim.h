/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Minimal userspace stand-ins for the atomisp/kernel headers that
** drivers/staging/media/atomisp/pci/runtime/rmgr/src/{rmgr,rmgr_vbuf}.c use.
** Every named header in this directory includes only this file. */
#ifndef RMGR_SHIM_H
#define RMGR_SHIM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;

/* pci/ia_css_types.h */
typedef u32 ia_css_ptr;

/* include/hmm/hmm.h */
#define mmgr_NULL      ((ia_css_ptr)0)
#define mmgr_EXCEPTION ((ia_css_ptr) - 1)
ia_css_ptr hmm_alloc (size_t bytes);
void hmm_free (ia_css_ptr ptr);

/* kvmalloc / kvfree: counted, with failure injection (see rmgr_harness.h) */
#define GFP_KERNEL 0
void *shim_kvmalloc (size_t n, int flags);
void shim_kvfree (void *p);
#define kvmalloc(n, f) shim_kvmalloc ((n), (f))
#define kvfree(p) shim_kvfree (p)

/* assert_support.h: assert(cnd) is BUG() when cnd is false.  A BUG reached
** by valid use of the API is a finding, so it fails the test case with an
** origin naming the kernel file and line. */
void shim_bug (const char *file, int line, const char *what) __attribute__ ((noreturn));
#define BUG() shim_bug (__FILE__, __LINE__, "BUG()")
#define assert(cnd) \
  do { \
    if (!(cnd)) \
      shim_bug (__FILE__, __LINE__, "assert(" #cnd ")"); \
  } while (0)

/* ia_css_debug.h */
#define IA_CSS_DEBUG_ERROR   1
#define IA_CSS_DEBUG_WARNING 3
#define IA_CSS_DEBUG_TRACE   6
#define ia_css_debug_dtrace(level, ...) do { (void)(level); } while (0)
#define IA_CSS_LOG(...) do { } while (0)

#endif /* RMGR_SHIM_H */
