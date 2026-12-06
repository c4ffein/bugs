/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for drivers/crypto/hisilicon/hpre/hpre_crypto.c.
**
** The kernel files are compiled straight from the checkout by #include (found via
** -I$(KERNEL)), so the driver's static functions are callable:
**   drivers/crypto/hisilicon/hpre/hpre_crypto.c   (the module under test)
**   crypto/dh_helper.c, crypto/ecdh_helper.c      (the real secret decoders it calls)
**   crypto/ecc_curve_defs.h                       (the real NIST curve constants)
** against the stand-in headers in shim/ (hpre_kshim.h).  What the driver gets from
** the rest of the kernel is stubbed here, recording what it was asked:
**   - DMA: every coherent allocation / single mapping is tracked; freeing an unknown
**     pointer, with a different size or handle, or unmapping a different size is a
**     test failure.  dma_live() counts what is still outstanding (leak check).
**   - the software fallback tfms, the crypto registry, the RNG, rsa_parse_*, the
**     queue (hisi_qp_send) and ktime are test-controlled.
** Static driver state (hpre_available_devs) is fresh in every case because the tests
** run in fork mode and the runner itself never calls the driver. */
#ifndef HPRE_HARNESS_H
#define HPRE_HARNESS_H

#include <stdarg.h>
#include "hegel_c.h"
#include <hpre_kshim.h>

#include "drivers/crypto/hisilicon/hpre/hpre_crypto.c"
#include "crypto/dh_helper.c"
#include "crypto/ecdh_helper.c"
#include "crypto/ecc_curve_defs.h"

int fips_enabled;

static void
shim_failf (const char *origin, const char *fmt, ...)
{
  char buf[400];
  va_list ap;
  va_start (ap, fmt);
  vsnprintf (buf, sizeof buf, fmt, ap);
  va_end (ap);
  hegel_fail_with_origin (origin, buf);
}

/* ---------------- DMA tracking ---------------- */
#define DMA_TRACK_MAX 64
static struct { void *p; size_t size; int mapped; int used; } dma_tab[DMA_TRACK_MAX];
static int dma_alloc_count;
static int dma_fail_at = -1;      /* index of the coherent allocation to fail, -1 none */

static int
dma_live (void)
{
  int n = 0;
  for (int i = 0; i < DMA_TRACK_MAX; i++)
    n += dma_tab[i].used;
  return n;
}

static int
dma_slot_new (void *p, size_t size, int mapped)
{
  for (int i = 0; i < DMA_TRACK_MAX; i++)
    if (!dma_tab[i].used) {
      dma_tab[i].p = p;
      dma_tab[i].size = size;
      dma_tab[i].mapped = mapped;
      dma_tab[i].used = 1;
      return i;
    }
  hegel_fail_with_origin ("shim: dma table full", "more than 64 live DMA buffers");
  return -1;
}

static int
dma_slot_find (const void *p, int mapped)
{
  for (int i = 0; i < DMA_TRACK_MAX; i++)
    if (dma_tab[i].used && dma_tab[i].p == p && dma_tab[i].mapped == mapped)
      return i;
  return -1;
}

void *
dma_alloc_coherent (struct device *dev, size_t size, dma_addr_t *handle, gfp_t gfp)
{
  (void) dev; (void) gfp;
  int idx = dma_alloc_count++;
  if (idx == dma_fail_at)
    return NULL;
  if (size > ((size_t) 1 << 26))   /* a 64 MB DMA buffer: treat as allocation failure */
    return NULL;
  void *p = calloc (1, size ? size : 1);   /* dma_alloc_coherent returns zeroed memory */
  if (!p)
    return NULL;
  dma_slot_new (p, size, 0);
  *handle = (dma_addr_t) (uintptr_t) p;
  return p;
}

