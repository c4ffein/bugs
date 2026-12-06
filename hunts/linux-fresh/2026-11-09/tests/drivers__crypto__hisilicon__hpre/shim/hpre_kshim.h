/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-ins for every kernel header that drivers/crypto/hisilicon/hpre/
** hpre_crypto.c, crypto/dh_helper.c and crypto/ecdh_helper.c include.  Each
** shim/<path>.h forwards here.  Only what those three files use is defined.
**
** Functions marked "harness" are declared here and defined (as recording stubs or
** simple models) by hpre_harness.h, next to the tests.  Host is x86-64: little
** endian, 64-bit pointers, so le*_to_cpu are identities and dma_addr_t is the
** pointer value. */
#ifndef HPRE_KSHIM_H
#define HPRE_KSHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <stdio.h>

/* ---- types ---- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
typedef u8  __u8;
typedef u16 __u16;
typedef u32 __u32;
typedef u64 __u64;
typedef u16 __le16;
typedef u32 __le32;
typedef u64 __le64;
typedef u64 dma_addr_t;
typedef unsigned int gfp_t;
typedef s64 time64_t;

typedef struct { s64 counter; } atomic64_t;
typedef struct { int dummy; } spinlock_t;
struct list_head { struct list_head *next, *prev; };
struct timespec64 { time64_t tv_sec; long tv_nsec; };
struct module;
struct device { int dummy; };
struct pci_dev { struct device dev; };

/* ---- compiler / util macros ---- */
#define likely(x)   __builtin_expect (!!(x), 1)
#define unlikely(x) __builtin_expect (!!(x), 0)
#define BIT(n)      (1UL << (n))
#define GENMASK(h, l) (((~0UL) >> (63 - (h))) & (~0UL << (l)))
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))
#define PTR_ALIGN(p, a) \
  ((__typeof__ (p)) (((uintptr_t) (p) + ((uintptr_t) (a) - 1)) & ~((uintptr_t) (a) - 1)))
#define max(a, b) ({ __typeof__ (a) _ka = (a); __typeof__ (b) _kb = (b); _ka > _kb ? _ka : _kb; })
#define min(a, b) ({ __typeof__ (a) _ka = (a); __typeof__ (b) _kb = (b); _ka < _kb ? _ka : _kb; })
#define swap(a, b) do { __typeof__ (a) _kt = (a); (a) = (b); (b) = _kt; } while (0)
#define MAX_ERRNO 4095
#define IS_ERR(p)  ((unsigned long) (const void *) (p) >= (unsigned long) -MAX_ERRNO)
#define PTR_ERR(p) ((long) (const void *) (p))
#define ERR_PTR(e) ((void *) (long) (e))
#define EXPORT_SYMBOL_GPL(sym) extern __typeof__ (sym) sym
#define EXPORT_SYMBOL(sym)     extern __typeof__ (sym) sym
#define THIS_MODULE ((struct module *) 0)
#define might_sleep() do { } while (0)

#define cpu_to_le32(x) ((u32) (x))
#define le32_to_cpu(x) ((u32) (x))
#define cpu_to_le64(x) ((u64) (x))
#define le64_to_cpu(x) ((u64) (x))

/* logging: swallowed (arguments still type-checked by nothing; keep them cheap) */
#define pr_err(...)                      do { } while (0)
#define pr_info(...)                     do { } while (0)
#define dev_err(dev, ...)                do { (void) (dev); } while (0)
#define dev_err_ratelimited(dev, ...)    do { (void) (dev); } while (0)
#define dev_info(dev, ...)               do { (void) (dev); } while (0)

/* ---- locks / atomics ---- */
struct mutex { int dummy; };
#define DEFINE_MUTEX(name) struct mutex name = { 0 }
static inline void mutex_lock (struct mutex *m)   { (void) m; }
static inline void mutex_unlock (struct mutex *m) { (void) m; }
static inline s64  atomic64_read (const atomic64_t *v)  { return v->counter; }
static inline void atomic64_set (atomic64_t *v, s64 i)  { v->counter = i; }
static inline void atomic64_inc (atomic64_t *v)         { v->counter++; }

