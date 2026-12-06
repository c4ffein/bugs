/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* snd_at73c213_set_bitrate robustness: an SSC clock too slow for the
** target (0 .. 4 MHz; clk_get_rate() is 0 for a clock with no rate yet)
** must give -ENXIO (or a valid configuration), never a division by zero:
** the first divider is ssc_rate / (TARGET * 32), which is 0 below
** 1.536 MHz.  Same contract as test_bitrate.c otherwise; a SIGFPE is a
** crash, which hegel-c reports as a failure. */
#define AT73_SSC_MIN 0UL
#define AT73_SSC_MAX 4000000UL
#include "test_bitrate.c"
