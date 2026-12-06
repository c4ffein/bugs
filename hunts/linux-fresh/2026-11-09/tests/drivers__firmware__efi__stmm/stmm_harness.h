/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for drivers/firmware/efi/stmm/tee_stmm_efi.c: compiles the
** driver here and plays OP-TEE + StandaloneMM on the other side of
** tee_client_invoke_func, with a small variable store that follows EDK2's
** VariableSmm.c handler rules (sizes checked against the communication
** buffer, names NUL-terminated within name_size, BUFFER_TOO_SMALL reports
** the needed size, data_size 0 or attributes 0 deletes, read-only
** properties).  Every malformed message the driver sends fails the case
** with its own assert line. */
#ifndef H26_STMM_HARNESS_H
#define H26_STMM_HARNESS_H

#include "prelude_stmm.h"
#include "drivers/firmware/efi/stmm/tee_stmm_efi.c"

/* ---- exact-size allocations ---- */
#define H_MAX_ALLOCS 16
static void *h_alloc_p[H_MAX_ALLOCS];
static size_t h_alloc_sz[H_MAX_ALLOCS];

void *h_alloc_pages_exact (size_t size)
{
  if (size > (64u << 20))
    return NULL;   /* alloc_pages_exact fails for absurd sizes */
  void *p = calloc (1, size ? size : 1);
  for (int i = 0; i < H_MAX_ALLOCS; i++)
    if (!h_alloc_p[i]) {
      h_alloc_p[i] = p;
      h_alloc_sz[i] = size;
      return p;
    }
  hegel_fail ("harness: too many live communication buffers");
  return NULL;
}

void h_free_pages_exact (void *p, size_t size)
{
  for (int i = 0; i < H_MAX_ALLOCS; i++)
    if (h_alloc_p[i] == p) {
      HEGEL_ASSERT (h_alloc_sz[i] == size, "free_pages_exact size %zu, allocated %zu", size,
                    h_alloc_sz[i]);
      free (p);
      h_alloc_p[i] = NULL;
      return;
    }
  HEGEL_ASSERT (p == NULL, "free_pages_exact of an unknown buffer");
}

static int h_live_allocs (void)
{
  int n = 0;
  for (int i = 0; i < H_MAX_ALLOCS; i++)
    n += h_alloc_p[i] != NULL;
  return n;
}

/* ---- TEE side ---- */
static struct tee_context h_ctx;
static struct tee_shm h_shm;
static int h_shm_live;
/* failure injection for the transport */
static int h_invoke_rc;          /* tee_client_invoke_func return */
static u32 h_invoke_ret;         /* arg->ret */
static long long h_spm_ret;      /* param[1].u.value.a (SPM status) */

struct tee_context *tee_client_open_context (struct tee_context *start,
                                             int (*match) (struct tee_ioctl_version_data *,
                                                           const void *),
                                             const void *data, void *vers)
{
  struct tee_ioctl_version_data v = { .impl_id = TEE_IMPL_ID_OPTEE };
  return match (&v, data) ? &h_ctx : ERR_PTR (-ENOENT);
}

int tee_client_open_session (struct tee_context *ctx, struct tee_ioctl_open_session_arg *arg,
                             struct tee_param *param)
{
  static const u8 pta[16] = { 0xed, 0x32, 0xd5, 0x33, 0x99, 0xe6, 0x42, 0x09,
                              0x9c, 0xc0, 0x2d, 0x72, 0xcd, 0xd9, 0x98, 0xa7 };
  HEGEL_ASSERT (memcmp (arg->uuid, pta, 16) == 0, "session opened with a wrong PTA UUID");
  arg->session = 7;
  arg->ret = 0;
  return 0;
}

struct tee_shm *tee_shm_register_kernel_buf (struct tee_context *ctx, void *addr, size_t len)
{
  HEGEL_ASSERT (!h_shm_live, "second shm registered while one is live");
  h_shm.kaddr = addr;
  h_shm.size = len;
  h_shm_live = 1;
  return &h_shm;
}

void tee_shm_free (struct tee_shm *shm)
{
  HEGEL_ASSERT (shm == &h_shm && h_shm_live, "tee_shm_free of an unknown shm");
  h_shm_live = 0;
}