void
dma_free_coherent (struct device *dev, size_t size, void *cpu, dma_addr_t handle)
{
  (void) dev;
  int i = dma_slot_find (cpu, 0);
  if (i < 0) {
    shim_failf ("shim: dma_free_coherent unknown", "dma_free_coherent(%p): not a live "
                "coherent allocation (double free / wrong pointer)", cpu);
    return;
  }
  if (dma_tab[i].size != size)
    shim_failf ("shim: dma_free_coherent size", "dma_free_coherent(%p): size %zu, "
                "allocated %zu", cpu, size, dma_tab[i].size);
  if (handle != (dma_addr_t) (uintptr_t) cpu)
    shim_failf ("shim: dma_free_coherent handle", "dma_free_coherent(%p): handle %#llx "
                "is not the one returned", cpu, (unsigned long long) handle);
  free (cpu);
  dma_tab[i].used = 0;
}

dma_addr_t
dma_map_single (struct device *dev, void *ptr, size_t size, enum dma_data_direction dir)
{
  (void) dev; (void) dir;
  dma_slot_new (ptr, size, 1);
  return (dma_addr_t) (uintptr_t) ptr;
}

void
dma_unmap_single (struct device *dev, dma_addr_t addr, size_t size,
                  enum dma_data_direction dir)
{
  (void) dev; (void) dir;
  int i = dma_slot_find ((void *) (uintptr_t) addr, 1);
  if (i < 0) {
    shim_failf ("shim: dma_unmap_single unknown", "dma_unmap_single(%#llx): not mapped",
                (unsigned long long) addr);
    return;
  }
  if (dma_tab[i].size != size)
    shim_failf ("shim: dma_unmap_single size", "dma_unmap_single: size %zu, mapped %zu",
                size, dma_tab[i].size);
  dma_tab[i].used = 0;
}

void
scatterwalk_map_and_copy (void *buf, struct scatterlist *sg, unsigned int start,
                          unsigned int nbytes, int out)
{
  /* plain copies: ASan judges both sides (sg buffers are malloc'd to their length) */
  if (out)
    memcpy ((char *) sg->buf + start, buf, nbytes);
  else
    memcpy (buf, (char *) sg->buf + start, nbytes);
}

/* ---------------- time ---------------- */
static struct timespec64 stub_now;
void
ktime_get_ts64 (struct timespec64 *ts)
{
  *ts = stub_now;
}

/* ---------------- software fallback tfms ---------------- */
static struct crypto_kpp stub_soft_kpp;
static struct crypto_akcipher stub_soft_akc;
static int stub_soft_kpp_allocs, stub_soft_kpp_frees;
static int stub_soft_akc_allocs, stub_soft_akc_frees;
static int stub_soft_set_secret_calls;
static const void *stub_soft_set_secret_buf;
static unsigned int stub_soft_set_secret_len;
static int stub_soft_set_secret_ret;
static int stub_soft_kpp_ops;
static int stub_soft_akc_setkey_ret;
static int stub_soft_akc_ops;

struct crypto_kpp *
crypto_alloc_kpp (const char *alg_name, u32 type, u32 mask)
{
  (void) alg_name; (void) type; (void) mask;
  stub_soft_kpp_allocs++;
  return &stub_soft_kpp;
}
void crypto_free_kpp (struct crypto_kpp *tfm) { (void) tfm; stub_soft_kpp_frees++; }
int
crypto_kpp_set_secret (struct crypto_kpp *tfm, const void *buffer, unsigned int len)
{
  (void) tfm;
  stub_soft_set_secret_calls++;
  stub_soft_set_secret_buf = buffer;
  stub_soft_set_secret_len = len;
  return stub_soft_set_secret_ret;
}
int crypto_kpp_generate_public_key (struct kpp_request *req)   { (void) req; stub_soft_kpp_ops++; return 0; }
int crypto_kpp_compute_shared_secret (struct kpp_request *req) { (void) req; stub_soft_kpp_ops++; return 0; }
unsigned int crypto_kpp_maxsize (struct crypto_kpp *tfm)       { (void) tfm; return 0x1234; }

static int stub_kpp_completions, stub_kpp_last_err;
void
kpp_request_complete (struct kpp_request *req, int err)
{
  (void) req;
  stub_kpp_completions++;
  stub_kpp_last_err = err;
}

