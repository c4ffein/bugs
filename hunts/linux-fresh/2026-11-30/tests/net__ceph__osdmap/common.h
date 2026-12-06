/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* The code under test, compiled into the test's own translation unit so the
** sanitizers instrument it and the tests reach its static functions:
**
**   net/ceph/osdmap.c            the target
**   net/ceph/decode.c            ceph_decode_entity_addr / _addrvec (it calls)
**   net/ceph/crush/crush.c       crush_destroy (it calls)
**   net/ceph/crush/mapper.c      crush_do_rule, crush_find_rule (it calls)
**   net/ceph/crush/hash.c        crush_hash32_* (it calls)
**   net/ceph/ceph_hash.c         ceph_str_hash (it calls)
**   tools/lib/rbtree.c           the kernel's rbtree, userspace copy
**
** Nothing is copied: the K_C_* macros are the files' paths in the kernel
** checkout, set by the Makefile.  A test includes this header first and
** no system header after it (kshim.h renames sockaddr_storage). */
#ifndef OSDMAP_COMMON_H
#define OSDMAP_COMMON_H

#include "kshim.h"

#include K_C_RBTREE

/* crush.h, crush.c, mapper.c and hash.c carry a userspace variant behind
** #ifndef __KERNEL__; the kernel variant is the one under test.  Defined only
** here, after every generic header has been read. */
#define __KERNEL__ 1

#include K_C_CRUSH_HASH
#include K_C_CRUSH
#include K_C_CRUSH_MAPPER
#include K_C_CEPH_HASH
#undef mix                      /* ceph_hash.c's helper macro */
#include K_C_DECODE
#include K_C_OSDMAP

#undef __KERNEL__

/* Leaks are checked by the tests themselves (shim_live_allocs), per case;
** LeakSanitizer would only see the blocks a failing case abandons. */
const char *__asan_default_options (void);
const char *__asan_default_options (void)
{
  return "detect_leaks=0:allocator_may_return_null=1";
}

/* ---- wire buffers ----
** The decoders get a heap block of exactly the message's size, so a read one
** byte past `end` is an ASan report.  (An empty message is a pointer to the
** end of a one-byte block.) */
typedef struct {
  uint8_t *base;
  uint8_t *p;      /* first byte of the message */
  size_t   n;
} t_wire;

static __attribute__ ((unused)) t_wire t_wire_new (const uint8_t *src, size_t n)
{
  t_wire w;

  w.n = n;
  if (n == 0) {
    w.base = malloc (1);
    w.p = w.base ? w.base + 1 : NULL;
  } else {
    w.base = malloc (n);
    w.p = w.base;
    if (w.base)
      memcpy (w.base, src, n);
  }
  if (w.base == NULL)
    hegel_health_fail ("t_wire_new: out of memory");
  return w;
}

static __attribute__ ((unused)) void t_wire_free (t_wire *w)
{
  free (w->base);
  w->base = NULL;
  w->p = NULL;
}

/* ---- using a map ----
** What net/ceph/osd_client.c (calc_target) and net/ceph/debugfs.c
** (osdmap_show) do with a decoded map: read every OSD slot, map PGs of every
** pool.  The sanitizers and the shim's BUG / WARN hooks are the oracle.
**
** known_types_only: skip pools whose type is neither replicated nor erasure.
** ceph_can_shift_osds () is BUG () for those; test_inc_failed_pool_then_map.c
** owns that, and the tests that pass 1 here look past it. */
static __attribute__ ((unused)) void
t_exercise_map (struct ceph_osdmap *map, const uint32_t *seeds, int n_seeds, int max_pools,
                int known_types_only)
{
  struct rb_node *n;
  unsigned long   sink = 0;
  int             pools = 0;
  u32             i;

  for (i = 0; i < map->max_osd; i++) {
    char sb[64];

    sink += map->osd_state[i];
    sink += map->osd_weight[i];
    sink += map->osd_addr[i].nonce;
    sink += ceph_get_primary_affinity (map, (int) i);
    sink += ceph_osd_is_up (map, (int) i);
    ceph_osdmap_state_str (sb, sizeof (sb), map->osd_state[i]);
    sink += (unsigned char) sb[0];
  }

  for (n = rb_first (&map->pg_pools); n != NULL && pools < max_pools; n = rb_next (n), pools++) {
    struct ceph_pg_pool_info *pi = rb_entry (n, struct ceph_pg_pool_info, node);
    int                       k;

    if (known_types_only && pi->type != CEPH_POOL_TYPE_REP && pi->type != CEPH_POOL_TYPE_EC)
      continue;
    for (k = 0; k < n_seeds; k++) {
      struct ceph_pg   raw;
      struct ceph_osds up, acting;

      raw.pool = (uint64_t) pi->id;
      raw.seed = seeds[k];
      ceph_pg_to_up_acting_osds (map, pi, &raw, &up, &acting);
      sink += (unsigned long) up.size + (unsigned long) acting.size;
    }
  }
  (void) sink;
}

#endif /* OSDMAP_COMMON_H */