/* ---- StandaloneMM variable store ---- */
#define H_MAX_VARS 24
#define H_MAX_NAME 1100      /* u16 units, terminator included */
#define H_MAX_DATA 4096
struct h_var {
  bool used;
  efi_guid_t guid;
  u16 name[H_MAX_NAME];
  size_t name_units;       /* including the terminator */
  u32 attr;
  u8 data[H_MAX_DATA];
  size_t size;
  bool ro;
};
static struct h_var h_vars[H_MAX_VARS];
static size_t h_fw_payload;            /* reported by GET_PAYLOAD_SIZE */
static u64 h_fw_query[3];
static int h_msgs;

static size_t h_u16len (const u16 *s, size_t max)
{
  size_t n = 0;
  while (n < max && s[n])
    n++;
  return n;
}

/* name is NUL-terminated within max_units u16s (callers check). */
static struct h_var *h_find (const efi_guid_t *g, const u16 *name, size_t max_units)
{
  size_t units = h_u16len (name, max_units) + 1;
  for (int i = 0; i < H_MAX_VARS; i++) {
    struct h_var *v = &h_vars[i];
    if (v->used && !memcmp (&v->guid, g, sizeof *g) && v->name_units == units
        && !memcmp (v->name, name, (units - 1) * 2))
      return v;
  }
  return NULL;
}

static struct h_var *h_store_put (const efi_guid_t *g, const u16 *name, u32 attr,
                                  const void *data, size_t size, bool ro)
{
  struct h_var *v = h_find (g, name, H_MAX_NAME - 1);
  for (int i = 0; !v && i < H_MAX_VARS; i++)
    if (!h_vars[i].used)
      v = &h_vars[i];
  if (!v || size > H_MAX_DATA)
    return NULL;
  if (!v->used) {
    v->used = true;
    v->guid = *g;
    v->name_units = h_u16len (name, H_MAX_NAME - 1) + 1;
    memcpy (v->name, name, v->name_units * 2);
    v->name[v->name_units - 1] = 0;
    v->ro = ro;
  }
  v->attr = attr;
  memcpy (v->data, data, size);
  v->size = size;
  return v;
}

/* a + b fits in room, without wrapping */
static bool h_fits (size_t room, size_t a, size_t b) { return a <= room && b <= room - a; }

static bool h_name_ok (const u16 *name, size_t name_size)
{
  return name_size >= 2 && !(name_size & 1) && name[name_size / 2 - 1] == 0;
}

