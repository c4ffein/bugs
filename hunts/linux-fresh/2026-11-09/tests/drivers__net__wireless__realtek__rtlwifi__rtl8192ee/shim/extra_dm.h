/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* extra_dm.h — list helpers rtl8192ee/dm.c needs beyond kshim.h (H08's
** dm.c tests).  Macros are guarded, in case kshim.h grows its own. */
#ifndef EXTRA_DM_H
#define EXTRA_DM_H

#include "kshim.h"

#ifndef container_of
#define container_of(ptr, type, member) \
  ((type *)((char *)(ptr) - offsetof(type, member)))
#endif

#ifndef list_for_each_entry
#define list_for_each_entry(pos, head, member) \
  for (pos = container_of((head)->next, typeof(*pos), member); \
       &pos->member != (head); \
       pos = container_of(pos->member.next, typeof(*pos), member))
#endif

static inline size_t dmt_list_count(struct list_head *head)
{
  struct list_head *p;
  size_t n = 0;

  for (p = head->next; p != head; p = p->next)
    n++;
  return n;
}
#ifndef list_count_nodes
#define list_count_nodes(head) dmt_list_count(head)
#endif

static inline void dmt_list_add_tail(struct list_head *n, struct list_head *head)
{
  n->prev = head->prev;
  n->next = head;
  head->prev->next = n;
  head->prev = n;
}

#endif /* EXTRA_DM_H */
