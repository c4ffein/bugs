/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  sized_strscpy()  [strscpy() / strscpy_pad()], in the
**            configuration without CONFIG_HAVE_EFFICIENT_UNALIGNED_ACCESS and
**            without CONFIG_DCACHE_WORD_ACCESS (HUNT_CONFIG 1): words only
**            when src and dest are both aligned, bytes otherwise
** Property:  for a source of length len and a destination of count bytes:
**            count == 0 -> -E2BIG; len < count -> returns len and dest is the
**            string with its NUL; len >= count -> -E2BIG and dest is the first
**            count-1 characters plus a NUL.  No byte of dest outside count is
**            written (ASan, exact-size buffer), and no byte the word loads
**            read past the source's NUL is stored in dest.
** Contract:  include/linux/string.h:88 kernel-doc of strscpy ("always NUL
**            terminated, unless it's zero-sized"; "Returns the number of
**            characters copied ... or -E2BIG if @size is 0 or the copy from
**            @src was truncated"); lib/tests/string_kunit.c:503 checks the
**            same table for counts 0..4; callers test `< 0` for truncation
**            and then use dest as a C string
** Inputs:    len 0..80 (edges around 8 and 16), count 0..len+24 (half of the
**            time len, len+1, len+2), every alignment of src and dest,
**            characters 1..255; count <= INT_MAX as the WARN_ON_ONCE requires
** Would catch: an off-by-one at the truncation boundary; a missing NUL when
**            the word loop ends exactly at count; the wrong zero mask (dest
**            receiving bytes from beyond the source's terminator, or losing
**            the last character before it); a word store past dest + count
** Artifact risk: the source is followed by 8 mapped bytes poisoned for ASan,
**            standing in for whatever follows a string in kernel memory; the
**            word loads are exempt from ASan as they are from KASAN
**            (shim/asm/rwonce.h), so only the byte loop is checked for
**            reading past the NUL */
#define HUNT_CONFIG 1
#include "common.h"
#include "prop_strscpy.h"

int main (void)
{
  hegel_run_test_n (prop_strscpy, 3000);
  return 0;
}