static efi_status_t h_stmm (size_t func, u8 *p, size_t plen)
{
  switch (func) {
  case SMM_VARIABLE_FUNCTION_GET_PAYLOAD_SIZE: {
    HEGEL_ASSERT (plen >= sizeof (struct smm_variable_payload_size), "short GET_PAYLOAD_SIZE");
    ((struct smm_variable_payload_size *) p)->size = h_fw_payload;
    return EFI_SUCCESS;
  }
  case SMM_VARIABLE_FUNCTION_GET_VARIABLE: {
    struct smm_variable_access *a = (void *) p;
    HEGEL_ASSERT (plen >= MM_VARIABLE_ACCESS_HEADER_SIZE, "short GET_VARIABLE");
    HEGEL_ASSERT (h_fits (plen - MM_VARIABLE_ACCESS_HEADER_SIZE, a->name_size, a->data_size),
                  "GET_VARIABLE: name_size %zu + data_size %zu exceed payload %zu",
                  a->name_size, a->data_size, plen - MM_VARIABLE_ACCESS_HEADER_SIZE);
    HEGEL_ASSERT (h_name_ok (a->name, a->name_size), "GET_VARIABLE: name not terminated");
    struct h_var *v = h_find (&a->guid, a->name, a->name_size / 2);
    if (!v)
      return EFI_NOT_FOUND;
    if (a->data_size < v->size) {
      a->data_size = v->size;
      return EFI_BUFFER_TOO_SMALL;
    }
    memcpy ((u8 *) a->name + a->name_size, v->data, v->size);
    a->data_size = v->size;
    a->attr = v->attr;
    return EFI_SUCCESS;
  }
  case SMM_VARIABLE_FUNCTION_GET_NEXT_VARIABLE_NAME: {
    struct smm_variable_getnext *g = (void *) p;
    HEGEL_ASSERT (plen >= MM_VARIABLE_GET_NEXT_HEADER_SIZE, "short GET_NEXT");
    HEGEL_ASSERT (h_fits (plen - MM_VARIABLE_GET_NEXT_HEADER_SIZE, g->name_size, 0),
                  "GET_NEXT: name_size %zu exceeds payload", g->name_size);
    HEGEL_ASSERT (g->name_size >= 2 && h_u16len (g->name, g->name_size / 2) < g->name_size / 2,
                  "GET_NEXT: name not terminated within name_size");
    int start = 0;
    if (g->name[0]) {
      struct h_var *cur = h_find (&g->guid, g->name, g->name_size / 2);
      if (!cur)
        return EFI_INVALID_PARAMETER;
      start = (int) (cur - h_vars) + 1;
    }
    for (int i = start; i < H_MAX_VARS; i++) {
      struct h_var *v = &h_vars[i];
      if (!v->used)
        continue;
      if (g->name_size < v->name_units * 2) {
        g->name_size = v->name_units * 2;
        return EFI_BUFFER_TOO_SMALL;
      }
      memcpy (g->name, v->name, v->name_units * 2);
      g->name_size = v->name_units * 2;
      g->guid = v->guid;
      return EFI_SUCCESS;
    }
    return EFI_NOT_FOUND;
  }
  case SMM_VARIABLE_FUNCTION_SET_VARIABLE: {
    struct smm_variable_access *a = (void *) p;
    HEGEL_ASSERT (plen >= MM_VARIABLE_ACCESS_HEADER_SIZE, "short SET_VARIABLE");
    HEGEL_ASSERT (h_fits (plen - MM_VARIABLE_ACCESS_HEADER_SIZE, a->name_size, a->data_size),
                  "SET_VARIABLE: name_size %zu + data_size %zu exceed payload %zu",
                  a->name_size, a->data_size, plen - MM_VARIABLE_ACCESS_HEADER_SIZE);
    HEGEL_ASSERT (h_name_ok (a->name, a->name_size), "SET_VARIABLE: name not terminated");
    struct h_var *v = h_find (&a->guid, a->name, a->name_size / 2);
    if (v && v->ro)
      return EFI_WRITE_PROTECTED;
    if (a->data_size == 0 || a->attr == 0) {
      if (!v)
        return EFI_NOT_FOUND;
      v->used = false;
      return EFI_SUCCESS;
    }
    if (!h_store_put (&a->guid, a->name, a->attr, (u8 *) a->name + a->name_size, a->data_size,
                      false))
      return EFI_OUT_OF_RESOURCES;
    return EFI_SUCCESS;
  }
  case SMM_VARIABLE_FUNCTION_QUERY_VARIABLE_INFO: {
    struct smm_variable_query_info *q = (void *) p;
    HEGEL_ASSERT (plen >= sizeof *q, "short QUERY_VARIABLE_INFO");
    q->max_variable_storage = h_fw_query[0];
    q->remaining_variable_storage = h_fw_query[1];
    q->max_variable_size = h_fw_query[2];
    return EFI_SUCCESS;
  }
  case SMM_VARIABLE_FUNCTION_VAR_CHECK_VARIABLE_PROPERTY_GET: {
    struct smm_variable_var_check_property *c = (void *) p;
    HEGEL_ASSERT (plen >= sizeof *c, "short PROPERTY_GET");
    HEGEL_ASSERT (h_fits (plen - sizeof *c, c->name_size, 0), "PROPERTY_GET: name too long");
    HEGEL_ASSERT (h_name_ok (c->name, c->name_size), "PROPERTY_GET: name not terminated");
    struct h_var *v = h_find (&c->guid, c->name, c->name_size / 2);
    if (!v || !v->ro)
      return EFI_NOT_FOUND;
    c->property.revision = VAR_CHECK_VARIABLE_PROPERTY_REVISION;
    c->property.property = VAR_CHECK_VARIABLE_PROPERTY_READ_ONLY;
    c->property.attributes = v->attr;
    c->property.minsize = 0;
    c->property.maxsize = ~(size_t) 0;
    return EFI_SUCCESS;
  }
  default:
    HEGEL_ASSERT (0, "unexpected SMM function %zu", func);
    return EFI_UNSUPPORTED;
  }
}

