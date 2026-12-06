/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Userspace stand-ins for what drivers/usb/usbip/usbip_common.{c,h} and
** usbip_event.c need (the test_common_* tests).  Every header those files
** name is a one-line file under shim/common/ forwarding here.  The kernel's
** own usbip_common.h is used as is (quoted include from the .c's directory).
**
** Fakes:
**   - a socket: sock_recvmsg serves bytes from kshim_wire, in drawn chunk
**     sizes, with an optional error/EOF at a given call;
**   - an allocator that can be told to fail the Nth allocation;
**   - a workqueue that only records queue_work (tests run the handler). */
#ifndef KSHIM_USBIP_COMMON_H
#define KSHIM_USBIP_COMMON_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/types.h>

/* ---- types / compiler ---- */
typedef uint8_t  u8;   typedef uint16_t u16;  typedef uint32_t u32;  typedef uint64_t u64;
typedef int8_t   s8;   typedef int16_t  s16;  typedef int32_t  s32;  typedef int64_t  s64;
typedef uint8_t  __u8; typedef uint16_t __u16; typedef uint32_t __u32; typedef uint64_t __u64;
typedef int8_t   __s8; typedef int16_t  __s16; typedef int32_t  __s32; typedef int64_t  __s64;
typedef uint16_t __le16; typedef uint32_t __le32; typedef uint64_t __le64;
typedef uint16_t __be16; typedef uint32_t __be32; typedef uint64_t __be64;
typedef unsigned int gfp_t;
typedef unsigned short umode_t;

#define __packed __attribute__((packed))
#define __init
#define __exit
#define __user
#define __iomem
#define __force
#define __must_check
#define likely(x)   __builtin_expect(!!(x), 1)
#define unlikely(x) __builtin_expect(!!(x), 0)
#define READ_ONCE(x) (*(volatile __typeof__(x) *)&(x))
#define WRITE_ONCE(x, v) (*(volatile __typeof__(x) *)&(x) = (v))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define container_of(ptr, type, member) \
  ((type *)((char *)(ptr) - offsetof(type, member)))
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define min_t(t, a, b) ((t)(a) < (t)(b) ? (t)(a) : (t)(b))

#define KBUILD_MODNAME "usbip"
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define module_init(fn)
#define module_exit(fn)
#define module_param(name, type, perm)
#define MODULE_PARM_DESC(name, desc)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_LICENSE(x)
#define S_IRUGO 0444
#define S_IWUSR 0200

/* ---- errno ---- */
#define EPERM 1
#define ENOENT 2
#define EIO 5
#define ENOMEM 12
#define EBUSY 16
#define EINVAL 22
#define EPIPE 32
#define EPROTO 71
#define ECONNRESET 104
#define ESHUTDOWN 108

/* ---- err.h ---- */
#define MAX_ERRNO 4095
static inline void *ERR_PTR (long e) { return (void *)e; }
static inline long PTR_ERR (const void *p) { return (long)p; }
static inline bool IS_ERR (const void *p) { return (unsigned long)p >= (unsigned long)-MAX_ERRNO; }

/* ---- byteorder (little-endian host) ---- */
#define cpu_to_be32(x) ((u32)__builtin_bswap32((u32)(x)))
#define be32_to_cpu(x) ((u32)__builtin_bswap32((u32)(x)))
#define cpu_to_be16(x) ((u16)__builtin_bswap16((u16)(x)))
#define be16_to_cpu(x) ((u16)__builtin_bswap16((u16)(x)))
#define cpu_to_le16(x) ((u16)(x))
#define le16_to_cpu(x) ((u16)(x))
#define cpu_to_le32(x) ((u32)(x))
#define le32_to_cpu(x) ((u32)(x))
#define cpu_to_be32s(p) (*(p) = (__typeof__(*(p)))__builtin_bswap32((u32)*(p)))
#define be32_to_cpus(p) (*(p) = (__typeof__(*(p)))__builtin_bswap32((u32)*(p)))

/* ---- printk / dev_* (formats unchecked, arguments evaluated) ---- */
static inline int kshim_printk (const char *fmt, ...) { (void)fmt; return 0; }
static inline int kshim_dev_printk (const void *dev, const char *fmt, ...)
{
  (void)dev; (void)fmt;
  return 0;
}
static int kshim_dev_err_count;
static inline int kshim_dev_err (const void *dev, const char *fmt, ...)
{
  (void)dev; (void)fmt;
  kshim_dev_err_count++;
  return 0;
}
#define pr_debug(...) kshim_printk (__VA_ARGS__)
#define pr_info(...)  kshim_printk (__VA_ARGS__)
#define pr_err(...)   kshim_printk (__VA_ARGS__)
#define pr_warn(...)  kshim_printk (__VA_ARGS__)
#define dev_dbg(dev, ...)  kshim_dev_printk ((dev), __VA_ARGS__)
#define dev_info(dev, ...) kshim_dev_printk ((dev), __VA_ARGS__)
#define dev_warn(dev, ...) kshim_dev_printk ((dev), __VA_ARGS__)
#define dev_err(dev, ...)  kshim_dev_err ((dev), __VA_ARGS__)
#define KERN_DEBUG ""
#define DUMP_PREFIX_OFFSET 1
static inline void print_hex_dump (const char *level, const char *prefix, int type, int rowsize,
                                   int groupsize, const void *buf, size_t len, bool ascii)
{
  (void)level; (void)prefix; (void)type; (void)rowsize; (void)groupsize; (void)buf;
  (void)len; (void)ascii;
}

/* ---- WARN/BUG: reached by valid input = a finding ---- */
void hegel_fail (const char *msg);
#define WARN_ON(c) ({ int __w = !!(c); if (__w) hegel_fail ("WARN_ON(" #c ")"); __w; })
#define WARN_ON_ONCE(c) WARN_ON (c)
#define BUG_ON(c) do { if (c) abort (); } while (0)
#define BUG() abort ()

/* ---- allocation (fail-at-N) ---- */
#define GFP_KERNEL 0u
#define GFP_ATOMIC 1u
#define GFP_NOIO   2u
static int kshim_alloc_fail_at;            /* 0 = never; N = the Nth call fails */
static int kshim_alloc_calls;
static inline bool kshim_alloc_should_fail (void)
{
  kshim_alloc_calls++;
  return kshim_alloc_fail_at && kshim_alloc_calls == kshim_alloc_fail_at;
}
static inline void *kmalloc (size_t n, gfp_t f)
{
  (void)f;
  return kshim_alloc_should_fail () ? NULL : malloc (n ? n : 1);
}
static inline void *kzalloc (size_t n, gfp_t f)
{
  (void)f;
  return kshim_alloc_should_fail () ? NULL : calloc (1, n ? n : 1);
}
static inline void *kcalloc (size_t n, size_t s, gfp_t f)
{
  (void)f;
  return kshim_alloc_should_fail () ? NULL : calloc (n ? n : 1, s ? s : 1);
}
static inline void kfree (const void *p) { free ((void *)p); }
#define kmalloc_obj(T, ...)      ((__typeof__(T) *)kmalloc (sizeof (__typeof__(T)), 0))
#define kzalloc_obj(T, ...)      ((__typeof__(T) *)kzalloc (sizeof (__typeof__(T)), 0))
#define kmalloc_objs(T, n, ...)  ((__typeof__(T) *)kcalloc ((n), sizeof (__typeof__(T)), 0))
#define kzalloc_objs(T, n, ...)  ((__typeof__(T) *)kcalloc ((n), sizeof (__typeof__(T)), 0))

/* ---- lists ---- */
struct list_head { struct list_head *next, *prev; };
#define LIST_HEAD_INIT(name) { &(name), &(name) }
#define LIST_HEAD(name) struct list_head name = LIST_HEAD_INIT (name)
static inline void INIT_LIST_HEAD (struct list_head *l) { l->next = l; l->prev = l; }
static inline void __list_add (struct list_head *n, struct list_head *prev, struct list_head *next)
{
  next->prev = n; n->next = next; n->prev = prev; prev->next = n;
}
static inline void list_add (struct list_head *n, struct list_head *h) { __list_add (n, h, h->next); }
static inline void list_add_tail (struct list_head *n, struct list_head *h) { __list_add (n, h->prev, h); }
static inline void list_del (struct list_head *e)
{
  e->next->prev = e->prev; e->prev->next = e->next;
  e->next = (struct list_head *)0x100; e->prev = (struct list_head *)0x122;
}
static inline void list_del_init (struct list_head *e)
{
  e->next->prev = e->prev; e->prev->next = e->next; INIT_LIST_HEAD (e);
}
static inline int list_empty (const struct list_head *h) { return h->next == h; }
#define list_entry(ptr, type, member) container_of (ptr, type, member)
#define list_first_entry(ptr, type, member) list_entry ((ptr)->next, type, member)
#define list_for_each_entry(pos, head, member) \
  for (pos = list_entry ((head)->next, __typeof__(*pos), member); \
       &pos->member != (head); \
       pos = list_entry (pos->member.next, __typeof__(*pos), member))
#define list_for_each_entry_reverse(pos, head, member) \
  for (pos = list_entry ((head)->prev, __typeof__(*pos), member); \
       &pos->member != (head); \
       pos = list_entry (pos->member.prev, __typeof__(*pos), member))
#define list_for_each_entry_safe(pos, n, head, member) \
  for (pos = list_entry ((head)->next, __typeof__(*pos), member), \
       n = list_entry (pos->member.next, __typeof__(*pos), member); \
       &pos->member != (head); \
       pos = n, n = list_entry (n->member.next, __typeof__(*n), member))

/* ---- locks, waitqueues, tasks (single-threaded no-ops) ---- */
typedef struct { int locked; } spinlock_t;
struct mutex { int locked; };
#define DEFINE_SPINLOCK(x) spinlock_t x = { 0 }
#define spin_lock_init(l) ((l)->locked = 0)
#define spin_lock(l) ((void)(l))
#define spin_unlock(l) ((void)(l))
#define spin_lock_irq(l) ((void)(l))
#define spin_unlock_irq(l) ((void)(l))
#define spin_lock_irqsave(l, f) ((void)(l), (f) = 0)
#define spin_unlock_irqrestore(l, f) ((void)(l), (void)(f))
#define mutex_init(m) ((m)->locked = 0)
#define mutex_lock(m) ((void)(m))
#define mutex_unlock(m) ((void)(m))
typedef struct { int dummy; } wait_queue_head_t;
#define init_waitqueue_head(w) ((void)(w))
static int kshim_wakeups;
#define wake_up(w) ((void)(w), kshim_wakeups++)
#define wake_up_interruptible(w) wake_up (w)
/* The condition must already hold: a single-threaded test cannot wait. */
static int kshim_wait_would_block;
#define wait_event_interruptible(w, cond) \
  ({ (void)(w); if (!(cond)) kshim_wait_would_block++; 0; })

struct task_struct { int pid; };
static struct task_struct kshim_current_task = { 1 };
#define current (&kshim_current_task)
static inline void get_task_struct (struct task_struct *t) { (void)t; }
static inline void put_task_struct (struct task_struct *t) { (void)t; }
static inline int wake_up_process (struct task_struct *t) { (void)t; return 1; }
#define kthread_create(fn, data, ...) ((struct task_struct *)ERR_PTR (-ENOMEM))
static inline bool kthread_should_stop (void) { return true; }
static inline int kthread_stop (struct task_struct *t) { (void)t; return 0; }

struct kcov_common_handle_id { u64 val; };
static inline struct kcov_common_handle_id kcov_common_handle (void)
{
  return (struct kcov_common_handle_id){ 0 };
}
static inline void kcov_remote_start_common (struct kcov_common_handle_id id) { (void)id; }
static inline void kcov_remote_stop (void) { }

/* ---- workqueue: records only ---- */
struct work_struct { void (*func) (struct work_struct *); };
struct workqueue_struct { int dummy; };
#define DECLARE_WORK(n, f) struct work_struct n = { (f) }
#define INIT_WORK(w, f) ((w)->func = (f))
static struct workqueue_struct kshim_wq;
static int kshim_wq_fail;
static int kshim_queue_work_calls;
static inline struct workqueue_struct *create_singlethread_workqueue (const char *name)
{
  (void)name;
  return kshim_wq_fail ? NULL : &kshim_wq;
}
static inline void destroy_workqueue (struct workqueue_struct *wq) { (void)wq; }
static inline bool queue_work (struct workqueue_struct *wq, struct work_struct *w)
{
  (void)wq; (void)w;
  kshim_queue_work_calls++;
  return true;
}

/* ---- device model ---- */
struct device { const char *init_name; };
static inline const char *dev_name (const struct device *d) { return d->init_name ? d->init_name : ""; }
struct attribute { const char *name; umode_t mode; };
struct device_attribute {
  struct attribute attr;
  ssize_t (*show) (struct device *, struct device_attribute *, char *);
  ssize_t (*store) (struct device *, struct device_attribute *, const char *, size_t);
};
#define DEVICE_ATTR_RW(_name) \
  struct device_attribute dev_attr_##_name = { \
    .attr = { .name = #_name, .mode = 0644 }, \
    .show = _name##_show, .store = _name##_store }

/* ---- USB (values as in include/linux/usb.h and uapi ch9.h) ---- */
#define USB_DIR_OUT 0
#define USB_DIR_IN  0x80
#define USB_TYPE_MASK     (0x03 << 5)
#define USB_TYPE_STANDARD (0x00 << 5)
#define USB_TYPE_CLASS    (0x01 << 5)
#define USB_TYPE_VENDOR   (0x02 << 5)
#define USB_TYPE_RESERVED (0x03 << 5)
#define USB_RECIP_MASK      0x1f
#define USB_RECIP_DEVICE    0x00
#define USB_RECIP_INTERFACE 0x01
#define USB_RECIP_ENDPOINT  0x02
#define USB_RECIP_OTHER     0x03
#define USB_REQ_GET_STATUS        0x00
#define USB_REQ_CLEAR_FEATURE     0x01
#define USB_REQ_SET_FEATURE       0x03
#define USB_REQ_SET_ADDRESS       0x05
#define USB_REQ_GET_DESCRIPTOR    0x06
#define USB_REQ_SET_DESCRIPTOR    0x07
#define USB_REQ_GET_CONFIGURATION 0x08
#define USB_REQ_SET_CONFIGURATION 0x09
#define USB_REQ_GET_INTERFACE     0x0A
#define USB_REQ_SET_INTERFACE     0x0B
#define USB_REQ_SYNCH_FRAME       0x0C

struct usb_ctrlrequest {
  __u8 bRequestType;
  __u8 bRequest;
  __le16 wValue;
  __le16 wIndex;
  __le16 wLength;
} __packed;

struct usb_endpoint_descriptor {
  __u8 bLength, bDescriptorType, bEndpointAddress, bmAttributes;
  __le16 wMaxPacketSize;
  __u8 bInterval;
} __packed;
struct usb_host_endpoint { struct usb_endpoint_descriptor desc; };

enum usb_device_speed {
  USB_SPEED_UNKNOWN = 0, USB_SPEED_LOW, USB_SPEED_FULL, USB_SPEED_HIGH,
  USB_SPEED_WIRELESS, USB_SPEED_SUPER, USB_SPEED_SUPER_PLUS,
};
static inline const char *usb_speed_string (enum usb_device_speed s) { (void)s; return "?"; }

struct usb_bus { int busnum; const char *bus_name; };
struct usb_device {
  int devnum;
  char devpath[16];
  enum usb_device_speed speed;
  int ttport;
  unsigned int toggle[2];
  struct usb_device *parent;
  struct usb_bus *bus;
  struct device dev;
  struct usb_host_endpoint *ep_in[16];
  struct usb_host_endpoint *ep_out[16];
  unsigned have_langid:1;
  int string_langid;
  int maxchild;
};
struct usb_interface { struct device dev; struct usb_device *udev; };
static inline struct usb_device *interface_to_usbdev (struct usb_interface *i) { return i->udev; }

#define URB_SHORT_NOT_OK        0x0001
#define URB_ISO_ASAP            0x0002
#define URB_NO_TRANSFER_DMA_MAP 0x0004
#define URB_ZERO_PACKET         0x0040
#define URB_NO_INTERRUPT        0x0080
#define URB_FREE_BUFFER         0x0100
#define URB_DIR_IN              0x0200
#define URB_DIR_OUT             0
#define URB_DIR_MASK            URB_DIR_IN
#define URB_DMA_MAP_SINGLE      0x00010000
#define URB_DMA_MAP_PAGE        0x00020000
#define URB_DMA_MAP_SG          0x00040000
#define URB_MAP_LOCAL           0x00080000
#define URB_SETUP_MAP_SINGLE    0x00100000
#define URB_SETUP_MAP_LOCAL     0x00200000
#define URB_DMA_SG_COMBINED     0x00400000
#define URB_ALIGNED_TEMP_BUFFER 0x00800000

#define PIPE_ISOCHRONOUS 0
#define PIPE_INTERRUPT   1
#define PIPE_CONTROL     2
#define PIPE_BULK        3
#define usb_pipein(pipe)       ((pipe) & USB_DIR_IN)
#define usb_pipeout(pipe)      (!usb_pipein (pipe))
#define usb_pipedevice(pipe)   (((pipe) >> 8) & 0x7f)
#define usb_pipeendpoint(pipe) (((pipe) >> 15) & 0xf)
#define usb_pipetype(pipe)     (((pipe) >> 30) & 3)
#define usb_pipeisoc(pipe)     (usb_pipetype ((pipe)) == PIPE_ISOCHRONOUS)
#define usb_pipeint(pipe)      (usb_pipetype ((pipe)) == PIPE_INTERRUPT)
#define usb_pipecontrol(pipe)  (usb_pipetype ((pipe)) == PIPE_CONTROL)
#define usb_pipebulk(pipe)     (usb_pipetype ((pipe)) == PIPE_BULK)

/* scatterlist: a plain array, sg_virt = the buffer */
struct scatterlist { void *buf; unsigned int length; };
#define for_each_sg(sglist, sg, nr, __i) \
  for (__i = 0, sg = (sglist); __i < (nr); __i++, sg++)
static inline void *sg_virt (struct scatterlist *sg) { return sg->buf; }

struct usb_iso_packet_descriptor {
  unsigned int offset;
  unsigned int length;
  unsigned int actual_length;
  int status;
};
struct urb {
  struct usb_device *dev;
  unsigned int pipe;
  int status;
  unsigned int transfer_flags;
  void *transfer_buffer;
  u32 transfer_buffer_length;
  u32 actual_length;
  unsigned char *setup_packet;
  int start_frame;
  int number_of_packets;
  int interval;
  int error_count;
  int num_sgs;
  struct scatterlist *sg;
  void *context;
  struct usb_iso_packet_descriptor iso_frame_desc[];
};

/* ---- net: a fake socket over kshim_wire ---- */
struct sock { gfp_t sk_allocation; bool sk_use_task_frag; };
struct socket { struct sock *sk; };
struct kvec { void *iov_base; size_t iov_len; };
struct iov_iter { char *base; size_t count; };
struct msghdr { int msg_flags; struct iov_iter msg_iter; };
#define ITER_DEST 1
#define MSG_NOSIGNAL 0x4000
#define MSG_WAITALL  0x100
static inline void iov_iter_kvec (struct iov_iter *i, unsigned int dir, const struct kvec *kv,
                                  unsigned long nr, size_t count)
{
  (void)dir; (void)nr;
  i->base = kv->iov_base;
  i->count = count;
}
static inline size_t msg_data_left (struct msghdr *m) { return m->msg_iter.count; }

struct kshim_wire {
  const u8 *data;      /* what the peer sends */
  size_t len;
  size_t pos;
  const int *chunks;   /* max bytes per sock_recvmsg call, cycled; NULL = all */
  int nchunks;
  int ci;
  int fail_call;       /* 1-based call that returns fail_ret instead; 0 = none */
  int fail_ret;
  int calls;
  size_t max_request;  /* largest count ever asked for */
};
static struct kshim_wire kshim_wire;
static struct sock kshim_sk;
static struct socket kshim_socket = { &kshim_sk };

static inline void kshim_wire_set (const u8 *data, size_t len)
{
  memset (&kshim_wire, 0, sizeof kshim_wire);
  kshim_wire.data = data;
  kshim_wire.len = len;
}

static inline int sock_recvmsg (struct socket *sock, struct msghdr *msg, int flags)
{
  (void)sock; (void)flags;
  struct kshim_wire *w = &kshim_wire;
  w->calls++;
  if (msg->msg_iter.count > w->max_request)
    w->max_request = msg->msg_iter.count;
  if (w->fail_call && w->calls == w->fail_call)
    return w->fail_ret;
  size_t avail = w->len - w->pos;
  if (avail == 0)
    return 0;                                /* peer closed */
  size_t n = msg->msg_iter.count;
  if (w->chunks && w->nchunks > 0) {
    size_t c = (size_t)w->chunks[w->ci++ % w->nchunks];
    if (c < 1) c = 1;
    if (n > c) n = c;
  }
  if (n > avail) n = avail;
  memcpy (msg->msg_iter.base, w->data + w->pos, n);
  msg->msg_iter.base += n;
  msg->msg_iter.count -= n;
  w->pos += n;
  return (int)n;
}

#endif /* KSHIM_USBIP_COMMON_H */
