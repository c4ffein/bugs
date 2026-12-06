/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: CP0 Status interrupt-pending bits (Status.IM / Cause.IP, bits 8..15). */
#ifndef SHIM_ASM_MIPSREGS_H
#define SHIM_ASM_MIPSREGS_H
#define STATUSF_IP0 (1UL << 8)
#define STATUSF_IP1 (1UL << 9)
#define STATUSF_IP2 (1UL << 10)
#define STATUSF_IP3 (1UL << 11)
#define STATUSF_IP4 (1UL << 12)
#define STATUSF_IP5 (1UL << 13)
#define STATUSF_IP6 (1UL << 14)
#define STATUSF_IP7 (1UL << 15)
#endif
