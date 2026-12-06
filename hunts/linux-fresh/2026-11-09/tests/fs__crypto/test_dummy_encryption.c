/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * fs/crypto/policy.c: the test_dummy_encryption mount option.
 *
 * Properties (kernel-doc of fscrypt_parse_test_dummy_encryption() and
 * friends):
 *  - "" / a flag parameter mean v2; "v1" and "v2" are accepted; anything
 *    else is -EINVAL and leaves the dummy policy unset;
 *  - giving the option twice: 0 if it names the same policy, -EEXIST if not
 *    (an invalid second argument is still -EINVAL), first policy kept;
 *  - the parsed policy is one fscrypt_supported_policy() accepts on a
 *    directory (otherwise the option would be unusable);
 *  - fscrypt_dummy_policies_equal() is true for both-unset or equal, false
 *    when exactly one is set;
 *  - show/parse round trip: what fscrypt_show_test_dummy_encryption() prints
 *    (",test_dummy_encryption=vN"), parsed again, gives an equal policy.
 */
#include "harness.h"

static const char *const args[] = { "", "v1", "v2", "v3", "V2", "v", "v20", "2", "v1 " };

static void draw_param(hegel_testcase *tc, struct fs_parameter *p, char *buf, int cap)
{
	int k = hegel_draw_int(tc, 0, 10);

	p->key = "test_dummy_encryption";
	if (k == 0) {
		p->type = fs_value_is_flag;
		p->string = NULL;
	} else if (k < 10) {
		p->type = fs_value_is_string;
		snprintf(buf, cap, "%s", args[k - 1]);
		p->string = buf;
	} else {
		p->type = fs_value_is_string;
		hegel_draw_text(tc, 0, 8, buf, cap);
		p->string = buf;
	}
}

static int model_version(const struct fs_parameter *p)
{
	const char *s = (p->type == fs_value_is_string && *p->string) ? p->string : "v2";

	if (!strcmp(s, "v1"))
		return 1;
	if (!strcmp(s, "v2"))
		return 2;
	return -1;
}

static void test_dummy(hegel_testcase *tc)
{
	struct fs_parameter p1, p2;
	char b1[64], b2[64];
	struct fscrypt_dummy_policy dp = { NULL }, empty = { NULL }, dp2 = { NULL };
	const union fscrypt_policy *first;
	struct kt_inode *dir;
	struct seq_file seq;
	int v1, v2, ret;

	kt_setup(false, false);
	draw_param(tc, &p1, b1, sizeof(b1));
	draw_param(tc, &p2, b2, sizeof(b2));
	v1 = model_version(&p1);
	v2 = model_version(&p2);

	ret = fscrypt_parse_test_dummy_encryption(&p1, &dp);
	if (v1 < 0) {
		HEGEL_ASSERT(ret == -EINVAL && dp.policy == NULL, "bad arg '%s': %d",
			     p1.string ? p1.string : "(flag)", ret);
		return;
	}
	HEGEL_ASSERT(ret == 0 && dp.policy, "valid arg '%s': %d", p1.string ? p1.string : "(flag)", ret);
	HEGEL_ASSERT(dp.policy->version == (v1 == 1 ? FSCRYPT_POLICY_V1 : FSCRYPT_POLICY_V2),
		     "policy version %u for v%d", dp.policy->version, v1);
	dir = kt_inode_new(S_IFDIR | 0755, 2);
	HEGEL_ASSERT(fscrypt_supported_policy(dp.policy, &dir->vfs),
		     "dummy policy v%d is not a supported policy", v1);
	HEGEL_ASSERT(fscrypt_dummy_policies_equal(&dp, &dp), "policy not equal to itself");
	HEGEL_ASSERT(fscrypt_dummy_policies_equal(&empty, &empty), "unset != unset");
	HEGEL_ASSERT(!fscrypt_dummy_policies_equal(&dp, &empty) &&
		     !fscrypt_dummy_policies_equal(&empty, &dp), "set == unset");

	first = dp.policy;
	ret = fscrypt_parse_test_dummy_encryption(&p2, &dp);
	if (v2 < 0)
		HEGEL_ASSERT(ret == -EINVAL, "second, bad arg: %d", ret);
	else
		HEGEL_ASSERT(ret == (v2 == v1 ? 0 : -EEXIST), "second arg v%d after v%d: %d",
			     v2, v1, ret);
	HEGEL_ASSERT(dp.policy == first, "first dummy policy replaced");

	/* show -> parse */
	kt_dummy_policy = dp.policy;
	memset(&seq, 0, sizeof(seq));
	fscrypt_show_test_dummy_encryption(&seq, ',', &kt_sb);
	HEGEL_ASSERT(!strncmp(seq.buf, ",test_dummy_encryption=", 23), "shown as '%s'", seq.buf);
	{
		struct fs_parameter p3 = { "test_dummy_encryption", fs_value_is_string, seq.buf + 23 };

		ret = fscrypt_parse_test_dummy_encryption(&p3, &dp2);
		HEGEL_ASSERT(ret == 0, "shown value '%s' does not parse: %d", seq.buf + 23, ret);
		HEGEL_ASSERT(fscrypt_dummy_policies_equal(&dp, &dp2),
			     "shown value '%s' parses to a different policy", seq.buf + 23);
	}
	fscrypt_free_dummy_policy(&dp);
	fscrypt_free_dummy_policy(&dp2);
}

int main(void)
{
	hegel_run_test_n(test_dummy, 500);
	return 0;
}
