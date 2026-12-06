/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* A small model of debugfs for visl-debugfs.c: directories and blob files
** are heap-allocated dentries with a name and a parent; creating a name
** that already exists under the same parent fails with -EEXIST (as
** debugfs_create_file does).  kshim_debugfs_live counts live dentries so a
** test can check that everything created was removed. */
#ifndef KSHIM_LINUX_DEBUGFS_H
#define KSHIM_LINUX_DEBUGFS_H
#include <kshim.h>
struct debugfs_blob_wrapper { void * data; unsigned long size; };

struct dentry {
  char                          name[64];
  struct dentry *               parent;
  struct debugfs_blob_wrapper * blob;
  struct dentry *               kshim_next;      /* registry of live dentries */
};

static struct dentry * kshim_debugfs_head;
static int kshim_debugfs_live;

static inline struct dentry * kshim_debugfs_new (const char * name, struct dentry * parent,
                                                 struct debugfs_blob_wrapper * blob)
{
  struct dentry * d;
  for (d = kshim_debugfs_head; d; d = d->kshim_next)
    if (d->parent == parent && strcmp (d->name, name) == 0)
      return (struct dentry *) ERR_PTR (-EEXIST);
  d = (struct dentry *) calloc (1, sizeof *d);
  if (!d)
    return (struct dentry *) ERR_PTR (-ENOMEM);
  snprintf (d->name, sizeof d->name, "%s", name);
  d->parent = parent;
  d->blob = blob;
  d->kshim_next = kshim_debugfs_head;
  kshim_debugfs_head = d;
  kshim_debugfs_live++;
  return d;
}
static inline struct dentry * debugfs_create_dir (const char * name, struct dentry * parent)
{
  return kshim_debugfs_new (name, parent, NULL);
}
static inline struct dentry * debugfs_create_blob (const char * name, unsigned int mode,
                                                   struct dentry * parent,
                                                   struct debugfs_blob_wrapper * blob)
{
  (void) mode;
  return kshim_debugfs_new (name, parent, blob);
}
/* Unlink and free one dentry (NULL and error pointers are ignored, as in
** the kernel). */
static inline void debugfs_remove (struct dentry * d)
{
  struct dentry ** pp;
  if (!d || IS_ERR (d))
    return;
  for (pp = &kshim_debugfs_head; *pp; pp = &(*pp)->kshim_next)
    if (*pp == d) {
      *pp = d->kshim_next;
      free (d);
      kshim_debugfs_live--;
      return;
    }
  kshim_warn (__FILE__, __LINE__, "debugfs_remove of an unknown dentry");
}
static inline void debugfs_remove_recursive (struct dentry * d)
{
  struct dentry * c;
  int again = 1;
  if (!d || IS_ERR (d))
    return;
  while (again) {
    again = 0;
    for (c = kshim_debugfs_head; c; c = c->kshim_next)
      if (c->parent == d) {
        debugfs_remove_recursive (c);
        again = 1;
        break;
      }
  }
  debugfs_remove (d);
}
#endif
