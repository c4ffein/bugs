/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* test_bitrate.c with CONFIG_SND_AT73C213_TARGET_BITRATE at the bottom of
** its Kconfig range (8000): same contract, different divider search
** (the "ssc_div -= 2" branch is reachable here). */
#define CONFIG_SND_AT73C213_TARGET_BITRATE 8000
#include "test_bitrate.c"
