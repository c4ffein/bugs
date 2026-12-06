/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-ins for what drivers/firmware/efi/stmm/tee_stmm_efi.c
** uses.  linux/efi.h, linux/kernel.h, linux/slab.h, linux/tee_drv.h and
** linux/ucs2_string.h are empty files in shim/; the TEE UAPI structs and
** constants come from the system <linux/tee.h> (linux-libc-dev), which the
** driver includes directly.  EFI status values are the ones in
** include/linux/efi.h for a 64-bit kernel.
**
** The TEE transport (tee_client_invoke_func) is implemented by the test
** harness as a fake StandaloneMM variable service.  alloc_pages_exact is
** malloc of exactly the requested size, so ASan sees any access past the
** communication buffer, and free_pages_exact checks the size matches. */
#ifndef H26_STMM_PRELUDE_H
#define H26_STMM_PRELUDE_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <linux/tee.h>
#include "hegel_c.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef unsigned long long u64;
typedef u16 efi_char16_t;
typedef unsigned long efi_status_t;
typedef unsigned int gfp_t;
#define GFP_KERNEL  0u
#define __GFP_ZERO  1u
#define __packed    __attribute__ ((packed))
#define BIT(n)      (1UL << (n))
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define IS_ERR(p)   ((unsigned long) (p) >= (unsigned long) -4095)
#define ERR_PTR(e)  ((void *) (long) (e))

typedef struct { u8 b[16]; } guid_t;
typedef guid_t efi_guid_t __attribute__ ((aligned (__alignof__ (u32))));
typedef struct { u8 b[16]; } uuid_t;
#define EFI_GUID(a, b, c, d...) ((efi_guid_t) { {					\
  (a) & 0xff, ((a) >> 8) & 0xff, ((a) >> 16) & 0xff, ((a) >> 24) & 0xff,	\
  (b) & 0xff, ((b) >> 8) & 0xff, (c) & 0xff, ((c) >> 8) & 0xff, d } })
#define UUID_INIT(a, b, c, d...) ((uuid_t) { {					\
  ((a) >> 24) & 0xff, ((a) >> 16) & 0xff, ((a) >> 8) & 0xff, (a) & 0xff,	\
  ((b) >> 8) & 0xff, (b) & 0xff, ((c) >> 8) & 0xff, (c) & 0xff, d } })
static inline void export_uuid (u8 *dst, const uuid_t *src) { memcpy (dst, src, 16); }

#define EFI_SUCCESS           0
#define EFI_INVALID_PARAMETER (2 | (1UL << 63))
#define EFI_UNSUPPORTED       (3 | (1UL << 63))
#define EFI_BUFFER_TOO_SMALL  (5 | (1UL << 63))
#define EFI_DEVICE_ERROR      (7 | (1UL << 63))
#define EFI_WRITE_PROTECTED   (8 | (1UL << 63))
#define EFI_OUT_OF_RESOURCES  (9 | (1UL << 63))
#define EFI_NOT_FOUND         (14 | (1UL << 63))
#define EFI_ACCESS_DENIED     (15 | (1UL << 63))
#define EFI_VAR_NAME_LEN      1024

/* lib/ucs2_string.c's contract: number of u16 before the first 0, at most
** maxlength. */
static inline unsigned long ucs2_strnlen (const efi_char16_t *s, size_t maxlength)
{
  unsigned long length = 0;
  while (*s++ != 0 && length < maxlength)
    length++;
  return length;
}

/* ---- efivars ---- */
typedef efi_status_t efi_get_variable_t (efi_char16_t *name, efi_guid_t *vendor, u32 *attr,
                                         unsigned long *data_size, void *data);
typedef efi_status_t efi_get_next_variable_t (unsigned long *name_size, efi_char16_t *name,
                                              efi_guid_t *vendor);
typedef efi_status_t efi_set_variable_t (efi_char16_t *name, efi_guid_t *vendor, u32 attr,
                                         unsigned long data_size, void *data);
typedef efi_status_t efi_query_variable_info_t (u32 attr, u64 *storage_space,
                                                u64 *remaining_space, u64 *max_variable_size);
typedef efi_status_t efi_query_variable_store_t (u32 attributes, unsigned long size,
                                                 bool nonblocking);
struct efivar_operations {
  efi_get_variable_t *get_variable;
  efi_get_next_variable_t *get_next_variable;
  efi_set_variable_t *set_variable;
  efi_set_variable_t *set_variable_nonblocking;
  efi_query_variable_store_t *query_variable_store;
  efi_query_variable_info_t *query_variable_info;
};
struct efivars { const struct efivar_operations *ops; };
static inline efi_status_t efi_query_variable_store (u32 a, unsigned long s, bool nb)
{ return EFI_SUCCESS; }
static inline int efivars_register (struct efivars *e, const struct efivar_operations *o)
{ e->ops = o; return 0; }
static inline int efivars_unregister (struct efivars *e) { e->ops = NULL; return 0; }
static inline void efivars_generic_ops_register (void) { }
static inline void efivars_generic_ops_unregister (void) { }

/* ---- device / printing ---- */
struct device { int dummy; };
#define dev_err(dev, ...) ((void) (dev))
#define dev_dbg(dev, ...) ((void) (dev))
#define pr_info(...)      ((void) 0)
static inline int devm_add_action_or_reset (struct device *d, void (*fn) (void *), void *data)
{ return 0; }
#define MODULE_DEVICE_TABLE(t, n)
#define MODULE_LICENSE(x)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)

/* ---- page allocation: exact-size heap blocks ---- */
void *h_alloc_pages_exact (size_t size);
void h_free_pages_exact (void *p, size_t size);
#define alloc_pages_exact(size, gfp) h_alloc_pages_exact (size)
#define free_pages_exact(p, size)    h_free_pages_exact ((p), (size))

/* ---- TEE client API (include/linux/tee_drv.h) ---- */
struct tee_context { int dummy; };
struct tee_shm { void *kaddr; size_t size; };
struct tee_param_memref { size_t shm_offs; size_t size; struct tee_shm *shm; };
struct tee_param_value { u64 a, b, c; };
struct tee_param {
  u64 attr;
  union { struct tee_param_memref memref; struct tee_param_value value; } u;
};
struct tee_client_device_id { uuid_t uuid; };
struct tee_client_device { struct device dev; };
struct device_driver { const char *name; };
struct tee_client_driver {
  const struct tee_client_device_id *id_table;
  int (*probe) (struct tee_client_device *);
  void (*remove) (struct tee_client_device *);
  struct device_driver driver;
};
#define module_tee_client_driver(d) struct tee_client_driver *h_registered_driver = &d

struct tee_context *tee_client_open_context (struct tee_context *start,
                                             int (*match) (struct tee_ioctl_version_data *,
                                                           const void *),
                                             const void *data, void *vers);
static inline void tee_client_close_context (struct tee_context *c) { }
int tee_client_open_session (struct tee_context *ctx, struct tee_ioctl_open_session_arg *arg,
                             struct tee_param *param);
static inline int tee_client_close_session (struct tee_context *c, u32 s) { return 0; }
struct tee_shm *tee_shm_register_kernel_buf (struct tee_context *ctx, void *addr, size_t len);
void tee_shm_free (struct tee_shm *shm);
int tee_client_invoke_func (struct tee_context *ctx, struct tee_ioctl_invoke_arg *arg,
                            struct tee_param *param);

#endif
