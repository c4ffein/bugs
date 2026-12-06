/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-ins for every kernel interface drivers/net/can/flexcan/
** flexcan-core.c (v7.4-rc2) touches.  Written from the kernel's documented
** semantics, not copied.  Every <linux/...> / <dt-bindings/...> header the
** driver includes is a one-line file in shim_core/ that includes this one.
**
** Conventions:
**   - MMIO accessors are plain memory loads/stores (the tests point
**     priv->regs at a zeroed struct flexcan_regs acting as device memory).
**   - WARN_ON counts into kshim.warns and prints; tests assert on the count.
**   - Every function is a static inline stub; the ones the tests observe
**     record their arguments into `kshim`.
**   - printk-style helpers drop their arguments (kernel no_printk). */
#ifndef FLEXCAN_CORE_KSHIM_H
#define FLEXCAN_CORE_KSHIM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- basic types ---- */
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef uint8_t __u8;
typedef uint16_t __u16;
typedef uint32_t __u32;
typedef uint64_t __u64;
typedef uint32_t __be32;
typedef uint32_t canid_t;
typedef uint32_t phandle;
typedef unsigned long kernel_ulong_t;

#define __iomem
#define __maybe_unused __attribute__((unused))
#define likely(x) __builtin_expect (!!(x), 1)
#define unlikely(x) __builtin_expect (!!(x), 0)

#undef static_assert
#define static_assert(expr, ...) _Static_assert (expr, #expr)

#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))

#define max(a, b) ({ __typeof__ (a) _ka = (a); __typeof__ (b) _kb = (b); _ka > _kb ? _ka : _kb; })
#define min(a, b) ({ __typeof__ (a) _ka = (a); __typeof__ (b) _kb = (b); _ka < _kb ? _ka : _kb; })
#define min_t(t, a, b) ({ t _ka = (a); t _kb = (b); _ka < _kb ? _ka : _kb; })

#define struct_group(NAME, ...) \
  union { struct { __VA_ARGS__ }; struct { __VA_ARGS__ } NAME; }

/* ---- bits / bitfield (linux/bits.h, linux/bitfield.h semantics) ---- */
#define BIT(nr) (1UL << (nr))
#define BIT_ULL(nr) (1ULL << (nr))
#define GENMASK(h, l) (((~0UL) - (1UL << (l)) + 1) & (~0UL >> (63 - (h))))
#define GENMASK_ULL(h, l) (((~0ULL) - (1ULL << (l)) + 1) & (~0ULL >> (63 - (h))))
#define FIELD_PREP(mask, val) \
  ((__typeof__ (mask)) (((__typeof__ (mask)) (val) << __builtin_ctzll (mask)) & (mask)))
#define FIELD_GET(mask, reg) \
  ((__typeof__ (mask)) (((reg) & (mask)) >> __builtin_ctzll (mask)))
#define upper_32_bits(n) ((u32) (((n) >> 16) >> 16))
#define lower_32_bits(n) ((u32) ((n) & 0xffffffff))

/* ---- errno ---- */
#ifndef EINVAL
#define EINVAL 22
#endif
#ifndef ENOMEM
#define ENOMEM 12
#endif
#ifndef ENODEV
#define ENODEV 19
#endif
#ifndef EBUSY
#define EBUSY 16
#endif
#ifndef ENOBUFS
#define ENOBUFS 105
#endif
#ifndef ETIMEDOUT
#define ETIMEDOUT 110
#endif
#ifndef EOPNOTSUPP
#define EOPNOTSUPP 95
#endif
#define EPROBE_DEFER 517
#define MAX_ERRNO 4095

static inline void *ERR_PTR (long error) { return (void *) error; }
static inline long PTR_ERR (const void *ptr) { return (long) ptr; }
static inline bool IS_ERR (const void *ptr)
{
  return (unsigned long) ptr >= (unsigned long) -MAX_ERRNO;
}

