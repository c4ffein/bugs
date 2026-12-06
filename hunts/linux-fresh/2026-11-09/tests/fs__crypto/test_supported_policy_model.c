/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * fs/crypto/policy.c: fscrypt_supported_policy() against a model written from
 * Documentation/filesystems/fscrypt.rst ("Encryption modes and usage",
 * "Setting an encryption policy", "IV generation"):
 *  v1: (contents, filenames) in {XTS/CTS-256, CBC/CTS-128, Adiantum/Adiantum};
 *      flags only padding | DIRECT_KEY; DIRECT_KEY needs equal modes with a
 *      >= 24-byte IV (Adiantum); not on a casefolded inode.
 *  v2: the v1 pairs plus XTS-256/HCTR2 and SM4-XTS/SM4-CTS; flags only padding |
 *      DIRECT_KEY | IV_INO_LBLK_64 | IV_INO_LBLK_32, at most one of the last
 *      three; log2_data_unit_size 0, or 9..i_blkbits on a filesystem that
 *      supports sub-block data units, and == i_blkbits with IV_INO_LBLK_32;
 *      IV_INO_LBLK_* need AES-256-XTS contents, stable 32-bit inode numbers,
 *      file DUNs that fit 32 bits, and (for _32) blocksize == PAGE_SIZE;
 *      reserved bytes zero.
 *  any other version: unsupported.
 * The whole input space is drawn (modes 0..12, all flag bytes, any data unit
 * size, inode type / casefold / block size, filesystem capabilities).
 */
#include "harness.h"

static bool pair_ok(int v2, int c, int f)
{
	if (c == FSCRYPT_MODE_AES_256_XTS && f == FSCRYPT_MODE_AES_256_CTS)
		return true;
	if (c == FSCRYPT_MODE_AES_128_CBC && f == FSCRYPT_MODE_AES_128_CTS)
		return true;
	if (c == FSCRYPT_MODE_ADIANTUM && f == FSCRYPT_MODE_ADIANTUM)
		return true;
	if (v2 && c == FSCRYPT_MODE_AES_256_XTS && f == FSCRYPT_MODE_AES_256_HCTR2)
		return true;
	if (v2 && c == FSCRYPT_MODE_SM4_XTS && f == FSCRYPT_MODE_SM4_CTS)
		return true;
	return false;
}

static int iv_bytes(int mode)
{
	return (mode == FSCRYPT_MODE_ADIANTUM || mode == FSCRYPT_MODE_AES_256_HCTR2) ? 32 : 16;
}

static bool model(const union fscrypt_policy *p, const struct inode *inode, bool stable,
		  bool has32, bool subblock, loff_t maxbytes, unsigned long blocksize)
{
	const u8 pad = FSCRYPT_POLICY_FLAGS_PAD_MASK, dk = FSCRYPT_POLICY_FLAG_DIRECT_KEY;
	const u8 l64 = FSCRYPT_POLICY_FLAG_IV_INO_LBLK_64, l32 = FSCRYPT_POLICY_FLAG_IV_INO_LBLK_32;

	if (p->version == FSCRYPT_POLICY_V1) {
		const struct fscrypt_policy_v1 *q = &p->v1;

		if (!pair_ok(0, q->contents_encryption_mode, q->filenames_encryption_mode))
			return false;
		if (q->flags & ~(pad | dk))
			return false;
		if ((q->flags & dk) && (q->contents_encryption_mode != q->filenames_encryption_mode ||
					iv_bytes(q->contents_encryption_mode) < 24))
			return false;
		if (inode->i_flags & S_CASEFOLD)
			return false;
		return true;
	}
	if (p->version == FSCRYPT_POLICY_V2) {
		const struct fscrypt_policy_v2 *q = &p->v2;
		int du = q->log2_data_unit_size ? q->log2_data_unit_size : inode->i_blkbits;
		int n = !!(q->flags & dk) + !!(q->flags & l64) + !!(q->flags & l32);

		if (!pair_ok(1, q->contents_encryption_mode, q->filenames_encryption_mode))
			return false;
		if (q->flags & ~(pad | dk | l64 | l32))
			return false;
		if (n > 1)
			return false;
		if (q->log2_data_unit_size) {
			if (!subblock)
				return false;
			if (q->log2_data_unit_size < 9 || q->log2_data_unit_size > inode->i_blkbits)
				return false;
			if (q->log2_data_unit_size != inode->i_blkbits && (q->flags & l32))
				return false;
		}
		if ((q->flags & dk) && (q->contents_encryption_mode != q->filenames_encryption_mode ||
					iv_bytes(q->contents_encryption_mode) < 24))
			return false;
		if (q->flags & (l64 | l32)) {
			u64 m = (u64)maxbytes - 1;
			int bits = (m ? 64 - __builtin_clzll(m) : 0) - du;

			if (q->contents_encryption_mode != FSCRYPT_MODE_AES_256_XTS)
				return false;
			if (!stable || !has32)
				return false;
			if (bits > 32)
				return false;
			if ((q->flags & l32) && blocksize != PAGE_SIZE)
				return false;
		}
		if (q->__reserved[0] || q->__reserved[1] || q->__reserved[2])
			return false;
		return true;
	}
	return false;
}

