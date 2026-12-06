/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for arch/riscv/include/asm/sbi.h.  The kernel's sbi_ecall is a
** macro issuing an ecall instruction; here it is a plain function with the 8-argument
** form errata.c uses, defined by the test harness (andes_harness.h), which records the
** arguments and returns a drawn sbiret. */
#ifndef SHIM_ASM_SBI_H
#define SHIM_ASM_SBI_H
struct sbiret {
  long error;
  long value;
};
struct sbiret sbi_ecall (int ext, int fid, unsigned long a0, unsigned long a1,
                         unsigned long a2, unsigned long a3, unsigned long a4,
                         unsigned long a5);
#endif
