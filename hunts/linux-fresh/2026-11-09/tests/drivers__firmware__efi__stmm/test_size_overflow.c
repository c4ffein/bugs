/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Size arithmetic of tee_set_variable / tee_get_variable (tee_stmm_efi.c)
** for data sizes near ULONG_MAX.  Boundary test of the functions' own
** checks, not of a reachable path: kernel callers pass sizes of real
** buffers (efivarfs caps writes far below), so this documents missing
** overflow checks (hardening).
**
**  SET: payload_size = MM_VARIABLE_ACCESS_HEADER_SIZE + name_size +
**       data_size is computed in size_t and compared with
**       max_payload_size.  For data_size >= 2^64 - (40 + name_size) the
**       sum wraps to a small value, the check passes, a small buffer is
**       allocated and memcpy(..., data, data_size) runs with the huge
**       size.  Property: such a request is rejected (INVALID_PARAMETER)
**       before any copy.
**  GET: name_size + *data_size wraps the same way for
**       *data_size >= 2^64 - name_size, so the output size is not trimmed
**       and the message declares a data_size far larger than its buffer.
**       Property: the message sent is self-consistent (checked by the fake
**       StandaloneMM) and the call returns SUCCESS for an existing small
**       variable, as it does for any *data_size >= the variable size.
** Two runs; each expected red. */
#include "stmm_harness.h"

static u16 name[64];

static void test_set_wrap (hegel_testcase *tc)
{
  h_reset ();
  HEGEL_ASSERT (h_probe ((size_t) hegel_draw_int (tc, 512, 4096)) == 0, "probe failed");
  size_t units = h_draw_name (tc, name, 32);
  size_t ns = (units + 1) * 2;
  unsigned long k = (unsigned long) hegel_draw_int (tc, 1, (int) (MM_VARIABLE_ACCESS_HEADER_SIZE + ns));
  unsigned long d = 0UL - k;
  u8 data[64] = { 1 };
  char note[96];
  snprintf (note, sizeof note, "SET name_size=%zu data_size=ULONG_MAX-%lu", ns, k - 1);
  hegel_note (tc, note);
  efi_status_t got;
  HEGEL_ISOLATED (tc) {
    got = tee_efivar_ops.set_variable (name, (efi_guid_t *) &h_guids[0], 7, d, data);
    HEGEL_ASSERT (got == EFI_INVALID_PARAMETER, "SET with data_size 2^64-%lu: %s", k,
                  h_status (got));
  }
}

static void test_get_wrap (hegel_testcase *tc)
{
  h_reset ();
  HEGEL_ASSERT (h_probe ((size_t) hegel_draw_int (tc, 512, 4096)) == 0, "probe failed");
  size_t units = h_draw_name (tc, name, 32);
  size_t ns = (units + 1) * 2;
  u8 val[16] = { 9, 8, 7 };
  efi_guid_t g = h_guids[1];
  h_store_put (&g, name, 7, val, sizeof val, false);
  unsigned long k = (unsigned long) hegel_draw_int (tc, 1, (int) ns);
  unsigned long dsz = 0UL - k;
  u8 *buf = calloc (1, 4096);   /* far more than the variable needs */
  char note[96];
  snprintf (note, sizeof note, "GET name_size=%zu *data_size=ULONG_MAX-%lu", ns, k - 1);
  hegel_note (tc, note);
  efi_status_t got = tee_efivar_ops.get_variable (name, &g, NULL, &dsz, buf);
  HEGEL_ASSERT (got == EFI_SUCCESS && dsz == sizeof val && !memcmp (buf, val, sizeof val),
                "GET with *data_size 2^64-%lu: %s size %lu", k, h_status (got), dsz);
  free (buf);
}

int main (void)
{
  int fail = 0;
  fail |= hegel_run_test_result_n (test_set_wrap, 200);
  fail |= hegel_run_test_result_n (test_get_wrap, 200);
  return fail;
}
