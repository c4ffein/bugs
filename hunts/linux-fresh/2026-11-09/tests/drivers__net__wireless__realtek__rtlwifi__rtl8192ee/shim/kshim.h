/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* kshim.h — the minimum of the kernel (types, bit helpers, byte order,
** sk_buff, locks, mac80211 / cfg80211 types and frame helpers) that the
** rtlwifi headers (wifi.h, pci.h, base.h, ...) and rtl8192ee/*.c need to
** compile in userspace.  Written from the kernel's documented semantics;
** no kernel source is copied.  Every <linux/...> / <net/...> header the
** rtlwifi code includes is a one-line file in this directory that pulls
** this one in.
**
** WARN_ON / WARN_ONCE / WARN: reached by valid input = a finding, so they
** fail the current hegel test case (origin = the WARN's file:line), unless
** a test sets kshim_warn_fatal = 0 to count them in kshim_warn_hits.
** BUG_ON aborts (a crash: fork mode shrinks it). */
#ifndef KSHIM_H
#define KSHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <limits.h>
#include "hegel_c.h"

/* ---- types ---- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
typedef uint8_t  __u8;
typedef uint16_t __u16;
typedef uint32_t __u32;
typedef uint64_t __u64;
typedef int8_t   __s8;
typedef int16_t  __s16;
typedef int32_t  __s32;
typedef int64_t  __s64;
typedef uint16_t __le16;
typedef uint32_t __le32;
typedef uint64_t __le64;
typedef uint16_t __be16;
typedef uint32_t __be32;
typedef uint64_t __be64;
typedef uint64_t dma_addr_t;
typedef int64_t  time64_t;
typedef unsigned long kernel_ulong_t;
typedef unsigned int gfp_t;
typedef struct { int counter; } atomic_t;
typedef struct { int dummy; } spinlock_t;
typedef struct { int dummy; } rwlock_t;

/* ---- attributes / compiler ---- */
#define __packed            __attribute__((packed))
#define __aligned(x)        __attribute__((aligned(x)))
#define __printf(a, b)      __attribute__((format(printf, a, b)))
#define __always_inline     inline __attribute__((always_inline))
#define __must_check
#define __iomem
#define __force
#define __rcu
#define __init
#define __exit
#define __maybe_unused      __attribute__((unused))
#define fallthrough         __attribute__((fallthrough))
#define likely(x)           __builtin_expect(!!(x), 1)
#define unlikely(x)         __builtin_expect(!!(x), 0)
#define KBUILD_MODNAME      "rtl8192ee"
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define MODULE_AUTHOR(x)
#define MODULE_LICENSE(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_FIRMWARE(x)
#define READ_ONCE(x)        (x)
#define WRITE_ONCE(x, v)    ((x) = (v))

/* ---- bits ---- */
#define BIT(n)              (1UL << (n))
#define BIT_ULL(n)          (1ULL << (n))
#define GENMASK(h, l)       ((~0UL << (l)) & (~0UL >> (sizeof(long) * 8 - 1 - (h))))
#define GENMASK_ULL(h, l)   ((~0ULL << (l)) & (~0ULL >> (63 - (h))))
#define DMA_BIT_MASK(n)     (((n) == 64) ? ~0ULL : ((1ULL << (n)) - 1))
#define ARRAY_SIZE(a)       (sizeof(a) / sizeof((a)[0]))
#define BUILD_BUG_ON(c)     ((void)sizeof(char[1 - 2 * !!(c)]))
#define __ffs(x)            ((unsigned long)__builtin_ctzl((unsigned long)(x)))
#define ffs(x)              __builtin_ffs(x)
#define DIV_ROUND_UP(n, d)  (((n) + (d) - 1) / (d))
#define ALIGN(x, a)         (((x) + ((a) - 1)) & ~((typeof(x))(a) - 1))
#define IS_ALIGNED(x, a)    (((x) & ((typeof(x))(a) - 1)) == 0)

#define min(a, b)           ((a) < (b) ? (a) : (b))
#define max(a, b)           ((a) > (b) ? (a) : (b))
#define min_t(t, a, b)      ((t)(a) < (t)(b) ? (t)(a) : (t)(b))
#define max_t(t, a, b)      ((t)(a) > (t)(b) ? (t)(a) : (t)(b))
#define clamp(v, lo, hi)    min(max(v, lo), hi)
#define clamp_t(t, v, lo, hi) min_t(t, max_t(t, v, lo), hi)
#define abs(x)              ((x) < 0 ? -(x) : (x))

