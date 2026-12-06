/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for arch/riscv/errata/andes/errata.c: compiles the kernel file straight from
** the checkout (#include, so its static helpers are reachable) against the stand-in
** headers in shim/, with recording stubs for the SBI call and the cache hooks.
**
** Define CONFIG_ERRATA_ANDES_CMO (to 1) before including this header to build the
** CMO-enabled variant.
**
** errata_probe_iocp keeps a function-static `done` flag that nothing can reset: the
** tests must run in fork mode (hegel_run_test_n), where every case is a fresh child of
** a runner that never called the kernel code, so every case starts with done == false. */
#ifndef ANDES_HARNESS_H
#define ANDES_HARNESS_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "hegel_c.h"
#include <asm/sbi.h>
#include <asm/cacheflush.h>

#define CBOM_SENTINEL 0xC0FFEEu

unsigned int riscv_cbom_block_size = CBOM_SENTINEL;

static int stub_ecall_calls;
static int stub_noncoherent_calls;
static long stub_ecall_ext, stub_ecall_fid;
static unsigned long stub_ecall_a[6];
static struct sbiret stub_ecall_ret;
/* riscv_cbom_block_size at the time riscv_noncoherent_supported() was called */
static unsigned int stub_cbom_at_noncoherent;

struct sbiret
sbi_ecall (int ext, int fid, unsigned long a0, unsigned long a1, unsigned long a2,
           unsigned long a3, unsigned long a4, unsigned long a5)
{
  stub_ecall_calls++;
  stub_ecall_ext = ext;
  stub_ecall_fid = fid;
  stub_ecall_a[0] = a0; stub_ecall_a[1] = a1; stub_ecall_a[2] = a2;
  stub_ecall_a[3] = a3; stub_ecall_a[4] = a4; stub_ecall_a[5] = a5;
  return stub_ecall_ret;
}

void
riscv_noncoherent_supported (void)
{
  stub_noncoherent_calls++;
  stub_cbom_at_noncoherent = riscv_cbom_block_size;
}

static void
stub_reset (long error, long value)
{
  stub_ecall_calls = 0;
  stub_noncoherent_calls = 0;
  stub_ecall_ext = stub_ecall_fid = -1;
  memset (stub_ecall_a, 0xff, sizeof stub_ecall_a);
  stub_ecall_ret.error = error;
  stub_ecall_ret.value = value;
  stub_cbom_at_noncoherent = 0;
  riscv_cbom_block_size = CBOM_SENTINEL;
}

#include "arch/riscv/errata/andes/errata.c"

/* ---- generators ---- */

/* An archid: the AX45MP one, a one-bit perturbation of it, its low 32 bits only, or
** anything. */
static unsigned long
draw_archid (hegel_testcase *tc)
{
  switch (HEGEL_DRAW_INT (0, 3)) {
  case 0:  return ANDES_AX45MP_MARCHID;
  case 1:  return ANDES_AX45MP_MARCHID ^ (1UL << HEGEL_DRAW_INT (0, 63));
  case 2:  return ANDES_AX45MP_MARCHID & 0xffffffffUL;
  default: return (unsigned long) HEGEL_DRAW_U64 ();
  }
}

static unsigned long
draw_impid (hegel_testcase *tc)
{
  switch (HEGEL_DRAW_INT (0, 2)) {
  case 0:  return ANDES_AX45MP_MIMPID;
  case 1:  return ANDES_AX45MP_MIMPID ^ (1UL << HEGEL_DRAW_INT (0, 63));
  default: return (unsigned long) HEGEL_DRAW_U64 ();
  }
}

/* A stage: one of the three defined ones, or any unsigned int. */
static unsigned int
draw_stage (hegel_testcase *tc)
{
  if (HEGEL_DRAW_INT (0, 3) < 3)
    return (unsigned int) HEGEL_DRAW_INT (0, 2);
  return (unsigned int) HEGEL_DRAW_U64 (0, UINT32_MAX);
}

/* An SBI result: success or one of the standard errors (-1..-14) or any long. */
static void
draw_sbiret (hegel_testcase *tc, long *error, long *value)
{
  switch (HEGEL_DRAW_INT (0, 2)) {
  case 0:  *error = 0; break;
  case 1:  *error = HEGEL_DRAW_INT (-14, -1); break;
  default: *error = (long) HEGEL_DRAW_I64 (); break;
  }
  switch (HEGEL_DRAW_INT (0, 2)) {
  case 0:  *value = 0; break;
  case 1:  *value = HEGEL_DRAW_INT (-2, 2); break;
  default: *value = (long) HEGEL_DRAW_I64 (); break;
  }
}

#endif /* ANDES_HARNESS_H */
