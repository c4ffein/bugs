/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/types.h> plus the few kernel-wide macros the SPEAr
** clock files use. */
#ifndef SHIM_LINUX_TYPES_H
#define SHIM_LINUX_TYPES_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

#define __iomem
#define __init

#ifndef BIT
#define BIT(n) (1UL << (n))
#endif
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#endif
#ifndef container_of
#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))
#endif

#define pr_err(fmt, ...) fprintf (stderr, fmt, ##__VA_ARGS__)
#define pr_warn(fmt, ...) fprintf (stderr, fmt, ##__VA_ARGS__)

/* WARN reached by valid input is a finding: the harness counts it. */
void shim_warn_hit (const char *file, int line);
#define WARN(cond, fmt, ...) \
  ({ int __w = !!(cond); if (__w) shim_warn_hit (__FILE__, __LINE__); __w; })
#define WARN_ON(cond) WARN (cond, "")

#endif
