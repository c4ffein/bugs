/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Userspace stand-in for <crypto/algapi.h>, so that crypto/tea.c builds
 * inside a hegel-c test.
 *
 * Reduced from include/linux/crypto.h and include/crypto/algapi.h of Linux
 * v7.4-rc2, modified for hegel-c on 2026-11-30: only the declarations
 * crypto/tea.c uses are kept.  struct crypto_alg and struct crypto_tfm keep
 * the members a single-block cipher and this harness touch, in upstream
 * order; the list heads, refcount, type pointer, init/exit hooks, NUMA node
 * and fallback pointer are dropped.  crypto_register_algs() and
 * crypto_unregister_algs() are only declared: the test (common.h) defines
 * them and records what the module registered.
 *
 * SPDX-FileCopyrightText: 2002 James Morris <jmorris@intercode.com.au>
 * SPDX-FileCopyrightText: 2002 David S. Miller (davem@redhat.com)
 * SPDX-FileCopyrightText: 2005 Herbert Xu <herbert@gondor.apana.org.au>
 * SPDX-FileCopyrightText: 2006 Herbert Xu <herbert@gondor.apana.org.au>
 * SPDX-FileCopyrightText: 2026 c4ffein
 */
#ifndef HEGEL_SHIM_CRYPTO_ALGAPI_H
#define HEGEL_SHIM_CRYPTO_ALGAPI_H

/*
 * tools/include's kernel.h comes first on purpose: it pulls in
 * linux/compiler.h (which must precede linux/compiler_types.h, and has
 * __always_unused), linux/types.h (u8, u32, __le32, bool) and the
 * le32_to_cpu()/cpu_to_le32() family that tools/include/linux/unaligned.h
 * expects to exist already, plus ARRAY_SIZE().
 */
#include <linux/kernel.h>
#include <linux/types.h>

/* include/linux/crypto.h */
#define CRYPTO_ALG_TYPE_MASK		0x0000000f
#define CRYPTO_ALG_TYPE_CIPHER		0x00000001

#define CRYPTO_MAX_ALG_NAME		128

/* x86-64: ARCH_KMALLOC_MINALIGN is __alignof__(unsigned long long). */
#define CRYPTO_MINALIGN __alignof__(unsigned long long)
#define CRYPTO_MINALIGN_ATTR __attribute__ ((__aligned__(CRYPTO_MINALIGN)))

/* include/crypto/algapi.h */
#define MAX_CIPHER_BLOCKSIZE		16
#define MAX_CIPHER_ALIGNMASK		15

struct module;
struct crypto_tfm;

struct cipher_alg {
	unsigned int cia_min_keysize;
	unsigned int cia_max_keysize;
	int (*cia_setkey)(struct crypto_tfm *tfm, const u8 *key,
	                  unsigned int keylen);
	void (*cia_encrypt)(struct crypto_tfm *tfm, u8 *dst, const u8 *src);
	void (*cia_decrypt)(struct crypto_tfm *tfm, u8 *dst, const u8 *src);
};

struct crypto_alg {
	u32 cra_flags;
	unsigned int cra_blocksize;
	unsigned int cra_ctxsize;
	unsigned int cra_alignmask;

	int cra_priority;

	char cra_name[CRYPTO_MAX_ALG_NAME];
	char cra_driver_name[CRYPTO_MAX_ALG_NAME];

	union {
		struct cipher_alg cipher;
	} cra_u;

	struct module *cra_module;
} CRYPTO_MINALIGN_ATTR;

struct crypto_tfm {

	u32 crt_flags;

	struct crypto_alg *__crt_alg;

	void *__crt_ctx[] CRYPTO_MINALIGN_ATTR;
};

static inline void *crypto_tfm_ctx(struct crypto_tfm *tfm)
{
	return tfm->__crt_ctx;
}

int crypto_register_algs(struct crypto_alg *algs, int count);
void crypto_unregister_algs(struct crypto_alg *algs, int count);

/*
 * Upstream this emits two MODULE_INFO(alias, ...) records.  Here it is a
 * forward declaration, so the `;` after each use closes a declaration.
 */
struct hegel_shim_modinfo;
#define MODULE_ALIAS_CRYPTO(name)	struct hegel_shim_modinfo

#endif /* HEGEL_SHIM_CRYPTO_ALGAPI_H */
