/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Modified for hegel-c (2026-11-30): a minimal stand-in for fs/ntfs/ntfs.h
 * and the parts of fs/ntfs/layout.h and fs/ntfs/volume.h it brings in,
 * reduced to the declarations fs/ntfs/unistr.c uses, so that file can be
 * compiled in userspace without the VFS headers.  The declarations below
 * reproduce kernel text from those three headers (Linux v7.4-rc2); nothing
 * else of them is kept.  struct ntfs_volume is cut down to the fields
 * unistr.c reads.
 *
 * SPDX-FileCopyrightText: 2001-2014 Anton Altaparmakov and Tuxera Inc.
 * SPDX-FileCopyrightText: 2002 Richard Russon
 * SPDX-FileCopyrightText: 2025 LG Electronics Co., Ltd.
 */
#ifndef HUNT_SHIM_NTFS_SHIM_H
#define HUNT_SHIM_NTFS_SHIM_H

#include <linux/types.h>
#include <linux/compiler.h>
#include <linux/nls.h>

struct super_block;
struct kmem_cache;

/* fs/ntfs/ntfs.h */
enum {
	NTFS_MAX_NAME_LEN	= 255,
	NTFS_MAX_LABEL_LEN	= 128,
};

enum {
	CASE_SENSITIVE = 0,
	IGNORE_CASE = 1,
};

/* fs/ntfs/layout.h */
enum {
	FILE_NAME_POSIX		= 0x00,
	FILE_NAME_WIN32		= 0x01,
	FILE_NAME_DOS		= 0x02,
	FILE_NAME_WIN32_AND_DOS	= 0x03,
};

struct file_name_attr {
	__le64 parent_directory;
	__le64 creation_time;
	__le64 last_data_change_time;
	__le64 last_mft_change_time;
	__le64 last_access_time;
	__le64 allocated_size;
	__le64 data_size;
	__le32 file_attributes;
	union {
		struct {
			__le16 packed_ea_size;
			__le16 reserved;
		} __packed ea;
		struct {
			__le32 reparse_point_tag;
		} __packed rp;
	} __packed type;
	u8 file_name_length;
	u8 file_name_type;
	__le16 file_name[];
} __packed;

/* fs/ntfs/volume.h: only the members fs/ntfs/unistr.c reads. */
struct ntfs_volume {
	struct super_block *sb;
	struct nls_table *nls_map;
	bool nls_utf8;
};

/* fs/ntfs/ntfs.h: "From fs/ntfs/unistr.c" */
bool ntfs_are_names_equal(const __le16 *s1, size_t s1_len,
		const __le16 *s2, size_t s2_len,
		const u32 ic,
		const __le16 *upcase, const u32 upcase_size);
int ntfs_collate_names(const __le16 *name1, const u32 name1_len,
		const __le16 *name2, const u32 name2_len,
		const bool check_invalid, const u32 ic,
		const __le16 *upcase, const u32 upcase_len);
int ntfs_ucsncmp(const __le16 *s1, const __le16 *s2, size_t n);
int ntfs_ucsncasecmp(const __le16 *s1, const __le16 *s2, size_t n,
		const __le16 *upcase, const u32 upcase_size);
int ntfs_file_compare_values(const struct file_name_attr *file_name_attr1,
		const struct file_name_attr *file_name_attr2,
		const bool check_invalid, const u32 ic,
		const __le16 *upcase, const u32 upcase_len);
int ntfs_nlstoucs(const struct ntfs_volume *vol, const char *ins,
		const int ins_len, __le16 **outs, int max_name_len);
int ntfs_ucstonls(const struct ntfs_volume *vol, const __le16 *ins,
		const int ins_len, unsigned char **outs, int outs_len);
__le16 *ntfs_ucsndup(const __le16 *s, u32 maxlen);
bool ntfs_names_are_equal(const __le16 *s1, size_t s1_len,
		const __le16 *s2, size_t s2_len,
		const u32 ic,
		const __le16 *upcase, const u32 upcase_size);

#endif /* HUNT_SHIM_NTFS_SHIM_H */
