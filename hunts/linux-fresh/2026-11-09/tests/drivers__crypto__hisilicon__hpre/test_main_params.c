/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hpre's module parameters vfs_num (ops vfs_num_ops -> vfs_num_set) and uacce_mode
** (hpre_uacce_mode_ops -> uacce_mode_set -> mode_set), both static inlines of the real
** include/linux/hisi_acc_qm.h, plus pf_q_num_set's flag.
**
** Contract: a setter that returns 0 stored exactly the number it validated.  Both setters
** validate with kstrtou32(val, 10, &n) (vfs_num: n <= QM_MAX_VFS_NUM_V2 = 63; uacce_mode:
** n in {0, 1}) and then store with param_set_int, which parses with base 0 (kernel/params.c),
** so a leading zero switches the stored parse to octal.
**
** Model: a base-10 parse of the string (optional '+', digits, optional '\n').  Properties:
** (A) ret == 0  =>  stored == the base-10 value;  (B) the base-10 value is in range  =>
** ret == 0.  Expected red for vfs_num ("010" validates as 10, stores 8; "08" validates and
** then fails), green for uacce_mode (leading zeros in "00"/"01" are harmless). */
#include "main_harness.h"

/* base-10 model of kstrtou32(s, 10, &n); returns 0 and sets *n, or -1 */
static int
model_u32_dec (const char *s, u32 *n)
{
  unsigned long long acc = 0;
  int digits = 0;
  if (*s == '+')
    s++;
  for (; *s >= '0' && *s <= '9'; s++, digits++) {
    acc = acc * 10 + (unsigned long long)(*s - '0');
    if (acc > UINT32_MAX)
      return -1;
  }
  if (!digits)
    return -1;
  if (*s == '\n')
    s++;
  if (*s)
    return -1;
  *n = (u32)acc;
  return 0;
}

static void
draw_param_string (hegel_testcase *tc, char *buf, size_t cap, int maxval)
{
  if (hegel_draw_int (tc, 0, 3) == 0) {
    /* free-form: digits, sign, x, newline, space */
    hegel_draw_regex (tc, "[0-9+\\-xX \\n]{1,6}", buf, (int)cap);
  } else {
    int zeros = hegel_draw_int (tc, 0, 2);
    int plus = hegel_draw_int (tc, 0, 4) == 0;
    int nl = hegel_draw_bool (tc);
    int n = hegel_draw_int (tc, 0, maxval);
    snprintf (buf, cap, "%s%.*s%d%s", plus ? "+" : "", zeros, "00", n, nl ? "\n" : "");
  }
}

static void
test_params (hegel_testcase *tc)
{
  char buf[32], note[128];
  struct kernel_param kp;
  int which = hegel_draw_int (tc, 0, 1);    /* 0 = vfs_num, 1 = uacce_mode */
  u32 sentinel = 0xA5A5A5A5u, model = 0;
  int mret, ret, in_range;

  memset (&kp, 0, sizeof (kp));
  draw_param_string (tc, buf, sizeof (buf), which == 0 ? 80 : 3);
  mret = model_u32_dec (buf, &model);

  if (which == 0) {
    vfs_num = sentinel;
    kp.arg = &vfs_num;
    kp.ops = &vfs_num_ops;
    in_range = mret == 0 && model <= QM_MAX_VFS_NUM_V2;
  } else {
    uacce_mode = sentinel;
    kp.arg = &uacce_mode;
    kp.ops = &hpre_uacce_mode_ops;
    in_range = mret == 0 && (model == UACCE_MODE_NOUACCE || model == UACCE_MODE_SVA);
  }
  ret = kp.ops->set (buf, &kp);
  snprintf (note, sizeof (note), "%s = \"%s\": ret %d, stored %u, base-10 model %s %u",
            which == 0 ? "vfs_num" : "uacce_mode", buf, ret, *(u32 *)kp.arg,
            mret == 0 ? "ok" : "invalid", model);
  hegel_note (tc, note);

  if (ret == 0)
    HEGEL_ASSERT (mret == 0 && *(u32 *)kp.arg == model,
                  "%s accepted \"%s\" but stored %u (validated value %u)",
                  which == 0 ? "vfs_num" : "uacce_mode", buf, *(u32 *)kp.arg, model);
  else
    HEGEL_ASSERT (*(u32 *)kp.arg == sentinel, "failed set changed the parameter to %u",
                  *(u32 *)kp.arg);
  if (in_range)
    HEGEL_ASSERT (ret == 0, "%s rejected in-range \"%s\" (base-10 value %u): %d",
                  which == 0 ? "vfs_num" : "uacce_mode", buf, model, ret);
  else
    HEGEL_ASSERT (ret != 0, "%s accepted out-of-range \"%s\"",
                  which == 0 ? "vfs_num" : "uacce_mode", buf);

  /* pf_q_num_set raises pf_q_num_flag whatever the outcome (noted, not asserted). */
  pf_q_num_flag = false;
  {
    struct kernel_param kq;
    u32 q = 0;
    memset (&kq, 0, sizeof (kq));
    kq.arg = &q;
    (void)pf_q_num_set (buf, &kq);
    HEGEL_ASSERT (pf_q_num_flag, "pf_q_num_set did not record the parameter");
  }
}

int
main (void)
{
  hegel_run_test_n (test_params, 1000);
  return 0;
}
