/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* tee_stmm_efi_probe / get_max_payload / tee_mm_communicate
** (tee_stmm_efi.c): payload negotiation and the transport's status
** mapping.
**
** Properties:
**  - probe succeeds iff the firmware's payload size is at least
**    MM_VARIABLE_ACCESS_HEADER_SIZE + 0x20; then max_payload_size is that
**    size - 2 (the documented EDK2 workaround) and max_buffer_size is the
**    MM + variable headers plus max_payload_size; otherwise -EIO and
**    the efivars ops are not registered;
**  - a firmware error status for GET_PAYLOAD_SIZE fails the probe (-EIO);
**  - for QueryVariableInfo: a TEE invoke failure (rc < 0 or arg.ret != 0)
**    is DEVICE_ERROR; SPM status SUCCESS gives the variable service's own
**    status, INVALID_PARAMS -> INVALID_PARAMETER, DENIED -> ACCESS_DENIED,
**    NO_MEMORY -> OUT_OF_RESOURCES, anything else -> ACCESS_DENIED; on any
**    failure the output values are left untouched;
**  - no communication buffer or shm outlives a call. */
#include "stmm_harness.h"

static void test_probe (hegel_testcase *tc)
{
  h_reset ();
  size_t fw = (size_t) hegel_draw_int (tc, 0, 8192);
  bool fw_err = hegel_draw_int (tc, 0, 5) == 0;
  if (fw_err)
    h_spm_ret = ARM_SVC_SPM_RET_DENIED;
  int rc = h_probe (fw);
  h_spm_ret = ARM_SVC_SPM_RET_SUCCESS;
  char note[64];
  snprintf (note, sizeof note, "firmware payload %zu%s", fw, fw_err ? " (status error)" : "");
  hegel_note (tc, note);
  HEGEL_ASSERT (h_live_allocs () == 0 && !h_shm_live, "probe leaked a buffer");
  if (fw_err) {
    HEGEL_ASSERT (rc == -EIO, "GET_PAYLOAD_SIZE failure ignored (rc %d)", rc);
    HEGEL_ASSERT (tee_efivars.ops == NULL, "ops registered after a failed probe");
    return;
  }
  if (fw < MM_VARIABLE_ACCESS_HEADER_SIZE + 0x20) {
    HEGEL_ASSERT (rc == -EIO, "payload %zu accepted (rc %d)", fw, rc);
    HEGEL_ASSERT (tee_efivars.ops == NULL, "ops registered after a failed probe");
    return;
  }
  HEGEL_ASSERT (rc == 0, "probe failed for payload %zu: %d", fw, rc);
  HEGEL_ASSERT (max_payload_size == fw - 2, "max_payload_size %zu", max_payload_size);
  HEGEL_ASSERT (max_buffer_size == MM_COMMUNICATE_HEADER_SIZE + MM_VARIABLE_COMMUNICATE_SIZE
                                     + fw - 2, "max_buffer_size %zu", max_buffer_size);
  HEGEL_ASSERT (tee_efivars.ops == &tee_efivar_ops, "ops not registered");

  /* transport status mapping */
  static const long long spm[] = { ARM_SVC_SPM_RET_SUCCESS, ARM_SVC_SPM_RET_NOT_SUPPORTED,
                                   ARM_SVC_SPM_RET_INVALID_PARAMS, ARM_SVC_SPM_RET_DENIED,
                                   ARM_SVC_SPM_RET_NO_MEMORY, -4, 1, 0x7fffffff };
  int which = hegel_draw_int (tc, 0, 2);
  efi_status_t want;
  if (which == 0) {
    h_invoke_rc = -hegel_draw_int (tc, 1, 200);
    want = EFI_DEVICE_ERROR;
  } else if (which == 1) {
    h_invoke_ret = (u32) hegel_draw_int (tc, 1, 0x7fffffff);
    want = EFI_DEVICE_ERROR;
  } else {
    h_spm_ret = spm[hegel_draw_int (tc, 0, ARRAY_SIZE (spm) - 1)];
    switch (h_spm_ret) {
    case ARM_SVC_SPM_RET_SUCCESS: want = EFI_SUCCESS; break;
    case ARM_SVC_SPM_RET_INVALID_PARAMS: want = EFI_INVALID_PARAMETER; break;
    case ARM_SVC_SPM_RET_NO_MEMORY: want = EFI_OUT_OF_RESOURCES; break;
    default: want = EFI_ACCESS_DENIED; break;
    }
  }
  h_fw_query[0] = 11; h_fw_query[1] = 22; h_fw_query[2] = 33;
  u64 a = 1, b = 2, c = 3;
  efi_status_t got = tee_efivar_ops.query_variable_info (0, &a, &b, &c);
  HEGEL_ASSERT (got == want, "status %s, expected %s (rc=%d ret=%u spm=%lld)", h_status (got),
                h_status (want), h_invoke_rc, h_invoke_ret, h_spm_ret);
  if (want == EFI_SUCCESS)
    HEGEL_ASSERT (a == 11 && b == 22 && c == 33, "values not passed through");
  else
    HEGEL_ASSERT (a == 1 && b == 2 && c == 3, "outputs written on failure");
  HEGEL_ASSERT (h_live_allocs () == 0 && !h_shm_live, "query leaked a buffer");
}

int main (void)
{
  hegel_run_test_n (test_probe, 1000);
  return 0;
}
