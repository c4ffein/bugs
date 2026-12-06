/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  sized_strscpy()  [strscpy() / strscpy_pad()] as
**            x86-64 builds it (HUNT_CONFIG 3): CONFIG_DCACHE_WORD_ACCESS, so
**            every word comes from load_unaligned_zeropad(), with
**            arch/x86/include/asm/word-at-a-time.h (has_zero, zero_bytemask
**            and find_zero differ from the generic header's)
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
** Would catch: x86's `create_zero_mask (bits) = bits` convention used with the
**            generic meaning somewhere (wrong length returned, or bytes after
**            the NUL copied); a word store past dest + count; a truncated
**            copy left unterminated
** Artifact risk: load_unaligned_zeropad() is the kernel's own `mov`, without
**            its exception-table entry (shim/asm/word-at-a-time.h).  The
**            fixup only matters when the word crosses into an unmapped page;
**            here 8 mapped bytes follow every source, so it never would run.
**            Inline asm is not instrumented by ASan, as it is not by KASAN */
#define HUNT_CONFIG 3
#include "common.h"
#include "prop_strscpy.h"

int main (void)
{
  hegel_run_test_n (prop_strscpy, 3000);
  return 0;
}
