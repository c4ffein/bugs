/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The spear1340 clock tree: spear1340_clock.c is #included from the kernel
** checkout and its init function run on zeroed memory standing in for the
** misc (and RAS) register blocks.  The properties are in soc_tree.h. */
#include "spear_fw.h"
#include "spear1340_clock.c"

#define SOC_NAME "spear1340"
static u32 misc_mem[0x10000 / 4];
static u32 ras_mem[0x10000 / 4];

static void *soc_misc_base (void) { return misc_mem; }

static void soc_init (void)
{
  (void) ras_mem;
  spear1340_clk_init (misc_mem);
}

#include "soc_tree.h"
