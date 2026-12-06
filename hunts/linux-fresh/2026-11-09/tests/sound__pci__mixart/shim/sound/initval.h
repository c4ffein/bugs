/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <sound/initval.h>: the module-parameter defaults. */
#ifndef KSHIM_SOUND_INITVAL_H
#define KSHIM_SOUND_INITVAL_H
#include <kshim.h>
#define SNDRV_DEFAULT_IDX         { [0 ... (SNDRV_CARDS - 1)] = -1 }
#define SNDRV_DEFAULT_STR         { [0 ... (SNDRV_CARDS - 1)] = NULL }
#define SNDRV_DEFAULT_ENABLE_PNP  { [0 ... (SNDRV_CARDS - 1)] = 1 }
#endif
