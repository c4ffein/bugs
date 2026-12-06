/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Modified for hegel-c (fresh hunt 2026-11-30): a reduced userspace stand-in
 * for the parts of include/linux/crypto.h, include/crypto/algapi.h,
 * include/crypto/hash.h, include/crypto/internal/hash.h,
 * include/crypto/internal/cipher.h and include/crypto/utils.h that
 * crypto/cmac.c uses.  Struct declarations keep the upstream member names
 * and nesting but only the members cmac.c and its harness touch; every
 * function body here is a test hook, not kernel code.  Not part of
 * libhegel_c.a.
 *
 * SPDX-FileCopyrightText: 2002 James Morris <jmorris@intercode.com.au>
 * SPDX-FileCopyrightText: 2002 David S. Miller (davem@redhat.com)
 * SPDX-FileCopyrightText: 2005-2008 Herbert Xu <herbert@gondor.apana.org.au>
 * SPDX-FileCopyrightText: 2026 c4ffein
 */
#ifndef HEGEL_CMAC_KAPI_H
#define HEGEL_CMAC_KAPI_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"

#include <linux/types.h>
#include <linux/compiler.h>
#include <linux/kernel.h>
#include <linux/err.h>
#include <linux/slab.h>

/* ---- include/linux/crypto.h ------------------------------------------- */

#define CRYPTO_ALG_TYPE_MASK		0x0000000f
#define CRYPTO_ALG_TYPE_CIPHER		0x00000001
#define CRYPTO_ALG_TYPE_SHASH		0x0000000e
#define CRYPTO_ALG_ASYNC		0x00000080
#define CRYPTO_ALG_NEED_FALLBACK	0x00000100
#define CRYPTO_ALG_ALLOCATES_MEMORY	0x00010000

#define CRYPTO_MAX_ALG_NAME		128

/* x86-64: ARCH_KMALLOC_MINALIGN is __alignof__(unsigned long long) */
#define CRYPTO_MINALIGN_ATTR \
	__attribute__ ((__aligned__(__alignof__(unsigned long long))))

struct module;
struct rtattr;
struct crypto_template;

struct crypto_alg {
	u32 cra_flags;
	unsigned int cra_blocksize;
	unsigned int cra_ctxsize;
	unsigned int cra_alignmask;

	int cra_priority;

	char cra_name[CRYPTO_MAX_ALG_NAME];
	char cra_driver_name[CRYPTO_MAX_ALG_NAME];

	struct module *cra_module;
} CRYPTO_MINALIGN_ATTR;

struct crypto_tfm {
	u32 crt_flags;

	struct crypto_alg *__crt_alg;

	void *__crt_ctx[] CRYPTO_MINALIGN_ATTR;
};

/* ---- include/crypto/algapi.h ------------------------------------------ */

#define CRYPTO_ALG_INHERITED_FLAGS	\
	(CRYPTO_ALG_ASYNC | CRYPTO_ALG_NEED_FALLBACK |	\
	 CRYPTO_ALG_ALLOCATES_MEMORY)

struct crypto_instance {
	struct crypto_alg alg;

	struct crypto_template *tmpl;

	void *__ctx[] CRYPTO_MINALIGN_ATTR;
};

struct crypto_template {
	struct module *module;

	int (*create)(struct crypto_template *tmpl, struct rtattr **tb);

	char name[CRYPTO_MAX_ALG_NAME];
};

struct crypto_spawn {
	struct crypto_alg *alg;
	struct crypto_instance *inst;
	u32 mask;
};

/* ---- include/crypto/hash.h -------------------------------------------- */

#define HASH_MAX_DIGESTSIZE	 64

struct crypto_shash;
struct shash_desc;

#define HASH_ALG_COMMON {		\
	unsigned int digestsize;	\
	unsigned int statesize;		\
					\
	struct crypto_alg base;		\
}
struct hash_alg_common HASH_ALG_COMMON;

struct shash_desc {
	struct crypto_shash *tfm;
	void *__ctx[] __attribute__ ((__aligned__(__alignof__(unsigned long long))));
};

struct shash_alg {
	int (*init)(struct shash_desc *desc);
	int (*update)(struct shash_desc *desc, const u8 *data,
		      unsigned int len);
	int (*final)(struct shash_desc *desc, u8 *out);
	int (*finup)(struct shash_desc *desc, const u8 *data,
		     unsigned int len, u8 *out);
	int (*digest)(struct shash_desc *desc, const u8 *data,
		      unsigned int len, u8 *out);
	int (*export)(struct shash_desc *desc, void *out);
	int (*import)(struct shash_desc *desc, const void *in);
	int (*export_core)(struct shash_desc *desc, void *out);
	int (*import_core)(struct shash_desc *desc, const void *in);
	int (*setkey)(struct crypto_shash *tfm, const u8 *key,
		      unsigned int keylen);
	int (*init_tfm)(struct crypto_shash *tfm);
	void (*exit_tfm)(struct crypto_shash *tfm);

	unsigned int descsize;

