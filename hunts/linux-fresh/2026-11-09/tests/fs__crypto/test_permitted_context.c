/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * fs/crypto/policy.c + hooks.c: fscrypt_has_permitted_context() and the
 * link/rename hooks built on it.
 *
 * Model, from the kernel-doc of fscrypt_has_permitted_context(): permitted
 * (1) if the child is not a regular file, directory or symlink, or the parent
 * is unencrypted; forbidden (0) if the parent is encrypted and the child is
 * not; otherwise both policies are compared (cached ones when the key is
 * set up, else from the on-disk contexts): permitted iff equal, or both
 * contexts unrecognized ("so that files with an unrecognized encryption
 * policy can be deleted"); any other error forbids.  Contexts are drawn as
 * valid ones (same or different policy, key present or not), garbage, too
 * long (-ERANGE), missing (-ENODATA) or unreadable (-EIO).
 * Also: the result does not depend on whether the keys are present, and
 * __fscrypt_prepare_link() / __fscrypt_prepare_rename() return -EXDEV exactly
 * when the context is forbidden.
 */
#include "harness.h"

enum { CTX_POLICY_A, CTX_POLICY_B, CTX_GARBAGE, CTX_TOO_LONG, CTX_MISSING, CTX_EIO, CTX_N };

struct side {
	int kind;
	bool encrypted, key;
};

static void apply_ctx(hegel_testcase *tc, struct kt_inode *ki, const struct side *s,
		      const union fscrypt_policy *a, const union fscrypt_policy *b,
		      const u8 *nonce)
{
	union fscrypt_context ctx;
	int n;

	if (!s->encrypted)
		return;
	ki->vfs.i_flags |= S_ENCRYPTED;
	switch (s->kind) {
	case CTX_POLICY_A:
	case CTX_POLICY_B:
		n = fscrypt_new_context(&ctx, s->kind == CTX_POLICY_A ? a : b, nonce);
		memcpy(ki->ctx, &ctx, n);
		ki->ctx_len = n;
		ki->key_present = s->key;
		break;
	case CTX_GARBAGE:
		ki->ctx_len = hegel_draw_int(tc, 1, 40);
		hegel_draw_bytes(tc, ki->ctx_len, ki->ctx_len, ki->ctx, ki->ctx_len);
		if (ki->ctx[0] == 1 || ki->ctx[0] == 2)
			ki->ctx[0] = 3;			/* keep it unrecognized */
		break;
	case CTX_TOO_LONG:
		ki->ctx_len = 50;			/* > sizeof(union fscrypt_context) */
		break;
	case CTX_MISSING:
		ki->ctx_len = -ENODATA;
		break;
	case CTX_EIO:
		ki->ctx_len = -EIO;
		break;
	}
}

static bool unrecognized(const struct side *s)
{
	return s->kind == CTX_GARBAGE || s->kind == CTX_TOO_LONG;
}
static bool errors(const struct side *s)
{
	return s->kind == CTX_MISSING || s->kind == CTX_EIO;
}

static void test_permitted(hegel_testcase *tc)
{
	union fscrypt_policy a, b;
	u8 n1[FSCRYPT_FILE_NONCE_SIZE] = { 1 }, n2[FSCRYPT_FILE_NONCE_SIZE] = { 2 };
	static const umode_t modes[] = { S_IFREG | 0644, S_IFDIR | 0755, S_IFLNK | 0777,
					 S_IFCHR | 0600 };
	struct side ps, cs;
	struct kt_inode *parent, *child;
	umode_t cmode;
	int got, want;
	char note[128];

	kt_setup(false, false);
	kt_draw_simple_policy(tc, &a);
	b = a;
	if (hegel_draw_bool(tc))
		kt_draw_simple_policy(tc, &b);		/* usually different */

	ps.encrypted = hegel_draw_bool(tc) || hegel_draw_bool(tc);
	ps.kind = hegel_draw_int(tc, 0, CTX_N - 1);
	ps.key = hegel_draw_bool(tc);
	cs.encrypted = hegel_draw_bool(tc) || hegel_draw_bool(tc);
	cs.kind = hegel_draw_int(tc, 0, CTX_N - 1);
	cs.key = hegel_draw_bool(tc);
	cmode = modes[hegel_draw_int(tc, 0, 3)];
	snprintf(note, sizeof(note), "parent enc=%d kind=%d key=%d / child enc=%d kind=%d key=%d mode=%o same=%d",
		 ps.encrypted, ps.kind, ps.key, cs.encrypted, cs.kind, cs.key, cmode,
		 fscrypt_policies_equal(&a, &b));
	hegel_note(tc, note);

	parent = kt_inode_new(S_IFDIR | 0755, 2);
	child = kt_inode_new(cmode, 3);
	apply_ctx(tc, parent, &ps, &a, &b, n1);
	apply_ctx(tc, child, &cs, &a, &b, n2);

	if (!S_ISREG(cmode) && !S_ISDIR(cmode) && !S_ISLNK(cmode))
		want = 1;
	else if (!ps.encrypted)
		want = 1;
	else if (!cs.encrypted)
		want = 0;
	else if (errors(&ps) || errors(&cs))
		want = 0;
	else if (unrecognized(&ps) && unrecognized(&cs))
		want = 1;
	else if (unrecognized(&ps) || unrecognized(&cs))
		want = 0;
	else {
		const union fscrypt_policy *pp = ps.kind == CTX_POLICY_A ? &a : &b;
		const union fscrypt_policy *cp = cs.kind == CTX_POLICY_A ? &a : &b;

		want = fscrypt_policies_equal(pp, cp);
	}

	got = fscrypt_has_permitted_context(&parent->vfs, &child->vfs);
	HEGEL_ASSERT(got == want, "has_permitted_context=%d, model %d", got, want);

	/* link: the child dentry is not a no-key name */
	{
		struct dentry dn;

		memset(&dn, 0, sizeof(dn));
		got = __fscrypt_prepare_link(&child->vfs, &parent->vfs, &dn);
		HEGEL_ASSERT(got == (want ? 0 : -EXDEV), "prepare_link=%d, permitted=%d", got, want);
		dn.d_flags = DCACHE_NOKEY_NAME;
		got = __fscrypt_prepare_link(&child->vfs, &parent->vfs, &dn);
		HEGEL_ASSERT(got == -ENOKEY, "prepare_link on a no-key dentry: %d", got);
	}
	/* rename from an unencrypted dir into parent */
	if (ps.encrypted) {
		struct kt_inode *src = kt_inode_new(S_IFDIR | 0755, 9);
		struct dentry od, nd;

		memset(&od, 0, sizeof(od));
		memset(&nd, 0, sizeof(nd));
		od.d_inode = &child->vfs;
		got = __fscrypt_prepare_rename(&src->vfs, &od, &parent->vfs, &nd, 0);
		HEGEL_ASSERT(got == (want ? 0 : -EXDEV), "prepare_rename=%d, permitted=%d", got, want);
	}
}

int main(void)
{
	hegel_run_test_n(test_permitted, 2000);
	return 0;
}
