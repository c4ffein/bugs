/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * fs/crypto/fname.c: the no-key name round trip.
 *
 * Without the key, readdir shows each on-disk (ciphertext) name through
 * fscrypt_fname_disk_to_usr() as a base64url "no-key name"; a later lookup of
 * that string goes through fscrypt_setup_filename(lookup=1) and
 * fscrypt_match_name().  The struct fscrypt_nokey_name comment promises:
 * every no-key name is legal (base64url, <= NAME_MAX), finds its directory
 * entry again (match_name true on the original ciphertext, dirhash
 * recovered), and is unambiguous (another ciphertext does not match, short of
 * a SHA-256 collision).  Ciphertext lengths 16..255 cover both the "full
 * ciphertext" (<= 149 bytes) and the "SHA-256 abbreviated" forms.
 */
#include "harness.h"

static void test_nokey_roundtrip(hegel_testcase *tc)
{
	union fscrypt_policy pol;
	u8 nonce[FSCRYPT_FILE_NONCE_SIZE] = { 1, 2, 3 };
	struct kt_inode *dir;
	struct fscrypt_str iname, oname;
	struct fscrypt_name fname;
	struct qstr q;
	u8 *ct, *ct2;
	int clen, i, ret, pos;
	u32 hash, minor;
	size_t expect_size;
	char note[160];

	kt_setup(false, false);
	kt_draw_simple_policy(tc, &pol);
	dir = kt_encrypted_inode(&pol, S_IFDIR | 0755, 2, nonce, false);

	clen = hegel_draw_int(tc, 16, NAME_MAX);
	ct = hegel_alloc(tc, clen + 1);
	hegel_draw_bytes(tc, clen, clen, ct, clen);
	hash = (u32)hegel_draw_u64(tc, 0, UINT32_MAX);
	minor = (u32)hegel_draw_u64(tc, 0, UINT32_MAX);
	snprintf(note, sizeof(note), "ciphertext len=%d hash=%08x minor=%08x", clen, hash, minor);
	hegel_note(tc, note);

	iname.name = ct;
	iname.len = clen;
	ret = fscrypt_fname_alloc_buffer(clen, &oname);
	HEGEL_ASSERT(ret == 0, "alloc_buffer: %d", ret);
	ret = fscrypt_fname_disk_to_usr(&dir->vfs, hash, minor, &iname, &oname);
	HEGEL_ASSERT(ret == 0, "disk_to_usr without key: %d", ret);

	expect_size = clen <= 149 ? 8 + (size_t)clen : FSCRYPT_NOKEY_NAME_MAX;
	HEGEL_ASSERT(oname.len == BASE64_CHARS(expect_size),
		     "no-key name length %u, expected %zu", oname.len,
		     (size_t)BASE64_CHARS(expect_size));
	HEGEL_ASSERT(oname.len <= NAME_MAX, "no-key name longer than NAME_MAX: %u", oname.len);
	for (i = 0; i < (int)oname.len; i++)
		HEGEL_ASSERT(kt_is_b64url(oname.name[i]), "illegal char 0x%02x at %d",
			     oname.name[i], i);

	/* creating without the key is refused */
	q.name = oname.name;
	q.len = oname.len;
	ret = fscrypt_setup_filename(&dir->vfs, &q, 0, &fname);
	HEGEL_ASSERT(ret == -ENOKEY, "setup_filename(lookup=0) without key: %d", ret);

	/* looking it up finds the entry again */
	ret = fscrypt_setup_filename(&dir->vfs, &q, 1, &fname);
	HEGEL_ASSERT(ret == 0, "setup_filename(lookup=1) on our own no-key name: %d", ret);
	HEGEL_ASSERT(fname.is_nokey_name, "not flagged as a no-key name");
	HEGEL_ASSERT(fname.hash == hash && fname.minor_hash == minor,
		     "dirhash %08x/%08x came back as %08x/%08x", hash, minor,
		     fname.hash, fname.minor_hash);
	if (clen <= 149)
		HEGEL_ASSERT(fname.disk_name.name && fname.disk_name.len == (u32)clen &&
			     !memcmp(fname.disk_name.name, ct, clen),
			     "full ciphertext not recovered (len %u)", fname.disk_name.len);
	else
		HEGEL_ASSERT(fname.disk_name.name == NULL, "abbreviated name has a disk_name");
	HEGEL_ASSERT(fscrypt_match_name(&fname, ct, clen), "no-key name does not match its entry");

	/* ...and not another one */
	ct2 = hegel_alloc(tc, NAME_MAX + 1);
	memcpy(ct2, ct, clen);
	pos = hegel_draw_int(tc, 0, clen - 1);
	ct2[pos] ^= (u8)hegel_draw_int(tc, 1, 255);
	HEGEL_ASSERT(!fscrypt_match_name(&fname, ct2, clen),
		     "no-key name matches a different entry (byte %d changed)", pos);
	if (clen < NAME_MAX) {
		memcpy(ct2, ct, clen);
		ct2[clen] = (u8)hegel_draw_int(tc, 0, 255);
		HEGEL_ASSERT(!fscrypt_match_name(&fname, ct2, clen + 1),
			     "no-key name matches an entry one byte longer");
	}
	if (clen > 16)
		HEGEL_ASSERT(!fscrypt_match_name(&fname, ct, clen - 1),
			     "no-key name matches an entry one byte shorter");

	fscrypt_free_filename(&fname);
	fscrypt_fname_free_buffer(&oname);
}

int main(void)
{
	hegel_run_test_n(test_nokey_roundtrip, 1000);
	return 0;
}
