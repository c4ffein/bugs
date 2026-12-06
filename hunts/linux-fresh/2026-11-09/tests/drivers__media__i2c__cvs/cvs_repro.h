/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Reproduced, for userspace property testing, from
 *   drivers/media/i2c/cvs/core.c  and  drivers/media/i2c/cvs/icvs.h
 * of the Linux kernel (tag v7.4-rc2).  The four helper functions below
 * (cvs_checksum, cvs_read_i2c, cvs_write_i2c, cvs_config_mipi,
 * cvs_set_quirks) and the data-structure / quirk-table definitions are
 * copied verbatim so the test exercises the kernel's own logic; only the
 * surrounding kernel headers are replaced by shim/kcvs.h.  These functions
 * are `static` in the kernel, so they cannot be reached by #include-ing
 * core.c without the full media/v4l2/i2c/acpi header stack.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Intel Corporation
 *
 * Modification notice: extracted from the two files named above and placed
 * in this header unchanged apart from (a) a reduced `struct icvs` holding
 * only the fields these helpers touch and (b) `cvs_dev(ctx)` defined to NULL
 * for the silent dev_dbg shim.  No logic was altered.
 */
#ifndef CVS_REPRO_H
#define CVS_REPRO_H

#include <stdbool.h>
#include "shim/kcvs.h"

/* ---- quirk flags (icvs.h) ---- */
#define ICVS_NO_MIPI_CONFIG		BIT(0)
#define ICVS_SKIP_FW_RESET		BIT(1)
#define ICVS_NO_CAPS			BIT(2)
#define ICVS_FW_BUF_SIZE_256		BIT(3)
#define ICVS_FW_HEADER_SIZE_256		BIT(4)
#define ICVS_HOST_SENSOR_PWR_CTRL	BIT(5)
#define ICVS_HOST_PRIV_CTRL		BIT(6)
#define ICVS_HOST_VISION_SENSING	BIT(7)
#define ICVS_NO_FW_UPDATE		BIT(8)

#define ICVS_PREFIX_VAL			0xCAFEB0BA
#define ICVS_HOST_SET_MIPI_CONFIG	0x0830

/* ---- data structures (icvs.h), verbatim layout ---- */
struct icvs_dt_config {
	u16	pixel_width;
	u16	pixel_height;
	u8	data_type;
	u8	reserved[3];
};
struct icvs_vc_config {
	u8	vc;
	u8	dt_count;
	struct icvs_dt_config dt_configs[4];
	u8	reserved[6];
};
struct icvs_link_cfg {
	u8	fps;
	u8	nr_of_lanes;
	u8	phy_mode;
	u8	vc_count;
	struct icvs_vc_config vc_configs[4];
	u32	link_freq;
	u8	reserved[8];
};
struct icvs_vid_pid {
	u16	v_id;
	u16	p_id;
};
struct icvs_mipi_data_packet {
	__be16	cmd_id;
	u32	size;
	u32	crc;
	struct icvs_link_cfg conf;
	u8	reserved[70];
} __packed;
struct icvs_cmd {
	__be16 cmd_id;
	union {
		u32 param;
		u32 host_id;
		struct icvs_link_cfg conf;
	} param;
} __packed;
struct icvs_device_quirk {
	u16 vid;
	u16 pid;
	unsigned long quirks;
};

/* reduced context: only the fields the reproduced helpers touch */
struct icvs {
	struct i2c_client *i2c_client;
	bool               prefix;
	unsigned long      quirks;
};
#define cvs_dev(ctx) NULL

/* ---- quirk table (core.c), verbatim ---- */
static const struct icvs_device_quirk cvs_quirk_table[] = {
	{ 0x2ac1, 0x20d0, ICVS_NO_MIPI_CONFIG |
			  ICVS_NO_CAPS |
			  ICVS_NO_FW_UPDATE
	},	/* Lattice NX33 */
	{ 0x2ac1, 0x20d1, ICVS_NO_MIPI_CONFIG |
			  ICVS_NO_CAPS |
			  ICVS_NO_FW_UPDATE
	},
	{ 0x06CB, 0x0701, ICVS_SKIP_FW_RESET |
			  ICVS_HOST_SENSOR_PWR_CTRL |
			  ICVS_HOST_PRIV_CTRL |
			  ICVS_FW_BUF_SIZE_256 |
			  ICVS_FW_HEADER_SIZE_256
	},	/* Synaptics SVP7xxx */
	{ }
};

/* ---- the helpers under test (core.c), verbatim ---- */

static void cvs_set_quirks(struct icvs *ctx, u16 vid, u16 pid)
{
	ctx->quirks = 0;

	for (unsigned int i = 0; i < ARRAY_SIZE(cvs_quirk_table); i++) {
		if (cvs_quirk_table[i].vid == vid &&
		    cvs_quirk_table[i].pid == pid) {
			ctx->quirks = cvs_quirk_table[i].quirks;
			dev_info(cvs_dev(ctx),
				 "Quirks: 0x%lx (VID:0x%04x PID:0x%04x)\n",
				 ctx->quirks, vid, pid);
			return;
		}
	}

	dev_info(cvs_dev(ctx),
		 "No quirks for device (VID:0x%04x PID:0x%04x)\n", vid, pid);
}

static int cvs_read_i2c(struct icvs *ctx, __be16 cmd_id, void *resp,
			size_t size)
{
	size_t prefix_size = ctx->prefix ? sizeof(u32) : 0;
	size_t read_size = size + prefix_size;
	struct i2c_client *i2c = ctx->i2c_client;
	u8 *buf __free(kfree) = NULL;
	int cnt;

	if (!resp || !size)
		return -EINVAL;

	cnt = i2c_master_send(i2c, (const char *)&cmd_id, sizeof(cmd_id));
	if (cnt != sizeof(cmd_id))
		return cnt < 0 ? cnt : -EIO;

	buf = kmalloc(read_size, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	cnt = i2c_master_recv(i2c, buf, read_size);
	if (cnt != read_size) {
		dev_dbg(cvs_dev(ctx), "recv cmd 0x%04x short read (%d/%zu)\n",
			be16_to_cpu(cmd_id), cnt, read_size);
		return cnt < 0 ? cnt : -EIO;
	}

	memcpy(resp, buf + prefix_size, size);

	return 0;
}

static int cvs_write_i2c(struct icvs *ctx, const void *data, int size)
{
	struct i2c_client *i2c = ctx->i2c_client;
	int cnt;

	if (size < 0 || !data)
		return -EINVAL;

	cnt = i2c_master_send(i2c, data, size);
	if (cnt != size) {
		dev_dbg(cvs_dev(ctx), "send short (%d/%d)\n", cnt, size);
		return cnt < 0 ? cnt : -EIO;
	}

	return 0;
}

static u32 cvs_checksum(const void *data, size_t len)
{
	const u32 *words = data;
	u32 csum = 0;

	if (WARN_ON_ONCE(len % sizeof(u32)))
		return 0;

	for (unsigned int i = 0; i < len / sizeof(u32); i++)
		csum += words[i];

	return csum;
}

static int cvs_config_mipi(struct icvs *ctx, struct icvs_cmd *c, size_t len)
{
	struct icvs_mipi_data_packet pkt = {
		.cmd_id = c->cmd_id,
		.size = sizeof(c->param.conf),
		.crc = cvs_checksum(&c->param.conf, sizeof(c->param.conf)),
		.conf = c->param.conf,
	};

	if (ctx->quirks & ICVS_NO_MIPI_CONFIG)
		return 0;

	return cvs_write_i2c(ctx, &pkt, sizeof(pkt));
}

#endif /* CVS_REPRO_H */
