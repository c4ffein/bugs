/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* kernfs_harness.h: compiles the kernel's lib/rbtree.c, fs/kernfs/dir.c and
** fs/kernfs/symlink.c straight from the checkout (one translation unit per
** test, so their static functions are reachable), provides the few symbols
** inode.c / file.c / mount.c would (stand-ins, written here), and a userspace
** model of a kernfs hierarchy the tests check the kernel structure against.
**
** Include this once, from a test_*.c. */

#ifndef KERNFS_HARNESS_H
#define KERNFS_HARNESS_H

#include <kshim.h>
#include "lib/rbtree.c"
#include "fs/kernfs/dir.c"
#include "fs/kernfs/symlink.c"

/* ---- stand-ins for symbols of mount.c / inode.c / file.c ---- */
const struct super_operations kernfs_sops = { 0 };
static struct kmem_cache kh_node_cache = { sizeof (struct kernfs_node) };
static struct kmem_cache kh_iattrs_cache = { sizeof (struct kernfs_iattrs) };
struct kmem_cache *kernfs_node_cache = &kh_node_cache;
struct kmem_cache *kernfs_iattrs_cache = &kh_iattrs_cache;
static struct kernfs_global_locks kh_global_locks;
struct kernfs_global_locks *kernfs_locks = &kh_global_locks;

/* Minimal: allocate the iattrs on demand and record uid/gid. */
int __kernfs_setattr (struct kernfs_node *kn, const struct iattr *iattr)
{
  if (!kn->iattr) {
    kn->iattr = kmem_cache_zalloc (kernfs_iattrs_cache, GFP_KERNEL);
    if (!kn->iattr)
      return -ENOMEM;
    INIT_LIST_HEAD (&kn->iattr->xattrs);
  }
  if (iattr->ia_valid & ATTR_UID)
    kn->iattr->ia_uid = iattr->ia_uid;
  if (iattr->ia_valid & ATTR_GID)
    kn->iattr->ia_gid = iattr->ia_gid;
  return 0;
}
int kernfs_iop_permission (const struct mnt_idmap *idmap, struct inode *inode, int mask)
{
  (void) idmap; (void) inode; (void) mask;
  return 0;
}
int kernfs_iop_setattr (const struct mnt_idmap *idmap, struct dentry *dentry,
                        struct iattr *iattr)
{
  (void) idmap; (void) dentry; (void) iattr;
  return 0;
}
int kernfs_iop_getattr (const struct mnt_idmap *idmap, const struct path *path,
                        struct kstat *stat, u32 request_mask, unsigned int query_flags)
{
  (void) idmap; (void) path; (void) stat; (void) request_mask; (void) query_flags;
  return 0;
}
ssize_t kernfs_iop_listxattr (struct dentry *dentry, char *buf, size_t size)
{
  (void) dentry; (void) buf; (void) size;
  return 0;
}
struct inode *kernfs_get_inode (struct super_block *sb, struct kernfs_node *kn)
{
  (void) sb; (void) kn;
  return NULL;
}
bool kernfs_should_drain_open_files (struct kernfs_node *kn) { (void) kn; return false; }
void kernfs_drain_open_files (struct kernfs_node *kn) { (void) kn; }

/* ---- the shim's global state, reset at the start of every case ---- */
static void kh_reset_shim (void)
{
  kshim_live = 0;
  kshim_alloc_count = 0;
  kshim_fail_at_alloc = -1;
  kshim_failed_allocs = 0;
  kshim_rcu_n = 0;
  kshim_hash_mode = 0;
  kshim_idr_start_cursor = 0;
}

/* Namespace tags (ids deliberately not in pointer order). */
static struct ns_common kh_ns_tags[4] = { { 0 }, { 907 }, { 13 }, { 400 } };
static const struct ns_common *kh_ns (int i) { return i ? &kh_ns_tags[i] : NULL; }

/* ---- names ---- */
/* A name of 1..maxlen characters from alphabet (small alphabets make
** duplicates and, with kshim_hash_mode 1, hash collisions likely). */
static int kh_gen_name (hegel_testcase *tc, char *buf, int cap, int maxlen, const char *alphabet)
{
  int k = (int) strlen (alphabet);
  int len = hegel_draw_int (tc, 1, maxlen < cap - 1 ? maxlen : cap - 1);
  int i;
  for (i = 0; i < len; i++)
    buf[i] = alphabet[hegel_draw_int (tc, 0, k - 1)];
  buf[len] = '\0';
  return len;
}