/* FIELD_PREP / FIELD_GET and the typed {u8,u16,u32,le16,le32}*_bits helpers.
** As in the kernel, the value is masked to the field's width. */
#define KSHIM_SHIFT(m)      ((unsigned)__builtin_ctzll((unsigned long long)(m)))
#define FIELD_PREP(m, v)    ((typeof(m))((((unsigned long long)(v)) << KSHIM_SHIFT(m)) & (m)))
#define FIELD_GET(m, r)     ((typeof(m))((((unsigned long long)(r)) & (m)) >> KSHIM_SHIFT(m)))
#define FIELD_MAX(m)        ((typeof(m))((m) >> KSHIM_SHIFT(m)))
#define FIELD_FIT(m, v)     (!((((unsigned long long)(v)) << KSHIM_SHIFT(m)) & ~(unsigned long long)(m)))

static inline u32 kshim_enc(unsigned long long v, unsigned long long m)
{
  return (u32)((v << KSHIM_SHIFT(m)) & m);
}
static inline u32 kshim_get(unsigned long long r, unsigned long long m)
{
  return (u32)((r & m) >> KSHIM_SHIFT(m));
}
#define u8_encode_bits(v, m)    ((u8)kshim_enc((v), (m)))
#define u16_encode_bits(v, m)   ((u16)kshim_enc((v), (m)))
#define u32_encode_bits(v, m)   ((u32)kshim_enc((v), (m)))
#define le16_encode_bits(v, m)  ((__le16)kshim_enc((v), (m)))
#define le32_encode_bits(v, m)  ((__le32)kshim_enc((v), (m)))
#define u8_get_bits(r, m)       ((u8)kshim_get((r), (m)))
#define u16_get_bits(r, m)      ((u16)kshim_get((r), (m)))
#define u32_get_bits(r, m)      ((u32)kshim_get((r), (m)))
#define le16_get_bits(r, m)     ((u16)kshim_get((r), (m)))
#define le32_get_bits(r, m)     ((u32)kshim_get((r), (m)))
#define u8p_replace_bits(p, v, m) \
  (*(p) = (u8)((*(p) & ~(unsigned long long)(m)) | kshim_enc((v), (m))))
#define u16p_replace_bits(p, v, m) \
  (*(p) = (u16)((*(p) & ~(unsigned long long)(m)) | kshim_enc((v), (m))))
#define u32p_replace_bits(p, v, m) \
  (*(p) = (u32)((*(p) & ~(unsigned long long)(m)) | kshim_enc((v), (m))))
#define le16p_replace_bits(p, v, m) u16p_replace_bits((p), (v), (m))
#define le32p_replace_bits(p, v, m) u32p_replace_bits((p), (v), (m))
#define u32_replace_bits(o, v, m)   ((u32)(((o) & ~(unsigned long long)(m)) | kshim_enc((v), (m))))

/* ---- byte order (x86-64: little endian) ---- */
#define cpu_to_le16(x)      ((__le16)(x))
#define cpu_to_le32(x)      ((__le32)(x))
#define cpu_to_le64(x)      ((__le64)(x))
#define le16_to_cpu(x)      ((u16)(x))
#define le32_to_cpu(x)      ((u32)(x))
#define le64_to_cpu(x)      ((u64)(x))
#define cpu_to_be16(x)      ((__be16)__builtin_bswap16((u16)(x)))
#define cpu_to_be32(x)      ((__be32)__builtin_bswap32((u32)(x)))
#define be16_to_cpu(x)      ((u16)__builtin_bswap16((u16)(x)))
#define be32_to_cpu(x)      ((u32)__builtin_bswap32((u32)(x)))
#define le16_to_cpus(p)     ((void)(p))
#define le32_to_cpus(p)     ((void)(p))
static inline u16 get_unaligned_le16(const void *p) { u16 v; memcpy(&v, p, 2); return v; }
static inline u32 get_unaligned_le32(const void *p) { u32 v; memcpy(&v, p, 4); return v; }
static inline void put_unaligned_le16(u16 v, void *p) { memcpy(p, &v, 2); }
static inline void put_unaligned_le32(u32 v, void *p) { memcpy(p, &v, 4); }

