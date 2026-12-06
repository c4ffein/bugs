/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * fs/crypto/crypto.c: IV generation and file contents en/decryption.
 *
 * 1. fscrypt_generate_iv(), against the IV layouts in
 *    Documentation/filesystems/fscrypt.rst ("IV generation"): the data unit
 *    index in the first 8 bytes (LE), plus the inode number in the high 32
 *    bits for IV_INO_LBLK_64, hashed inode number + index truncated to 32
 *    bits for IV_INO_LBLK_32, the file nonce in bytes 8..23 for DIRECT_KEY,
 *    every other byte zero.
 * 2. fscrypt_encrypt_block_inplace() then fscrypt_decrypt_block_inplace() on
 *    the same (len, offs, lblk) restores the page, touches only
 *    [offs, offs+len), and two different block numbers (with lblk <= U32_MAX)
 *    give different ciphertexts for the same plaintext.
 * 3. fscrypt_encrypt_pagecache_blocks() with sub-block data units (v2
 *    log2_data_unit_size 9..12): the bounce page carries the folio as private
 *    data, and decrypting each data unit with its index
 *    ((folio_pos + offs) >> du_bits, +1 per unit) gives the plaintext back.
 */
#include "harness.h"

static void draw_contents_policy(hegel_testcase *tc, union fscrypt_policy *pol, bool subblock)
{
	int which = hegel_draw_int(tc, 0, 3);

	if (subblock)
		which = 0;
	memset(pol, 0, sizeof(*pol));
	pol->v2.version = FSCRYPT_POLICY_V2;
	hegel_draw_bytes(tc, 16, 16, pol->v2.master_key_identifier, 16);
	switch (which) {
	case 0:	/* plain AES-256-XTS */
		pol->v2.contents_encryption_mode = FSCRYPT_MODE_AES_256_XTS;
		pol->v2.filenames_encryption_mode = FSCRYPT_MODE_AES_256_CTS;
		break;
	case 1:	/* DIRECT_KEY needs Adiantum */
		pol->v2.contents_encryption_mode = FSCRYPT_MODE_ADIANTUM;
		pol->v2.filenames_encryption_mode = FSCRYPT_MODE_ADIANTUM;
		pol->v2.flags = FSCRYPT_POLICY_FLAG_DIRECT_KEY;
		break;
	case 2:
		pol->v2.contents_encryption_mode = FSCRYPT_MODE_AES_256_XTS;
		pol->v2.filenames_encryption_mode = FSCRYPT_MODE_AES_256_CTS;
		pol->v2.flags = FSCRYPT_POLICY_FLAG_IV_INO_LBLK_64;
		break;
	case 3:
		pol->v2.contents_encryption_mode = FSCRYPT_MODE_AES_256_XTS;
		pol->v2.filenames_encryption_mode = FSCRYPT_MODE_AES_256_CTS;
		pol->v2.flags = FSCRYPT_POLICY_FLAG_IV_INO_LBLK_32;
		break;
	}
	if (subblock)
		pol->v2.log2_data_unit_size = (u8)hegel_draw_int(tc, 9, 12);
}

static struct kt_inode *make_file(hegel_testcase *tc, const union fscrypt_policy *pol)
{
	u8 nonce[FSCRYPT_FILE_NONCE_SIZE];
	u64 ino = hegel_draw_u64(tc, 1, U32_MAX);
	struct kt_inode *ki;

	hegel_draw_bytes(tc, sizeof(nonce), sizeof(nonce), nonce, sizeof(nonce));
	ki = kt_encrypted_inode(pol, S_IFREG | 0644, ino, nonce, true);
	HEGEL_ASSERT(fscrypt_supported_policy(pol, &ki->vfs), "test policy not supported");
	return ki;
}

static void test_generate_iv(hegel_testcase *tc)
{
	union fscrypt_policy pol;
	struct kt_inode *ki;
	union fscrypt_iv iv;
	u64 index = hegel_draw_u64(tc, 0, U32_MAX), want;
	u8 flags;
	int i;

	kt_setup(true, false);
	draw_contents_policy(tc, &pol, false);
	ki = make_file(tc, &pol);
	flags = pol.v2.flags;
	memset(&iv, 0xee, sizeof(iv));
	fscrypt_generate_iv(&iv, index, ki->ci);

	if (flags & FSCRYPT_POLICY_FLAG_IV_INO_LBLK_64)
		want = index | (ki->vfs.i_ino << 32);
	else if (flags & FSCRYPT_POLICY_FLAG_IV_INO_LBLK_32)
		want = (u32)(ki->ci->ci_hashed_ino + index);
	else
		want = index;
	HEGEL_ASSERT(le64_to_cpu(iv.index) == want, "IV index %llx, want %llx (flags 0x%x)",
		     (unsigned long long)iv.index, (unsigned long long)want, flags);
	for (i = 8; i < FSCRYPT_MAX_IV_SIZE; i++) {
		u8 w = 0;

		if ((flags & FSCRYPT_POLICY_FLAG_DIRECT_KEY) && i < 8 + FSCRYPT_FILE_NONCE_SIZE)
			w = ki->ci->ci_nonce[i - 8];
		HEGEL_ASSERT(iv.raw[i] == w, "IV byte %d = %02x, want %02x (flags 0x%x)",
			     i, iv.raw[i], w, flags);
	}
}