/* A long name, cheap to draw: length and a phase, then a fixed pattern. */
static char *kh_gen_long_name (hegel_testcase *tc, int minlen, int maxlen)
{
  int len = hegel_draw_int (tc, minlen, maxlen);
  int phase = hegel_draw_int (tc, 0, 25);
  char *s = hegel_alloc (tc, (size_t) len + 1);
  int i;
  for (i = 0; i < len; i++)
    s[i] = (char) ('a' + (phase + i * 7) % 26);
  s[len] = '\0';
  return s;
}

static char *kh_strdup (hegel_testcase *tc, const char *s)
{
  size_t n = strlen (s) + 1;
  char *p = hegel_alloc (tc, n);
  memcpy (p, s, n);
  return p;
}

/* ---- the model ---- */
#define KH_MAX 48

struct kh_node {
  struct kernfs_node *kn;   /* the test holds one reference on it */
  int parent;               /* model index, -1 for the root */
  char *name;               /* hegel_alloc'd */
  unsigned type;            /* KERNFS_DIR / KERNFS_FILE / KERNFS_LINK */
  int target;               /* links: model index of the target */
  bool alive;               /* linked into the hierarchy */
  bool empty_dir;
  int ns;                   /* index into kh_ns_tags, 0 = none */
};

struct kh_tree {
  hegel_testcase *tc;
  struct kernfs_root *root;
  struct kh_node *nodes;
  int n;
  bool check_active;        /* alive nodes must be active (roots without CREATE_DEACTIVATED) */
};

static void kh_begin (hegel_testcase *tc, struct kh_tree *t, unsigned int root_flags)
{
  kh_reset_shim ();
  memset (t, 0, sizeof *t);
  t->tc = tc;
  t->nodes = hegel_alloc (tc, KH_MAX * sizeof *t->nodes);
  t->root = kernfs_create_root (NULL, root_flags, NULL);
  HEGEL_ASSERT (!IS_ERR_OR_NULL (t->root), "kernfs_create_root failed: %ld", PTR_ERR (t->root));
  t->check_active = !(root_flags & KERNFS_ROOT_CREATE_DEACTIVATED);
  t->nodes[0].kn = t->root->kn;
  t->nodes[0].parent = -1;
  t->nodes[0].name = kh_strdup (tc, "");
  t->nodes[0].type = KERNFS_DIR;
  t->nodes[0].alive = true;
  kernfs_get (t->root->kn);
  t->n = 1;
}

/* Drop the test's references, destroy the hierarchy, let a grace period
** pass: every node, name and the root must be freed. */
static void kh_end (struct kh_tree *t)
{
  int i;
  for (i = t->n - 1; i >= 0; i--)
    kernfs_put (t->nodes[i].kn);
  kernfs_destroy_root (t->root);
  kshim_rcu_flush ();
  HEGEL_ASSERT (kshim_live == 0,
                "kernfs_destroy_root left %ld allocations alive (refcount leak)", kshim_live);
}

static int kh_index_of (const struct kh_tree *t, const struct kernfs_node *kn)
{
  int i;
  for (i = 0; i < t->n; i++)
    if (t->nodes[i].kn == kn)
      return i;
  return -1;
}

static int kh_find_child (const struct kh_tree *t, int parent, const char *name, int ns)
{
  int i;
  for (i = 1; i < t->n; i++)
    if (t->nodes[i].alive && t->nodes[i].parent == parent && t->nodes[i].ns == ns
        && strcmp (t->nodes[i].name, name) == 0)
      return i;
  return -1;
}

/* a is an ancestor of b, or b itself */
static bool kh_is_ancestor (const struct kh_tree *t, int a, int b)
{
  while (b >= 0) {
    if (a == b)
      return true;
    b = t->nodes[b].parent;
  }
  return false;
}

static int kh_depth (const struct kh_tree *t, int i)
{
  int d = 0;
  while (t->nodes[i].parent >= 0) {
    i = t->nodes[i].parent;
    d++;
  }
  return d;
}

static void kh_mark_removed (struct kh_tree *t, int i)
{
  int j;
  if (!t->nodes[i].alive)
    return;
  t->nodes[i].alive = false;
  for (j = 1; j < t->n; j++)
    if (t->nodes[j].alive && t->nodes[j].parent == i)
      kh_mark_removed (t, j);
}