/* ---- recorded state ---- */
enum can_state {
  CAN_STATE_ERROR_ACTIVE = 0,
  CAN_STATE_ERROR_WARNING,
  CAN_STATE_ERROR_PASSIVE,
  CAN_STATE_BUS_OFF,
  CAN_STATE_STOPPED,
  CAN_STATE_SLEEPING,
  CAN_STATE_MAX
};

enum can_mode { CAN_MODE_STOP = 0, CAN_MODE_START, CAN_MODE_SLEEP };

struct sk_buff {
  unsigned char *data;
  unsigned int len;
  int kind;                     /* 1 = can_frame, 2 = canfd_frame, 3 = test-built */
};

static struct {
  int warns;
  int fail_alloc;               /* alloc_can*_skb return NULL while set */
  int n_alloc;
  struct sk_buff *last_alloc;
  int n_echo;
  struct sk_buff *echo_skb;
  int n_queue;
  u32 queue_ts;
  struct sk_buff *queued;
  int n_change_state;
  enum can_state cs_tx, cs_rx;
  int n_bus_off;
  int n_add_ts, n_add_fifo;
  unsigned int add_weight;
  unsigned int add_mb_first, add_mb_last;
} kshim;

#define WARN_ON(cond) ({ \
    int _kw = !!(cond); \
    if (_kw) { \
      kshim.warns++; \
      fprintf (stderr, "kshim: WARN_ON(%s) at %s:%d\n", #cond, __FILE__, __LINE__); \
    } \
    _kw; })

/* ---- byte order / MMIO ---- */
static inline u32 be32_to_cpup (const __be32 *p) { return __builtin_bswap32 (*p); }
#define cpu_to_be32(x) ((__be32) __builtin_bswap32 ((u32) (x)))
static inline u32 ioread32 (const volatile void __iomem *addr) { return *(const volatile u32 *) addr; }
static inline void iowrite32 (u32 v, volatile void __iomem *addr) { *(volatile u32 *) addr = v; }
static inline u32 ioread32be (const volatile void __iomem *addr)
{
  return __builtin_bswap32 (*(const volatile u32 *) addr);
}
static inline void iowrite32be (u32 v, volatile void __iomem *addr)
{
  *(volatile u32 *) addr = __builtin_bswap32 (v);
}
static inline void memset_io (volatile void __iomem *addr, int c, size_t n)
{
  memset ((void *) addr, c, n);
}
static inline void udelay (unsigned long us) { (void) us; }

/* ---- module / printk ---- */
#define MODULE_AUTHOR(...) extern int kshim_modinfo_dummy
#define MODULE_LICENSE(...) extern int kshim_modinfo_dummy
#define MODULE_DESCRIPTION(...) extern int kshim_modinfo_dummy
#define MODULE_DEVICE_TABLE(...) extern int kshim_modinfo_dummy
#define module_platform_driver(...) extern int kshim_modinfo_dummy
#define netdev_dbg(...) do { } while (0)
#define netdev_warn(...) do { } while (0)
#define netdev_err(...) do { } while (0)
#define netdev_info(...) do { } while (0)
#define dev_dbg(...) do { } while (0)
#define dev_err(...) do { } while (0)

/* ---- device model ---- */
struct device_node { const char *full_name; };
struct device {
  struct device_node *of_node;
  void *platform_data;
  void *driver_data;
};
struct platform_device { struct device dev; };
struct of_device_id { const char *compatible; const void *data; };
struct platform_device_id { const char *name; kernel_ulong_t driver_data; };
struct dev_pm_ops {
  int (*suspend) (struct device *dev);
  int (*resume) (struct device *dev);
  int (*runtime_suspend) (struct device *dev);
  int (*runtime_resume) (struct device *dev);
  int (*runtime_idle) (struct device *dev);
  int (*suspend_noirq) (struct device *dev);
  int (*resume_noirq) (struct device *dev);
};
#define SET_SYSTEM_SLEEP_PM_OPS(s, r) .suspend = (s), .resume = (r),
#define SET_RUNTIME_PM_OPS(s, r, i) .runtime_suspend = (s), .runtime_resume = (r), .runtime_idle = (i),
#define SET_NOIRQ_SYSTEM_SLEEP_PM_OPS(s, r) .suspend_noirq = (s), .resume_noirq = (r),
struct device_driver {
  const char *name;
  const struct dev_pm_ops *pm;
  const struct of_device_id *of_match_table;
};
struct platform_driver {
  struct device_driver driver;
  int (*probe) (struct platform_device *pdev);
  void (*remove) (struct platform_device *pdev);
  const struct platform_device_id *id_table;
};

