/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * fs/crypto/hooks.c: encrypted symlink targets.
 *
 * fscrypt_prepare_symlink() sizes the on-disk target (le16 length prefix +
 * padded ciphertext + NUL) and checks it against the filesystem's max_len;
 * __fscrypt_encrypt_symlink() writes it; fscrypt_get_symlink() reads it back.
 * Properties:
 *  - prepare: 0 with disk_link->len <= max_len exactly when the target fits
 *    the model (len <= max_len - 3, padded size capped at max_len - 3),
 *    -ENAMETOOLONG otherwise;
 *  - with the key, get_symlink returns the original target byte for byte;
 *  - without the key, it returns a base64url no-key name of the predicted
 *    length, and fscrypt_symlink_getattr() reports st_size == strlen of what
 *    readlink would show;
 *  - an unencrypted directory just stores the target (len + 1 <= max_len).
 * max_len is drawn 19..4096 (block-sized buffers, as in-tree filesystems pass).
 */
#include "harness.h"

static const u8 *kt_link_disk;
static unsigned int kt_link_disk_len;

static const char *kt_get_link(struct dentry *dentry, struct inode *inode,
			       struct delayed_call *done)
{
	(void)dentry;
	return fscrypt_get_symlink(inode, kt_link_disk, kt_link_disk_len, done);
}
static const struct inode_operations kt_symlink_iops = { .get_link = kt_get_link };

static u32 model_size(u32 orig, u32 max_len, int pad)
{
	u64 l = orig < 16 ? 16 : orig;

	l = (l + pad - 1) / pad * pad;
	return l < max_len ? (u32)l : max_len;
}

