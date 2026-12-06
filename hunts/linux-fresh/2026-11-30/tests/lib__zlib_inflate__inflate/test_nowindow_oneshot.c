/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    lib/zlib_inflate/inflate.c  zlib_inflateInit2(), zlib_inflate()
**            and zlib_updatewindow() in the configuration the boot
**            decompressor runs them in: no sliding window at all
** Property:  set up as lib/decompress_inflate.c does when the output is one
**            buffer (a workspace of only sizeof (struct inflate_state)
**            bytes; after zlib_inflateInit2 (-MAX_WBITS), wsize = 0 and
**            window = NULL; one zlib_inflate (strm, 0) call with the whole
**            input and the whole output buffer):
**              - a complete valid stream gives Z_STREAM_END, the bytes it
**                encodes, and next_in just past the stream;
**              - a truncated one gives Z_OK or Z_BUF_ERROR and a prefix of
**                those bytes, never an error and never a crash;
**            and in neither case is the workspace touched past the state
**            struct (ASan: the allocation is exactly that size) or the NULL
**            window dereferenced
** Contract:  lib/decompress_inflate.c:86-87 (the workspace allocation),
**            :133-141 (the setup), :156 (the call), :171-177 (only
**            Z_STREAM_END is success) and :183 (next_in locates the gzip
**            trailer); inflate.c:324-326 ("inflate() always defers the
**            allocation of and copying into a sliding window until
**            necessary"), inflate.c:744-746 (the condition under which the
**            window is updated).  Every gzip-compressed kernel image and
**            the boot wrappers of arm, sh, mips and others go through this
** Inputs:    a generated raw stream of up to 80 KB of output, matches up to
**            32768 back (all inside the single output buffer); whole, or
**            cut at a drawn byte
** Would catch: any path that reads or writes the window although the whole
**            history is in the output buffer (a NULL dereference, or a
**            write past the short workspace); zlib_updatewindow() doing
**            more than a zero-length copy when wsize is 0; a match refused
**            as "too far back" although its source is in the same buffer
** Artifact risk: built with ZT_KERNEL_MEMCPY: on a truncated stream
**            zlib_updatewindow() calls memcpy (NULL, next_out, 0).  That is
**            harmless with the kernel's memcpy but a UBSan "null argument"
**            report with glibc's declaration, so common.h routes the kernel
**            files' memcpy through a wrapper that skips zero-length copies
**            only.  The stream's distances may exceed nothing: the window
**            is the output buffer itself. */

#define ZT_KERNEL_MEMCPY 1
#include "common.h"

static void prop_nowindow_oneshot (hegel_testcase *tc)
{
  const zt_shape sh = { .max_syms = 40, .max_rep = 150, .stored_max = 2000 };
  zt_stream    s;
  z_stream     strm, *sp = &strm;
  uint8_t     *in, *out;
  void *volatile ws_opaque;
  void        *ws;
  size_t       in_len, out_cap, produced;
  int          cut, fill, rc;
  char         note[96];

  zt_gen_stream (tc, &s, 0, hegel_draw_int (tc, 8, 15), 5, &sh, 80u * 1024u);
  cut = hegel_draw_bool (tc) ? 1 : 0;
  in_len = cut ? hegel_draw_usize (tc, 0, s.comp_len - 1) : s.comp_len;
  fill = hegel_draw_int (tc, 0, 255);
  zt_note_stream (tc, &s, -MAX_WBITS);
  snprintf (note, sizeof (note), "input: %zu of %zu bytes", in_len, s.comp_len);
  hegel_note (tc, note);

  in = zt_exact_copy (s.comp, in_len);
  out_cap = s.plain_len + 64;
  out = zt_malloc (out_cap);

  /* lib/decompress_inflate.c:86-87 and :133-141.  The pointer goes through a
  ** volatile so the compiler does not carry the allocation's size into the
  ** kernel's WS() cast to the larger struct inflate_workspace (the kernel
  ** gets this pointer from its own malloc, opaque as well). */
  ws_opaque = zt_malloc (sizeof (struct inflate_state));
  ws = ws_opaque;
  memset (ws, fill, sizeof (struct inflate_state));
  memset (sp, 0, sizeof (*sp));
  sp->workspace = ws;
  sp->next_in = in;
  sp->avail_in = in_len;
  sp->next_out = out;
  sp->avail_out = out_cap;
  rc = zlib_inflateInit2 (sp, -MAX_WBITS);
  HEGEL_ASSERT (rc == Z_OK, "zlib_inflateInit2 returned %d", rc);
  WS (sp)->inflate_state.wsize = 0;
  WS (sp)->inflate_state.window = NULL;

  rc = zlib_inflate (sp, 0);

  HEGEL_ASSERT (sp->avail_out <= out_cap, "avail_out grew to %lu", sp->avail_out);
  produced = out_cap - (size_t) sp->avail_out;
  HEGEL_ASSERT_LE (produced, s.plain_len, "bytes produced");
  HEGEL_ASSERT_BYTES_EQ (out, s.plain, produced, "decoded bytes against the generator's");
  if (!cut) {
    HEGEL_ASSERT (rc == Z_STREAM_END, "a complete stream gave %d (%s), %zu of %zu bytes out", rc,
                  sp->msg != NULL ? sp->msg : "no msg", produced, s.plain_len);
    HEGEL_ASSERT_EQ (produced, s.plain_len);
    HEGEL_ASSERT (sp->next_in == in + s.comp_len, "next_in is %td bytes into the input, not %zu",
                  sp->next_in - in, s.comp_len);
    HEGEL_ASSERT_EQ (sp->total_in, s.comp_len);
  } else {
    HEGEL_ASSERT (rc == Z_OK || rc == Z_BUF_ERROR,
                  "a stream cut at %zu of %zu bytes gave %d (%s)", in_len, s.comp_len, rc,
                  sp->msg != NULL ? sp->msg : "no msg");
    HEGEL_ASSERT_EQ (sp->avail_in, 0, "input left although the stream is not over");
  }
  rc = zlib_inflateEnd (sp);
  HEGEL_ASSERT (rc == Z_OK, "zlib_inflateEnd returned %d", rc);

  free (ws);
  free (out);
  free (in);
}

int main (void)
{
  hegel_run_test_n (prop_nowindow_oneshot, 800);
  return 0;
}