/* ---- WARN / BUG ---- */
static int kshim_warn_hits __maybe_unused;
static int kshim_warn_fatal __maybe_unused = 1;
static inline void kshim_warn(const char *where)
{
  kshim_warn_hits++;
  if (kshim_warn_fatal)
    hegel_fail_with_origin(where, where);
}
#define KSHIM_WHERE(kind)   kind " at " __FILE__ ":" HEGEL__STR(__LINE__)
#define WARN_ON(c)          ({ int __w = !!(c); if (__w) kshim_warn(KSHIM_WHERE("WARN_ON")); __w; })
#define WARN_ON_ONCE(c)     ({ int __w = !!(c); if (__w) kshim_warn(KSHIM_WHERE("WARN_ON_ONCE")); __w; })
#define WARN(c, ...)        ({ int __w = !!(c); if (__w) kshim_warn(KSHIM_WHERE("WARN")); __w; })
#define WARN_ONCE(c, ...)   ({ int __w = !!(c); if (__w) kshim_warn(KSHIM_WHERE("WARN_ONCE")); __w; })
#define BUG()               abort()
#define BUG_ON(c)           do { if (c) abort(); } while (0)

/* ---- printing: compiled out (arguments not evaluated) ---- */
#define printk(...)         ((void)0)
#define pr_err(...)         ((void)0)
#define pr_warn(...)        ((void)0)
#define pr_info(...)        ((void)0)
#define pr_debug(...)       ((void)0)
#define pr_notice(...)      ((void)0)
#define dev_err(...)        ((void)0)
#define dev_warn(...)       ((void)0)
#define dev_info(...)       ((void)0)
#define dev_dbg(...)        ((void)0)
#define net_ratelimit()     0

/* ---- memory ---- */
#define GFP_KERNEL          0u
#define GFP_ATOMIC          1u
#define kmalloc(s, f)       malloc(s)
#define kzalloc(s, f)       calloc(1, (s))
#define kcalloc(n, s, f)    calloc((n), (s))
#define kfree(p)            free((void *)(p))
#define vmalloc(s)          malloc(s)
#define vzalloc(s)          calloc(1, (s))
#define vfree(p)            free((void *)(p))
static inline void *kmemdup(const void *src, size_t len, gfp_t gfp)
{
  void *p = malloc(len ? len : 1);
  (void)gfp;
  if (p) memcpy(p, src, len);
  return p;
}

/* ---- time / delays (no-ops) ---- */
#define HZ                  1000
#define MSEC_PER_SEC        1000L
static unsigned long jiffies __maybe_unused;
#define msecs_to_jiffies(m) ((unsigned long)(m))
#define jiffies_to_msecs(j) ((unsigned int)(j))
#define time_after(a, b)    ((long)((b) - (a)) < 0)
#define time_before(a, b)   time_after(b, a)
#define udelay(x)           ((void)(x))
#define mdelay(x)           ((void)(x))
#define ndelay(x)           ((void)(x))
#define msleep(x)           ((void)(x))
#define usleep_range(a, b)  ((void)(a), (void)(b))
static inline time64_t ktime_get_real_seconds(void) { return 0; }

/* ---- locks, rcu, atomics (single-threaded no-ops) ---- */
struct mutex { int dummy; };
#define spin_lock_init(l)            ((void)(l))
#define spin_lock(l)                 ((void)(l))
#define spin_unlock(l)               ((void)(l))
#define spin_lock_bh(l)              ((void)(l))
#define spin_unlock_bh(l)            ((void)(l))
#define spin_lock_irqsave(l, f)      ((void)(l), (f) = 0)
#define spin_unlock_irqrestore(l, f) ((void)(l), (void)(f))
#define mutex_init(m)                ((void)(m))
#define mutex_lock(m)                ((void)(m))
#define mutex_unlock(m)              ((void)(m))
#define rcu_read_lock()              ((void)0)
#define rcu_read_unlock()            ((void)0)
#define atomic_read(a)               ((a)->counter)
#define atomic_set(a, v)             ((a)->counter = (v))
#define atomic_inc(a)                ((a)->counter++)
#define atomic_inc_return(a)         (++(a)->counter)

/* ---- lists ---- */
struct list_head { struct list_head *next, *prev; };
static inline void INIT_LIST_HEAD(struct list_head *l) { l->next = l; l->prev = l; }
static inline int list_empty(const struct list_head *l) { return l->next == l; }

/* ---- deferred work, timers, completion (layout only) ---- */
struct timer_list { void (*function)(struct timer_list *); unsigned long expires; };
struct work_struct { void (*func)(struct work_struct *); };
struct delayed_work { struct work_struct work; struct timer_list timer; };
struct tasklet_struct { void (*callback)(struct tasklet_struct *); unsigned long data; };
struct completion { unsigned int done; };
struct workqueue_struct;
#define mod_timer(t, e)     ((void)(t), (void)(e), 0)
#define del_timer_sync(t)   ((void)(t), 0)
#define complete(c)         ((void)(c))

/* ---- devices, PCI, firmware, USB (layout only) ---- */
struct device { int dummy; };
struct pci_dev { struct device dev; u16 vendor; u16 device; u16 subsystem_vendor;
                 u16 subsystem_device; u8 revision; unsigned int devfn; };