static void test_symlink(hegel_testcase *tc)
{
	union fscrypt_policy pol;
	u8 nonce[FSCRYPT_FILE_NONCE_SIZE] = { 9 }, nonce2[FSCRYPT_FILE_NONCE_SIZE];
	struct kt_inode *dir, *link, *link2;
	struct fscrypt_str disk_link;
	char *target;
	unsigned int max_len;
	int len, i, ret, pad;
	bool fits;
	u32 clen;
	const char *got;
	char note[128];

	kt_setup(false, false);
	kt_draw_simple_policy(tc, &pol);
	pad = 4 << (fscrypt_policy_flags(&pol) & FSCRYPT_POLICY_FLAGS_PAD_MASK);
	hegel_draw_bytes(tc, sizeof(nonce2), sizeof(nonce2), nonce2, sizeof(nonce2));
	/* >= 19: below that the padded ciphertext would be < 16 bytes, which
	 * prepare_symlink accepts but no fscrypt filenames mode can encrypt
	 * (noted in the wiki; no in-tree filesystem passes such a max_len). */
	max_len = (unsigned int)hegel_draw_int(tc, 19, 4096);
	len = hegel_draw_int(tc, 1, 4200);
	target = hegel_alloc(tc, len + 1);
	hegel_draw_bytes(tc, len, len, (u8 *)target, len);
	for (i = 0; i < len; i++)
		if (target[i] == 0)
			target[i] = 'z';
	target[len] = 0;
	snprintf(note, sizeof(note), "target len=%d max_len=%u pad=%d version=%u",
		 len, max_len, pad, pol.version);
	hegel_note(tc, note);

	if (hegel_draw_bool(tc)) {
		/* unencrypted directory: the target is stored as is */
		struct kt_inode *plain = kt_inode_new(S_IFDIR | 0755, 2);

		ret = fscrypt_prepare_symlink(&plain->vfs, target, len, max_len, &disk_link);
		if ((unsigned int)len + 1 <= max_len)
			HEGEL_ASSERT(ret == 0 && disk_link.name == (unsigned char *)target &&
				     disk_link.len == (u32)len + 1, "plain prepare: %d", ret);
		else
			HEGEL_ASSERT(ret == -ENAMETOOLONG, "plain prepare of too-long target: %d", ret);
		return;
	}

	dir = kt_encrypted_inode(&pol, S_IFDIR | 0755, 2, nonce, true);
	ret = fscrypt_prepare_symlink(&dir->vfs, target, len, max_len, &disk_link);
	fits = (unsigned int)len <= max_len - 3;
	if (!fits) {
		HEGEL_ASSERT(ret == -ENAMETOOLONG, "prepare accepted %d bytes into %u: %d",
			     len, max_len, ret);
		return;
	}
	HEGEL_ASSERT(ret == 0, "prepare refused %d bytes into %u: %d", len, max_len, ret);
	clen = model_size(len, max_len - 3, pad);
	HEGEL_ASSERT(disk_link.len == clen + 3, "disk_link.len %u, model %u", disk_link.len, clen + 3);
	HEGEL_ASSERT(disk_link.len <= max_len, "disk_link.len %u > max_len %u", disk_link.len, max_len);
	HEGEL_ASSERT(disk_link.name == NULL, "prepare set a buffer for an encrypted link");

	link = kt_encrypted_inode(&pol, S_IFLNK | 0777, 3, nonce2, true);
	ret = __fscrypt_encrypt_symlink(&link->vfs, target, len, &disk_link);
	HEGEL_ASSERT(ret == 0, "encrypt_symlink: %d", ret);
	HEGEL_ASSERT(link->vfs.i_link && !strcmp(link->vfs.i_link, target),
		     "plaintext target not cached in i_link");
	HEGEL_ASSERT(disk_link.name[0] == (u8)clen && disk_link.name[1] == (u8)(clen >> 8),
		     "length prefix does not say %u", clen);
	HEGEL_ASSERT(disk_link.name[disk_link.len - 1] == 0, "on-disk target not NUL-terminated");

	/* read back with the key, cache dropped (as after inode eviction) */
	free(link->vfs.i_link);
	link->vfs.i_link = NULL;
	{
		DEFINE_DELAYED_CALL(done);

		got = fscrypt_get_symlink(&link->vfs, disk_link.name, disk_link.len, &done);
		HEGEL_ASSERT(!IS_ERR(got), "get_symlink with key: %ld", PTR_ERR(got));
		HEGEL_ASSERT(strlen(got) == (size_t)len && !memcmp(got, target, len),
			     "decrypted target differs (len %zu vs %d)", strlen(got), len);
		do_delayed_call(&done);
	}

	/* without the key: a no-key name, and st_size agrees with readlink */
	link2 = kt_encrypted_inode(&pol, S_IFLNK | 0777, 3, nonce2, false);
	link2->vfs.i_op = &kt_symlink_iops;
	kt_link_disk = disk_link.name;
	kt_link_disk_len = disk_link.len;
	{
		DEFINE_DELAYED_CALL(done);
		struct dentry d;
		struct path p;
		struct kstat st;
		size_t expect = BASE64_CHARS(clen <= 149 ? 8 + clen : FSCRYPT_NOKEY_NAME_MAX);

		got = fscrypt_get_symlink(&link2->vfs, disk_link.name, disk_link.len, &done);
		HEGEL_ASSERT(!IS_ERR(got), "get_symlink without key: %ld", PTR_ERR(got));
		HEGEL_ASSERT(strlen(got) == expect, "no-key target length %zu, expected %zu",
			     strlen(got), expect);
		for (i = 0; got[i]; i++)
			HEGEL_ASSERT(kt_is_b64url((unsigned char)got[i]), "illegal char at %d", i);
		HEGEL_ASSERT(link2->vfs.i_link == NULL, "no-key target was cached in i_link");
		do_delayed_call(&done);

		memset(&d, 0, sizeof(d));
		d.d_inode = &link2->vfs;
		p.dentry = &d;
		st.size = -1;
		ret = fscrypt_symlink_getattr(&p, &st);
		HEGEL_ASSERT(ret == 0 && st.size == (loff_t)expect,
			     "getattr: %d, st_size %lld, readlink length %zu", ret,
			     (long long)st.size, expect);
	}
	free(disk_link.name);
}

int main(void)
{
	hegel_run_test_n(test_symlink, 1000);
	return 0;
}
