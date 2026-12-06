/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* test_bitrate_lowclk.c with the Kconfig target at 8000: here the divider
** can also reach 0 through the "ssc_div -= 2" step (ssc_div == 2 and the
** rate still below BITRATE_MIN, ssc rate in [256 kHz, 512 kHz)). */
#define CONFIG_SND_AT73C213_TARGET_BITRATE 8000
#define AT73_SSC_MIN 0UL
#define AT73_SSC_MAX 4000000UL
#include "test_bitrate.c"
