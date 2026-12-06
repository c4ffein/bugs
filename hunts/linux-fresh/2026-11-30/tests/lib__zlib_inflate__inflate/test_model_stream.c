/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    lib/zlib_inflate/inflate.c  zlib_inflateInit2(), zlib_inflate(),
**            zlib_updatewindow(), zlib_inflateEnd(); with inftrees.c and
**            inffast.c (x86-64 variant of the match copy)
** Property:  a valid deflate stream (raw or zlib-wrapped) whose matches reach
**            at most 2^w back, inflated with windowBits >= w, yields exactly
**            the bytes it encodes and Z_STREAM_END, however the caller cuts
**            the input and the output into chunks; total_in is the stream's
**            length (bytes after it are left alone), total_out the output's,
**            strm->adler its Adler-32 (zlib streams); a call after the end
**            returns Z_STREAM_END again and touches nothing
** Contract:  include/linux/zlib.h:343-438 (inflate: "Decompress more input
**            starting at next_in ...", "Z_STREAM_END if the end of the
**            compressed data has been reached and all uncompressed output has
**            been produced", strm->adler) and :520-534 (windowBits "must be
**            greater than or equal to the windowBits value provided to
**            deflateInit2() while compressing"); callers that inflate in
**            pieces into a reused buffer: fs/btrfs/zlib.c:389,
**            fs/squashfs/zlib_wrapper.c:109, lib/decompress_inflate.c:156
**            (which also reads next_in after the end to find the trailer)
** Inputs:    1..5 blocks (stored / fixed / dynamic Huffman, drawn code
**            shapes up to 15-bit codes, run-length coded headers), literals
**            and matches with lengths 3..258 and distances up to the window,
**            up to 80 KB of output so every window size wraps; windowBits
**            8..15 or -8..-15; workspace pre-filled with a drawn byte (the
**            kernel's is vmalloc'ed, not zeroed); input chunks 1..64 bytes
**            or drawn per refill, output chunks 1..600 bytes or drawn per
**            call (0 included: crypto/deflate.c:175 calls with no space)
** Would catch: a window copy that starts at the wrong offset once the window
**            has wrapped (zlib_updatewindow / the MATCH state / the three
**            window branches of inflate_fast); the 16-bit copy loop of
**            inffast.c mishandling distance 1 or 2 or an odd length; a state
**            that loses bits when NEEDBITS runs out of input mid-field; a
**            dependence on stale workspace contents; input consumed past the
**            end of the stream
** Artifact risk: the stream comes from this test's own encoder (common.h):
**            an encoder bug would show up here as a kernel failure.  Its
**            tables are derived, its codes checked for completeness, and a
**            wrong stream is far more likely to end in Z_DATA_ERROR on the
**            first block than in a late mismatch: read the note before
**            believing a red run.  Distances never exceed the decoder's
**            window, so "invalid distance too far back" is not a legal
**            outcome here. */

#include "prop_model_stream.h"