/* Absolute path as kernfs_path() prints it: "/" for the root, "/a/b". */
static int kh_path (const struct kh_tree *t, int i, char *buf, size_t cap)
{
  int chain[KH_MAX + 1], n = 0, k;
  size_t len = 0;
  if (t->nodes[i].parent < 0)
    return snprintf (buf, cap, "/");
  while (t->nodes[i].parent >= 0) {
    chain[n++] = i;
    i = t->nodes[i].parent;
  }
  buf[0] = '\0';
  for (k = n - 1; k >= 0; k--)
    len += (size_t) snprintf (buf + (len < cap ? len : cap), len < cap ? cap - len : 0,
                              "/%s", t->nodes[chain[k]].name);
  return (int) len;
}

/* Pick a model index in [from, n) satisfying pred, starting at a drawn
** index; -1 if none. */
static int kh_pick (struct kh_tree *t, int from, bool (*pred) (const struct kh_tree *, int))
{
  int k, start;
  if (t->n <= from)
    return -1;
  start = hegel_draw_int (t->tc, from, t->n - 1);
  for (k = 0; k < t->n - from; k++) {
    int i = from + (start - from + k) % (t->n - from);
    if (!pred || pred (t, i))
      return i;
  }
  return -1;
}
static bool kh_is_dir (const struct kh_tree *t, int i) { return t->nodes[i].type == KERNFS_DIR; }
static bool kh_is_alive_dir (const struct kh_tree *t, int i)
{
  return t->nodes[i].type == KERNFS_DIR && t->nodes[i].alive;
}
static bool kh_is_alive (const struct kh_tree *t, int i) { return t->nodes[i].alive; }

static int kh_add_model (struct kh_tree *t, struct kernfs_node *kn, int parent,
                         const char *name, unsigned type, int ns)
{
  int i = t->n++;
  t->nodes[i].kn = kn;
  t->nodes[i].parent = parent;
  t->nodes[i].name = kh_strdup (t->tc, name);
  t->nodes[i].type = type;
  t->nodes[i].target = -1;
  t->nodes[i].alive = true;
  t->nodes[i].empty_dir = false;
  t->nodes[i].ns = ns;
  kernfs_get (kn);
  return i;
}

/* What kernfs_add_one() should answer for a new child of parent. */
static int kh_expect_add (const struct kh_tree *t, int parent, const char *name, int ns)
{
  const struct kh_node *p = &t->nodes[parent];
  if (p->type != KERNFS_DIR)
    return -EINVAL;
  if (!p->alive || p->empty_dir)
    return -ENOENT;
  if (kh_find_child (t, parent, name, ns) >= 0)
    return -EEXIST;
  return 0;
}

/* ---- operations: each runs the kernel call, checks its answer against
** the model and updates the model ---- */

static int kh_op_mkdir (struct kh_tree *t, int parent, const char *name, bool empty)
{
  int expect = kh_expect_add (t, parent, name, 0);
  struct kernfs_node *kn;
  char note[160];
  snprintf (note, sizeof note, "%s(parent=#%d, \"%s\")",
            empty ? "kernfs_create_empty_dir" : "kernfs_create_dir", parent, name);
  hegel_note (t->tc, note);
  if (empty)
    kn = kernfs_create_empty_dir (t->nodes[parent].kn, name);
  else
    kn = kernfs_create_dir (t->nodes[parent].kn, name, 0755, NULL);
  if (IS_ERR (kn)) {
    HEGEL_ASSERT (PTR_ERR (kn) == expect, "%s returned %ld, model expects %d",
                  note, PTR_ERR (kn), expect);
    return (int) PTR_ERR (kn);
  }
  HEGEL_ASSERT (kn && expect == 0, "%s succeeded, model expects %d", note, expect);
  {
    int i = kh_add_model (t, kn, parent, name, KERNFS_DIR, 0);
    t->nodes[i].empty_dir = empty;
    return i;
  }
}

/* A regular file node, built as __kernfs_create_file() (fs/kernfs/file.c)
** does: kernfs_new_node() + attr fields + kernfs_add_one(). */
static const struct kernfs_ops kh_file_ops = { 0 };
static struct kernfs_node *kh_create_file (struct kernfs_node *parent, const char *name,
                                           loff_t size, const struct ns_common *ns)
{
  struct kernfs_node *kn;
  int rc;
  kn = kernfs_new_node (parent, name, 0644 | S_IFREG, GLOBAL_ROOT_UID, GLOBAL_ROOT_GID,
                        KERNFS_FILE);
  if (!kn)
    return ERR_PTR (-ENOMEM);
  kn->attr.ops = &kh_file_ops;
  kn->attr.size = size;
  kn->ns = ns;
  rc = kernfs_add_one (kn);
  if (rc) {
    kernfs_put (kn);
    return ERR_PTR (rc);
  }
  return kn;
}

