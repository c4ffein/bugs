/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for <asm/byteorder.h>, which include/asm-generic/word-at-a-time.h
** includes only to learn the byte order.  Little-endian, checked against the
** compiler; __BIG_ENDIAN stays undefined (see shim/asm/word-at-a-time.h).
*/
#ifndef HUNT_SHIM_ASM_BYTEORDER_H
#define HUNT_SHIM_ASM_BYTEORDER_H

#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "this module is written for a little-endian build"
#endif
#ifndef __LITTLE_ENDIAN
#define __LITTLE_ENDIAN 1234
#endif

#endif /* HUNT_SHIM_ASM_BYTEORDER_H */
