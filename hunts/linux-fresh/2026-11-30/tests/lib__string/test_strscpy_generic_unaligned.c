/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  sized_strscpy()  [strscpy() / strscpy_pad()], with
**            CONFIG_HAVE_EFFICIENT_UNALIGNED_ACCESS and without
**            CONFIG_DCACHE_WORD_ACCESS (HUNT_CONFIG 2, e.g. loongarch): word
**            loads and stores at any alignment, with
**            include/asm-generic/word-at-a-time.h
** Property:  for a source of length len and a destination of count bytes:
**            count == 0 -> -E2BIG; len < count -> returns len and dest is the
**            string with its NUL; len >= count -> -E2BIG and dest is the first
**            count-1 characters plus a NUL.  No byte of dest outside count is
**            written (ASan, exact-size buffer), and no byte the word loads
**            read past the source's NUL is stored in dest.
** Contract:  include/linux/string.h:88 kernel-doc of strscpy; the table in
**            lib/tests/string_kunit.c:503; callers test `< 0` for truncation
**            and then use dest as a C string
** Inputs:    len 0..80 (edges around 8 and 16), count 0..len+24 (half of the
**            time len, len+1, len+2), every alignment of src and dest,
**            characters 1..255
** Would catch: an unaligned word store that runs past dest + count; a wrong
**            ALLBUTLAST_BYTE_MASK (truncated copy not terminated, or its last
**            character lost); has_zero / create_zero_mask / find_zero
**            disagreeing on where the NUL is in a word
** Artifact risk: as test_strscpy_generic_aligned.c (8 poisoned bytes after
**            the source; word loads exempt from ASan as from KASAN) */
#define HUNT_CONFIG 2
#include "common.h"
#include "prop_strscpy.h"

int main (void)
{
  hegel_run_test_n (prop_strscpy, 3000);
  return 0;
}
