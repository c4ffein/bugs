/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * harness.h — compiles fs/crypto/{crypto,fname,policy,hooks}.c and
 * lib/base64.c straight from the kernel checkout (by #include, so their
 * static helpers are reachable), and provides what they call from the files
 * that are NOT compiled here (keysetup.c, keyring.c): a model of key setup
 * driven by per-inode test state.
 *
 * Include this first, and only this, from each test file.
 */
#ifndef FSCRYPT_HARNESS_H
#define FSCRYPT_HARNESS_H

#include <kshim.h>

#include <lib/base64.c>
#include <fs/crypto/crypto.c>
#include <fs/crypto/fname.c>
#include <fs/crypto/policy.c>
#include <fs/crypto/hooks.c>

/* ------------------------------------------------------------------ */
/* SHA-256 (FIPS 180-4), written for the harness                       */
/* ------------------------------------------------------------------ */
static const u32 kt_sha_k[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1,
	0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
	0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786,
	0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
	0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
	0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
	0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a,
	0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
	0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

#define KT_ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void kt_sha256_block(u32 h[8], const u8 b[64])
{
	u32 w[64], a, bb, c, d, e, f, g, hh, t1, t2;
	int i;

	for (i = 0; i < 16; i++)
		w[i] = (u32)b[4 * i] << 24 | (u32)b[4 * i + 1] << 16 |
		       (u32)b[4 * i + 2] << 8 | (u32)b[4 * i + 3];
	for (i = 16; i < 64; i++) {
		u32 s0 = KT_ROR(w[i - 15], 7) ^ KT_ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
		u32 s1 = KT_ROR(w[i - 2], 17) ^ KT_ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);

		w[i] = w[i - 16] + s0 + w[i - 7] + s1;
	}
	a = h[0]; bb = h[1]; c = h[2]; d = h[3];
	e = h[4]; f = h[5]; g = h[6]; hh = h[7];
	for (i = 0; i < 64; i++) {
		u32 S1 = KT_ROR(e, 6) ^ KT_ROR(e, 11) ^ KT_ROR(e, 25);
		u32 ch = (e & f) ^ (~e & g);
		u32 S0 = KT_ROR(a, 2) ^ KT_ROR(a, 13) ^ KT_ROR(a, 22);
		u32 mj = (a & bb) ^ (a & c) ^ (bb & c);

		t1 = hh + S1 + ch + kt_sha_k[i] + w[i];
		t2 = S0 + mj;
		hh = g; g = f; f = e; e = d + t1;
		d = c; c = bb; bb = a; a = t1 + t2;
	}
	h[0] += a; h[1] += bb; h[2] += c; h[3] += d;
	h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

void sha256(const u8 *data, size_t len, u8 out[SHA256_DIGEST_SIZE])
{
	u32 h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
		     0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
	u8 block[64];
	size_t i, rem;
	u64 bits = (u64)len * 8;

	for (i = 0; i + 64 <= len; i += 64)
		kt_sha256_block(h, data + i);
	rem = len - i;
	memset(block, 0, sizeof(block));
	if (rem)
		memcpy(block, data + i, rem);
	block[rem] = 0x80;
	if (rem >= 56) {
		kt_sha256_block(h, block);
		memset(block, 0, sizeof(block));
	}
	for (i = 0; i < 8; i++)
		block[63 - i] = (u8)(bits >> (8 * i));
	kt_sha256_block(h, block);
	for (i = 0; i < 8; i++) {
		out[4 * i] = (u8)(h[i] >> 24);
		out[4 * i + 1] = (u8)(h[i] >> 16);
		out[4 * i + 2] = (u8)(h[i] >> 8);
		out[4 * i + 3] = (u8)h[i];
	}
}

/* siphash stand-in (FNV-1a over key and data): only fscrypt_fname_siphash
 * uses it, and no property here depends on its cryptographic strength. */
u64 siphash(const void *data, size_t len, const siphash_key_t *key)
{
	const u8 *p = data;
	u64 h = 0xcbf29ce484222325ull ^ key->key[0] ^ (key->key[1] << 1);
	size_t i;

	for (i = 0; i < len; i++) {
		h ^= p[i];
		h *= 0x100000001b3ull;
	}
	return h;
}

/* ------------------------------------------------------------------ */
/* toy skcipher (see kshim.h)                                          */
/* ------------------------------------------------------------------ */
int kshim_toy_crypt(struct skcipher_request *req, bool enc)
{
	unsigned int n = req->cryptlen, i;
	const u8 *k = req->tfm->key;
	const u8 *iv = req->iv;		/* always a union fscrypt_iv: 32 bytes */
	u64 ivh = 0xcbf29ce484222325ull;
	u8 prev;

	if (n < 16)
		return -EINVAL;		/* CTS-like modes need a full block */
	if (n > req->src->length || n > req->dst->length) {
		hegel_fail("toy skcipher: cryptlen exceeds a scatterlist (fscrypt passed a short buffer)");
		return -EINVAL;
	}
	for (i = 0; i < 32; i++) {	/* every IV byte reaches every output byte */
		ivh ^= iv[i];
		ivh *= 0x100000001b3ull;
	}
	prev = (u8)(ivh >> 56);
	for (i = 0; i < n; i++) {
		u8 s = req->src->buf[i];
		u8 mask = k[i & 31] ^ (u8)(ivh >> ((i & 7) * 8)) ^ (u8)(i * 167u);
		u8 d;

		if (enc) {
			d = (u8)((s ^ mask) + prev);
			prev = d;
		} else {
			d = (u8)((u8)(s - prev) ^ mask);
			prev = s;
		}
		req->dst->buf[i] = d;
	}
	return 0;
}

/* ------------------------------------------------------------------ */
/* keysetup.c / keyring.c stand-ins                                    */
/* ------------------------------------------------------------------ */

/* Only friendly_name and ivsize matter to the compiled code (policy.c's
 * supported_direct_key_modes); ivsizes as documented for each mode. */
struct fscrypt_mode fscrypt_modes[] = {
	[FSCRYPT_MODE_AES_256_XTS] = { .friendly_name = "AES-256-XTS", .keysize = 64, .ivsize = 16 },
	[FSCRYPT_MODE_AES_256_CTS] = { .friendly_name = "AES-256-CBC-CTS", .keysize = 32, .ivsize = 16 },
	[FSCRYPT_MODE_AES_128_CBC] = { .friendly_name = "AES-128-CBC-ESSIV", .keysize = 16, .ivsize = 16 },
	[FSCRYPT_MODE_AES_128_CTS] = { .friendly_name = "AES-128-CBC-CTS", .keysize = 16, .ivsize = 16 },
	[FSCRYPT_MODE_SM4_XTS] = { .friendly_name = "SM4-XTS", .keysize = 32, .ivsize = 16 },
	[FSCRYPT_MODE_SM4_CTS] = { .friendly_name = "SM4-CBC-CTS", .keysize = 16, .ivsize = 16 },
	[FSCRYPT_MODE_ADIANTUM] = { .friendly_name = "Adiantum", .keysize = 32, .ivsize = 32 },
	[FSCRYPT_MODE_AES_256_HCTR2] = { .friendly_name = "AES-256-HCTR2", .keysize = 32, .ivsize = 32 },
};

struct kt_inode {
	struct inode vfs;		/* must stay first */
	struct fscrypt_inode_info *ci;	/* s_cop->inode_info_offs points here */
	u8 ctx[64];
	int ctx_len;			/* < 0: get_context returns this */
	bool key_present;		/* is the master key "in the keyring"? */
	int setup_err;			/* error key setup returns, if any */
};
#define KT(i) ((struct kt_inode *)(i))

static struct fscrypt_operations kt_cop;
static struct super_block kt_sb;
static bool kt_stable_inodes = true;
static bool kt_dir_empty = true;
static int kt_verify_key_err;
static const union fscrypt_policy *kt_dummy_policy;
static int kt_set_context_calls;

static int kt_get_context(struct inode *inode, void *ctx, size_t len)
{
	struct kt_inode *ki = KT(inode);

	if (ki->ctx_len < 0)
		return ki->ctx_len;
	if ((size_t)ki->ctx_len > len)
		return -ERANGE;
	memcpy(ctx, ki->ctx, ki->ctx_len);
	return ki->ctx_len;
}

static int kt_set_context(struct inode *inode, const void *ctx, size_t len, void *fs_data)
{
	struct kt_inode *ki = KT(inode);

	(void)fs_data;
	kt_set_context_calls++;
	HEGEL_ASSERT(len <= FSCRYPT_SET_CONTEXT_MAX_SIZE,
		     "set_context called with len %zu > FSCRYPT_SET_CONTEXT_MAX_SIZE", len);
	memcpy(ki->ctx, ctx, len);
	ki->ctx_len = (int)len;
	inode->i_flags |= S_ENCRYPTED;
	return 0;
}

static bool kt_empty_dir_fn(struct inode *inode) { (void)inode; return kt_dir_empty; }
static bool kt_has_stable_inodes(struct super_block *sb) { (void)sb; return kt_stable_inodes; }
static const union fscrypt_policy *kt_get_dummy_policy(struct super_block *sb)
{
	(void)sb;
	return kt_dummy_policy;
}

/* Reset the fake filesystem.  Call at the start of every test case. */
static void kt_setup(bool has_32bit_inodes, bool subblock_du)
{
	memset(&kt_cop, 0, sizeof(kt_cop));
	kt_cop.inode_info_offs = offsetof(struct kt_inode, ci);
	kt_cop.is_block_based = 1;
	kt_cop.has_32bit_inodes = has_32bit_inodes;
	kt_cop.supports_subblock_data_units = subblock_du;
	kt_cop.get_context = kt_get_context;
	kt_cop.set_context = kt_set_context;
	kt_cop.get_dummy_policy = kt_get_dummy_policy;
	kt_cop.empty_dir = kt_empty_dir_fn;
	kt_cop.has_stable_inodes = kt_has_stable_inodes;
	memset(&kt_sb, 0, sizeof(kt_sb));
	kt_sb.s_cop = &kt_cop;
	kt_sb.s_maxbytes = (loff_t)1 << 44;	/* 16 TiB, 4K blocks: 32-bit DUNs */
	kt_sb.s_blocksize = 4096;
	kt_sb.s_blocksize_bits = 12;
	strcpy(kt_sb.s_id, "hegelfs");
	kt_stable_inodes = true;
	kt_dir_empty = true;
	kt_verify_key_err = 0;
	kt_dummy_policy = NULL;
	kt_set_context_calls = 0;
}

static struct kt_inode *kt_inode_new(umode_t mode, u64 ino)
{
	struct kt_inode *ki = calloc(1, sizeof(*ki));

	if (!ki)
		abort();
	ki->vfs.i_mode = mode;
	ki->vfs.i_ino = ino;
	ki->vfs.i_blkbits = 12;
	ki->vfs.i_sb = &kt_sb;
	ki->ctx_len = -ENODATA;
	return ki;
}

/* key derivation model: the same master key + nonce always gives the same
 * per-file key; DIRECT_KEY policies ignore the nonce, as the real ones do. */
static void kt_derive_key(u8 out[32], const union fscrypt_policy *pol, const u8 *nonce)
{
	u8 buf[64];
	struct fscrypt_key_specifier spec;
	size_t n = 0;

	memset(&spec, 0, sizeof(spec));
	memset(buf, 0, sizeof(buf));
	if (fscrypt_policy_to_key_spec(pol, &spec) == 0) {
		memcpy(buf, spec.u.__reserved, 32);
		n = 32;
	}
	if (!(fscrypt_policy_flags(pol) & FSCRYPT_POLICY_FLAG_DIRECT_KEY)) {
		memcpy(buf + n, nonce, FSCRYPT_FILE_NONCE_SIZE);
		n += FSCRYPT_FILE_NONCE_SIZE;
	}
	sha256(buf, n, out);
}

static struct fscrypt_inode_info *kt_make_ci(struct kt_inode *ki,
					     const union fscrypt_policy *pol,
					     const u8 *nonce)
{
	struct fscrypt_inode_info *ci = calloc(1, sizeof(*ci));
	struct crypto_sync_skcipher *tfm = calloc(1, sizeof(*tfm));

	if (!ci || !tfm)
		abort();
	ci->ci_policy = *pol;
	ci->ci_inode = &ki->vfs;
	memcpy(ci->ci_nonce, nonce, FSCRYPT_FILE_NONCE_SIZE);
	kt_derive_key(tfm->key, pol, nonce);
	ci->ci_enc_key.tfm = tfm;
	ci->ci_data_unit_bits = fscrypt_policy_du_bits(pol, &ki->vfs);
	ci->ci_hashed_ino = (u32)(ki->vfs.i_ino * 0x9e3779b1u);
	ci->ci_mode = &fscrypt_modes[S_ISREG(ki->vfs.i_mode) ?
				     fscrypt_policy_contents_mode(pol) :
				     fscrypt_policy_fnames_mode(pol)];
	ki->ci = ci;
	return ci;
}

/* Mirrors keysetup.c's fscrypt_get_encryption_info() contract: 0 when the key
 * got set up or is simply unavailable; errors for bad contexts unless
 * allow_unsupported. */
int fscrypt_get_encryption_info(struct inode *inode, bool allow_unsupported)
{
	struct kt_inode *ki = KT(inode);
	union fscrypt_context ctx;
	union fscrypt_policy policy;
	int res;

	if (fscrypt_has_encryption_key(inode))
		return 0;
	res = kt_get_context(inode, &ctx, sizeof(ctx));
	if (res < 0) {
		if (res == -ERANGE && allow_unsupported)
			return 0;
		return res;
	}
	res = fscrypt_policy_from_context(&policy, &ctx, res);
	if (res)
		return allow_unsupported ? 0 : res;
	if (!fscrypt_supported_policy(&policy, inode))
		return allow_unsupported ? 0 : -EINVAL;
	if (ki->setup_err)
		return ki->setup_err;
	if (!ki->key_present)
		return 0;			/* -ENOKEY is reported as 0 */
	kt_make_ci(ki, &policy, fscrypt_context_nonce(&ctx));
	return 0;
}

int fscrypt_verify_key_added(struct super_block *sb,
			     const u8 identifier[FSCRYPT_KEY_IDENTIFIER_SIZE])
{
	(void)sb; (void)identifier;
	return kt_verify_key_err;
}

void fscrypt_get_test_dummy_key_identifier(u8 key_identifier[FSCRYPT_KEY_IDENTIFIER_SIZE])
{
	int i;

	for (i = 0; i < FSCRYPT_KEY_IDENTIFIER_SIZE; i++)
		key_identifier[i] = (u8)(0xd0 + i);
}

void fscrypt_hash_inode_number(struct fscrypt_inode_info *ci,
			       const struct fscrypt_master_key *mk)
{
	(void)mk;
	ci->ci_hashed_ino = (u32)(ci->ci_inode->i_ino * 0x9e3779b1u);
}

void fscrypt_derive_dirhash_key(struct fscrypt_inode_info *ci,
				const struct fscrypt_master_key *mk)
{
	(void)mk;
	memset(&ci->ci_dirhash_key, 0x11, sizeof(ci->ci_dirhash_key));
	ci->ci_dirhash_key_initialized = 1;
}

void fscrypt_init_keyring(void) { }

/* ------------------------------------------------------------------ */
/* generators                                                           */
/* ------------------------------------------------------------------ */

static const u8 kt_valid_v1_pairs[][2] = {
	{ FSCRYPT_MODE_AES_256_XTS, FSCRYPT_MODE_AES_256_CTS },
	{ FSCRYPT_MODE_AES_128_CBC, FSCRYPT_MODE_AES_128_CTS },
	{ FSCRYPT_MODE_ADIANTUM, FSCRYPT_MODE_ADIANTUM },
};
static const u8 kt_valid_v2_pairs[][2] = {
	{ FSCRYPT_MODE_AES_256_XTS, FSCRYPT_MODE_AES_256_CTS },
	{ FSCRYPT_MODE_AES_128_CBC, FSCRYPT_MODE_AES_128_CTS },
	{ FSCRYPT_MODE_ADIANTUM, FSCRYPT_MODE_ADIANTUM },
	{ FSCRYPT_MODE_AES_256_XTS, FSCRYPT_MODE_AES_256_HCTR2 },
	{ FSCRYPT_MODE_SM4_XTS, FSCRYPT_MODE_SM4_CTS },
};

/* A policy fscrypt_supported_policy() accepts on kt_sb with a 4K-block
 * inode, padding flags drawn; no IV_INO_LBLK / DIRECT_KEY flags (those
 * depend on the modes: see test_supported_policy_model.c). */
static void kt_draw_simple_policy(hegel_testcase *tc, union fscrypt_policy *pol)
{
	int v2 = hegel_draw_bool(tc);
	int pad = hegel_draw_int(tc, 0, 3);

	memset(pol, 0, sizeof(*pol));
	if (!v2) {
		int p = hegel_draw_int(tc, 0, 2);

		pol->v1.version = FSCRYPT_POLICY_V1;
		pol->v1.contents_encryption_mode = kt_valid_v1_pairs[p][0];
		pol->v1.filenames_encryption_mode = kt_valid_v1_pairs[p][1];
		pol->v1.flags = (u8)pad;
		hegel_draw_bytes(tc, FSCRYPT_KEY_DESCRIPTOR_SIZE, FSCRYPT_KEY_DESCRIPTOR_SIZE,
				 pol->v1.master_key_descriptor, FSCRYPT_KEY_DESCRIPTOR_SIZE);
	} else {
		int p = hegel_draw_int(tc, 0, 4);

		pol->v2.version = FSCRYPT_POLICY_V2;
		pol->v2.contents_encryption_mode = kt_valid_v2_pairs[p][0];
		pol->v2.filenames_encryption_mode = kt_valid_v2_pairs[p][1];
		pol->v2.flags = (u8)pad;
		hegel_draw_bytes(tc, FSCRYPT_KEY_IDENTIFIER_SIZE, FSCRYPT_KEY_IDENTIFIER_SIZE,
				 pol->v2.master_key_identifier, FSCRYPT_KEY_IDENTIFIER_SIZE);
	}
}

/* Make an encrypted inode carrying a context for @pol; with_key sets up its
 * key now (as an unlocked directory would have). */
static struct kt_inode *kt_encrypted_inode(const union fscrypt_policy *pol, umode_t mode,
					   u64 ino, const u8 nonce[FSCRYPT_FILE_NONCE_SIZE],
					   bool with_key)
{
	struct kt_inode *ki = kt_inode_new(mode, ino);
	union fscrypt_context ctx;
	int n = fscrypt_new_context(&ctx, pol, nonce);

	memcpy(ki->ctx, &ctx, n);
	ki->ctx_len = n;
	ki->vfs.i_flags |= S_ENCRYPTED;
	ki->key_present = with_key;
	if (with_key)
		kt_make_ci(ki, pol, nonce);
	return ki;
}

/* Is c a base64url character? */
static inline bool kt_is_b64url(unsigned char c)
{
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
	       (c >= '0' && c <= '9') || c == '-' || c == '_';
}

#endif /* FSCRYPT_HARNESS_H */
