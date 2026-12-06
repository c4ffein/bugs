/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * fs/crypto/policy.c: FS_IOC_SET_ENCRYPTION_POLICY and the GET ioctls, as a
 * model test on one directory.
 *
 * Model (Documentation/filesystems/fscrypt.rst, "Setting an encryption
 * policy" / "Getting an encryption policy"):
 *  - set on an unencrypted inode: -ENOTDIR if not a directory, -ENOENT if
 *    deleted, -ENOTEMPTY if not empty, -EINVAL if unsupported (or unknown
 *    version), the key-check error for v2, else 0 and exactly one context
 *    written;
 *  - set again with the same policy: 0 (no new context); with another: -EEXIST;
 *  - GET_ENCRYPTION_POLICY: the v1 policy, -EINVAL for v2;
 *    GET_ENCRYPTION_POLICY_EX: -EOVERFLOW if the user's size is too small,
 *    else the policy and its size; GET_ENCRYPTION_NONCE: the context's nonce;
 *    on an unencrypted inode: -ENODATA;
 *  - a file created with the same policy is permitted in the directory.
 */
#include "harness.h"

static void test_ioctl_policy(hegel_testcase *tc)
{
	union fscrypt_policy a, b, out;
	struct fscrypt_get_policy_ex_arg ex;
	struct kt_inode *dir;
	struct file f;
	u8 nonce[FSCRYPT_FILE_NONCE_SIZE];
	int ret, want, kind, user_size;
	bool supported;
	char note[128];

	kt_setup(hegel_draw_bool(tc), hegel_draw_bool(tc));
	kind = hegel_draw_int(tc, 0, 3);	/* 0 empty dir, 1 non-empty, 2 regular, 3 deleted */
	dir = kt_inode_new(kind == 2 ? S_IFREG | 0644 : S_IFDIR | 0755, 2);
	kt_dir_empty = kind != 1;
	if (kind == 3)
		dir->vfs.i_flags |= S_DEAD;
	kt_verify_key_err = hegel_draw_int(tc, 0, 3) == 0 ? -ENOKEY : 0;
	f.f_inode = &dir->vfs;
	f.f_dentry = NULL;

	if (hegel_draw_bool(tc)) {
		kt_draw_simple_policy(tc, &a);
	} else {
		memset(&a, 0, sizeof(a));
		hegel_draw_bytes(tc, 1, sizeof(a), (u8 *)&a, sizeof(a));
		if (hegel_draw_bool(tc))
			a.version = hegel_draw_bool(tc) ? FSCRYPT_POLICY_V2 : FSCRYPT_POLICY_V1;
	}
	supported = fscrypt_supported_policy(&a, &dir->vfs);
	snprintf(note, sizeof(note), "kind=%d version=%u supported=%d keyerr=%d",
		 kind, a.version, supported, kt_verify_key_err);
	hegel_note(tc, note);

	/* GET on an unencrypted inode */
	ret = fscrypt_ioctl_get_policy(&f, &out);
	HEGEL_ASSERT(ret == -ENODATA, "get_policy on unencrypted inode: %d", ret);

	ret = fscrypt_ioctl_set_policy(&f, &a);
	if (fscrypt_policy_size(&a) <= 0)
		want = -EINVAL;
	else if (kind == 2)
		want = -ENOTDIR;
	else if (kind == 3)
		want = -ENOENT;
	else if (kind == 1)
		want = -ENOTEMPTY;
	else if (!supported)
		want = -EINVAL;
	else if (a.version == FSCRYPT_POLICY_V2 && kt_verify_key_err)
		want = kt_verify_key_err;
	else
		want = 0;
	HEGEL_ASSERT(ret == want, "set_policy returned %d, model %d", ret, want);
	HEGEL_ASSERT(kt_set_context_calls == (want == 0), "set_context called %d times",
		     kt_set_context_calls);
	if (ret)
		return;
	HEGEL_ASSERT(IS_ENCRYPTED(&dir->vfs), "directory not marked encrypted");

	/* GET_ENCRYPTION_POLICY */
	memset(&out, 0, sizeof(out));
	ret = fscrypt_ioctl_get_policy(&f, &out);
	if (a.version == FSCRYPT_POLICY_V1)
		HEGEL_ASSERT(ret == 0 && !memcmp(&out.v1, &a.v1, sizeof(a.v1)),
			     "get_policy v1: %d", ret);
	else
		HEGEL_ASSERT(ret == -EINVAL, "get_policy on a v2 policy: %d", ret);

	/* GET_ENCRYPTION_POLICY_EX */
	user_size = hegel_draw_int(tc, 0, 32);
	memset(&ex, 0, sizeof(ex));
	ex.policy_size = user_size;
	ret = fscrypt_ioctl_get_policy_ex(&f, &ex);
	if (user_size < fscrypt_policy_size(&a)) {
		HEGEL_ASSERT(ret == -EOVERFLOW, "get_policy_ex with size %d: %d", user_size, ret);
	} else {
		HEGEL_ASSERT(ret == 0, "get_policy_ex with size %d: %d", user_size, ret);
		HEGEL_ASSERT(ex.policy_size == (u64)fscrypt_policy_size(&a),
			     "policy_size %llu", (unsigned long long)ex.policy_size);
		HEGEL_ASSERT(!memcmp(&ex.policy, &a, fscrypt_policy_size(&a)),
			     "get_policy_ex returned a different policy");
	}

	/* GET_ENCRYPTION_NONCE */
	ret = fscrypt_ioctl_get_nonce(&f, nonce);
	HEGEL_ASSERT(ret == 0, "get_nonce: %d", ret);
	HEGEL_ASSERT(!memcmp(nonce, fscrypt_context_nonce((union fscrypt_context *)dir->ctx),
			     sizeof(nonce)), "nonce differs from the stored context");

	/* setting again */
	ret = fscrypt_ioctl_set_policy(&f, &a);
	HEGEL_ASSERT(ret == 0 && kt_set_context_calls == 1, "re-set same policy: %d", ret);
	b = a;
	if (b.version == FSCRYPT_POLICY_V1)
		b.v1.master_key_descriptor[hegel_draw_int(tc, 0, 7)] ^= 1;
	else
		b.v2.master_key_identifier[hegel_draw_int(tc, 0, 15)] ^= 1;
	ret = fscrypt_ioctl_set_policy(&f, &b);
	HEGEL_ASSERT(ret == -EEXIST, "set of a different policy on an encrypted dir: %d", ret);

	/* a child with the same policy is permitted, one with another policy is not */
	{
		u8 n2[FSCRYPT_FILE_NONCE_SIZE] = { 7 };
		struct kt_inode *same = kt_encrypted_inode(&a, S_IFREG | 0644, 3, n2, false);
		struct kt_inode *other = kt_encrypted_inode(&b, S_IFREG | 0644, 4, n2, false);

		HEGEL_ASSERT(fscrypt_has_permitted_context(&dir->vfs, &same->vfs) == 1,
			     "child with the same policy forbidden");
		HEGEL_ASSERT(fscrypt_has_permitted_context(&dir->vfs, &other->vfs) == 0,
			     "child with another policy permitted");
	}
}

int main(void)
{
	hegel_run_test_n(test_ioctl_policy, 1500);
	return 0;
}