/* ---- memory ---- */
#define GFP_KERNEL 0x1u
#define GFP_ATOMIC 0x2u
static inline void *kzalloc (size_t n, gfp_t gfp) { (void) gfp; return calloc (1, n ? n : 1); }
static inline void *kmalloc (size_t n, gfp_t gfp) { (void) gfp; return malloc (n ? n : 1); }
static inline void  kfree (const void *p)         { free ((void *) p); }
static inline void  memzero_explicit (void *p, size_t n) { memset (p, 0, n); }
static inline void *
memchr_inv (const void *start, int c, size_t bytes)
{
  const u8 *p = start;
  for (size_t i = 0; i < bytes; i++)
    if (p[i] != (u8) c)
      return (void *) (p + i);
  return NULL;
}

/* ---- time (harness) ---- */
void ktime_get_ts64 (struct timespec64 *ts);

/* ---- fips ---- */
extern int fips_enabled;

/* ---- DMA (harness: tracked allocations) ---- */
enum dma_data_direction {
  DMA_BIDIRECTIONAL = 0,
  DMA_TO_DEVICE = 1,
  DMA_FROM_DEVICE = 2,
  DMA_NONE = 3,
};
#define DMA_MAPPING_ERROR (~(dma_addr_t) 0)
void *dma_alloc_coherent (struct device *dev, size_t size, dma_addr_t *handle, gfp_t gfp);
void  dma_free_coherent (struct device *dev, size_t size, void *cpu, dma_addr_t handle);
dma_addr_t dma_map_single (struct device *dev, void *ptr, size_t size,
                           enum dma_data_direction dir);
void  dma_unmap_single (struct device *dev, dma_addr_t addr, size_t size,
                        enum dma_data_direction dir);
static inline int dma_mapping_error (struct device *dev, dma_addr_t addr)
{
  (void) dev;
  return addr == DMA_MAPPING_ERROR;
}

/* ---- scatterlist: one flat entry per list ---- */
struct scatterlist {
  void *buf;
  unsigned int length;
  bool last;
};
static inline void *sg_virt (struct scatterlist *sg)   { return sg->buf; }
static inline bool  sg_is_last (struct scatterlist *sg) { return sg->last; }
/* harness: out == 0 copies sg -> buf, out == 1 buf -> sg, both at sg offset start */
void scatterwalk_map_and_copy (void *buf, struct scatterlist *sg, unsigned int start,
                               unsigned int nbytes, int out);

/* ---- crypto core ---- */
#define CRYPTO_TFM_REQ_MAY_SLEEP  0x00000200
#define CRYPTO_ALG_NEED_FALLBACK  0x00000100
typedef void (*crypto_completion_t) (void *data, int err);
struct crypto_async_request {
  u32 flags;
  crypto_completion_t complete;
  void *data;
};
struct crypto_alg {
  u32 cra_flags;
  unsigned int cra_ctxsize;
  int cra_priority;
  char cra_name[128];
  char cra_driver_name[128];
  struct module *cra_module;
};
static inline unsigned int crypto_dma_align (void)          { return 64; }
static inline unsigned int crypto_tfm_ctx_alignment (void)  { return 8; }