struct crypto_akcipher *
crypto_alloc_akcipher (const char *alg_name, u32 type, u32 mask)
{
  (void) alg_name; (void) type; (void) mask;
  stub_soft_akc_allocs++;
  return &stub_soft_akc;
}
void crypto_free_akcipher (struct crypto_akcipher *tfm) { (void) tfm; stub_soft_akc_frees++; }
int crypto_akcipher_encrypt (struct akcipher_request *req) { (void) req; stub_soft_akc_ops++; return 0; }
int crypto_akcipher_decrypt (struct akcipher_request *req) { (void) req; stub_soft_akc_ops++; return 0; }
int
crypto_akcipher_set_pub_key (struct crypto_akcipher *tfm, const void *key, unsigned int keylen)
{
  (void) tfm; (void) key; (void) keylen;
  return stub_soft_akc_setkey_ret;
}
int
crypto_akcipher_set_priv_key (struct crypto_akcipher *tfm, const void *key, unsigned int keylen)
{
  (void) tfm; (void) key; (void) keylen;
  return stub_soft_akc_setkey_ret;
}
unsigned int crypto_akcipher_maxsize (struct crypto_akcipher *tfm) { (void) tfm; return 0x4321; }

static int stub_akc_completions, stub_akc_last_err;
void
akcipher_request_complete (struct akcipher_request *req, int err)
{
  (void) req;
  stub_akc_completions++;
  stub_akc_last_err = err;
}

/* ---------------- crypto registry ---------------- */
#define REG_MAX 16
static const void *stub_registered[REG_MAX];
static int stub_register_calls;
static int stub_register_fail_at = -1;   /* index of the register call to fail */
static int stub_unregister_calls;

static int
reg_find (const void *alg)
{
  for (int i = 0; i < REG_MAX; i++)
    if (stub_registered[i] == alg)
      return i;
  return -1;
}
static int
reg_count (void)
{
  int n = 0;
  for (int i = 0; i < REG_MAX; i++)
    n += stub_registered[i] != NULL;
  return n;
}
static int
reg_add (const void *alg)
{
  int idx = stub_register_calls++;
  if (idx == stub_register_fail_at)
    return -EEXIST;
  if (reg_find (alg) >= 0) {
    hegel_fail_with_origin ("shim: double register", "algorithm registered twice");
    return -EEXIST;
  }
  int slot = reg_find (NULL);
  stub_registered[slot] = alg;
  return 0;
}
static void
reg_del (const void *alg)
{
  stub_unregister_calls++;
  int i = reg_find (alg);
  if (i < 0) {
    hegel_fail_with_origin ("shim: unregister unknown",
                            "unregistering an algorithm that is not registered");
    return;
  }
  stub_registered[i] = NULL;
}
int  crypto_register_kpp (struct kpp_alg *alg)            { return reg_add (alg); }
void crypto_unregister_kpp (struct kpp_alg *alg)          { reg_del (alg); }
int  crypto_register_akcipher (struct akcipher_alg *alg)  { return reg_add (alg); }
void crypto_unregister_akcipher (struct akcipher_alg *alg) { reg_del (alg); }

/* ---------------- RNG ---------------- */
static u8 stub_rng_byte = 0x5a;
static int stub_rng_ret;
static int stub_rng_calls;
static unsigned int stub_rng_len;
int
crypto_stdrng_get_bytes (void *buf, unsigned int len)
{
  stub_rng_calls++;
  stub_rng_len = len;
  memset (buf, stub_rng_byte, len);
  return stub_rng_ret;
}

/* ---------------- curves (the real constants) ---------------- */
const struct ecc_curve *
ecc_get_curve (unsigned int curve_id)
{
  switch (curve_id) {
  case ECC_CURVE_NIST_P192: return &nist_p192;
  case ECC_CURVE_NIST_P256: return &nist_p256;
  case ECC_CURVE_NIST_P384: return &nist_p384;
  case ECC_CURVE_NIST_P521: return &nist_p521;
  default: return NULL;
  }
}