int tee_client_invoke_func (struct tee_context *ctx, struct tee_ioctl_invoke_arg *arg,
                            struct tee_param *param)
{
  h_msgs++;
  HEGEL_ASSERT (ctx == &h_ctx && arg->func == PTA_STMM_CMD_COMMUNICATE && arg->session == 7
                  && arg->num_params == 4, "bad invoke arguments");
  HEGEL_ASSERT (param[0].attr == TEE_IOCTL_PARAM_ATTR_TYPE_MEMREF_INOUT
                  && param[0].u.memref.shm == &h_shm && h_shm_live
                  && param[0].u.memref.size == h_shm.size, "bad memref parameter");
  u8 *buf = h_shm.kaddr;
  size_t len = h_shm.size;
  HEGEL_ASSERT (len >= MM_COMMUNICATE_HEADER_SIZE + MM_VARIABLE_COMMUNICATE_SIZE,
                "communication buffer of %zu bytes", len);
  struct efi_mm_communicate_header *mh = (void *) buf;
  const efi_guid_t g = EFI_MM_VARIABLE_GUID;
  HEGEL_ASSERT (!memcmp (&mh->header_guid, &g, sizeof g), "wrong MM header GUID");
  HEGEL_ASSERT (mh->message_len + MM_COMMUNICATE_HEADER_SIZE == len,
                "message_len %zu inconsistent with buffer %zu", (size_t) mh->message_len, len);
  struct smm_variable_communicate_header *vh = (void *) mh->data;
  size_t plen = mh->message_len - MM_VARIABLE_COMMUNICATE_SIZE;
  if (vh->function != SMM_VARIABLE_FUNCTION_GET_PAYLOAD_SIZE)
    HEGEL_ASSERT (plen <= h_fw_payload, "payload %zu above the firmware's %zu", plen,
                  h_fw_payload);
  if (h_invoke_rc || h_invoke_ret) {
    arg->ret = h_invoke_ret;
    return h_invoke_rc;
  }
  vh->ret_status = h_stmm (vh->function, vh->data, plen);
  param[1].u.value.a = (u64) h_spm_ret;
  arg->ret = 0;
  return 0;
}

/* ---- setup ---- */
static struct tee_client_device h_tdev;

static void h_reset (void)
{
  memset (h_vars, 0, sizeof h_vars);
  memset (h_alloc_p, 0, sizeof h_alloc_p);
  h_shm_live = 0;
  h_invoke_rc = 0; h_invoke_ret = 0; h_spm_ret = ARM_SVC_SPM_RET_SUCCESS;
  h_msgs = 0;
  max_buffer_size = 0;
  max_payload_size = 0;
  memset (&pvt_data, 0, sizeof pvt_data);
  tee_efivars.ops = NULL;
}

/* Probe with a firmware payload size; returns probe's result. */
static int h_probe (size_t fw_payload)
{
  h_fw_payload = fw_payload;
  return tee_stmm_efi_probe (&h_tdev);
}

static const efi_guid_t h_guids[2] = {
  EFI_GUID (0x8be4df61, 0x93ca, 0x11d2, 0xaa, 0x0d, 0x00, 0xe0, 0x98, 0x03, 0x2b, 0x8c),
  EFI_GUID (0x12345678, 0x1234, 0x5678, 0x9a, 0xbc, 0xde, 0xf0, 0x12, 0x34, 0x56, 0x78),
};

/* A NUL-terminated name of 1..maxlen units from a small alphabet (so that
** names collide), written into out (maxlen + 1 units). Returns units
** without the terminator. */
static size_t h_draw_name (hegel_testcase *tc, u16 *out, int maxlen)
{
  static const u16 alpha[] = { 'A', 'B', 'c', 0x00e9, 0x4e2d, 0xffff };
  int n = hegel_draw_int (tc, 1, maxlen);
  for (int i = 0; i < n; i++)
    out[i] = alpha[hegel_draw_int (tc, 0, 5)];
  out[n] = 0;
  return (size_t) n;
}

static const char *h_status (efi_status_t s)
{
  switch (s) {
  case EFI_SUCCESS: return "SUCCESS";
  case EFI_INVALID_PARAMETER: return "INVALID_PARAMETER";
  case EFI_UNSUPPORTED: return "UNSUPPORTED";
  case EFI_BUFFER_TOO_SMALL: return "BUFFER_TOO_SMALL";
  case EFI_DEVICE_ERROR: return "DEVICE_ERROR";
  case EFI_WRITE_PROTECTED: return "WRITE_PROTECTED";
  case EFI_OUT_OF_RESOURCES: return "OUT_OF_RESOURCES";
  case EFI_NOT_FOUND: return "NOT_FOUND";
  case EFI_ACCESS_DENIED: return "ACCESS_DENIED";
  default: return "?";
  }
}

#endif