static int kh_op_file (struct kh_tree *t, int parent, const char *name)
{
  int expect = kh_expect_add (t, parent, name, 0);
  struct kernfs_node *kn;
  char note[160];
  snprintf (note, sizeof note, "create_file(parent=#%d, \"%s\")", parent, name);
  hegel_note (t->tc, note);
  kn = kh_create_file (t->nodes[parent].kn, name, 0, NULL);
  if (IS_ERR (kn)) {
    HEGEL_ASSERT (PTR_ERR (kn) == expect, "%s returned %ld, model expects %d",
                  note, PTR_ERR (kn), expect);
    return (int) PTR_ERR (kn);
  }
  HEGEL_ASSERT (expect == 0, "%s succeeded, model expects %d", note, expect);
  return kh_add_model (t, kn, parent, name, KERNFS_FILE, 0);
}

static int kh_op_link (struct kh_tree *t, int parent, const char *name, int target)
{
  int expect = kh_expect_add (t, parent, name, 0);
  struct kernfs_node *kn;
  char note[160];
  snprintf (note, sizeof note, "kernfs_create_link(parent=#%d, \"%s\", target=#%d)",
            parent, name, target);
  hegel_note (t->tc, note);
  kn = kernfs_create_link (t->nodes[parent].kn, name, t->nodes[target].kn);
  if (IS_ERR (kn)) {
    HEGEL_ASSERT (PTR_ERR (kn) == expect, "%s returned %ld, model expects %d",
                  note, PTR_ERR (kn), expect);
    return (int) PTR_ERR (kn);
  }
  HEGEL_ASSERT (expect == 0, "%s succeeded, model expects %d", note, expect);
  {
    int i = kh_add_model (t, kn, parent, name, KERNFS_LINK, 0);
    t->nodes[i].target = target;
    return i;
  }
}

static void kh_op_remove (struct kh_tree *t, int i)
{
  char note[96];
  snprintf (note, sizeof note, "kernfs_remove(#%d)", i);
  hegel_note (t->tc, note);
  kernfs_remove (t->nodes[i].kn);
  kh_mark_removed (t, i);
}

static void kh_op_remove_by_name (struct kh_tree *t, int parent, const char *name)
{
  int victim = kh_find_child (t, parent, name, 0);
  int ret;
  char note[160];
  snprintf (note, sizeof note, "kernfs_remove_by_name(#%d, \"%s\")", parent, name);
  hegel_note (t->tc, note);
  ret = kernfs_remove_by_name (t->nodes[parent].kn, name);
  HEGEL_ASSERT (ret == (victim >= 0 ? 0 : -ENOENT), "%s returned %d, model expects %d",
                note, ret, victim >= 0 ? 0 : -ENOENT);
  if (victim >= 0)
    kh_mark_removed (t, victim);
}

/* new_parent must be a directory outside i's subtree. */
static int kh_op_rename (struct kh_tree *t, int i, int new_parent, const char *new_name)
{
  struct kh_node *n = &t->nodes[i], *np = &t->nodes[new_parent];
  int expect, ret;
  char note[200];
  if (!n->alive || !np->alive || np->empty_dir)
    expect = -ENOENT;
  else if (n->parent == new_parent && strcmp (n->name, new_name) == 0)
    expect = 0;
  else if (kh_find_child (t, new_parent, new_name, 0) >= 0)
    expect = -EEXIST;
  else
    expect = 0;
  snprintf (note, sizeof note, "kernfs_rename(#%d \"%s\" -> parent #%d, \"%s\")",
            i, n->name, new_parent, new_name);
  hegel_note (t->tc, note);
  ret = kernfs_rename (n->kn, np->kn, new_name);
  HEGEL_ASSERT (ret == expect, "%s returned %d, model expects %d", note, ret, expect);
  if (ret == 0) {
    n->parent = new_parent;
    n->name = kh_strdup (t->tc, new_name);
  }
  return ret;
}

/* ---- invariants ---- */