/* ---------------- rsa_parse_* ---------------- */
static struct rsa_key stub_rsa_key;
static int stub_rsa_ret;
int
rsa_parse_pub_key (struct rsa_key *rsa_key, const void *key, unsigned int key_len)
{
  (void) key; (void) key_len;
  if (stub_rsa_ret)
    return stub_rsa_ret;
  /* the real BER decoder only fills n and e for a public key */
  rsa_key->n = stub_rsa_key.n;
  rsa_key->n_sz = stub_rsa_key.n_sz;
  rsa_key->e = stub_rsa_key.e;
  rsa_key->e_sz = stub_rsa_key.e_sz;
  return 0;
}
int
rsa_parse_priv_key (struct rsa_key *rsa_key, const void *key, unsigned int key_len)
{
  (void) key; (void) key_len;
  if (stub_rsa_ret)
    return stub_rsa_ret;
  *rsa_key = stub_rsa_key;
  return 0;
}

/* ---------------- queue manager ---------------- */
static struct pci_dev g_pdev;
static struct hpre g_hpre;
static struct hisi_qp g_qp;
static int stub_qp_available = 1;
static int stub_create_qp_calls;
static u8 stub_create_qp_type;
static int stub_free_qps_calls;

struct hisi_qp *
hpre_create_qp (u8 type)
{
  stub_create_qp_calls++;
  stub_create_qp_type = type;
  if (!stub_qp_available)
    return NULL;
  g_hpre.qm.pdev = &g_pdev;
  g_qp.qm = &g_hpre.qm;
  return &g_qp;
}

void
hisi_qm_free_qps (struct hisi_qp **qps, int qp_num)
{
  (void) qps; (void) qp_num;
  stub_free_qps_calls++;
}

#define SEND_SCRIPT_MAX 256
static int stub_send_script[SEND_SCRIPT_MAX];  /* return of the i-th hisi_qp_send */
static int stub_send_script_len;
static int stub_send_calls;
static struct hpre_sqe stub_last_sqe;
int
hisi_qp_send (struct hisi_qp *qp, const void *msg)
{
  (void) qp;
  int i = stub_send_calls++;
  memcpy (&stub_last_sqe, msg, sizeof stub_last_sqe);
  return i < stub_send_script_len ? stub_send_script[i] : 0;
}

static u32 stub_alg_caps = 0x7;
bool
hpre_check_alg_support (struct hisi_qm *qm, u32 alg)
{
  (void) qm;
  return (stub_alg_caps & alg) != 0;
}

/* ---------------- helpers for tests ---------------- */

/* A driver context bound to the fake queue, as hpre_*_init_tfm leaves it. */
static void
ctx_init_hw (struct hpre_ctx *ctx, u8 type)
{
  memset (ctx, 0, sizeof *ctx);
  stub_qp_available = 1;
  int ret = hpre_ctx_init (ctx, type);
  if (ret)
    hegel_health_fail ("hpre_ctx_init failed with the fake queue available");
}

/* Big-endian bytes of the number held in little-endian u64 digits, right-aligned in
** `out` of `out_len` bytes (bytes beyond the number's width are zero; higher digit
** bytes beyond out_len are dropped).  The model for fill_curve_param. */
static void
model_be_from_digits (u8 *out, size_t out_len, const u64 *digits, unsigned int ndigits)
{
  memset (out, 0, out_len);
  for (size_t i = 0; i < out_len; i++) {
    size_t byte_index = i;           /* 0 = least significant */
    size_t d = byte_index / 8, s = byte_index % 8;
    u8 v = d < ndigits ? (u8) (digits[d] >> (8 * s)) : 0;
    out[out_len - 1 - i] = v;
  }
}

static void
note_hex (hegel_testcase *tc, const char *label, const void *p, size_t n)
{
  char buf[600];
  const u8 *b = p;
  int k = snprintf (buf, sizeof buf, "%s (%zu):", label, n);
  for (size_t i = 0; i < n && k < (int) sizeof buf - 4; i++)
    k += snprintf (buf + k, sizeof buf - k, " %02x", b[i]);
  hegel_note (tc, buf);
}

#endif /* HPRE_HARNESS_H */