struct pci_device_id { u32 vendor, device, subvendor, subdevice, class, class_mask;
                       kernel_ulong_t driver_data; };
#define PCI_ANY_ID          (~0u)
struct firmware { size_t size; const u8 *data; };
struct urb;
struct dentry;
struct seq_file;
struct wiphy;
struct regulatory_request;

static inline u8  readb(const volatile void *a) { return *(const volatile u8 *)a; }
static inline u16 readw(const volatile void *a) { return *(const volatile u16 *)a; }
static inline u32 readl(const volatile void *a) { return *(const volatile u32 *)a; }
static inline void writeb(u8 v, volatile void *a)  { *(volatile u8 *)a = v; }
static inline void writew(u16 v, volatile void *a) { *(volatile u16 *)a = v; }
static inline void writel(u32 v, volatile void *a) { *(volatile u32 *)a = v; }

/* ---- DMA: the bus address is the CPU address ---- */
enum dma_data_direction { DMA_BIDIRECTIONAL = 0, DMA_TO_DEVICE = 1, DMA_FROM_DEVICE = 2,
                          DMA_NONE = 3 };
static inline dma_addr_t dma_map_single(struct device *d, void *p, size_t s,
                                        enum dma_data_direction dir)
{
  (void)d; (void)s; (void)dir;
  return (dma_addr_t)(uintptr_t)p;
}
static inline int dma_mapping_error(struct device *d, dma_addr_t a) { (void)d; (void)a; return 0; }
#define dma_unmap_single(d, a, s, dir) ((void)(a))

/* ---- sk_buff (just what the drivers touch) ---- */
struct sk_buff {
  struct sk_buff *next, *prev;
  u8 *head;
  u8 *data;
  unsigned int len;
  unsigned int truesize;
  u32 priority;
  u16 queue_mapping;
  u8 cb[64] __aligned(8);
};
struct sk_buff_head { struct sk_buff *next, *prev; u32 qlen; spinlock_t lock; };
static inline u8 *skb_push(struct sk_buff *skb, unsigned int len)
{
  skb->data -= len;
  skb->len += len;
  return skb->data;
}
static inline u8 *skb_pull(struct sk_buff *skb, unsigned int len)
{
  if (len > skb->len) return NULL;
  skb->len -= len;
  return skb->data += len;
}
static inline u8 *skb_put(struct sk_buff *skb, unsigned int len)
{
  u8 *t = skb->data + skb->len;
  skb->len += len;
  return t;
}
static inline unsigned int skb_queue_len(const struct sk_buff_head *q) { return q->qlen; }
static inline void skb_queue_head_init(struct sk_buff_head *q)
{
  q->next = q->prev = (struct sk_buff *)q;
  q->qlen = 0;
}

/* ---- Ethernet addresses ---- */
#define ETH_ALEN            6
static inline void ether_addr_copy(u8 *d, const u8 *s) { memcpy(d, s, ETH_ALEN); }
static inline bool ether_addr_equal(const u8 *a, const u8 *b) { return memcmp(a, b, ETH_ALEN) == 0; }
static inline bool is_multicast_ether_addr(const u8 *a) { return a[0] & 1; }
static inline bool is_broadcast_ether_addr(const u8 *a)
{
  return (a[0] & a[1] & a[2] & a[3] & a[4] & a[5]) == 0xff;
}
static inline bool is_zero_ether_addr(const u8 *a)
{
  return (a[0] | a[1] | a[2] | a[3] | a[4] | a[5]) == 0;
}
static inline bool is_valid_ether_addr(const u8 *a)
{
  return !is_multicast_ether_addr(a) && !is_zero_ether_addr(a);
}
static inline void eth_zero_addr(u8 *a) { memset(a, 0, ETH_ALEN); }

/* ---- nl80211 / cfg80211 ---- */
enum nl80211_band { NL80211_BAND_2GHZ, NL80211_BAND_5GHZ, NL80211_BAND_60GHZ,
                    NL80211_BAND_6GHZ, NL80211_BAND_S1GHZ, NL80211_BAND_LC,
                    NUM_NL80211_BANDS };
enum nl80211_iftype { NL80211_IFTYPE_UNSPECIFIED, NL80211_IFTYPE_ADHOC,
                      NL80211_IFTYPE_STATION, NL80211_IFTYPE_AP, NL80211_IFTYPE_AP_VLAN,
                      NL80211_IFTYPE_WDS, NL80211_IFTYPE_MONITOR,
                      NL80211_IFTYPE_MESH_POINT, NL80211_IFTYPE_P2P_CLIENT,
                      NL80211_IFTYPE_P2P_GO, NL80211_IFTYPE_P2P_DEVICE,
                      NL80211_IFTYPE_OCB, NL80211_IFTYPE_NAN };