static void test_supported_policy(hegel_testcase *tc)
{
	union fscrypt_policy pol;
	struct kt_inode *ino;
	bool has32 = hegel_draw_bool(tc), subblock = hegel_draw_bool(tc);
	bool got, want;
	static const umode_t modes[] = { S_IFREG | 0644, S_IFDIR | 0755, S_IFLNK | 0777 };
	char note[192];

	kt_setup(has32, subblock);
	kt_stable_inodes = hegel_draw_bool(tc);
	kt_sb.s_maxbytes = (loff_t)1 << hegel_draw_int(tc, 30, 62);
	kt_sb.s_blocksize = hegel_draw_bool(tc) ? 4096 : 1024UL << hegel_draw_int(tc, 0, 4);
	ino = kt_inode_new(modes[hegel_draw_int(tc, 0, 2)], 12);
	ino->vfs.i_blkbits = (u8)hegel_draw_int(tc, 9, 16);
	if (hegel_draw_bool(tc))
		ino->vfs.i_flags |= S_CASEFOLD;

	memset(&pol, 0, sizeof(pol));
	pol.version = (u8)(hegel_draw_bool(tc) ? (hegel_draw_bool(tc) ? 2 : 0)
					       : hegel_draw_int(tc, 0, 255));
	if (pol.version == FSCRYPT_POLICY_V2) {
		pol.v2.contents_encryption_mode = (u8)hegel_draw_int(tc, 0, 12);
		pol.v2.filenames_encryption_mode = (u8)hegel_draw_int(tc, 0, 12);
		pol.v2.flags = (u8)(hegel_draw_bool(tc) ? hegel_draw_int(tc, 0, 0x1f)
							: hegel_draw_int(tc, 0, 255));
		pol.v2.log2_data_unit_size = (u8)(hegel_draw_bool(tc) ? 0 : hegel_draw_int(tc, 0, 20));
		if (hegel_draw_int(tc, 0, 7) == 0)
			pol.v2.__reserved[hegel_draw_int(tc, 0, 2)] = (u8)hegel_draw_int(tc, 1, 255);
	} else {
		pol.v1.contents_encryption_mode = (u8)hegel_draw_int(tc, 0, 12);
		pol.v1.filenames_encryption_mode = (u8)hegel_draw_int(tc, 0, 12);
		pol.v1.flags = (u8)(hegel_draw_bool(tc) ? hegel_draw_int(tc, 0, 0x1f)
							: hegel_draw_int(tc, 0, 255));
	}
	snprintf(note, sizeof(note),
		 "ver=%u c=%u f=%u flags=0x%02x du=%u blkbits=%u casefold=%d stable=%d has32=%d sub=%d maxbytes=2^%d bs=%lu",
		 pol.version, pol.v1.contents_encryption_mode, pol.v1.filenames_encryption_mode,
		 pol.version == 2 ? pol.v2.flags : pol.v1.flags,
		 pol.version == 2 ? pol.v2.log2_data_unit_size : 0, ino->vfs.i_blkbits,
		 !!(ino->vfs.i_flags & S_CASEFOLD), kt_stable_inodes, has32, subblock,
		 fls64(kt_sb.s_maxbytes) - 1, kt_sb.s_blocksize);
	hegel_note(tc, note);

	got = fscrypt_supported_policy(&pol, &ino->vfs);
	want = model(&pol, &ino->vfs, kt_stable_inodes, has32, subblock, kt_sb.s_maxbytes,
		     kt_sb.s_blocksize);
	HEGEL_ASSERT(got == want, "fscrypt_supported_policy=%d, documented rules say %d", got, want);
}

int main(void)
{
	hegel_run_test_n(test_supported_policy, 3000);
	return 0;
}