static inline void *dev_get_drvdata (const struct device *dev) { return dev->driver_data; }
static inline void *platform_get_drvdata (const struct platform_device *pdev)
{
  return pdev->dev.driver_data;
}
static inline void platform_set_drvdata (struct platform_device *pdev, void *data)
{
  pdev->dev.driver_data = data;
}
static inline void *dev_get_platdata (const struct device *dev) { return dev->platform_data; }
static inline int platform_get_irq (struct platform_device *pdev, unsigned int n) { return -ENODEV; }
static inline int platform_get_irq_byname (struct platform_device *pdev, const char *name)
{
  return -ENODEV;
}
static inline void __iomem *devm_platform_ioremap_resource (struct platform_device *pdev,
                                                            unsigned int index)
{
  return ERR_PTR (-ENODEV);
}
static inline const void *device_get_match_data (const struct device *dev) { return NULL; }
static inline int dev_err_probe (const struct device *dev, int err, const char *fmt, ...)
{
  return err;
}
static inline void device_set_wakeup_capable (struct device *dev, bool capable) { }
static inline int device_set_wakeup_enable (struct device *dev, bool enable) { return 0; }
static inline bool device_may_wakeup (struct device *dev) { return false; }

/* ---- of / property / syscon / regmap ---- */
struct regmap;
static inline int of_property_read_u32 (const struct device_node *np, const char *name, u32 *out)
{
  return -EINVAL;
}
static inline int of_property_read_u8 (const struct device_node *np, const char *name, u8 *out)
{
  return -EINVAL;
}
static inline int of_property_read_u32_array (const struct device_node *np, const char *name,
                                              u32 *out, size_t sz)
{
  return -EINVAL;
}
static inline bool of_property_read_bool (const struct device_node *np, const char *name)
{
  return false;
}
static inline struct device_node *of_find_node_by_phandle (phandle handle) { return NULL; }
static inline void of_node_put (struct device_node *np) { }
static inline struct regmap *syscon_node_to_regmap (struct device_node *np)
{
  return ERR_PTR (-ENODEV);
}
static inline int regmap_update_bits (struct regmap *map, unsigned int reg, unsigned int mask,
                                      unsigned int val)
{
  return 0;
}

/* ---- imx scu ---- */
struct imx_sc_ipc;
#define IMX_SC_R_CAN_0 105
#define IMX_SC_R_CAN(x) (IMX_SC_R_CAN_0 + (x))
#define IMX_SC_C_IPG_STOP 52
static inline int imx_sc_misc_set_control (struct imx_sc_ipc *ipc, u32 resource, u8 ctrl, u32 val)
{
  return 0;
}
static inline int imx_scu_get_handle (struct imx_sc_ipc **ipc) { return -ENODEV; }

