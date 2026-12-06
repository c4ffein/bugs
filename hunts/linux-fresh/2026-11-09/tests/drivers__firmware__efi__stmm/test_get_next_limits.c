/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* tee_get_next_variable (tee_stmm_efi.c) with long names and buffer sizes
** around the payload limit, the caller's name buffer an exact-size heap
** block (ASan sees any write past *name_size bytes).
**
** Store: two variables A then B with drawn name lengths (up to
** EFI_VAR_NAME_LEN units).  Call GetNextVariableName(A) with a buffer of
** cap bytes holding A.  Properties (UEFI GetNextVariableName contract and
** the driver's admission rules):
**  - cap < size(A) -> INVALID_PARAMETER (the driver's rule);
**  - size(A) > max_payload - GET_NEXT header -> INVALID_PARAMETER;
**  - otherwise, if size(B) fits both cap and the payload, SUCCESS with
**    B's name and GUID and *name_size = size(B); else BUFFER_TOO_SMALL
**    with *name_size = size(B);
**  - BUFFER_TOO_SMALL reports a size larger than cap (suspect: when B fits
**    cap but not the trimmed payload, the "needed" size is <= cap and a
**    grow-and-retry caller loops; its own assert line);
**  - nothing is written past cap bytes; the buffer is untouched on error. */
#include "stmm_harness.h"

#define GN_HDR MM_VARIABLE_GET_NEXT_HEADER_SIZE

static u16 na[EFI_VAR_NAME_LEN + 1], nb_[EFI_VAR_NAME_LEN + 1];

static size_t fill (u16 *n, size_t units, u16 base)
{
  for (size_t i = 0; i < units; i++)
    n[i] = (u16) (base + i % 20);
  n[units] = 0;
  return (units + 1) * 2;
}

static void test_next (hegel_testcase *tc)
{
  h_reset ();
  size_t fw = (size_t) hegel_draw_int (tc, 74, 2200);
  HEGEL_ASSERT (h_probe (fw) == 0, "probe failed");
  size_t maxp = max_payload_size;
  size_t sa = fill (na, (size_t) hegel_draw_int (tc, 1, EFI_VAR_NAME_LEN - 1), 'a');
  size_t sb = fill (nb_, (size_t) hegel_draw_int (tc, 1, EFI_VAR_NAME_LEN - 1), 'A');
  efi_guid_t ga = h_guids[0], gb = h_guids[hegel_draw_int (tc, 0, 1)];
  u8 one = 1;
  h_store_put (&ga, na, 7, &one, 1, false);
  h_store_put (&gb, nb_, 7, &one, 1, false);
  unsigned long cap = (unsigned long) sa + (unsigned long) hegel_draw_int (tc, -4, 2200);
  cap &= ~1UL;
  if (cap < 2) cap = 2;

  char note[128];
  snprintf (note, sizeof note, "maxp=%zu size(A)=%zu size(B)=%zu cap=%lu", maxp, sa, sb, cap);
  hegel_note (tc, note);

  /* the buffer always holds A with its terminator (UEFI: VariableName is
  ** a NUL-terminated string); *name_size may claim less */
  size_t bufsz = cap > sa ? cap : sa;
  u16 *buf = malloc (bufsz);
  memset (buf, 0xee, bufsz);
  memcpy (buf, na, sa);
  unsigned long ns = cap;
  efi_guid_t g = ga;
  efi_status_t got;
  if (cap < sa) {
    got = tee_efivar_ops.get_next_variable (&ns, buf, &g);
    HEGEL_ASSERT (got == EFI_INVALID_PARAMETER, "cap < size(A): %s", h_status (got));
    free (buf);
    return;
  }
  got = tee_efivar_ops.get_next_variable (&ns, buf, &g);
  HEGEL_ASSERT (h_live_allocs () == 0, "buffer leaked");
  if (sa > maxp - GN_HDR) {
    HEGEL_ASSERT (got == EFI_INVALID_PARAMETER, "oversized current name: %s", h_status (got));
  } else if (sb <= cap && sb <= maxp - GN_HDR) {
    HEGEL_ASSERT (got == EFI_SUCCESS && ns == sb && !memcmp (buf, nb_, sb)
                    && !memcmp (&g, &gb, sizeof g),
                  "GetNext: %s ns=%lu", h_status (got), ns);
  } else {
    HEGEL_ASSERT (got == EFI_BUFFER_TOO_SMALL && ns == sb, "GetNext: %s ns=%lu, want %zu",
                  h_status (got), ns, sb);
    HEGEL_ASSERT (ns > cap, "BUFFER_TOO_SMALL with needed %lu <= supplied %lu", ns, cap);
  }
  free (buf);
}

int main (void)
{
  hegel_run_test_n (test_next, 1500);
  return 0;
}
