/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  sized_strscpy(), HUNT_CONFIG 1 (no efficient
**            unaligned access: word loads only when src and dest are aligned)
** Property:  sized_strscpy never touches the page after the one that holds
**            the source's terminator: with the source placed so that its NUL
**            is 0..9 bytes before an inaccessible page, the call does not
**            fault, whatever count is, and returns what the kernel-doc says
** Contract:  lib/string.c:109-118 ("don't cross a page boundary, since we
**            don't know if the next page is mapped"; "If src or dest is
**            unaligned, don't do word-at-a-time"): callers pass strings that
**            end anywhere in a page, with count = sizeof(dest), often far
**            more than strlen(src); include/linux/string.h:88 for the result
** Inputs:    len 0..48 or PAGE_SIZE-24..PAGE_SIZE+24 (the string then starts
**            in the previous page), 0..9 readable bytes after the NUL, count
**            0..len+64 (half of the time len, len+1, len+2), dest at every
**            alignment in an exact-size heap buffer
** Would catch: a word load issued for an unaligned source; a word loop that
**            keeps going past the word holding the NUL; count trusted as the
**            source's readable size
** Artifact risk: the guard page is real (mprotect PROT_NONE): a fault is a
**            read or write the kernel would also make.  PAGE_SIZE is not
**            used by this configuration */
#define HUNT_CONFIG 1
#include "common.h"
#include "prop_strscpy.h"

int main (void)
{
  hegel_run_test_n (prop_strscpy_guard, 2000);
  return 0;
}