/* ---- clk / regulator / phy / pinctrl / pm_runtime ---- */
struct clk;
struct regulator;
struct phy_attrs { u32 max_link_rate; };
struct phy { struct phy_attrs attrs; };
static inline int clk_prepare_enable (struct clk *clk) { return 0; }
static inline void clk_disable_unprepare (struct clk *clk) { }
static inline struct clk *devm_clk_get (struct device *dev, const char *id)
{
  return ERR_PTR (-ENODEV);
}
static inline unsigned long clk_get_rate (struct clk *clk) { return 0; }
static inline struct regulator *devm_regulator_get_optional (struct device *dev, const char *id)
{
  return ERR_PTR (-ENODEV);
}
static inline int regulator_enable (struct regulator *r) { return 0; }
static inline int regulator_disable (struct regulator *r) { return 0; }
static inline struct phy *devm_phy_optional_get (struct device *dev, const char *string)
{
  return NULL;
}
static inline int phy_power_on (struct phy *phy) { return 0; }
static inline int phy_power_off (struct phy *phy) { return 0; }
static inline int pinctrl_pm_select_sleep_state (struct device *dev) { return 0; }
static inline int pinctrl_pm_select_default_state (struct device *dev) { return 0; }
static inline int pm_runtime_resume_and_get (struct device *dev) { return 0; }
static inline int pm_runtime_put (struct device *dev) { return 0; }
static inline void pm_runtime_get_noresume (struct device *dev) { }
static inline int pm_runtime_set_active (struct device *dev) { return 0; }
static inline void pm_runtime_enable (struct device *dev) { }
static inline void pm_runtime_disable (struct device *dev) { }
static inline void pm_runtime_put_noidle (struct device *dev) { }
static inline int pm_runtime_force_suspend (struct device *dev) { return 0; }
static inline int pm_runtime_force_resume (struct device *dev) { return 0; }

/* ---- interrupts ---- */
typedef enum irqreturn { IRQ_NONE = 0, IRQ_HANDLED = 1 } irqreturn_t;
typedef irqreturn_t (*irq_handler_t) (int irq, void *dev_id);
#define IRQF_SHARED 0x00000080
static inline int request_irq (unsigned int irq, irq_handler_t handler, unsigned long flags,
                               const char *name, void *dev)
{
  return 0;
}
static inline const void *free_irq (unsigned int irq, void *dev_id) { return NULL; }
static inline void disable_irq (unsigned int irq) { }
static inline void enable_irq (unsigned int irq) { }
static inline int enable_irq_wake (unsigned int irq) { return 0; }
static inline int disable_irq_wake (unsigned int irq) { return 0; }

/* ---- CAN uapi (linux/can.h, linux/can/error.h, linux/can/netlink.h) ---- */
#define CAN_EFF_FLAG 0x80000000U
#define CAN_RTR_FLAG 0x40000000U
#define CAN_ERR_FLAG 0x20000000U
#define CAN_SFF_MASK 0x000007FFU
#define CAN_EFF_MASK 0x1FFFFFFFU
#define CAN_MAX_DLEN 8
#define CANFD_MAX_DLEN 64
#define CANFD_BRS 0x01
#define CANFD_ESI 0x02
#define CANFD_FDF 0x04

struct can_frame {
  canid_t can_id;
  union {
    __u8 len;
    __u8 can_dlc;
  } __attribute__((packed));
  __u8 __pad;
  __u8 __res0;
  __u8 len8_dlc;
  __u8 data[CAN_MAX_DLEN] __attribute__((aligned(8)));
};
struct canfd_frame {
  canid_t can_id;
  __u8 len;
  __u8 flags;
  __u8 __res0;
  __u8 __res1;
  __u8 data[CANFD_MAX_DLEN] __attribute__((aligned(8)));
};
#define CAN_MTU (sizeof (struct can_frame))
#define CANFD_MTU (sizeof (struct canfd_frame))

#define CAN_ERR_DLC 8
#define CAN_ERR_CRTL 0x00000004U
#define CAN_ERR_PROT 0x00000008U
#define CAN_ERR_ACK 0x00000020U
#define CAN_ERR_BUSOFF 0x00000040U
#define CAN_ERR_BUSERROR 0x00000080U
#define CAN_ERR_PROT_BIT 0x01
#define CAN_ERR_PROT_FORM 0x02
#define CAN_ERR_PROT_STUFF 0x04
#define CAN_ERR_PROT_BIT0 0x08
#define CAN_ERR_PROT_BIT1 0x10
#define CAN_ERR_PROT_LOC_CRC_SEQ 0x08
#define CAN_ERR_PROT_LOC_ACK 0x19

