/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for <asm/byteorder.h>, for fs/nls/nls_base.c built in userspace:
** the four 16-bit conversions put_utf16() / get_utf16() use, for a
** little-endian host (the only configuration this module is built for).
*/
#ifndef HUNT_SHIM_ASM_BYTEORDER_H
#define HUNT_SHIM_ASM_BYTEORDER_H

#include <linux/types.h>

#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "fs__ntfs__unistr: this shim is written for a little-endian host"
#endif

#ifndef __cpu_to_le16
#define __cpu_to_le16(x) ((__le16) (__u16) (x))
#endif
#ifndef __le16_to_cpu
#define __le16_to_cpu(x) ((__u16) (__le16) (x))
#endif
#ifndef __cpu_to_be16
#define __cpu_to_be16(x) ((__be16) __builtin_bswap16 ((__u16) (x)))
#endif
#ifndef __be16_to_cpu
#define __be16_to_cpu(x) __builtin_bswap16 ((__u16) (__be16) (x))
#endif

#endif /* HUNT_SHIM_ASM_BYTEORDER_H */
