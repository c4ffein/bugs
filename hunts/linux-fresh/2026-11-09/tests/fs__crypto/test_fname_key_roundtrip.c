/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * fs/crypto/fname.c: plaintext name -> on-disk name -> plaintext, with the key.
 *
 * fscrypt_setup_filename(dir with key) pads the name with NULs to the size
 * __fscrypt_fname_encrypted_size() gives and encrypts it; readdir then
 * decrypts it with fscrypt_fname_disk_to_usr(), which recovers the length
 * with strnlen().  Property: every legal filename (1..NAME_MAX bytes, no NUL,
 * no '/', not "." or "..") survives the trip byte for byte, the on-disk name
 * has the padded size, encryption is deterministic (a second lookup gives the
 * same on-disk name, which is what lets lookups find entries), and names
 * longer than NAME_MAX are refused with -ENAMETOOLONG.  The cipher is the
 * harness's toy (kshim.h), which also checks fscrypt never hands it a buffer
 * shorter than the length it asks to process.
 */
#include "harness.h"

static void test_key_roundtrip(hegel_testcase *tc)
{
	union fscrypt_policy pol;
	u8 nonce[FSCRYPT_FILE_NONCE_SIZE];
	struct kt_inode *dir;
	struct fscrypt_name fname, fname2;
	struct fscrypt_str oname;
	struct qstr q;
	unsigned char *name;
	int len, i, ret, pad;
	u32 expect;
	char note[96];

	kt_setup(false, false);
	kt_draw_simple_policy(tc, &pol);
	hegel_draw_bytes(tc, sizeof(nonce), sizeof(nonce), nonce, sizeof(nonce));
	dir = kt_encrypted_inode(&pol, S_IFDIR | 0755, 2, nonce, true);
	pad = 4 << (fscrypt_policy_flags(&pol) & FSCRYPT_POLICY_FLAGS_PAD_MASK);

	len = hegel_draw_int(tc, 1, NAME_MAX + 8);
	name = hegel_alloc(tc, len + 1);
	hegel_draw_bytes(tc, len, len, name, len);
	for (i = 0; i < len; i++)
		if (name[i] == 0 || name[i] == '/')
			name[i] = 'a' + (name[i] & 7);
	hegel_assume(tc, !name_is_dot_dotdot(name, len));
	snprintf(note, sizeof(note), "name len=%d pad=%d version=%u", len, pad, pol.version);
	hegel_note(tc, note);

	q.name = name;
	q.len = len;
	ret = fscrypt_setup_filename(&dir->vfs, &q, 0, &fname);
	if (len > NAME_MAX) {
		HEGEL_ASSERT(ret == -ENAMETOOLONG, "name of %d bytes: %d", len, ret);
		return;
	}
	HEGEL_ASSERT(ret == 0, "setup_filename with key: %d", ret);
	HEGEL_ASSERT(!fname.is_nokey_name, "flagged no-key with the key present");
	HEGEL_ASSERT(__fscrypt_fname_encrypted_size(&pol, len, NAME_MAX, &expect),
		     "encrypted_size refused a %d-byte name", len);
	HEGEL_ASSERT(fname.disk_name.len == expect, "on-disk length %u, expected %u",
		     fname.disk_name.len, expect);
	HEGEL_ASSERT(fname.disk_name.len >= (u32)len && fname.disk_name.len <= NAME_MAX,
		     "on-disk length %u out of [%d, NAME_MAX]", fname.disk_name.len, len);
	HEGEL_ASSERT(fscrypt_match_name(&fname, fname.disk_name.name, fname.disk_name.len),
		     "name does not match its own on-disk form");

	ret = fscrypt_setup_filename(&dir->vfs, &q, 1, &fname2);
	HEGEL_ASSERT(ret == 0, "second setup_filename: %d", ret);
	HEGEL_ASSERT(fname2.disk_name.len == fname.disk_name.len &&
		     !memcmp(fname2.disk_name.name, fname.disk_name.name, fname.disk_name.len),
		     "encryption is not deterministic: lookups would miss");
	fscrypt_free_filename(&fname2);

	ret = fscrypt_fname_alloc_buffer(NAME_MAX, &oname);
	HEGEL_ASSERT(ret == 0, "alloc_buffer: %d", ret);
	ret = fscrypt_fname_disk_to_usr(&dir->vfs, 0, 0, &fname.disk_name, &oname);
	HEGEL_ASSERT(ret == 0, "disk_to_usr with key: %d", ret);
	HEGEL_ASSERT(oname.len == (u32)len, "decrypted length %u, original %d", oname.len, len);
	HEGEL_ASSERT(!memcmp(oname.name, name, len), "decrypted name differs from the original");

	fscrypt_fname_free_buffer(&oname);
	fscrypt_free_filename(&fname);
}

/* "." and ".." are never encrypted, in either direction. */
static void test_dot_dotdot(hegel_testcase *tc)
{
	union fscrypt_policy pol;
	u8 nonce[FSCRYPT_FILE_NONCE_SIZE] = { 0 };
	struct kt_inode *dir;
	struct fscrypt_name fname;
	struct fscrypt_str iname, oname;
	struct qstr q;
	int len = hegel_draw_int(tc, 1, 2);
	bool key = hegel_draw_bool(tc);
	unsigned char dots[3] = "..";
	int ret;

	kt_setup(false, false);
	kt_draw_simple_policy(tc, &pol);
	dir = kt_encrypted_inode(&pol, S_IFDIR | 0755, 2, nonce, key);
	q.name = dots;
	q.len = len;
	ret = fscrypt_setup_filename(&dir->vfs, &q, 1, &fname);
	HEGEL_ASSERT(ret == 0 && fname.disk_name.name == dots && fname.disk_name.len == (u32)len,
		     "setup_filename on a dot entry: %d", ret);
	fscrypt_free_filename(&fname);

	iname.name = dots;
	iname.len = len;
	ret = fscrypt_fname_alloc_buffer(NAME_MAX, &oname);
	HEGEL_ASSERT(ret == 0, "alloc_buffer: %d", ret);
	memset(oname.name, 'X', oname.len);
	ret = fscrypt_fname_disk_to_usr(&dir->vfs, 0, 0, &iname, &oname);
	HEGEL_ASSERT(ret == 0 && oname.len == (u32)len && !memcmp(oname.name, dots, len),
		     "disk_to_usr on a dot entry: %d, len %u", ret, oname.len);
	fscrypt_fname_free_buffer(&oname);
}

int main(void)
{
	int fails = 0;

	fails += hegel_run_test_result_n(test_key_roundtrip, 1000);
	fails += hegel_run_test_result_n(test_dot_dotdot, 100);
	return fails ? 1 : 0;
}
