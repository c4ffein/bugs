/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * fs/crypto/policy.c + fscrypt_private.h: policy <-> on-disk context.
 *
 * 1. Round trip: for any v1/v2 policy (arbitrary modes, flags, key bytes; v2
 *    reserved bytes zero, as fscrypt_supported_policy() requires before a
 *    context is ever written), fscrypt_new_context() gives a context of the
 *    documented size (28 / 40) that fscrypt_context_is_valid() accepts, whose
 *    nonce is the one given, and fscrypt_policy_from_context() gives back a
 *    policy fscrypt_policies_equal() to the original, with the same key
 *    specifier.
 * 2. Robustness: fscrypt_policy_from_context() on arbitrary bytes and sizes
 *    (the context comes from an xattr on disk) returns 0 exactly for
 *    (version 1, size 28) and (version 2, size 40), leaves an all-zero policy
 *    on failure, and on success maps each field.
 */
#include "harness.h"

static void draw_any_policy(hegel_testcase *tc, union fscrypt_policy *pol)
{
	memset(pol, 0, sizeof(*pol));
	if (hegel_draw_bool(tc)) {
		pol->v1.version = FSCRYPT_POLICY_V1;
		pol->v1.contents_encryption_mode = (u8)hegel_draw_int(tc, 0, 255);
		pol->v1.filenames_encryption_mode = (u8)hegel_draw_int(tc, 0, 255);
		pol->v1.flags = (u8)hegel_draw_int(tc, 0, 255);
		hegel_draw_bytes(tc, 8, 8, pol->v1.master_key_descriptor, 8);
	} else {
		pol->v2.version = FSCRYPT_POLICY_V2;
		pol->v2.contents_encryption_mode = (u8)hegel_draw_int(tc, 0, 255);
		pol->v2.filenames_encryption_mode = (u8)hegel_draw_int(tc, 0, 255);
		pol->v2.flags = (u8)hegel_draw_int(tc, 0, 255);
		pol->v2.log2_data_unit_size = (u8)hegel_draw_int(tc, 0, 255);
		hegel_draw_bytes(tc, 16, 16, pol->v2.master_key_identifier, 16);
	}
}

static void test_context_roundtrip(hegel_testcase *tc)
{
	union fscrypt_policy pol, back;
	union fscrypt_context ctx;
	struct fscrypt_key_specifier s1, s2;
	u8 nonce[FSCRYPT_FILE_NONCE_SIZE];
	int n, ret;

	draw_any_policy(tc, &pol);
	hegel_draw_bytes(tc, sizeof(nonce), sizeof(nonce), nonce, sizeof(nonce));

	n = fscrypt_new_context(&ctx, &pol, nonce);
	HEGEL_ASSERT(n == (pol.version == FSCRYPT_POLICY_V1 ? 28 : 40),
		     "context size %d for policy version %u", n, pol.version);
	HEGEL_ASSERT(fscrypt_context_is_valid(&ctx, n), "fresh context not valid");
	HEGEL_ASSERT(!memcmp(fscrypt_context_nonce(&ctx), nonce, sizeof(nonce)), "nonce not stored");

	ret = fscrypt_policy_from_context(&back, &ctx, n);
	HEGEL_ASSERT(ret == 0, "policy_from_context on a fresh context: %d", ret);
	HEGEL_ASSERT(fscrypt_policies_equal(&pol, &back), "policy changed across the context");
	HEGEL_ASSERT(fscrypt_policy_size(&back) == fscrypt_policy_size(&pol), "policy size changed");

	memset(&s1, 0, sizeof(s1));
	memset(&s2, 0, sizeof(s2));
	HEGEL_ASSERT(fscrypt_policy_to_key_spec(&pol, &s1) == 0, "key_spec of policy");
	HEGEL_ASSERT(fscrypt_policy_to_key_spec(&back, &s2) == 0, "key_spec of round-tripped policy");
	HEGEL_ASSERT(!memcmp(&s1, &s2, sizeof(s1)), "key specifiers differ");
	HEGEL_ASSERT(master_key_spec_len(&s1) ==
		     (pol.version == FSCRYPT_POLICY_V1 ? FSCRYPT_KEY_DESCRIPTOR_SIZE :
		      FSCRYPT_KEY_IDENTIFIER_SIZE), "key spec length");
}

static void test_from_context_robust(hegel_testcase *tc)
{
	union fscrypt_context ctx;
	union fscrypt_policy pol;
	u8 raw[sizeof(ctx)];
	int size, ret;
	bool want;
	static const u8 zero[sizeof(union fscrypt_policy)];

	memset(raw, 0, sizeof(raw));
	hegel_draw_bytes(tc, 1, sizeof(raw), raw, sizeof(raw));
	raw[0] = (u8)hegel_draw_int(tc, 0, 4);	/* bias the version to the interesting ones */
	size = hegel_draw_int(tc, -4, (int)sizeof(ctx));
	memcpy(&ctx, raw, sizeof(ctx));
	memset(&pol, 0xa5, sizeof(pol));

	ret = fscrypt_policy_from_context(&pol, &ctx, size);
	want = (raw[0] == FSCRYPT_CONTEXT_V1 && size == 28) ||
	       (raw[0] == FSCRYPT_CONTEXT_V2 && size == 40);
	HEGEL_ASSERT((ret == 0) == want, "version %u size %d -> %d", raw[0], size, ret);
	if (!want) {
		HEGEL_ASSERT(ret == -EINVAL, "error %d", ret);
		HEGEL_ASSERT(!memcmp(&pol, zero, sizeof(pol)), "policy not cleared on failure");
		return;
	}
	if (raw[0] == FSCRYPT_CONTEXT_V1) {
		HEGEL_ASSERT(pol.version == FSCRYPT_POLICY_V1 &&
			     pol.v1.contents_encryption_mode == ctx.v1.contents_encryption_mode &&
			     pol.v1.filenames_encryption_mode == ctx.v1.filenames_encryption_mode &&
			     pol.v1.flags == ctx.v1.flags &&
			     !memcmp(pol.v1.master_key_descriptor, ctx.v1.master_key_descriptor, 8),
			     "v1 fields not mapped");
	} else {
		HEGEL_ASSERT(pol.version == FSCRYPT_POLICY_V2 &&
			     pol.v2.contents_encryption_mode == ctx.v2.contents_encryption_mode &&
			     pol.v2.filenames_encryption_mode == ctx.v2.filenames_encryption_mode &&
			     pol.v2.flags == ctx.v2.flags &&
			     pol.v2.log2_data_unit_size == ctx.v2.log2_data_unit_size &&
			     !memcmp(pol.v2.__reserved, ctx.v2.__reserved, 3) &&
			     !memcmp(pol.v2.master_key_identifier, ctx.v2.master_key_identifier, 16),
			     "v2 fields not mapped");
	}
}

int main(void)
{
	int fails = 0;

	fails += hegel_run_test_result_n(test_context_roundtrip, 1000);
	fails += hegel_run_test_result_n(test_from_context_robust, 1000);
	return fails ? 1 : 0;
}
