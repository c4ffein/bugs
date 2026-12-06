/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <target/iscsi/iscsi_target_core.h>: only the structures
** iscsi_target_parameters.c and iscsi_target_auth.c touch, with the
** kernel's field names and types (our layout where the kernel's has more). */
#ifndef ISHIM_ISCSI_TARGET_CORE_H
#define ISHIM_ISCSI_TARGET_CORE_H
#include "../../ishim.h"
#include <scsi/iscsi_proto.h>

#define ISCSI_IQN_LEN 224

struct kvec { void *iov_base; size_t iov_len; };
struct timer_list;
struct task_struct;
struct iscsi_r2t;
struct iscsi_seq;
struct iscsi_queue_req;
struct iscsi_tiqn;
struct iscsi_conn_recovery;
struct iscsit_cmd;
struct iscsit_session;

struct iscsi_param_list {
  bool iser;
  struct list_head param_list;
  struct list_head extra_response_list;
};

struct iscsi_conn_ops {
  u8  HeaderDigest;
  u8  DataDigest;
  u32 MaxRecvDataSegmentLength;
  u32 MaxXmitDataSegmentLength;
  u32 InitiatorRecvDataSegmentLength;
  u32 TargetRecvDataSegmentLength;
};

struct iscsi_sess_ops {
  char InitiatorName[ISCSI_IQN_LEN];
  char InitiatorAlias[256];
  char TargetName[ISCSI_IQN_LEN];
  char TargetAlias[256];
  char TargetAddress[256];
  u16  TargetPortalGroupTag;
  u16  MaxConnections;
  u8   InitialR2T;
  u8   ImmediateData;
  u32  MaxBurstLength;
  u32  FirstBurstLength;
  u16  DefaultTime2Wait;
  u16  DefaultTime2Retain;
  u16  MaxOutstandingR2T;
  u8   DataPDUInOrder;
  u8   DataSequenceInOrder;
  u8   ErrorRecoveryLevel;
  u8   SessionType;
  u8   RDMAExtensions;
};

enum naf_flags_table {
  NAF_USERID_SET      = 0x01,
  NAF_PASSWORD_SET    = 0x02,
  NAF_USERID_IN_SET   = 0x04,
  NAF_PASSWORD_IN_SET = 0x08,
};

#define MAX_USER_LEN 256
#define MAX_PASS_LEN 256
struct iscsi_node_auth {
  enum naf_flags_table naf_flags;
  int  authenticate_target;
  int  enforce_discovery_auth;
  char userid[MAX_USER_LEN];
  char password[MAX_PASS_LEN];
  char userid_mutual[MAX_USER_LEN];
  char password_mutual[MAX_PASS_LEN];
};

struct iscsi_portal_group { u8 tpg_chap_id; };

struct iscsit_conn {
  struct iscsi_conn_ops *conn_ops;
  struct iscsi_param_list *param_list;
  void *auth_protocol;
  struct iscsi_portal_group *tpg;
};

#endif
