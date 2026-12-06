/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <scsi/iscsi_proto.h>: the constants the iSCSI target's
** parameter and CHAP code use (values as include/scsi/iscsi_proto.h). */
#ifndef ISHIM_ISCSI_PROTO_H
#define ISHIM_ISCSI_PROTO_H
#include "../ishim.h"
#define ISCSI_HDR_LEN       48
#define MAX_KEY_VALUE_PAIRS 8192
#define KEY_MAXLEN          64
#define VALUE_MAXLEN        255
typedef __u32 itt_t;
#endif
