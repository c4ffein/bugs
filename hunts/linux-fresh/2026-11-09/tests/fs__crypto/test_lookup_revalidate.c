/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * fs/crypto/hooks.c + fname.c: lookup hooks and dentry revalidation across a
 * key being added.
 *
 * Properties (kernel-doc of fscrypt_prepare_lookup(), fscrypt_d_revalidate(),
 * fscrypt_prepare_lookup_partial()):
 *  - a lookup in a locked directory marks the dentry DCACHE_NOKEY_NAME
 *    (also when the name is not a valid no-key name: -ENOENT, still marked);
 *    with the key it does not;
 *  - fscrypt_d_revalidate(): plaintext dentries are always valid (1); a no-key
 *    dentry is -ECHILD in RCU mode, valid while the key is still absent, and
 *    invalid (0) once the key has been added, so stale no-key dentries get
 *    dropped;
 *  - fscrypt_prepare_lookup_partial() marks exactly when the key is absent;
 *  - fscrypt_fname_siphash() is a function of the name (same name, same hash).
 * Steps (lookups, key arrival, revalidations) are a drawn sequence.
 */
#include "harness.h"

static const struct dentry_operations kt_dops = { .d_revalidate = fscrypt_d_revalidate };

static void test_lookup_revalidate(hegel_testcase *tc)
{
	union fscrypt_policy pol;
	u8 nonce[FSCRYPT_FILE_NONCE_SIZE] = { 3 };
	struct kt_inode *dir;
	struct dentry dentries[8];
	bool was_nokey[8];
	int nd = 0, step, nsteps, i, ret;
	bool key_added = false;
	char names[8][40];

	kt_setup(false, false);
	kt_draw_simple_policy(tc, &pol);
	dir = kt_encrypted_inode(&pol, S_IFDIR | 0755, 2, nonce, false);
	memset(dentries, 0, sizeof(dentries));

	nsteps = hegel_draw_int(tc, 1, 12);
	for (step = 0; step < nsteps; step++) {
		int op = hegel_draw_int(tc, 0, 3);

		if (op == 0 && nd < 8) {			/* lookup */
			struct dentry *d = &dentries[nd];
			struct fscrypt_name fname;
			int len = hegel_draw_text(tc, 1, 36, names[nd], sizeof(names[nd]));

			hegel_assume(tc, !name_is_dot_dotdot(names[nd], len) &&
				     !memchr(names[nd], '/', len));
			d->d_name.name = (unsigned char *)names[nd];
			d->d_name.len = len;
			d->d_op = &kt_dops;
			d->d_flags = DCACHE_OP_REVALIDATE;
			ret = fscrypt_prepare_lookup(&dir->vfs, d, &fname);
			if (key_added) {
				HEGEL_ASSERT(ret == 0 || ret == -ENAMETOOLONG,
					     "lookup with key: %d", ret);
				HEGEL_ASSERT(!(d->d_flags & DCACHE_NOKEY_NAME),
					     "dentry marked no-key with the key present");
			} else {
				HEGEL_ASSERT(ret == 0 || ret == -ENOENT, "lookup without key: %d", ret);
				HEGEL_ASSERT(d->d_flags & DCACHE_NOKEY_NAME,
					     "dentry from a keyless lookup not marked no-key (ret %d)", ret);
			}
			was_nokey[nd] = !!(d->d_flags & DCACHE_NOKEY_NAME);
			if (ret == 0)
				fscrypt_free_filename(&fname);
			nd++;
		} else if (op == 1 && !key_added) {		/* key added */
			dir->key_present = true;
			key_added = true;
		} else if (op == 2 && nd > 0) {			/* revalidate one */
			struct dentry *d;
			bool rcu = hegel_draw_bool(tc);

			i = hegel_draw_int(tc, 0, nd - 1);
			d = &dentries[i];
			ret = fscrypt_d_revalidate(&dir->vfs, &d->d_name, d, rcu ? LOOKUP_RCU : 0);
			if (!was_nokey[i])
				HEGEL_ASSERT(ret == 1, "plaintext dentry revalidated to %d", ret);
			else if (rcu)
				HEGEL_ASSERT(ret == -ECHILD, "no-key dentry in RCU mode: %d", ret);
			else
				HEGEL_ASSERT(ret == (key_added ? 0 : 1),
					     "no-key dentry revalidated to %d, key %s", ret,
					     key_added ? "added" : "absent");
		} else {					/* partial lookup */
			struct dentry d;

			memset(&d, 0, sizeof(d));
			d.d_op = &kt_dops;
			ret = fscrypt_prepare_lookup_partial(&dir->vfs, &d);
			HEGEL_ASSERT(ret == 0, "prepare_lookup_partial: %d", ret);
			HEGEL_ASSERT(!!(d.d_flags & DCACHE_NOKEY_NAME) == !key_added,
				     "partial lookup marked=%d with key %s",
				     !!(d.d_flags & DCACHE_NOKEY_NAME), key_added ? "added" : "absent");
		}
	}

	if (key_added) {
		struct qstr q = QSTR_INIT("hegel", 5);

		dir->ci->ci_dirhash_key_initialized = 1;
		HEGEL_ASSERT(fscrypt_fname_siphash(&dir->vfs, &q) ==
			     fscrypt_fname_siphash(&dir->vfs, &q), "siphash not a function");
	}
}

int main(void)
{
	hegel_run_test_n(test_lookup_revalidate, 1000);
	return 0;
}