	union {
		struct HASH_ALG_COMMON;
		struct hash_alg_common halg;
	};
};
#undef HASH_ALG_COMMON

struct crypto_shash {
	struct crypto_tfm base;
};

/* ---- include/crypto/internal/hash.h ----------------------------------- */

/* Set this bit to handle partial blocks in the API. */
#define CRYPTO_AHASH_ALG_BLOCK_ONLY	0x01000000

/* Set this bit if final requires at least one byte. */
#define CRYPTO_AHASH_ALG_FINAL_NONZERO	0x02000000

struct shash_instance {
	void (*free)(struct shash_instance *inst);
	union {
		struct {
			char head[offsetof(struct shash_alg, base)];
			struct crypto_instance base;
		} s;
		struct shash_alg alg;
	};
};

/* The layout cmac_create() relies on: the instance's crypto_alg is the
 * shash_alg's, and the instance context starts where *inst ends. */
_Static_assert (offsetof(struct shash_instance, alg.base) ==
		offsetof(struct shash_instance, s.base.alg),
		"shim: shash_instance union must overlay alg.base on s.base.alg");
_Static_assert (offsetof(struct shash_instance, s.base.__ctx) ==
		sizeof(struct shash_instance),
		"shim: instance context must start at sizeof(struct shash_instance)");

static inline void *crypto_shash_ctx(struct crypto_shash *tfm)
{
	return tfm->base.__crt_ctx;
}

static inline unsigned int crypto_shash_blocksize(struct crypto_shash *tfm)
{
	return tfm->base.__crt_alg->cra_blocksize;
}

static inline void *shash_desc_ctx(struct shash_desc *desc)
{
	return desc->__ctx;
}

static inline struct crypto_instance *shash_crypto_instance(
	struct shash_instance *inst)
{
	return &inst->s.base;
}

static inline struct shash_instance *shash_instance(
	struct crypto_instance *inst)
{
	return container_of(inst, struct shash_instance, s.base);
}

static inline struct shash_instance *shash_alg_instance(
	struct crypto_shash *shash)
{
	return shash_instance(container_of(shash->base.__crt_alg,
					   struct crypto_instance, alg));
}

static inline void *shash_instance_ctx(struct shash_instance *inst)
{
	return shash_crypto_instance(inst)->__ctx;
}

/* ---- include/crypto/internal/cipher.h --------------------------------- */

struct crypto_cipher_spawn {
	struct crypto_spawn base;
};

/* ======================================================================
 * Everything below is the harness: the child cipher object and the hooks
 * that stand in for the crypto core.  cmac.c only ever holds pointers to a
 * struct crypto_cipher, so its layout is ours.
 * ====================================================================== */

#define HK_MAX_BLOCK	16

struct crypto_cipher {
	unsigned int blocksize;
	/* 0, or the error crypto_cipher_setkey() returns without keying */
	int setkey_err;
	int (*setkey)(struct crypto_cipher *c, const u8 *key,
		      unsigned int keylen);
	/* dst and src are distinct blocksize-byte buffers */
	void (*encrypt)(struct crypto_cipher *c, u8 *dst, const u8 *src);
	/* key schedule, owned by the cipher implementation */
	u8 ks[256];
	unsigned int ks_n;
	/* observations */
	unsigned long n_setkey;
	unsigned long n_encrypt;
};

struct cmac_hooks {
	/* inputs of cmac_create() */
	struct crypto_alg child_alg;	/* what the spawn resolves to */
	const char *child_name;		/* crypto_attr_alg_name() result */
	u32 attr_mask;			/* crypto_check_attr_type() mask */
	int attr_err;			/* nonzero: that call fails */
	int grab_err;
	int setname_err;
	int register_err;
	/* inputs of cmac_init_tfm() */
	struct crypto_cipher *spawn_cipher;
	int spawn_tfm_err;
	/* observations */
	int attr_calls, grab_calls, setname_calls, register_calls;
	int spawns_live;		/* grabbed and not yet dropped */
	int inst_frees;
	int ciphers_live;		/* spawned and not yet freed */
	u32 seen_attr_type, seen_grab_type, seen_grab_mask;
	struct shash_instance *registered;
	struct crypto_cipher *last_freed_cipher;
};

static struct cmac_hooks hk;

/* crypto/algapi.c crypto_check_attr_type(): 0 and the inherited mask, or
 * an error and *mask_ret untouched. */
static inline int crypto_check_attr_type(struct rtattr **tb, u32 type,
					 u32 *mask_ret)
{
	hk.attr_calls++;
	hk.seen_attr_type = type;
	if (hk.attr_err)
		return hk.attr_err;
	*mask_ret = hk.attr_mask;
	return 0;
}

/* crypto/algapi.c crypto_attr_alg_name(): the name, or an ERR_PTR. */
static inline const char *crypto_attr_alg_name(struct rtattr *rta)
{
	return hk.child_name;
}

/* crypto_grab_cipher() -> crypto/algapi.c crypto_grab_spawn(): an ERR_PTR
 * name is returned as its error; on success the spawn holds the algorithm
 * and the instance inherits the child's CRYPTO_ALG_INHERITED_FLAGS; on
 * failure the spawn is left untouched (alg == NULL). */