#define CAN_CTRLMODE_LOOPBACK 0x01
#define CAN_CTRLMODE_LISTENONLY 0x02
#define CAN_CTRLMODE_3_SAMPLES 0x04
#define CAN_CTRLMODE_ONE_SHOT 0x08
#define CAN_CTRLMODE_BERR_REPORTING 0x10
#define CAN_CTRLMODE_FD 0x20
#define CAN_CTRLMODE_PRESUME_ACK 0x40
#define CAN_CTRLMODE_FD_NON_ISO 0x80
#define CAN_CTRLMODE_RESTRICTED 0x800

struct can_bittiming {
  __u32 bitrate;
  __u32 sample_point;
  __u32 tq;
  __u32 prop_seg;
  __u32 phase_seg1;
  __u32 phase_seg2;
  __u32 sjw;
  __u32 brp;
};
struct can_bittiming_const {
  char name[16];
  __u32 tseg1_min;
  __u32 tseg1_max;
  __u32 tseg2_min;
  __u32 tseg2_max;
  __u32 sjw_max;
  __u32 brp_min;
  __u32 brp_max;
  __u32 brp_inc;
};
struct can_clock { __u32 freq; };
struct can_berr_counter { __u16 txerr; __u16 rxerr; };
struct can_device_stats {
  __u32 bus_error;
  __u32 error_warning;
  __u32 error_passive;
  __u32 bus_off;
  __u32 arbitration_lost;
  __u32 restarts;
};

/* ---- netdevice ---- */
#define IFF_ECHO (1 << 18)
typedef enum netdev_tx { NETDEV_TX_OK = 0x00, NETDEV_TX_BUSY = 0x10 } netdev_tx_t;
struct net_device_stats {
  unsigned long rx_packets, tx_packets, rx_bytes, tx_bytes;
  unsigned long rx_errors, tx_errors, rx_dropped, tx_dropped;
  unsigned long rx_over_errors, rx_fifo_errors;
};
struct net_device;
struct net_device_ops {
  int (*ndo_open) (struct net_device *dev);
  int (*ndo_stop) (struct net_device *dev);
  netdev_tx_t (*ndo_start_xmit) (struct sk_buff *skb, struct net_device *dev);
};
struct ethtool_ops { int kshim_dummy; };
struct net_device {
  char name[16];
  int irq;
  unsigned int flags;
  struct net_device_stats stats;
  const struct net_device_ops *netdev_ops;
  const struct ethtool_ops *ethtool_ops;
  bool running;
  void *kshim_priv;             /* what netdev_priv() returns */
};
static inline void *netdev_priv (const struct net_device *dev) { return dev->kshim_priv; }
#define SET_NETDEV_DEV(net, pdev) do { (void) (net); (void) (pdev); } while (0)
static inline void netif_stop_queue (struct net_device *dev) { }
static inline void netif_wake_queue (struct net_device *dev) { }
static inline void netif_start_queue (struct net_device *dev) { }
static inline bool netif_running (const struct net_device *dev) { return dev->running; }
static inline void netif_device_detach (struct net_device *dev) { }
static inline void netif_device_attach (struct net_device *dev) { }

/* ---- linux/can/dev.h ---- */
struct can_priv {
  struct can_bittiming bittiming;
  const struct can_bittiming_const *bittiming_const;
  struct {
    struct can_bittiming data_bittiming;
    const struct can_bittiming_const *data_bittiming_const;
  } fd;
  struct can_clock clock;
  enum can_state state;
  u32 ctrlmode;
  u32 ctrlmode_supported;
  u32 bitrate_max;
  struct can_device_stats can_stats;
  int (*do_set_mode) (struct net_device *dev, enum can_mode mode);
  int (*do_get_berr_counter) (const struct net_device *dev, struct can_berr_counter *bec);
};

