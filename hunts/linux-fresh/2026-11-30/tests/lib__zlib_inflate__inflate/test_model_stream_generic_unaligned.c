/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    lib/zlib_inflate/inffast.c  inflate_fast() as built WITHOUT
**            CONFIG_HAVE_EFFICIENT_UNALIGNED_ACCESS (get_unaligned16() in the
**            match copy, inffast.c:257-260), under lib/zlib_inflate/inflate.c
** Property:  the same as test_model_stream.c: a valid stream decodes to the
**            bytes it encodes, with Z_STREAM_END and exact byte counts, under
**            any chunking
** Contract:  include/linux/zlib.h:343-438; inffast.c:18 ("Endian independent
**            version"): the two variants of the copy loop must agree
** Inputs:    as test_model_stream.c
** Would catch: a difference between the generic 16-bit copy and the direct
**            one (the configuration every architecture without efficient
**            unaligned access runs, which the x86-64 build of the other test
**            never executes)
** Artifact risk: as test_model_stream.c.  This is still a little-endian
**            build: the big-endian byte order of the `union uu` pattern for
**            distance 1 is not exercised. */

#define ZT_GENERIC_UNALIGNED 1
#include "prop_model_stream.h"
