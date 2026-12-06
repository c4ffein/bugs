/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef KSHIM_LINUX_LIST_H
#define KSHIM_LINUX_LIST_H
#include <kshim.h>
struct list_head { struct list_head * next, * prev; };
static inline void INIT_LIST_HEAD (struct list_head * l) { l->next = l; l->prev = l; }
static inline int list_empty (const struct list_head * l) { return l->next == l; }
static inline void list_add_tail (struct list_head * n, struct list_head * h)
{
  n->prev = h->prev; n->next = h; h->prev->next = n; h->prev = n;
}
static inline void list_del (struct list_head * e)
{
  e->prev->next = e->next; e->next->prev = e->prev; e->next = e->prev = NULL;
}
#define list_entry(ptr, type, member) container_of (ptr, type, member)
#define list_for_each_entry(pos, head, member) \
  for (pos = list_entry ((head)->next, __typeof__ (*pos), member); \
       &pos->member != (head); \
       pos = list_entry (pos->member.next, __typeof__ (*pos), member))
#define list_for_each_entry_safe(pos, n, head, member) \
  for (pos = list_entry ((head)->next, __typeof__ (*pos), member), \
       n = list_entry (pos->member.next, __typeof__ (*pos), member); \
       &pos->member != (head); \
       pos = n, n = list_entry (n->member.next, __typeof__ (*n), member))
#endif