static inline int crypto_grab_cipher(struct crypto_cipher_spawn *spawn,
				     struct crypto_instance *inst,
				     const char *name, u32 type, u32 mask)
{
	hk.grab_calls++;
	if (!inst)
		hegel_fail("crypto_grab_spawn: WARN_ON_ONCE(inst == NULL)");
	if (IS_ERR(name))
		return PTR_ERR(name);
	hk.seen_grab_type = type;
	hk.seen_grab_mask = mask;
	if (hk.grab_err)
		return hk.grab_err;
	spawn->base.alg = &hk.child_alg;
	spawn->base.inst = inst;
	spawn->base.mask = mask;
	inst->alg.cra_flags |=
		(hk.child_alg.cra_flags & CRYPTO_ALG_INHERITED_FLAGS);
	hk.spawns_live++;
	return 0;
}

static inline struct crypto_alg *crypto_spawn_cipher_alg(
	struct crypto_cipher_spawn *spawn)
{
	return spawn->base.alg;
}

/* crypto/algapi.c crypto_drop_spawn(): a spawn that was never grabbed is
 * skipped. */
static inline void crypto_drop_spawn(struct crypto_spawn *spawn)
{
	if (!spawn->alg)
		return;
	hk.spawns_live--;
}

/* crypto/algapi.c __crypto_inst_setname() */
static inline int hk_inst_setname(struct crypto_instance *inst,
				  const char *name, struct crypto_alg *alg)
{
	hk.setname_calls++;
	if (hk.setname_err)
		return hk.setname_err;
	if (snprintf(inst->alg.cra_name, CRYPTO_MAX_ALG_NAME, "%s(%s)", name,
		     alg->cra_name) >= CRYPTO_MAX_ALG_NAME)
		return -ENAMETOOLONG;
	if (snprintf(inst->alg.cra_driver_name, CRYPTO_MAX_ALG_NAME, "%s(%s)",
		     name, alg->cra_driver_name) >= CRYPTO_MAX_ALG_NAME)
		return -ENAMETOOLONG;
	return 0;
}
#define crypto_inst_setname(inst, name, alg) hk_inst_setname(inst, name, alg)

/* crypto/shash.c shash_free_singlespawn_instance() */
static inline void shash_free_singlespawn_instance(struct shash_instance *inst)
{
	hk.inst_frees++;
	if (hk.registered == inst)
		hk.registered = NULL;
	crypto_drop_spawn(shash_instance_ctx(inst));
	kfree(inst);
}

/* crypto/shash.c shash_register_instance(): on success the crypto core
 * owns the instance (the harness frees it through inst->free). */
static inline int shash_register_instance(struct crypto_template *tmpl,
					  struct shash_instance *inst)
{
	hk.register_calls++;
	if (!inst->free)
		hegel_fail("shash_register_instance: WARN_ON(!inst->free)");
	if (hk.register_err)
		return hk.register_err;
	hk.registered = inst;
	return 0;
}

static inline int crypto_register_template(struct crypto_template *tmpl)
{
	return 0;
}

static inline void crypto_unregister_template(struct crypto_template *tmpl)
{
}

/* crypto_spawn_cipher(): a new child tfm, or an ERR_PTR. */
static inline struct crypto_cipher *crypto_spawn_cipher(
	struct crypto_cipher_spawn *spawn)
{
	if (hk.spawn_tfm_err)
		return ERR_PTR(hk.spawn_tfm_err);
	hk.ciphers_live++;
	return hk.spawn_cipher;
}

static inline void crypto_free_cipher(struct crypto_cipher *tfm)
{
	hk.ciphers_live--;
	hk.last_freed_cipher = tfm;
}

static inline int crypto_cipher_setkey(struct crypto_cipher *tfm,
				       const u8 *key, unsigned int keylen)
{
	tfm->n_setkey++;
	if (tfm->setkey_err)
		return tfm->setkey_err;
	return tfm->setkey(tfm, key, keylen);
}

/* One block in, one block out; dst may be src (cmac.c encrypts in place).
 * Reads exactly blocksize bytes of src and writes exactly blocksize bytes
 * of dst, so the sanitizer sees any short buffer. */
static inline void crypto_cipher_encrypt_one(struct crypto_cipher *tfm,
					     u8 *dst, const u8 *src)
{
	u8 in[HK_MAX_BLOCK], out[HK_MAX_BLOCK];

	tfm->n_encrypt++;
	memcpy(in, src, tfm->blocksize);
	tfm->encrypt(tfm, out, in);
	memcpy(dst, out, tfm->blocksize);
}

/* ---- include/crypto/utils.h ------------------------------------------- */

/* dst ^= src over exactly size bytes (lib/crypto/utils.c __crypto_xor) */
static inline void crypto_xor(u8 *dst, const u8 *src, unsigned int size)
{
	unsigned int i;

	for (i = 0; i < size; i++)
		dst[i] ^= src[i];
}

#endif /* HEGEL_CMAC_KAPI_H */
