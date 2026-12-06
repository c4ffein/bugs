/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rust/helpers/err.c (ERR_PTR / IS_ERR / PTR_ERR, include/linux/err.h) and
** rust/helpers/build_bug.c (errname, lib/errname.c with
** CONFIG_SYMBOLIC_ERRNAME, what %pe prints):
**   - every errno -MAX_ERRNO..-1 round-trips through ERR_PTR / PTR_ERR and
**     is IS_ERR; 0 is NULL; nothing outside that window is IS_ERR, real
**     pointers included; IS_ERR_OR_NULL / PTR_ERR_OR_ZERO agree;
**   - errname on any int, INT_MIN included, never reads out of its tables
**     (ASan) and returns NULL or "E..." / "-E..."; errname(-e) is "-" +
**     errname(e);
**   - every errno glibc names (1..133 here) has a kernel name, and it is
**     glibc's name up to the well-known aliases. */
#define CONFIG_SYMBOLIC_ERRNAME 1
#include "hegel_c.h"
#include "include/linux/errno.h"     /* the kernel-internal 512+ codes */

#define __rust_helper
#include "rust/helpers/err.c"
#include "rust/helpers/build_bug.c"
#include "lib/errname.c"

extern const char * strerrorname_np (int errnum);   /* glibc >= 2.32 */

static void
test_err_ptr (hegel_testcase * tc)
{
  int kind = hegel_draw_int (tc, 0, 3);
  long e;
  switch (kind) {
  case 0: e = -(long) hegel_draw_int (tc, 1, MAX_ERRNO); break;          /* an errno */
  case 1: e = -(long) MAX_ERRNO - 1 - hegel_draw_i64 (tc, 0, 1000); break; /* just below */
  case 2: e = (long) hegel_draw_i64 (tc, INT64_MIN, INT64_MAX); break;
  default: e = hegel_draw_bool (tc) ? (long) (intptr_t) &kind
                                    : (long) (intptr_t) hegel_alloc (tc, 16); break;
  }
  void * p = rust_helper_ERR_PTR (e);
  bool want = e >= -MAX_ERRNO && e <= -1;
  HEGEL_ASSERT (rust_helper_PTR_ERR (p) == e, "PTR_ERR(ERR_PTR(%ld)) = %ld", e,
                rust_helper_PTR_ERR (p));
  HEGEL_ASSERT (rust_helper_IS_ERR (p) == want, "IS_ERR(ERR_PTR(%ld)) = %d", e,
                rust_helper_IS_ERR (p));
  HEGEL_ASSERT (IS_ERR_OR_NULL (p) == (want || e == 0), "IS_ERR_OR_NULL(%ld) wrong", e);
  HEGEL_ASSERT (PTR_ERR_OR_ZERO (p) == (want ? (int) e : 0), "PTR_ERR_OR_ZERO(%ld) = %d", e,
                PTR_ERR_OR_ZERO (p));
  HEGEL_ASSERT (ERR_CAST (p) == p, "ERR_CAST changed the pointer");
}

static void
test_errname_any (hegel_testcase * tc)
{
  int e;
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0: e = hegel_draw_int (tc, -700, 700); break;
  case 1: e = hegel_draw_bool (tc) ? INT_MIN + hegel_draw_int (tc, 0, 2)
                                   : INT_MAX - hegel_draw_int (tc, 0, 2); break;
  default: e = hegel_draw_int (tc, INT_MIN, INT_MAX); break;
  }
  char note[48];
  snprintf (note, sizeof note, "err = %d", e);
  hegel_note (tc, note);
  const char * n = rust_helper_errname (e);
  if (!n)
    return;
  if (e > 0)
    HEGEL_ASSERT (n[0] == 'E', "errname(%d) = \"%s\" does not start with E", e, n);
  else
    HEGEL_ASSERT (e < 0 && n[0] == '-' && n[1] == 'E', "errname(%d) = \"%s\"", e, n);
  HEGEL_ASSERT (strlen (n) < 32, "errname(%d) is %zu chars long", e, strlen (n));
  /* the other sign: same name, sign prefix toggled */
  if (e != INT_MIN) {
    const char * o = rust_helper_errname (-e);
    HEGEL_ASSERT (o != NULL, "errname(%d) = %s but errname(%d) = NULL", e, n, -e);
    const char * pos = e > 0 ? n : o, * neg = e > 0 ? o : n;
    HEGEL_ASSERT (neg[0] == '-' && strcmp (neg + 1, pos) == 0,
                  "errname(%d) = %s, errname(%d) = %s", e, n, -e, o);
  }
}

static int
alias_ok (const char * a, const char * b)
{
  static const char * const pairs[][2] = {
    { "EAGAIN", "EWOULDBLOCK" }, { "EDEADLK", "EDEADLOCK" }, { "EOPNOTSUPP", "ENOTSUP" },
  };
  for (size_t i = 0; i < sizeof pairs / sizeof pairs[0]; i++)
    if ((!strcmp (a, pairs[i][0]) && !strcmp (b, pairs[i][1])) ||
        (!strcmp (a, pairs[i][1]) && !strcmp (b, pairs[i][0])))
      return 1;
  return 0;
}

static void
test_errname_vs_glibc (hegel_testcase * tc)
{
  int e = hegel_draw_int (tc, 1, 133);   /* EHWPOISON is 133 on x86 */
  const char * g = strerrorname_np (e);
  hegel_assume (tc, g != NULL);
  const char * k = rust_helper_errname (e);
  HEGEL_ASSERT (k != NULL, "glibc names errno %d %s, kernel errname has no name", e, g);
  HEGEL_ASSERT (!strcmp (k, g) || alias_ok (k, g), "errno %d: kernel %s, glibc %s", e, k, g);
}

int
main (void)
{
  hegel_run_test_n (test_err_ptr, 1000);
  hegel_run_test_n (test_errname_any, 2000);
  hegel_run_test_n (test_errname_vs_glibc, 500);
  return 0;
}