enum nl80211_channel_type { NL80211_CHAN_NO_HT, NL80211_CHAN_HT20,
                            NL80211_CHAN_HT40MINUS, NL80211_CHAN_HT40PLUS };
enum nl80211_chan_width { NL80211_CHAN_WIDTH_20_NOHT, NL80211_CHAN_WIDTH_20,
                          NL80211_CHAN_WIDTH_40, NL80211_CHAN_WIDTH_80,
                          NL80211_CHAN_WIDTH_80P80, NL80211_CHAN_WIDTH_160 };
enum ieee80211_smps_mode { IEEE80211_SMPS_AUTOMATIC, IEEE80211_SMPS_OFF,
                           IEEE80211_SMPS_STATIC, IEEE80211_SMPS_DYNAMIC,
                           IEEE80211_SMPS_NUM_MODES };
enum rate_info_bw { RATE_INFO_BW_20 = 0, RATE_INFO_BW_5, RATE_INFO_BW_10,
                    RATE_INFO_BW_40, RATE_INFO_BW_80, RATE_INFO_BW_160,
                    RATE_INFO_BW_HE_RU, RATE_INFO_BW_320 };
enum mac80211_rx_encoding { RX_ENC_LEGACY = 0, RX_ENC_HT, RX_ENC_VHT, RX_ENC_HE };

struct ieee80211_channel { enum nl80211_band band; u32 center_freq; u16 hw_value;
                           u32 flags; int max_antenna_gain; int max_power; };
struct ieee80211_rate { u32 flags; u16 bitrate; u16 hw_value; u16 hw_value_short; };
struct ieee80211_mcs_info { u8 rx_mask[10]; __le16 rx_highest; u8 tx_params; u8 reserved[3]; };
struct ieee80211_sta_ht_cap { u16 cap; bool ht_supported; u8 ampdu_factor; u8 ampdu_density;
                              struct ieee80211_mcs_info mcs; };
struct ieee80211_vht_mcs_info { __le16 rx_mcs_map; __le16 rx_highest; __le16 tx_mcs_map;
                                __le16 tx_highest; };
struct ieee80211_sta_vht_cap { bool vht_supported; u32 cap; struct ieee80211_vht_mcs_info vht_mcs; };
struct ieee80211_supported_band {
  struct ieee80211_channel *channels;
  struct ieee80211_rate *bitrates;
  enum nl80211_band band;
  int n_channels;
  int n_bitrates;
  struct ieee80211_sta_ht_cap ht_cap;
  struct ieee80211_sta_vht_cap vht_cap;
};
struct cfg80211_chan_def { struct ieee80211_channel *chan; enum nl80211_chan_width width;
                           u32 center_freq1; u32 center_freq2; };
#define IEEE80211_CHAN_NO_IR        BIT(1)
#define IEEE80211_CHAN_RADAR        BIT(3)
#define IEEE80211_CHAN_DISABLED     BIT(0)

/* ---- mac80211 ---- */
enum ieee80211_ac_numbers { IEEE80211_AC_VO = 0, IEEE80211_AC_VI = 1, IEEE80211_AC_BE = 2,
                            IEEE80211_AC_BK = 3 };
#define IEEE80211_NUM_ACS   4
struct ieee80211_tx_queue_params { u16 txop; u16 cw_min; u16 cw_max; u8 aifs; bool acm;
                                   bool uapsd; bool mu_edca; };
struct ieee80211_conf { u32 flags; int power_level; int dynamic_ps_timeout; u16 listen_interval;
                        u8 ps_dtim_period; u8 long_frame_max_tx_count;
                        u8 short_frame_max_tx_count; struct cfg80211_chan_def chandef;
                        bool radar_enabled; enum ieee80211_smps_mode smps_mode; };
#define IEEE80211_CONF_PS           BIT(1)
#define IEEE80211_CONF_IDLE         BIT(2)
struct ieee80211_hw { struct ieee80211_conf conf; struct wiphy *wiphy; const char *rate_control_algorithm;
                      void *priv; unsigned long flags[1]; unsigned int extra_tx_headroom;
                      int channel_change_time; int vif_data_size; int sta_data_size;
                      u16 queues; u16 max_listen_interval; s8 max_signal; u8 max_rates;
                      u8 max_rate_tries; };
struct ieee80211_link_sta { struct ieee80211_sta_ht_cap ht_cap; struct ieee80211_sta_vht_cap vht_cap;
                            u32 supp_rates[NUM_NL80211_BANDS]; int bandwidth; u8 rx_nss; };
