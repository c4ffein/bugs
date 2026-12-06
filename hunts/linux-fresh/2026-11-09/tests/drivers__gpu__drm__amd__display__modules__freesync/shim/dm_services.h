/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for amd/display/dc/dm_services.h, with only what
** modules/freesync/freesync.c uses: kernel integer helpers with their
** documented semantics (div_u64's divisor is a u32), allocation, ASSERT
** (counted, so a test can fail on it), and a mock DM clock. */
#ifndef FS_SHIM_DM_SERVICES_H
#define FS_SHIM_DM_SERVICES_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

typedef uint64_t u64;
typedef uint32_t u32;

#ifndef container_of
#define container_of(ptr, type, member) ((type *)((char *)(ptr) - offsetof(type, member)))
#endif

static inline u64 div64_u64 (u64 dividend, u64 divisor) { return dividend / divisor; }
static inline u64 div_u64 (u64 dividend, u32 divisor) { return dividend / divisor; }

#define kzalloc_obj(T, ...) ((__typeof__ (T) *) calloc (1, sizeof (T)))
#define kfree(p) free (p)

/* ASSERT in DC prints a warning and goes on: count them. */
static int fs_assert_count;
static const char *fs_assert_last;
#define FS_STR2(x) #x
#define FS_STR(x) FS_STR2 (x)
#define ASSERT(expr) do { if (!(expr)) { fs_assert_count++;                 \
      fs_assert_last = "ASSERT(" #expr ") at line " FS_STR (__LINE__); } } while (0)

struct dc_context;
static unsigned long long fs_clock_ns;    /* the mock DM clock */
static inline unsigned long long dm_get_timestamp (struct dc_context *ctx)
{
  (void) ctx;
  return fs_clock_ns;
}
static inline unsigned long long dm_get_elapse_time_in_ns (struct dc_context *ctx,
                                                           unsigned long long current_time_stamp,
                                                           unsigned long long last_time_stamp)
{
  (void) ctx;
  return current_time_stamp - last_time_stamp;
}

#endif
