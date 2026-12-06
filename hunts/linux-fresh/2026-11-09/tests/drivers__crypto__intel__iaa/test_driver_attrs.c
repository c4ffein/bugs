/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (contract, Documentation/driver-api/crypto/iaa/iaa-crypto.rst):
** the sync_mode and verify_compress driver attributes against a model.
**   - store("sync" | "async_irq") selects that mode, "async" selects sync
**     (the documented caveat), a trailing newline is accepted (echo),
**     anything else is -EINVAL and changes nothing; a valid store returns
**     its count;
**   - verify_compress takes a kstrtobool value;
**   - both refuse with -EBUSY while the driver is enabled (a wq bound);
**   - show prints the current setting;
**   - a tfm initialised afterwards (iaa_comp_init_fixed) carries exactly
**     the selected verify / async / irq settings. */
#include "iaa_harness.h"

static const char *const mode_inputs[] = {
  "sync", "async", "async_irq", "sync\n", "async\n", "async_irq\n",
  "", "\n", "Sync", "async_irqx", "asyn", "sync\n\n", "async_irq ",
};
static const char *const bool_inputs[] = {
  "1", "0", "y", "n", "Y", "N", "on", "off", "On", "oFf", "true", "false",
  "1\n", "0\n", "x", "", "o", "2",
};

/* model */
static int  m_mode;     /* 0 sync, 2 async_irq */
static bool m_verify;

static const char *mode_name (int m) { return m == 2 ? "async_irq" : "sync"; }

static void check_show (void)
{
  static char buf[PAGE_SIZE];
  char want[32];
  ssize_t n;

  n = sync_mode_show (&iaa_crypto_driver.drv, buf);
  snprintf (want, sizeof want, "%s\n", mode_name (m_mode));
  HEGEL_ASSERT (n == (ssize_t) strlen (want) && strcmp (buf, want) == 0,
                "sync_mode shows '%s' (%zd), model '%s'", buf, n, mode_name (m_mode));
  n = verify_compress_show (&iaa_crypto_driver.drv, buf);
  snprintf (want, sizeof want, "%d\n", m_verify ? 1 : 0);
  HEGEL_ASSERT (strcmp (buf, want) == 0, "verify_compress shows '%s', model %d", buf, m_verify);
}

static void test_attrs (hegel_testcase *tc)
{
  int nwq[1] = { 1 }, maxw[1] = { 1 };
  int i, nops;
  bool bound = false;
  char note[120];

  h_tc = tc;
  h_fixed_topology (2, 1);
  h_platform (1, nwq, maxw);
  HEGEL_ASSERT (h_module_init () == 0, "iaa_crypto_init_module failed");
  m_mode = 0;
  m_verify = true;   /* documented default: verify all compresses */
  check_show ();

  nops = hegel_draw_int (tc, 1, 20);
  for (i = 0; i < nops; i++) {
    int op = hegel_draw_int (tc, 0, 3);
    if (op == 0) {
      const char *s = mode_inputs[hegel_draw_int (tc, 0, (int) (sizeof mode_inputs /
                                                               sizeof *mode_inputs) - 1)];
      size_t len = strlen (s);
      ssize_t ret;
      int want_mode = -1;
      snprintf (note, sizeof note, "sync_mode <- '%s'%s", s, bound ? " (enabled)" : "");
      hegel_note (tc, note);
      if (!strcmp (s, "sync") || !strcmp (s, "sync\n") || !strcmp (s, "async")
          || !strcmp (s, "async\n"))
        want_mode = 0;
      else if (!strcmp (s, "async_irq") || !strcmp (s, "async_irq\n"))
        want_mode = 2;
      ret = sync_mode_store (&iaa_crypto_driver.drv, s, len);
      if (bound)
        HEGEL_ASSERT (ret == -EBUSY, "sync_mode store while enabled returned %zd", ret);
      else if (want_mode < 0)
        HEGEL_ASSERT (ret == -EINVAL, "sync_mode store of an invalid name returned %zd", ret);
      else {
        HEGEL_ASSERT (ret == (ssize_t) len, "sync_mode store returned %zd, count %zu", ret, len);
        m_mode = want_mode;
      }
    } else if (op == 1) {
      const char *s = bool_inputs[hegel_draw_int (tc, 0, (int) (sizeof bool_inputs /
                                                               sizeof *bool_inputs) - 1)];
      size_t len = strlen (s);
      bool parsed;
      int pr = kstrtobool (s, &parsed);
      ssize_t ret;
      snprintf (note, sizeof note, "verify_compress <- '%s'%s", s, bound ? " (enabled)" : "");
      hegel_note (tc, note);
      ret = verify_compress_store (&iaa_crypto_driver.drv, s, len);
      if (bound)
        HEGEL_ASSERT (ret == -EBUSY, "verify_compress store while enabled returned %zd", ret);
      else if (pr)
        HEGEL_ASSERT (ret == pr, "invalid verify_compress store returned %zd, want %d", ret, pr);
      else {
        HEGEL_ASSERT (ret == (ssize_t) len, "verify_compress store returned %zd", ret);
        m_verify = parsed;
      }
    } else if (op == 2 && !bound) {
      int ret = h_probe (0, 0);
      HEGEL_ASSERT (ret == 0, "probe failed: %d", ret);
      bound = true;
      hegel_note (tc, "bind");
    } else if (op == 3) {
      struct crypto_acomp acomp;
      struct iaa_compression_ctx *ctx;
      memset (&acomp, 0, sizeof acomp);
      HEGEL_ASSERT (iaa_comp_init_fixed (&acomp) == 0, "iaa_comp_init_fixed failed");
      ctx = crypto_tfm_ctx (crypto_acomp_tfm (&acomp));
      HEGEL_ASSERT (ctx->verify_compress == m_verify, "tfm verify %d, model %d",
                    ctx->verify_compress, m_verify);
      HEGEL_ASSERT (ctx->async_mode == (m_mode == 2) && ctx->use_irq == (m_mode == 2),
                    "tfm async=%d irq=%d for mode %s", ctx->async_mode, ctx->use_irq,
                    mode_name (m_mode));
      HEGEL_ASSERT (ctx->mode == IAA_MODE_FIXED, "tfm mode %d", (int) ctx->mode);
    }
    check_show ();
  }
}

int main (void)
{
  h_run (test_attrs, 500);
  return 0;
}