struct ieee80211_sta { u8 addr[ETH_ALEN]; u16 aid; bool wme; u8 uapsd_queues; u8 max_sp;
                       struct ieee80211_link_sta deflink; u8 drv_priv[] __aligned(sizeof(void *)); };
struct ieee80211_bss_conf { u8 bssid_storage[ETH_ALEN]; const u8 *bssid; bool use_short_preamble;
                            bool use_short_slot; u16 aid; u16 beacon_int; u8 dtim_period;
                            u32 basic_rates; bool assoc; };
struct ieee80211_vif { enum nl80211_iftype type; struct ieee80211_bss_conf bss_conf;
                       u8 addr[ETH_ALEN] __aligned(2); bool p2p;
                       u8 drv_priv[] __aligned(sizeof(void *)); };
struct ieee80211_key_conf { u32 cipher; u8 icv_len; u8 iv_len; u8 hw_key_idx; s8 keyidx;
                            u16 flags; u8 keylen; u8 key[32]; };
struct ieee80211_tx_rate { s8 idx; u16 count:5, flags:11; } __packed;
struct ieee80211_tx_info {
  u32 flags;
  u32 band;
  u8 hw_queue;
  u16 ack_frame_id;
  union {
    struct {
      struct ieee80211_tx_rate rates[4];
      s8 rts_cts_rate_idx;
      struct ieee80211_vif *vif;
      struct ieee80211_key_conf *hw_key;
      u32 flags;
    } control;
    struct {
      struct ieee80211_tx_rate rates[4];
      s32 ack_signal;
      u8 ampdu_ack_len;
      u8 ampdu_len;
      u8 antenna;
      u16 tx_time;
      void *status_driver_data[16 / sizeof(void *)];
    } status;
    void *driver_data[40 / sizeof(void *)];
  };
};
#define IEEE80211_SKB_CB(skb)   ((struct ieee80211_tx_info *)((skb)->cb))
#define IEEE80211_TX_CTL_REQ_TX_STATUS  BIT(0)
#define IEEE80211_TX_CTL_NO_ACK         BIT(2)
#define IEEE80211_TX_CTL_AMPDU          BIT(6)
#define IEEE80211_TX_STAT_ACK           BIT(9)
#define IEEE80211_TX_RC_USE_RTS_CTS     BIT(2)
#define IEEE80211_TX_RC_USE_CTS_PROTECT BIT(3)
#define IEEE80211_TX_RC_USE_SHORT_PREAMBLE BIT(4)
#define IEEE80211_TX_RC_MCS             BIT(5)
#define IEEE80211_TX_RC_40_MHZ_WIDTH    BIT(7)
#define IEEE80211_TX_RC_SHORT_GI        BIT(10)

struct ieee80211_rx_status {
  u64 mactime;
  u64 boottime_ns;
  u32 device_timestamp;
  u32 ampdu_reference;
  u32 flag;
  u16 freq;
  u8 enc_flags;
  u8 encoding;
  u8 bw;
  u8 rate_idx;
  u8 nss;
  u8 rx_flags;
  u8 band;
  u8 antenna;
  s8 signal;
  u8 chains;
  s8 chain_signal[4];
};
#define RX_FLAG_MMIC_ERROR      BIT(0)
#define RX_FLAG_DECRYPTED       BIT(1)
#define RX_FLAG_MMIC_STRIPPED   BIT(3)
#define RX_FLAG_IV_STRIPPED     BIT(4)
#define RX_FLAG_FAILED_FCS_CRC  BIT(5)
#define RX_FLAG_FAILED_PLCP_CRC BIT(6)
#define RX_FLAG_MACTIME_START   (2u << 16)
#define RX_ENC_FLAG_SHORTPRE    BIT(0)
#define RX_ENC_FLAG_SHORT_GI    BIT(2)

static inline struct ieee80211_sta *ieee80211_find_sta(struct ieee80211_vif *vif, const u8 *addr)
{
  (void)vif; (void)addr;
  return NULL;
}