/* Red-black validity of a subtree: returns its black height, -1 if broken. */
static int kh_rb_check (const struct rb_node *node, const struct rb_node *parent)
{
  int l, r;
  if (!node)
    return 1;
  if (rb_parent (node) != parent)
    return -1;
  if (rb_is_red (node) && ((node->rb_left && rb_is_red (node->rb_left))
                           || (node->rb_right && rb_is_red (node->rb_right))))
    return -1;
  l = kh_rb_check (node->rb_left, node);
  r = kh_rb_check (node->rb_right, node);
  if (l < 0 || r < 0 || l != r)
    return -1;
  return l + (rb_is_black (node) ? 1 : 0);
}

/* One directory's sibling tree against the model. */
static void kh_check_dir (struct kh_tree *t, int d)
{
  struct kernfs_node *dir = t->nodes[d].kn;
  struct rb_node *rbn;
  struct kernfs_node *prev = NULL;
  int count = 0, model_count = 0, dirs = 0, j;
  const struct rb_node *top = dir->dir.children.rb_node;

  HEGEL_ASSERT (!top || rb_is_black (top), "dir #%d: rbtree root is red", d);
  HEGEL_ASSERT (kh_rb_check (top, NULL) >= 0, "dir #%d: sibling rbtree is not a valid red-black tree", d);
  HEGEL_ASSERT (dir->dir.root == t->root, "dir #%d: dir.root is not the hierarchy's root", d);

  for (rbn = rb_first (&dir->dir.children); rbn; rbn = rb_next (rbn)) {
    struct kernfs_node *kn = rb_to_kn (rbn);
    int i = kh_index_of (t, kn);
    count++;
    HEGEL_ASSERT (i > 0, "dir #%d: sibling tree holds a node the test never created", d);
    HEGEL_ASSERT (t->nodes[i].alive && t->nodes[i].parent == d,
                  "dir #%d: sibling tree holds #%d \"%s\" (model: alive=%d parent=#%d)",
                  d, i, t->nodes[i].name, t->nodes[i].alive, t->nodes[i].parent);
    HEGEL_ASSERT (rcu_access_pointer (kn->__parent) == dir,
                  "#%d: in dir #%d's tree but its parent pointer differs", i, d);
    if (kernfs_type (kn) == KERNFS_DIR)
      dirs++;
    if (prev)
      HEGEL_ASSERT (kernfs_sd_compare (prev, kn) < 0,
                    "dir #%d: siblings out of order (\"%s\" before \"%s\")",
                    d, kernfs_rcu_name (prev), kernfs_rcu_name (kn));
    prev = kn;
  }
  for (j = 1; j < t->n; j++)
    if (t->nodes[j].alive && t->nodes[j].parent == d)
      model_count++;
  HEGEL_ASSERT (count == model_count, "dir #%d: %d entries in the rbtree, model has %d",
                d, count, model_count);
  HEGEL_ASSERT (dir->dir.subdirs == (unsigned long) dirs,
                "dir #%d: subdirs=%lu but %d directory children", d, dir->dir.subdirs, dirs);
}

static void kh_check (struct kh_tree *t)
{
  int i, j;
  HEGEL_ASSERT (t->root->kn == t->nodes[0].kn, "root->kn changed");
  for (i = 0; i < t->n; i++) {
    struct kh_node *m = &t->nodes[i];
    struct kernfs_node *kn = m->kn;
    int expect_count = (m->alive ? 1 : 0) + 1;
    for (j = 1; j < t->n; j++) {
      if (t->nodes[j].parent == i)
        expect_count++;
      if (t->nodes[j].type == KERNFS_LINK && t->nodes[j].target == i)
        expect_count++;
    }
    HEGEL_ASSERT (atomic_read (&kn->count) == expect_count,
                  "#%d \"%s\" (alive=%d): count=%d, expected %d", i, m->name, m->alive,
                  atomic_read (&kn->count), expect_count);
    HEGEL_ASSERT (kernfs_type (kn) == m->type, "#%d: type %u, model %u", i,
                  (unsigned) kernfs_type (kn), m->type);
    if (m->alive) {
      HEGEL_ASSERT (strcmp (kernfs_rcu_name (kn), m->name) == 0,
                    "#%d: name \"%s\", model \"%s\"", i, kernfs_rcu_name (kn), m->name);
      HEGEL_ASSERT (!(kn->flags & KERNFS_REMOVING), "#%d: alive but KERNFS_REMOVING", i);
      if (i > 0) {
        HEGEL_ASSERT (rcu_access_pointer (kn->__parent) == t->nodes[m->parent].kn,
                      "#%d: parent pointer is not model parent #%d", i, m->parent);
        HEGEL_ASSERT (!RB_EMPTY_NODE (&kn->rb), "#%d: alive but not linked", i);
        HEGEL_ASSERT (kn->hash == kernfs_name_hash (m->name, kh_ns (m->ns)),
                      "#%d: hash %u is not kernfs_name_hash(name)", i, kn->hash);
      }
      if (t->check_active)
        HEGEL_ASSERT (atomic_read (&kn->active) >= 0, "#%d: alive but inactive (%d)",
                      i, atomic_read (&kn->active));
      if (m->type == KERNFS_DIR)
        kh_check_dir (t, i);
    } else {
      HEGEL_ASSERT (RB_EMPTY_NODE (&kn->rb), "#%d: removed but still linked", i);
      HEGEL_ASSERT (kn->flags & KERNFS_REMOVING, "#%d: removed without KERNFS_REMOVING", i);
      HEGEL_ASSERT (atomic_read (&kn->active) == KN_DEACTIVATED_BIAS,
                    "#%d: removed but active=%d", i, atomic_read (&kn->active));
    }
  }
}

