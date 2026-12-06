/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  sized_strscpy(), HUNT_CONFIG 2
**            (CONFIG_HAVE_EFFICIENT_UNALIGNED_ACCESS without
**            CONFIG_DCACHE_WORD_ACCESS): unaligned word loads, limited to the
**            source's page by `max = min (PAGE_SIZE - (src & (PAGE_SIZE - 1)),
**            max)`
** Property:  sized_strscpy never touches the page after the one that holds
**            the source's terminator: with the source placed so that its NUL
**            is 0..9 bytes before an inaccessible page, the call does not
**            fault, whatever count is, and returns what the kernel-doc says
** Contract:  lib/string.c:109-114 ("If src is unaligned, don't cross a page
**            boundary, since we don't know if the next page is mapped");
**            include/linux/string.h:88 for the result
** Inputs:    len 0..48 or PAGE_SIZE-24..PAGE_SIZE+24 (the string then starts
**            in the previous page, so the clamp is computed for one page and
**            the terminator is in the next), 0..9 readable bytes after the
**            NUL, count 0..len+64 (half of the time len, len+1, len+2), dest
**            at every alignment in an exact-size heap buffer
** Would catch: the clamp computed from dest instead of src, or off by one
**            word; an unaligned word load in the last 7 bytes of a page; the
**            clamp applied to the first page only while word loads resume in
**            the second
** Artifact risk: the guard page is real (mprotect PROT_NONE).  The kernel
**            code is compiled for 4 KiB pages (shim/asm/page.h); on a host
**            with larger pages the test is weaker (the clamp fires at 4 KiB
**            boundaries that are not page ends) but cannot fail spuriously */
#define HUNT_CONFIG 2
#include "common.h"
#include "prop_strscpy.h"

int main (void)
{
  hegel_run_test_n (prop_strscpy_guard, 2000);
  return 0;
}
