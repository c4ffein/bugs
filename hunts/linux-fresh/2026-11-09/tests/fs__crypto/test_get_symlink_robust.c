/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * fs/crypto/hooks.c: fscrypt_get_symlink() on arbitrary on-disk contents.
 *
 * The on-disk symlink body comes from the (possibly corrupted or crafted)
 * filesystem image.  Properties, for 0..400-byte bodies with a drawn length
 * prefix, with and without the key:
 *  - the result is an ERR_PTR(-EUCLEAN) exactly when the model says the body
 *    is malformed (max_size < 3, prefix 0, prefix + 2 > max_size, a
 *    ciphertext shorter than 16 that is not "." / "..", or a decryption whose
 *    first byte is NUL), never another error;
 *  - otherwise a NUL-terminated string, base64url when keyless;
 *  - no read past max_size and no write past the presented-name buffer (ASan).
 */
#include "harness.h"

static void test_get_symlink_robust(hegel_testcase *tc)
{
	union fscrypt_policy pol;
	u8 nonce[FSCRYPT_FILE_NONCE_SIZE] = { 4 };
	struct kt_inode *link;
	unsigned int max_size, clen;
	u8 *body;
	bool key, dot, malformed;
	const char *got;
	int i;
	char note[128];
	DEFINE_DELAYED_CALL(done);

	kt_setup(false, false);
	kt_draw_simple_policy(tc, &pol);
	key = hegel_draw_bool(tc);
	link = kt_encrypted_inode(&pol, S_IFLNK | 0777, 7, nonce, key);

	max_size = (unsigned int)hegel_draw_int(tc, 0, 400);
	body = hegel_alloc(tc, max_size ? max_size : 1);
	hegel_draw_bytes(tc, max_size, max_size, body, max_size);
	if (max_size >= 2 && hegel_draw_bool(tc)) {
		/* mostly-consistent prefix: around max_size - 2 */
		int l = (int)max_size - 2 + hegel_draw_int(tc, -3, 3);

		if (l < 0)
			l = 0;
		body[0] = (u8)l;
		body[1] = (u8)(l >> 8);
	}
	clen = max_size >= 2 ? (unsigned int)(body[0] | body[1] << 8) : 0;
	snprintf(note, sizeof(note), "max_size=%u prefix=%u key=%d", max_size, clen, key);
	hegel_note(tc, note);

	got = fscrypt_get_symlink(&link->vfs, body, max_size, &done);

	malformed = max_size < 3 || clen == 0 || clen + 2 > max_size;
	dot = !malformed && name_is_dot_dotdot(body + 2, clen);
	if (!malformed && !dot && clen < 16)
		malformed = true;
	if (malformed) {
		HEGEL_ASSERT(IS_ERR(got) && PTR_ERR(got) == -EUCLEAN,
			     "malformed body accepted or wrong error (%ld)",
			     IS_ERR(got) ? PTR_ERR(got) : 0L);
		return;
	}
	if (IS_ERR(got)) {
		/* the only other legitimate refusal: decrypted to an empty string */
		HEGEL_ASSERT(key && PTR_ERR(got) == -EUCLEAN,
			     "well-formed body refused: %ld (key=%d)", PTR_ERR(got), key);
		return;
	}
	HEGEL_ASSERT(strlen(got) >= 1, "empty symlink target returned");
	if (!key && !dot)
		for (i = 0; got[i]; i++)
			HEGEL_ASSERT(kt_is_b64url((unsigned char)got[i]),
				     "illegal char 0x%02x in no-key target", (unsigned char)got[i]);
	if (key)
		HEGEL_ASSERT(strlen(got) <= clen, "decrypted target longer than the ciphertext");
	do_delayed_call(&done);
}

int main(void)
{
	hegel_run_test_n(test_get_symlink_robust, 2000);
	return 0;
}