/* ---- kpp ---- */
struct crypto_kpp {
  u32 flags;
  unsigned int reqsize;
  const char *alg_name;
  void *ctx;                  /* the driver's tfm context (struct hpre_ctx) */
};
struct kpp_request {
  struct crypto_async_request base;
  struct scatterlist *src;
  struct scatterlist *dst;
  unsigned int src_len;
  unsigned int dst_len;
  struct crypto_kpp *tfm;
  void *__ctx;                /* request context (reqsize bytes) */
};
struct kpp_alg {
  int (*set_secret) (struct crypto_kpp *tfm, const void *buffer, unsigned int len);
  int (*generate_public_key) (struct kpp_request *req);
  int (*compute_shared_secret) (struct kpp_request *req);
  unsigned int (*max_size) (struct crypto_kpp *tfm);
  int (*init) (struct crypto_kpp *tfm);
  void (*exit) (struct crypto_kpp *tfm);
  struct crypto_alg base;
};
enum {
  CRYPTO_KPP_SECRET_TYPE_UNKNOWN,
  CRYPTO_KPP_SECRET_TYPE_DH,
  CRYPTO_KPP_SECRET_TYPE_ECDH,
};
struct kpp_secret {
  unsigned short type;
  unsigned short len;
};
static inline void *kpp_tfm_ctx (struct crypto_kpp *tfm)               { return tfm->ctx; }
static inline void *kpp_request_ctx (struct kpp_request *req)          { return req->__ctx; }
static inline struct crypto_kpp *crypto_kpp_reqtfm (struct kpp_request *req) { return req->tfm; }
static inline const char *kpp_alg_name (struct crypto_kpp *tfm)        { return tfm->alg_name; }
static inline u32  crypto_kpp_get_flags (struct crypto_kpp *tfm)       { return tfm->flags; }
static inline void crypto_kpp_set_flags (struct crypto_kpp *tfm, u32 f) { tfm->flags |= f; }
static inline unsigned int crypto_kpp_reqsize (struct crypto_kpp *tfm) { return tfm->reqsize; }
static inline void kpp_set_reqsize (struct crypto_kpp *tfm, unsigned int s) { tfm->reqsize = s; }
static inline void kpp_request_set_tfm (struct kpp_request *req, struct crypto_kpp *tfm)
{
  req->tfm = tfm;
}
static inline void kpp_request_set_callback (struct kpp_request *req, u32 flags,
                                             crypto_completion_t cmpl, void *data)
{
  req->base.flags = flags;
  req->base.complete = cmpl;
  req->base.data = data;
}
static inline void kpp_request_set_input (struct kpp_request *req, struct scatterlist *in,
                                          unsigned int len)
{
  req->src = in;
  req->src_len = len;
}
static inline void kpp_request_set_output (struct kpp_request *req, struct scatterlist *out,
                                           unsigned int len)
{
  req->dst = out;
  req->dst_len = len;
}
/* harness */
struct crypto_kpp *crypto_alloc_kpp (const char *alg_name, u32 type, u32 mask);
void crypto_free_kpp (struct crypto_kpp *tfm);
int  crypto_kpp_set_secret (struct crypto_kpp *tfm, const void *buffer, unsigned int len);
int  crypto_kpp_generate_public_key (struct kpp_request *req);
int  crypto_kpp_compute_shared_secret (struct kpp_request *req);
unsigned int crypto_kpp_maxsize (struct crypto_kpp *tfm);
void kpp_request_complete (struct kpp_request *req, int err);
int  crypto_register_kpp (struct kpp_alg *alg);
void crypto_unregister_kpp (struct kpp_alg *alg);

/* ---- akcipher ---- */
struct crypto_akcipher {
  u32 flags;
  unsigned int reqsize;
  void *ctx;
};
struct akcipher_request {
  struct crypto_async_request base;
  struct scatterlist *src;
  struct scatterlist *dst;
  unsigned int src_len;
  unsigned int dst_len;
  struct crypto_akcipher *tfm;
  void *__ctx;
};
struct akcipher_alg {
  int (*encrypt) (struct akcipher_request *req);
  int (*decrypt) (struct akcipher_request *req);
  int (*set_pub_key) (struct crypto_akcipher *tfm, const void *key, unsigned int keylen);
  int (*set_priv_key) (struct crypto_akcipher *tfm, const void *key, unsigned int keylen);
  unsigned int (*max_size) (struct crypto_akcipher *tfm);
  int (*init) (struct crypto_akcipher *tfm);
  void (*exit) (struct crypto_akcipher *tfm);
  struct crypto_alg base;
};
static inline void *akcipher_tfm_ctx (struct crypto_akcipher *tfm)      { return tfm->ctx; }
static inline void *akcipher_request_ctx (struct akcipher_request *req) { return req->__ctx; }
static inline struct crypto_akcipher *crypto_akcipher_reqtfm (struct akcipher_request *req)
{
  return req->tfm;
}
static inline void akcipher_request_set_tfm (struct akcipher_request *req,
                                             struct crypto_akcipher *tfm)
{
  req->tfm = tfm;
}
static inline void akcipher_set_reqsize (struct crypto_akcipher *tfm, unsigned int s)
{
  tfm->reqsize = s;
}
/* harness */
struct crypto_akcipher *crypto_alloc_akcipher (const char *alg_name, u32 type, u32 mask);
void crypto_free_akcipher (struct crypto_akcipher *tfm);
int  crypto_akcipher_encrypt (struct akcipher_request *req);
int  crypto_akcipher_decrypt (struct akcipher_request *req);
int  crypto_akcipher_set_pub_key (struct crypto_akcipher *tfm, const void *key,
                                  unsigned int keylen);