/* ---- readdir plumbing: a struct file over a kernfs directory ---- */
struct kh_dirfile {
  struct super_block sb;
  struct kernfs_super_info info;
  struct inode inode;
  struct dentry dentry;
  struct file file;
  struct kernfs_node *dir;
};

static void kh_dirfile_open (struct kh_dirfile *f, struct kernfs_node *dir,
                             const struct ns_common *ns)
{
  memset (f, 0, sizeof *f);
  f->info.ns = ns;
  f->info.root = kernfs_root (dir);
  INIT_LIST_HEAD (&f->info.node);
  f->sb.s_fs_info = &f->info;
  f->sb.s_op = &kernfs_sops;
  f->inode.i_private = dir;
  f->inode.i_sb = &f->sb;
  f->inode.i_mode = dir->mode;
  f->dentry.d_inode = &f->inode;
  f->dentry.d_sb = &f->sb;
  f->file.f_path.dentry = &f->dentry;
  f->dir = dir;
  kernfs_get (dir);         /* the inode's reference */
}

static void kh_dirfile_close (struct kh_dirfile *f)
{
  kernfs_dir_fops.release (&f->inode, &f->file);
  kernfs_put (f->dir);
}

#define KH_RNAME 64
#define KH_RMAX  256

struct kh_reader {
  struct dir_context ctx;
  hegel_testcase *tc;
  int budget;                    /* entries the actor still accepts in this call */
  int dots, dotdots;
  int n;                         /* entries recorded */
  char names[KH_RMAX][KH_RNAME];
  u64 inos[KH_RMAX];
  unsigned types[KH_RMAX];
  loff_t poss[KH_RMAX];
  bool overflow;
  void (*hook) (struct kh_reader *r, void *arg);  /* runs after an accepted entry */
  void *hook_arg;
};

static bool kh_actor (struct dir_context *ctx, const char *name, int namelen, loff_t pos,
                      u64 ino, unsigned type)
{
  struct kh_reader *r = container_of (ctx, struct kh_reader, ctx);
  if (r->budget <= 0)
    return false;
  HEGEL_ASSERT (namelen >= 0 && (size_t) namelen == strlen (name),
                "dir_emit namelen %d but strlen(name) = %zu", namelen, strlen (name));
  r->budget--;
  if (namelen == 1 && name[0] == '.') {
    r->dots++;
    return true;
  }
  if (namelen == 2 && name[0] == '.' && name[1] == '.') {
    r->dotdots++;
    return true;
  }
  if (r->n >= KH_RMAX || namelen >= KH_RNAME) {
    r->overflow = true;
    return false;
  }
  memcpy (r->names[r->n], name, (size_t) namelen + 1);
  r->inos[r->n] = ino;
  r->types[r->n] = type;
  r->poss[r->n] = pos;
  r->n++;
  if (r->hook)
    r->hook (r, r->hook_arg);
  return true;
}

static void kh_reader_init (struct kh_reader *r, hegel_testcase *tc)
{
  memset (r, 0, sizeof *r);
  r->ctx.actor = kh_actor;
  r->ctx.pos = 0;
  r->tc = tc;
}

#endif /* KERNFS_HARNESS_H */