/* ---- 802.11 frames (linux/ieee80211.h semantics) ---- */
#define IEEE80211_FCTL_VERS         0x0003
#define IEEE80211_FCTL_FTYPE        0x000c
#define IEEE80211_FCTL_STYPE        0x00f0
#define IEEE80211_FCTL_TODS         0x0100
#define IEEE80211_FCTL_FROMDS       0x0200
#define IEEE80211_FCTL_MOREFRAGS    0x0400
#define IEEE80211_FCTL_RETRY        0x0800
#define IEEE80211_FCTL_PM           0x1000
#define IEEE80211_FCTL_MOREDATA     0x2000
#define IEEE80211_FCTL_PROTECTED    0x4000
#define IEEE80211_FCTL_ORDER        0x8000
#define IEEE80211_FTYPE_MGMT        0x0000
#define IEEE80211_FTYPE_CTL         0x0004
#define IEEE80211_FTYPE_DATA        0x0008
#define IEEE80211_STYPE_ASSOC_REQ   0x0000
#define IEEE80211_STYPE_ASSOC_RESP  0x0010
#define IEEE80211_STYPE_REASSOC_REQ 0x0020
#define IEEE80211_STYPE_PROBE_REQ   0x0040
#define IEEE80211_STYPE_PROBE_RESP  0x0050
#define IEEE80211_STYPE_BEACON      0x0080
#define IEEE80211_STYPE_ATIM        0x0090
#define IEEE80211_STYPE_DISASSOC    0x00A0
#define IEEE80211_STYPE_AUTH        0x00B0
#define IEEE80211_STYPE_DEAUTH      0x00C0
#define IEEE80211_STYPE_ACTION      0x00D0
#define IEEE80211_STYPE_PSPOLL      0x00A0
#define IEEE80211_STYPE_NULLFUNC    0x0040
#define IEEE80211_STYPE_QOS_DATA    0x0080
#define IEEE80211_STYPE_QOS_NULLFUNC 0x00C0
#define IEEE80211_SCTL_FRAG         0x000F
#define IEEE80211_SCTL_SEQ          0xFFF0
#define IEEE80211_QOS_CTL_TID_MASK  0x000f
#define IEEE80211_HT_CAP_SUP_WIDTH_20_40 0x0002
#define IEEE80211_HT_CAP_SGI_20     0x0020
#define IEEE80211_HT_CAP_SGI_40     0x0040
#define WLAN_CIPHER_SUITE_WEP40     0x000FAC01
#define WLAN_CIPHER_SUITE_TKIP      0x000FAC02
#define WLAN_CIPHER_SUITE_CCMP      0x000FAC04
#define WLAN_CIPHER_SUITE_WEP104    0x000FAC05
#define WLAN_CIPHER_SUITE_AES_CMAC  0x000FAC06
#define WLAN_CATEGORY_PUBLIC        4
#define WLAN_CATEGORY_HT            7
#define WLAN_CATEGORY_SELF_PROTECTED 15
#define WLAN_CATEGORY_VENDOR_SPECIFIC 127
#define FIF_ALLMULTI                BIT(1)
#define FIF_FCSFAIL                 BIT(2)
#define FIF_PLCPFAIL                BIT(3)
#define FIF_BCN_PRBRESP_PROMISC     BIT(4)
#define FIF_CONTROL                 BIT(5)
#define FIF_OTHER_BSS               BIT(6)

struct ieee80211_hdr { __le16 frame_control; __le16 duration_id; u8 addr1[ETH_ALEN];
                       u8 addr2[ETH_ALEN]; u8 addr3[ETH_ALEN]; __le16 seq_ctrl;
                       u8 addr4[ETH_ALEN]; } __packed __aligned(2);
struct ieee80211_hdr_3addr { __le16 frame_control; __le16 duration_id; u8 addr1[ETH_ALEN];
                             u8 addr2[ETH_ALEN]; u8 addr3[ETH_ALEN]; __le16 seq_ctrl; }
                           __packed __aligned(2);
struct ieee80211_qos_hdr { __le16 frame_control; __le16 duration_id; u8 addr1[ETH_ALEN];
                           u8 addr2[ETH_ALEN]; u8 addr3[ETH_ALEN]; __le16 seq_ctrl;
                           __le16 qos_ctrl; } __packed __aligned(2);