/* DLC <-> length, written from linux/can/length.h's documentation. */
#define can_cc_dlc2len(dlc) (min_t (u8, (dlc), CAN_MAX_DLEN))
static inline u8 can_fd_dlc2len (u8 dlc)
{
  switch (dlc & 0x0f) {
  case 9: return 12;
  case 10: return 16;
  case 11: return 20;
  case 12: return 24;
  case 13: return 32;
  case 14: return 48;
  case 15: return 64;
  default: return dlc & 0x0f;
  }
}
static inline u8 can_fd_len2dlc (u8 len)
{
  if (len <= 8) return len;
  if (len <= 12) return 9;
  if (len <= 16) return 10;
  if (len <= 20) return 11;
  if (len <= 24) return 12;
  if (len <= 32) return 13;
  if (len <= 48) return 14;
  return 15;
}

static inline struct sk_buff *kshim_alloc_skb (size_t size, int kind)
{
  struct sk_buff *skb;

  if (kshim.fail_alloc)
    return NULL;
  skb = calloc (1, sizeof *skb);
  if (!skb)
    abort ();
  skb->data = calloc (1, size);  /* exactly the frame: ASan sees any overrun */
  if (!skb->data)
    abort ();
  skb->len = (unsigned int) size;
  skb->kind = kind;
  kshim.n_alloc++;
  kshim.last_alloc = skb;
  return skb;
}
static inline void kshim_free_skb (struct sk_buff *skb)
{
  if (skb && !IS_ERR (skb)) {
    free (skb->data);
    free (skb);
  }
}
static inline struct sk_buff *alloc_can_skb (struct net_device *dev, struct can_frame **cf)
{
  struct sk_buff *skb = kshim_alloc_skb (sizeof (struct can_frame), 1);

  *cf = skb ? (struct can_frame *) skb->data : NULL;
  return skb;
}
static inline struct sk_buff *alloc_canfd_skb (struct net_device *dev, struct canfd_frame **cfd)
{
  struct sk_buff *skb = kshim_alloc_skb (sizeof (struct canfd_frame), 2);

  *cfd = skb ? (struct canfd_frame *) skb->data : NULL;
  if (*cfd)
    (*cfd)->flags = CANFD_FDF;
  return skb;
}
static inline struct sk_buff *alloc_can_err_skb (struct net_device *dev, struct can_frame **cf)
{
  struct sk_buff *skb = alloc_can_skb (dev, cf);

  if (!skb)
    return NULL;
  (*cf)->can_id = CAN_ERR_FLAG;
  (*cf)->len = CAN_ERR_DLC;
  return skb;
}
static inline bool can_is_canfd_skb (const struct sk_buff *skb)
{
  const struct canfd_frame *cfd = (const struct canfd_frame *) skb->data;

  return skb->len == CANFD_MTU && cfd->len <= CANFD_MAX_DLEN;
}
static inline bool can_is_can_skb (const struct sk_buff *skb)
{
  const struct can_frame *cf = (const struct can_frame *) skb->data;

  return skb->len == CAN_MTU && cf->len <= CAN_MAX_DLEN;
}
/* linux/can/dev.h: drop in silent modes, FD frames with FD off, and frames
** whose length does not match a CAN or CAN FD frame.  (Does not free: the
** tests own their skbs.) */
static inline bool can_dev_dropped_skb (struct net_device *dev, struct sk_buff *skb)
{
  struct can_priv *priv = netdev_priv (dev);

  if (priv->ctrlmode & (CAN_CTRLMODE_LISTENONLY | CAN_CTRLMODE_RESTRICTED))
    return true;
  if (!(priv->ctrlmode & CAN_CTRLMODE_FD) && can_is_canfd_skb (skb))
    return true;
  return !(can_is_can_skb (skb) || can_is_canfd_skb (skb));
}
static inline int can_put_echo_skb (struct sk_buff *skb, struct net_device *dev,
                                    unsigned int idx, unsigned int frame_len)
{
  kshim.n_echo++;
  kshim.echo_skb = skb;
  return 0;
}
/* can_change_state() as linux/can/dev.c documents it: the new state is
** max(tx_state, rx_state); same state = "oops" (counted as a warning). */
static inline void can_change_state (struct net_device *dev, struct can_frame *cf,
                                     enum can_state tx_state, enum can_state rx_state)
{
  struct can_priv *priv = netdev_priv (dev);
  enum can_state new_state = tx_state > rx_state ? tx_state : rx_state;