int  crypto_akcipher_set_priv_key (struct crypto_akcipher *tfm, const void *key,
                                   unsigned int keylen);
unsigned int crypto_akcipher_maxsize (struct crypto_akcipher *tfm);
void akcipher_request_complete (struct akcipher_request *req, int err);
int  crypto_register_akcipher (struct akcipher_alg *alg);
void crypto_unregister_akcipher (struct akcipher_alg *alg);

/* ---- rng (harness) ---- */
int crypto_stdrng_get_bytes (void *buf, unsigned int len);

/* ---- DH / ECDH / RSA key structs (interfaces of include/crypto/{dh,ecdh}.h and
** include/crypto/internal/rsa.h) ---- */
struct dh {
  const void *key;
  const void *p;
  const void *g;
  unsigned int key_size;
  unsigned int p_size;
  unsigned int g_size;
};
unsigned int crypto_dh_key_len (const struct dh *params);
int crypto_dh_encode_key (char *buf, unsigned int len, const struct dh *params);
int crypto_dh_decode_key (const char *buf, unsigned int len, struct dh *params);
int __crypto_dh_decode_key (const char *buf, unsigned int len, struct dh *params);

#define ECC_CURVE_NIST_P192 0x0001
#define ECC_CURVE_NIST_P256 0x0002
#define ECC_CURVE_NIST_P384 0x0003
#define ECC_CURVE_NIST_P521 0x0004
struct ecdh {
  char *key;
  unsigned short key_size;
};
unsigned int crypto_ecdh_key_len (const struct ecdh *params);
int crypto_ecdh_encode_key (char *buf, unsigned int len, const struct ecdh *p);
int crypto_ecdh_decode_key (const char *buf, unsigned int len, struct ecdh *p);

struct ecc_point {
  u64 *x;
  u64 *y;
  u8 ndigits;
};
struct ecc_curve {
  char *name;
  u32 nbits;
  struct ecc_point g;
  u64 *p;
  u64 *n;
  u64 *a;
  u64 *b;
};
const struct ecc_curve *ecc_get_curve (unsigned int curve_id);   /* harness */

struct rsa_key {
  const u8 *n;
  const u8 *e;
  const u8 *d;
  const u8 *p;
  const u8 *q;
  const u8 *dp;
  const u8 *dq;
  const u8 *qinv;
  size_t n_sz;
  size_t e_sz;
  size_t d_sz;
  size_t p_sz;
  size_t q_sz;
  size_t dp_sz;
  size_t dq_sz;
  size_t qinv_sz;
};
/* harness: hand back a test-chosen key */
int rsa_parse_pub_key (struct rsa_key *rsa_key, const void *key, unsigned int key_len);
int rsa_parse_priv_key (struct rsa_key *rsa_key, const void *key, unsigned int key_len);

/* ---- hisi_acc_qm (the queue manager the driver sits on) ---- */
struct hisi_qm {
  struct pci_dev *pdev;
  u32 ver;
  int use_sva;
  u32 qp_num;
};
struct hisi_qp {
  u32 qp_id;
  void (*req_cb) (struct hisi_qp *qp, void *data);
  struct hisi_qm *qm;
};
/* harness */
void hisi_qm_free_qps (struct hisi_qp **qps, int qp_num);
int  hisi_qp_send (struct hisi_qp *qp, const void *msg);

#endif /* HPRE_KSHIM_H */