#define KSHIM_FC(fc)        le16_to_cpu(fc)
static inline bool ieee80211_has_tods(__le16 fc)      { return KSHIM_FC(fc) & IEEE80211_FCTL_TODS; }
static inline bool ieee80211_has_fromds(__le16 fc)    { return KSHIM_FC(fc) & IEEE80211_FCTL_FROMDS; }
static inline bool ieee80211_has_a4(__le16 fc)
{
  return (KSHIM_FC(fc) & (IEEE80211_FCTL_TODS | IEEE80211_FCTL_FROMDS))
         == (IEEE80211_FCTL_TODS | IEEE80211_FCTL_FROMDS);
}
static inline bool ieee80211_has_protected(__le16 fc) { return KSHIM_FC(fc) & IEEE80211_FCTL_PROTECTED; }
static inline bool ieee80211_has_morefrags(__le16 fc) { return KSHIM_FC(fc) & IEEE80211_FCTL_MOREFRAGS; }
static inline bool ieee80211_is_mgmt(__le16 fc)
{
  return (KSHIM_FC(fc) & IEEE80211_FCTL_FTYPE) == IEEE80211_FTYPE_MGMT;
}
static inline bool ieee80211_is_ctl(__le16 fc)
{
  return (KSHIM_FC(fc) & IEEE80211_FCTL_FTYPE) == IEEE80211_FTYPE_CTL;
}
static inline bool ieee80211_is_data(__le16 fc)
{
  return (KSHIM_FC(fc) & IEEE80211_FCTL_FTYPE) == IEEE80211_FTYPE_DATA;
}
static inline bool ieee80211_is_data_qos(__le16 fc)
{
  return (KSHIM_FC(fc) & (IEEE80211_FCTL_FTYPE | IEEE80211_STYPE_QOS_DATA))
         == (IEEE80211_FTYPE_DATA | IEEE80211_STYPE_QOS_DATA);
}
#define KSHIM_IS_MGMT_STYPE(name, st) \
  static inline bool ieee80211_is_##name(__le16 fc) \
  { return (KSHIM_FC(fc) & (IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE)) \
           == (IEEE80211_FTYPE_MGMT | (st)); }
KSHIM_IS_MGMT_STYPE(beacon, IEEE80211_STYPE_BEACON)
KSHIM_IS_MGMT_STYPE(probe_resp, IEEE80211_STYPE_PROBE_RESP)
KSHIM_IS_MGMT_STYPE(probe_req, IEEE80211_STYPE_PROBE_REQ)
KSHIM_IS_MGMT_STYPE(assoc_req, IEEE80211_STYPE_ASSOC_REQ)
KSHIM_IS_MGMT_STYPE(assoc_resp, IEEE80211_STYPE_ASSOC_RESP)
KSHIM_IS_MGMT_STYPE(auth, IEEE80211_STYPE_AUTH)
KSHIM_IS_MGMT_STYPE(deauth, IEEE80211_STYPE_DEAUTH)
KSHIM_IS_MGMT_STYPE(disassoc, IEEE80211_STYPE_DISASSOC)
KSHIM_IS_MGMT_STYPE(action, IEEE80211_STYPE_ACTION)
static inline bool ieee80211_is_nullfunc(__le16 fc)
{
  return (KSHIM_FC(fc) & (IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE))
         == (IEEE80211_FTYPE_DATA | IEEE80211_STYPE_NULLFUNC);
}
static inline bool ieee80211_is_qos_nullfunc(__le16 fc)
{
  return (KSHIM_FC(fc) & (IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE))
         == (IEEE80211_FTYPE_DATA | IEEE80211_STYPE_QOS_NULLFUNC);
}
static inline u8 *ieee80211_get_SA(struct ieee80211_hdr *hdr)
{
  if (ieee80211_has_a4(hdr->frame_control)) return hdr->addr4;
  if (ieee80211_has_fromds(hdr->frame_control)) return hdr->addr3;
  return hdr->addr2;
}
static inline u8 *ieee80211_get_DA(struct ieee80211_hdr *hdr)
{
  if (ieee80211_has_tods(hdr->frame_control)) return hdr->addr3;
  return hdr->addr1;
}
static inline u8 *ieee80211_get_qos_ctl(struct ieee80211_hdr *hdr)
{
  return (u8 *)hdr + (ieee80211_has_a4(hdr->frame_control) ? 30 : 24);
}
static inline u8 ieee80211_get_tid(struct ieee80211_hdr *hdr)
{
  return ieee80211_get_qos_ctl(hdr)[0] & IEEE80211_QOS_CTL_TID_MASK;
}
/* Robust management frames (802.11w): deauth, disassoc, and action frames
** outside the public / HT / self-protected / vendor categories. */
static inline bool _ieee80211_is_robust_mgmt_frame(struct ieee80211_hdr *hdr)
{
  if (ieee80211_is_disassoc(hdr->frame_control) || ieee80211_is_deauth(hdr->frame_control))
    return true;
  if (ieee80211_is_action(hdr->frame_control)) {
    u8 cat;
    if (ieee80211_has_protected(hdr->frame_control))
      return true;
    cat = ((u8 *)hdr)[24];
    return cat != WLAN_CATEGORY_PUBLIC && cat != WLAN_CATEGORY_HT &&
           cat != WLAN_CATEGORY_SELF_PROTECTED && cat != WLAN_CATEGORY_VENDOR_SPECIFIC;
  }
  return false;
}

#endif /* KSHIM_H */