  kshim.n_change_state++;
  kshim.cs_tx = tx_state;
  kshim.cs_rx = rx_state;
  if (new_state == priv->state) {
    kshim.warns++;
    fprintf (stderr, "kshim: can_change_state: oops, state did not change\n");
    return;
  }
  priv->state = new_state;
  if (!cf)
    return;
  if (new_state == CAN_STATE_BUS_OFF)
    cf->can_id |= CAN_ERR_BUSOFF;
  else
    cf->can_id |= CAN_ERR_CRTL;
}
static inline void can_bus_off (struct net_device *dev) { kshim.n_bus_off++; }
static inline struct net_device *alloc_candev (int sizeof_priv, unsigned int echo_skb_max)
{
  return NULL;
}
static inline void free_candev (struct net_device *dev) { }
static inline int open_candev (struct net_device *dev) { return 0; }
static inline void close_candev (struct net_device *dev) { }
static inline int register_candev (struct net_device *dev) { return 0; }
static inline void unregister_candev (struct net_device *dev) { }
static inline void of_can_transceiver (struct net_device *dev) { }

/* ---- linux/can/rx-offload.h ---- */
struct can_rx_offload {
  struct net_device *dev;
  struct sk_buff *(*mailbox_read) (struct can_rx_offload *offload, unsigned int mb,
                                   u32 *timestamp, bool drop);
  u32 skb_queue_len_max;
  unsigned int mb_first;
  unsigned int mb_last;
  bool inc;
};
/* argument checks as in drivers/net/can/dev/rx-offload.c */
static inline int can_rx_offload_add_timestamp (struct net_device *dev,
                                                struct can_rx_offload *offload)
{
  kshim.n_add_ts++;
  kshim.add_mb_first = offload->mb_first;
  kshim.add_mb_last = offload->mb_last;
  if (offload->mb_first > 64 || offload->mb_last > 64 || !offload->mailbox_read)
    return -EINVAL;
  offload->inc = offload->mb_first < offload->mb_last;
  return 0;
}
static inline int can_rx_offload_add_fifo (struct net_device *dev,
                                           struct can_rx_offload *offload, unsigned int weight)
{
  kshim.n_add_fifo++;
  kshim.add_weight = weight;
  if (!offload->mailbox_read)
    return -EINVAL;
  return 0;
}
static inline int can_rx_offload_queue_timestamp (struct can_rx_offload *offload,
                                                  struct sk_buff *skb, u32 timestamp)
{
  kshim.n_queue++;
  kshim.queue_ts = timestamp;
  kshim.queued = skb;
  return 0;
}
static inline int can_rx_offload_irq_offload_timestamp (struct can_rx_offload *offload, u64 reg)
{
  return 0;
}
static inline int can_rx_offload_irq_offload_fifo (struct can_rx_offload *offload) { return 0; }
static inline unsigned int
can_rx_offload_get_echo_skb_queue_timestamp (struct can_rx_offload *offload, unsigned int idx,
                                             u32 timestamp, unsigned int *frame_len_ptr)
{
  return 0;
}
static inline void can_rx_offload_irq_finish (struct can_rx_offload *offload) { }
static inline void can_rx_offload_enable (struct can_rx_offload *offload) { }
static inline void can_rx_offload_disable (struct can_rx_offload *offload) { }
static inline void can_rx_offload_del (struct can_rx_offload *offload) { }

/* ---- linux/can/platform/flexcan.h ---- */
struct flexcan_platform_data {
  u32 clock_frequency;
  u8 clk_src;
};

#endif /* FLEXCAN_CORE_KSHIM_H */
