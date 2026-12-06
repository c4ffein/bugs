/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * fs/crypto/fname.c: __fscrypt_fname_encrypted_size() and
 * fscrypt_fname_encrypted_size().
 *
 * Contract (kernel-doc): false iff orig_len > max_len; otherwise the length
 * is orig_len padded with NULs to a multiple of the policy's padding
 * (4 << (flags & PAD_MASK)), at least FSCRYPT_FNAME_MIN_MSG_LEN (16), and
 * never more than max_len.  Checked against an independent model, plus the
 * inode wrapper agreeing with the policy-level function.
 */
#include "harness.h"

static u32 model_size(u32 orig, u32 max_len, int pad)
{
	u64 l = orig < 16 ? 16 : orig;

	l = (l + pad - 1) / pad * pad;
	return l < max_len ? (u32)l : max_len;
}

static void test_encrypted_size(hegel_testcase *tc)
{
	union fscrypt_policy pol;
	struct kt_inode *dir;
	u8 nonce[FSCRYPT_FILE_NONCE_SIZE] = { 0 };
	u32 orig, max_len, out = 0xdeadbeef, out2 = 0xdeadbeef;
	int pad;
	bool ok, ok2;
	char note[128];

	kt_setup(false, false);
	kt_draw_simple_policy(tc, &pol);
	pad = 4 << (fscrypt_policy_flags(&pol) & FSCRYPT_POLICY_FLAGS_PAD_MASK);
	max_len = (u32)hegel_draw_int(tc, 0, 4096);
	orig = (u32)hegel_draw_int(tc, 0, 4200);
	snprintf(note, sizeof(note), "orig=%u max_len=%u pad=%d version=%u",
		 orig, max_len, pad, pol.version);
	hegel_note(tc, note);

	ok = __fscrypt_fname_encrypted_size(&pol, orig, max_len, &out);
	HEGEL_ASSERT(ok == (orig <= max_len), "returned %d for orig %u max %u", ok, orig, max_len);
	if (!ok) {
		HEGEL_ASSERT(out == 0xdeadbeef, "wrote %u on failure", out);
		return;
	}
	HEGEL_ASSERT(out == model_size(orig, max_len, pad), "got %u, model %u",
		     out, model_size(orig, max_len, pad));
	HEGEL_ASSERT(out <= max_len, "encrypted length %u > max_len %u", out, max_len);
	HEGEL_ASSERT(out >= orig, "encrypted length %u < orig %u (would truncate)", out, orig);
	HEGEL_ASSERT(out % pad == 0 || out == max_len, "length %u neither padded nor max", out);

	dir = kt_encrypted_inode(&pol, S_IFDIR | 0755, 2, nonce, true);
	ok2 = fscrypt_fname_encrypted_size(&dir->vfs, orig, max_len, &out2);
	HEGEL_ASSERT(ok2 == ok && out2 == out, "inode wrapper disagrees: %d/%u vs %d/%u",
		     ok2, out2, ok, out);
}

int main(void)
{
	hegel_run_test_n(test_encrypted_size, 1000);
	return 0;
}
