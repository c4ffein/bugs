/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <net/pkt_cls.h>: hwif.h only names tc offload structs
** through pointers (it forward-declares them itself). */
#ifndef KSHIM_NET_PKT_CLS_H
#define KSHIM_NET_PKT_CLS_H
struct tc_mqprio_qopt_offload;
struct tc_cls_u32_offload;
struct tc_cbs_qopt_offload;
struct flow_cls_offload;
struct tc_taprio_qopt_offload;
struct tc_etf_qopt_offload;
struct tc_query_caps_base;
#include <linux/netdevice.h>
#endif
