/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Minimal userspace stand-ins for drivers/net/ethernet/qualcomm/
** qca_7k_common.c and its header: fixed-width types, little-endian
** cpu_to_le16 (x86-64 host), the Ethernet length constants (uapi values),
** and empty module macros. */
#ifndef QCA_SHIM_H
#define QCA_SHIM_H

#include <stdint.h>
#include <stddef.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t  s32;
typedef uint16_t __le16;

#define cpu_to_le16(x) ((__le16) (x))

#define ETH_ZLEN      60
#define ETH_HLEN      14
#define ETH_DATA_LEN  1500
#define VLAN_ETH_HLEN 18

#define EXPORT_SYMBOL_GPL(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_AUTHOR(x)
#define MODULE_LICENSE(x)

#endif /* QCA_SHIM_H */
