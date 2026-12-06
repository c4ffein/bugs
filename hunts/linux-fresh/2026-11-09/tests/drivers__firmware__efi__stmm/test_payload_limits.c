/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* tee_set_variable / tee_get_variable (tee_stmm_efi.c) at the edge of the
** StandaloneMM payload (max_payload_size = firmware size - 2).
**
** Both functions admit a request when MM_VARIABLE_ACCESS_HEADER_SIZE (40
** bytes on 64-bit) + name_size (+ data) fits max_payload_size, then call
** get_property_int(), whose message needs
** sizeof(struct smm_variable_var_check_property) (48 bytes) + name_size.
**
** Properties (UEFI GetVariable/SetVariable contract, plus the driver's
** own admission rule):
**  - SET: a request with 40 + name_size + data_size <= max_payload is
**    carried out (SUCCESS here: the fake store has room); a larger one
**    gives INVALID_PARAMETER;
**  - GET of an existing variable with 40 + name_size <= max_payload:
**    SUCCESS with the data when it fits both the caller's buffer and the
**    payload, BUFFER_TOO_SMALL otherwise; never INVALID_PARAMETER;
**  - GET with a longer name: INVALID_PARAMETER;
**  - BUFFER_TOO_SMALL reports a needed size larger than the caller's
**    buffer (UEFI: "DataSize has been updated with the size needed").
**
** Suspects (each its own assert line): names with
** max_payload - 48 < name_size <= max_payload - 40 pass the admission
** check but make get_property_int fail with INVALID_PARAMETER (GET after
** a successful read; SET when data_size < 8); and a variable whose data
** does not fit the payload next to its name yields BUFFER_TOO_SMALL with a
** "needed" size the caller already supplied, so grow-and-retry callers
** cannot make progress. */
#include "stmm_harness.h"

#define HDR MM_VARIABLE_ACCESS_HEADER_SIZE
#define PROP_HDR sizeof (struct smm_variable_var_check_property)

static u16 name[EFI_VAR_NAME_LEN + 1];

static void test_limits (hegel_testcase *tc)
{
  h_reset ();
  size_t fw = (size_t) hegel_draw_int (tc, HDR + 0x20 + 2, 700);
  HEGEL_ASSERT (h_probe (fw) == 0, "probe failed");
  size_t maxp = max_payload_size;
  HEGEL_ASSERT (maxp == fw - 2, "max_payload_size %zu for firmware %zu", maxp, fw);

  /* name_size = 2 * (units + 1), aimed at the edge: within +-12 bytes of
  ** maxp - HDR or maxp - PROP_HDR, or anywhere */
  long target;
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0: target = (long) (maxp - HDR); break;
  case 1: target = (long) (maxp - PROP_HDR); break;
  default: target = hegel_draw_int (tc, 2, (int) maxp); break;
  }
  long ns = target + hegel_draw_int (tc, -12, 12);
  ns &= ~1L;
  if (ns < 2) ns = 2;
  if (ns > 2 * (EFI_VAR_NAME_LEN + 1)) ns = 2 * (EFI_VAR_NAME_LEN + 1);
  size_t units = (size_t) ns / 2 - 1;
  for (size_t i = 0; i < units; i++)
    name[i] = (u16) ('a' + i % 26);
  name[units] = 0;
  size_t name_size = (size_t) ns;
  efi_guid_t guid = h_guids[hegel_draw_int (tc, 0, 1)];

  bool do_set = hegel_draw_bool (tc);
  char note[128];
  if (do_set) {
    size_t d = (size_t) hegel_draw_int (tc, 1, 64);
    u8 *data = hegel_alloc (tc, d);
    snprintf (note, sizeof note, "SET maxp=%zu name_size=%zu data=%zu", maxp, name_size, d);
    hegel_note (tc, note);
    efi_status_t got = tee_efivar_ops.set_variable (name, &guid, 7, d, data);
    if (HDR + name_size + d > maxp) {
      HEGEL_ASSERT (got == EFI_INVALID_PARAMETER, "oversized SET: %s", h_status (got));
    } else if (PROP_HDR + name_size > maxp) {
      HEGEL_ASSERT (got == EFI_SUCCESS,
                    "SET of %zu+%zu bytes (fits %zu) failed in the property lookup: %s",
                    name_size, d, maxp, h_status (got));
    } else {
      HEGEL_ASSERT (got == EFI_SUCCESS, "SET: %s", h_status (got));
    }
    HEGEL_ASSERT (h_live_allocs () == 0, "buffer leaked");
    return;
  }

  size_t vsize = (size_t) hegel_draw_int (tc, 1, 700);
  u8 *vdata = hegel_alloc (tc, vsize);
  for (size_t i = 0; i < vsize; i++)
    vdata[i] = (u8) i;
  h_store_put (&guid, name, 7, vdata, vsize, false);
  unsigned long bsz = (unsigned long) hegel_draw_int (tc, 0, 800);
  u8 *buf = malloc (bsz ? bsz : 1);
  unsigned long dsz = bsz;
  snprintf (note, sizeof note, "GET maxp=%zu name_size=%zu var=%zu buf=%lu", maxp, name_size,
            vsize, bsz);
  hegel_note (tc, note);
  efi_status_t got = tee_efivar_ops.get_variable (name, &guid, NULL, &dsz, buf);
  HEGEL_ASSERT (h_live_allocs () == 0, "buffer leaked");

  if (HDR + name_size > maxp) {
    HEGEL_ASSERT (got == EFI_INVALID_PARAMETER, "GET with oversized name: %s", h_status (got));
  } else if (vsize <= bsz && vsize <= maxp - HDR - name_size) {
    if (PROP_HDR + name_size > maxp)
      HEGEL_ASSERT (got == EFI_SUCCESS,
                    "GET of a %zu-byte name (fits %zu) failed in the property lookup: %s",
                    name_size, maxp, h_status (got));
    HEGEL_ASSERT (got == EFI_SUCCESS && dsz == vsize && !memcmp (buf, vdata, vsize),
                  "GET: %s size %lu", h_status (got), dsz);
  } else {
    HEGEL_ASSERT (got == EFI_BUFFER_TOO_SMALL, "GET of %zu into %lu: %s", vsize, bsz,
                  h_status (got));
    HEGEL_ASSERT (dsz > bsz, "BUFFER_TOO_SMALL with needed size %lu <= supplied %lu", dsz,
                  bsz);
  }
  free (buf);
}

int main (void)
{
  hegel_run_test_n (test_limits, 2000);
  return 0;
}
