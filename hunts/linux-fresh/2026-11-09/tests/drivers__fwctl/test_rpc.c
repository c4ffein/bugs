/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* FWCTL_RPC (drivers/fwctl/main.c fwctl_cmd_rpc), 1-3 calls per case on one
** open file, against a model of the documented behaviour:
**  - in_len or out_len > 2 MiB -> -EMSGSIZE; unknown scope -> -EOPNOTSUPP;
**    DEBUG_WRITE_FULL without CAP_SYS_RAWIO -> -EPERM; none reach the driver;
**  - DEBUG_WRITE / DEBUG_WRITE_FULL taint the kernel exactly once;
**  - the driver sees the scope, in_len, the user's in bytes and
**    *out_len == the user's out_len;
**  - the user out buffer receives min(user out_len, driver out_len) bytes of
**    the reply and nothing beyond (exact-size malloc: ASan); the reply
**    struct's out_len is the driver's length; a driver error is returned;
**  - a faulting in or out buffer gives -EFAULT;
**  - every buffer (kernel in-copy, driver reply, in-place reply) is freed
**    exactly once on every path. */
#include "h24_fwctl.h"

#define SMALL 300

static void one_rpc (hegel_testcase *tc, struct h_env *e, int idx, int *tainted)
{
  int big = hegel_draw_int (tc, 0, 9) == 0;
  u32 scope = (u32) (hegel_draw_int (tc, 0, 7) == 0 ? hegel_draw_int (tc, 4, 1 << 20)
                                                    : hegel_draw_int (tc, 0, 3));
  u32 in_len = (u32) (big && hegel_draw_bool (tc) ? hegel_draw_u64 (tc, SZ_2M + 1ull, UINT32_MAX)
                                                  : (u64) hegel_draw_int (tc, 0, SMALL));
  u32 out_len = (u32) (big && hegel_draw_bool (tc) ? hegel_draw_u64 (tc, SZ_2M + 1ull, UINT32_MAX)
                                                   : (u64) hegel_draw_int (tc, 0, SMALL));
  int cap = hegel_draw_bool (tc);
  int fault = hegel_draw_int (tc, 0, 5); /* 1: in faults, 2: out faults, else none */
  unsigned char *in = NULL, *out = NULL;
  struct fwctl_rpc *rpc = malloc (sizeof *rpc);
  int calls_before = cfg.rpc_calls;
  long r, exp;
  int reaches_driver;
  size_t drv_len = 0, n_copy = 0;
  char note[200];

  cfg.rpc_mode = hegel_draw_int (tc, 0, 2);
  cfg.rpc_out_len = (size_t) hegel_draw_int (tc, 0, SMALL + 50);
  cfg.rpc_seed = (unsigned) hegel_draw_int (tc, 0, 255);
  h_capable_rawio = cap;

  if (in_len <= SZ_2M) {
    in = malloc (in_len ? in_len : 1);
    for (u32 i = 0; i < in_len; i++)
      in[i] = (unsigned char) (i * 13u + 5u + (unsigned) idx);
  }
  if (out_len <= SZ_2M) {
    out = malloc (out_len ? out_len : 1);
    memset (out, 0xEE, out_len ? out_len : 1);
  }
  memset (rpc, 0, sizeof *rpc);
  rpc->size = sizeof *rpc;
  rpc->scope = scope;
  rpc->in_len = in_len;
  rpc->out_len = out_len;
  rpc->in = (u64) (uintptr_t) in;
  rpc->out = (u64) (uintptr_t) out;

  /* Model. */
  if (in_len > SZ_2M || out_len > SZ_2M)
    exp = -EMSGSIZE;
  else if (scope > FWCTL_RPC_DEBUG_WRITE_FULL)
    exp = -EOPNOTSUPP;
  else if (scope == FWCTL_RPC_DEBUG_WRITE_FULL && !cap)
    exp = -EPERM;
  else
    exp = 1; /* reaches copy-in */
  if (exp == 1 && (scope == FWCTL_RPC_DEBUG_WRITE || scope == FWCTL_RPC_DEBUG_WRITE_FULL))
    *tainted = 1;
  if (exp == 1 && fault == 1 && in_len > 0)
    exp = -EFAULT; /* copy_from_user fails before the driver */
  reaches_driver = exp == 1;
  if (reaches_driver) {
    if (cfg.rpc_mode == 2) {
      exp = -EIO;
    } else {
      drv_len = cfg.rpc_mode == 0 ? cfg.rpc_out_len
                                  : (cfg.rpc_out_len < in_len ? cfg.rpc_out_len : in_len);
      n_copy = drv_len < out_len ? drv_len : out_len;
      exp = (fault == 2 && n_copy > 0) ? -EFAULT : 0;
    }
  }

  snprintf (note, sizeof note,
            "rpc %d: scope=%u in_len=%u out_len=%u cap=%d fault=%d mode=%d drv_out=%zu", idx,
            scope, in_len, out_len, cap, fault, cfg.rpc_mode, cfg.rpc_out_len);
  hegel_note (tc, note);

  if (fault == 1 && in) { h_fault_lo = (uintptr_t) in; h_fault_hi = (uintptr_t) in + in_len; }
  if (fault == 2 && out) { h_fault_lo = (uintptr_t) out; h_fault_hi = (uintptr_t) out + out_len; }
  r = h_ioctl (e, FWCTL_RPC, rpc);
  h_fault_lo = h_fault_hi = 0;

  HEGEL_ASSERT (r == exp, "rpc %d returned %ld, model %ld", idx, r, exp);
  HEGEL_ASSERT (cfg.rpc_calls == calls_before + (reaches_driver ? 1 : 0),
                "rpc %d: driver called %d times, model %d", idx, cfg.rpc_calls - calls_before,
                reaches_driver);
  HEGEL_ASSERT (h_taints == *tainted, "rpc %d: %d taints, model %d", idx, h_taints, *tainted);
  if (reaches_driver) {
    HEGEL_ASSERT (cfg.rpc_scope == scope && cfg.rpc_in_len == in_len &&
                  cfg.rpc_out_len_in == out_len,
                  "driver saw scope %u in_len %zu out_len %zu", cfg.rpc_scope, cfg.rpc_in_len,
                  cfg.rpc_out_len_in);
    for (u32 i = 0; i < in_len && i < sizeof cfg.rpc_in; i++)
      HEGEL_ASSERT (cfg.rpc_in[i] == in[i], "driver saw in[%u] = %u, user wrote %u", i,
                    cfg.rpc_in[i], in[i]);
  }
  if (r == 0) {
    for (u32 i = 0; i < out_len; i++) {
      unsigned char want = i < n_copy ? fake_byte (cfg.rpc_seed, i) : 0xEE;
      HEGEL_ASSERT (out[i] == want, "out[%u] = 0x%02x, expected 0x%02x (copied %zu of %zu)", i,
                    out[i], want, n_copy, drv_len);
    }
    HEGEL_ASSERT (rpc->out_len == drv_len, "reply out_len %u, driver produced %zu",
                  rpc->out_len, drv_len);
  }
  HEGEL_ASSERT (h_live_allocs == 2, "rpc %d: %ld live allocations, expected 2 (device + uctx)",
                idx, h_live_allocs);
  free (in);
  free (out);
  free (rpc);
}

static void test_rpc (hegel_testcase *tc)
{
  struct h_env e;
  int n = hegel_draw_int (tc, 1, 3), i, tainted = 0;

  h_env_up (&e, &fake_ops_info);
  for (i = 0; i < n; i++)
    one_rpc (tc, &e, i, &tainted);
  h_env_down (&e);
  HEGEL_ASSERT (h_live_allocs == 0, "%ld allocations leaked", h_live_allocs);
}

int main (void)
{
  hegel_run_test_n (test_rpc, 1500);
  return 0;
}