static void test_block_inplace(hegel_testcase *tc)
{
	union fscrypt_policy pol;
	struct kt_inode *ki;
	struct page page;
	u8 *orig, *ct1;
	unsigned int len, offs;
	u64 lblk, lblk2;
	int ret;
	char note[96];

	kt_setup(true, false);
	draw_contents_policy(tc, &pol, false);
	ki = make_file(tc, &pol);
	len = 16 * (unsigned int)hegel_draw_int(tc, 1, PAGE_SIZE / 16);
	offs = 16 * (unsigned int)hegel_draw_int(tc, 0, (PAGE_SIZE - len) / 16);
	lblk = hegel_draw_u64(tc, 0, U32_MAX);
	snprintf(note, sizeof(note), "len=%u offs=%u lblk=%llu flags=0x%x", len, offs,
		 (unsigned long long)lblk, pol.v2.flags);
	hegel_note(tc, note);

	memset(&page, 0, sizeof(page));
	page.data = hegel_alloc(tc, PAGE_SIZE);
	hegel_draw_bytes(tc, PAGE_SIZE, PAGE_SIZE, page.data, PAGE_SIZE);
	orig = hegel_alloc(tc, PAGE_SIZE);
	memcpy(orig, page.data, PAGE_SIZE);

	ret = fscrypt_encrypt_block_inplace(&ki->vfs, &page, len, offs, lblk);
	HEGEL_ASSERT(ret == 0, "encrypt_block_inplace: %d", ret);
	HEGEL_ASSERT(!memcmp(page.data, orig, offs) &&
		     !memcmp(page.data + offs + len, orig + offs + len, PAGE_SIZE - offs - len),
		     "bytes outside [offs, offs+len) changed");
	ct1 = hegel_alloc(tc, PAGE_SIZE);
	memcpy(ct1, page.data, PAGE_SIZE);
	ret = fscrypt_decrypt_block_inplace(&ki->vfs, &page, len, offs, lblk);
	HEGEL_ASSERT(ret == 0, "decrypt_block_inplace: %d", ret);
	HEGEL_ASSERT(!memcmp(page.data, orig, PAGE_SIZE), "decrypt(encrypt(x)) != x");

	lblk2 = hegel_draw_u64(tc, 0, U32_MAX);
	hegel_assume(tc, lblk2 != lblk);
	ret = fscrypt_encrypt_block_inplace(&ki->vfs, &page, len, offs, lblk2);
	HEGEL_ASSERT(ret == 0, "encrypt_block_inplace #2: %d", ret);
	HEGEL_ASSERT(memcmp(page.data + offs, ct1 + offs, len),
		     "blocks %llu and %llu encrypt identically (IV collision)",
		     (unsigned long long)lblk, (unsigned long long)lblk2);
}

static void test_pagecache_blocks(hegel_testcase *tc)
{
	union fscrypt_policy pol;
	struct kt_inode *ki;
	struct address_space mapping;
	struct folio folio;
	struct page *bounce;
	u8 *orig;
	unsigned int du_bits, du, len, offs, i;
	u64 index;
	int ret;
	char note[96];

	kt_setup(true, true);
	kt_cop.needs_bounce_pages = 1;
	HEGEL_ASSERT(fscrypt_initialize(&kt_sb) == 0, "fscrypt_initialize");
	draw_contents_policy(tc, &pol, true);
	ki = make_file(tc, &pol);
	du_bits = ki->ci->ci_data_unit_bits;
	HEGEL_ASSERT(du_bits == pol.v2.log2_data_unit_size, "ci_data_unit_bits %u", du_bits);
	du = 1u << du_bits;
	len = du * (unsigned int)hegel_draw_int(tc, 1, PAGE_SIZE / du);
	offs = du * (unsigned int)hegel_draw_int(tc, 0, (PAGE_SIZE - len) / du);
	snprintf(note, sizeof(note), "du=%u len=%u offs=%u", du, len, offs);
	hegel_note(tc, note);

	memset(&folio, 0, sizeof(folio));
	mapping.host = &ki->vfs;
	folio.mapping = &mapping;
	folio.page.mapping = &mapping;
	folio.page.data = hegel_alloc(tc, PAGE_SIZE);
	folio.pos = (loff_t)PAGE_SIZE * hegel_draw_int(tc, 0, 1 << 16);
	folio.locked = true;
	hegel_draw_bytes(tc, PAGE_SIZE, PAGE_SIZE, folio.page.data, PAGE_SIZE);
	orig = hegel_alloc(tc, PAGE_SIZE);
	memcpy(orig, folio.page.data, PAGE_SIZE);

	bounce = fscrypt_encrypt_pagecache_blocks(&folio, len, offs, GFP_NOFS);
	HEGEL_ASSERT(!IS_ERR(bounce) && bounce, "encrypt_pagecache_blocks: %ld",
		     IS_ERR(bounce) ? PTR_ERR(bounce) : 0L);
	HEGEL_ASSERT(fscrypt_is_bounce_page(bounce), "bounce page has a mapping");
	HEGEL_ASSERT((struct folio *)page_private(bounce) == &folio, "bounce page private != folio");
	HEGEL_ASSERT(!memcmp(folio.page.data, orig, PAGE_SIZE), "pagecache plaintext modified");

	index = ((u64)folio.pos + offs) >> du_bits;
	for (i = offs; i < offs + len; i += du, index++) {
		ret = fscrypt_crypt_data_unit(ki->ci, FS_DECRYPT, index, bounce, bounce, du, i);
		HEGEL_ASSERT(ret == 0, "decrypt data unit at %u: %d", i, ret);
	}
	HEGEL_ASSERT(!memcmp(bounce->data + offs, orig + offs, len),
		     "decrypting the bounce page per data unit does not give the plaintext");
	fscrypt_free_bounce_page(bounce);
}

int main(void)
{
	int fails = 0;

	fails += hegel_run_test_result_n(test_generate_iv, 1000);
	fails += hegel_run_test_result_n(test_block_inplace, 500);
	fails += hegel_run_test_result_n(test_pagecache_blocks, 500);
	return fails ? 1 : 0;
}
