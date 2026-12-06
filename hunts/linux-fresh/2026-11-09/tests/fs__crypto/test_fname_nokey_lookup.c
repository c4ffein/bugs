/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * fs/crypto/fname.c: lookups of arbitrary user strings in a locked directory.
 *
 * Any process can look up any name in an encrypted directory whose key is
 * absent; fscrypt_setup_filename(lookup=1) base64url-decodes it into a
 * fscrypt_nokey_name.  Properties, for strings of 0..300 bytes that are
 * mostly base64url with stray other bytes:
 *  - only 0 or -ENOENT come back, and no out-of-bounds access (ASan);
 *  - an accepted string decodes to 9..157 bytes, or exactly 189 (the
 *    abbreviated form), and disk_name points at the ciphertext part;
 *  - no-key names are canonical: when the decoded entry holds a full
 *    ciphertext that fscrypt itself could have produced (>= 16 bytes), encoding
 *    it again with fscrypt_fname_disk_to_usr() gives back exactly the string
 *    looked up.  Two different strings resolving to the same entry would let
 *    the dcache hold two no-key aliases of one file;
 *  - fscrypt_match_name() against arbitrary entries (0..255 bytes) never reads
 *    out of bounds and, with a full disk_name, is plain equality.
 */
#include "harness.h"

static const char kt_b64url[] =
	"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

static void test_nokey_lookup(hegel_testcase *tc)
{
	union fscrypt_policy pol;
	u8 nonce[FSCRYPT_FILE_NONCE_SIZE] = { 0 };
	struct kt_inode *dir;
	struct fscrypt_name fname;
	struct fscrypt_str oname;
	struct qstr q;
	unsigned char *s, *de;
	int len, i, ret, delen;
	bool m;
	char note[96];

	kt_setup(false, false);
	kt_draw_simple_policy(tc, &pol);
	dir = kt_encrypted_inode(&pol, S_IFDIR | 0755, 2, nonce, false);

	len = hegel_draw_int(tc, 0, 300);
	s = hegel_alloc(tc, len + 1);
	for (i = 0; i < len; i++) {
		int c = hegel_draw_int(tc, 0, 64);

		s[i] = c < 64 ? (unsigned char)kt_b64url[c] : (unsigned char)hegel_draw_int(tc, 1, 255);
	}
	snprintf(note, sizeof(note), "user name len=%d", len);
	hegel_note(tc, note);

	q.name = s;
	q.len = len;
	ret = fscrypt_setup_filename(&dir->vfs, &q, 1, &fname);
	if (name_is_dot_dotdot(s, len)) {
		HEGEL_ASSERT(ret == 0 && fname.disk_name.name == s, "dot entry: %d", ret);
		return;
	}
	HEGEL_ASSERT(ret == 0 || ret == -ENOENT, "setup_filename returned %d", ret);
	if (len > (int)FSCRYPT_NOKEY_NAME_MAX_ENCODED)
		HEGEL_ASSERT(ret == -ENOENT, "over-long no-key name accepted (%d bytes)", len);
	if (ret)
		return;

	HEGEL_ASSERT(fname.is_nokey_name, "not flagged no-key");
	HEGEL_ASSERT((fname.crypto_buf.len >= 9 && fname.crypto_buf.len <= 157) ||
		     fname.crypto_buf.len == FSCRYPT_NOKEY_NAME_MAX,
		     "decoded size %u accepted", fname.crypto_buf.len);
	if (fname.crypto_buf.len != FSCRYPT_NOKEY_NAME_MAX) {
		HEGEL_ASSERT(fname.disk_name.name == fname.crypto_buf.name + 8 &&
			     fname.disk_name.len == fname.crypto_buf.len - 8,
			     "disk_name does not cover the ciphertext part");
	} else {
		HEGEL_ASSERT(fname.disk_name.name == NULL, "abbreviated form has a disk_name");
	}

	/* canonical encoding */
	if (fname.disk_name.name && fname.disk_name.len >= 16) {
		ret = fscrypt_fname_alloc_buffer(NAME_MAX, &oname);
		HEGEL_ASSERT(ret == 0, "alloc_buffer: %d", ret);
		ret = fscrypt_fname_disk_to_usr(&dir->vfs, fname.hash, fname.minor_hash,
						&fname.disk_name, &oname);
		HEGEL_ASSERT(ret == 0, "re-encoding: %d", ret);
		HEGEL_ASSERT(oname.len == (u32)len && !memcmp(oname.name, s, len),
			     "no-key name not canonical: %d-byte lookup string re-encodes to %u bytes%s",
			     len, oname.len,
			     oname.len == (u32)len ? " (different bytes)" : "");
		fscrypt_fname_free_buffer(&oname);
	}

	/* matching against arbitrary entries */
	delen = hegel_draw_int(tc, 0, NAME_MAX);
	de = hegel_alloc(tc, delen + 1);
	hegel_draw_bytes(tc, delen, delen, de, delen);
	if (fname.disk_name.name && hegel_draw_bool(tc) && fname.disk_name.len <= NAME_MAX) {
		delen = fname.disk_name.len;
		de = hegel_alloc(tc, delen + 1);
		memcpy(de, fname.disk_name.name, delen);
	}
	m = fscrypt_match_name(&fname, de, delen);
	if (fname.disk_name.name)
		HEGEL_ASSERT(m == ((u32)delen == fname.disk_name.len &&
				   !memcmp(de, fname.disk_name.name, delen)),
			     "match_name(%d-byte entry) = %d disagrees with equality", delen, m);
	else if (delen <= 149)
		HEGEL_ASSERT(!m, "abbreviated no-key name matched a %d-byte entry", delen);

	fscrypt_free_filename(&fname);
}

int main(void)
{
	hegel_run_test_n(test_nokey_lookup, 2000);
	return 0;
}
