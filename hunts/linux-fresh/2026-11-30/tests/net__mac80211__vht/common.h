/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared by every test of net/mac80211/vht.c: the stand-in types (shim/),
** recording stubs for the functions vht.c calls into other files, the
** kernel file itself (included, not copied, so it is built with the
** sanitizers and its static functions are reachable), a small world of
** wired-up objects, and generators.
**
** Configuration: vht.c has no CONFIG_ variants.  64-bit little-endian.
**
** Stubs (none of them is code under test):
**   ieee80211_sta_recalc_aggregates, cfg80211_sta_opmode_change_notify,
**   ieee80211_link_info_change_notify, ieee80211_recalc_min_chandef,
**   rate_control_rate_update          -> count the call, keep the arguments
**   ieee80211_sta_current_bw          -> min (vht_log.usable_bw, op_mode_bw):
**       the real one (sta_info.c:3810) is that same min with further limits
**       (RX OMI, UHR DBE, channel width) that the tests leave at "no limit"
**   ieee80211_sta_rx_bw_to_chan_width -> the 5-entry mapping of util.c:3886 */

#ifndef VHT_TEST_COMMON_H
#define VHT_TEST_COMMON_H

#include "hegel_c.h"

#include <stdlib.h>
#include <string.h>

#include <net/mac80211.h>
#include "vht_internal.h"

/* ---- recording stubs ---------------------------------------------------- */

struct vht_stub_log {
  /* input to the ieee80211_sta_current_bw stand-in */
  enum ieee80211_sta_rx_bandwidth usable_bw;

  int                               recalc_aggregates;
  struct ieee80211_sta *            recalc_sta;

  int                               cur_bw_calls;
  struct link_sta_info *            cur_bw_link_sta;
  struct cfg80211_chan_def *        cur_bw_chandef;
  enum ieee80211_sta_bw_direction   cur_bw_direction;

  int                               opmode_notify;
  struct net_device *               opmode_dev;
  const u8 *                        opmode_mac;
  struct sta_opmode_info            opmode_info;

  int                               link_notify;
  struct ieee80211_sub_if_data *    link_notify_sdata;
  struct ieee80211_link_data *      link_notify_link;
  u64                               link_notify_changed;

  int                               min_chandef;
  int                               min_chandef_link_id;

  int                               rc_update;
  struct ieee80211_supported_band * rc_sband;
  struct link_sta_info *            rc_link_sta;
  u32                               rc_changed;
};

static struct vht_stub_log vht_log;

static void
vht_log_reset (void)
{
  enum ieee80211_sta_rx_bandwidth usable = vht_log.usable_bw;

  memset (&vht_log, 0, sizeof (vht_log));
  vht_log.usable_bw = usable;
}

void
ieee80211_sta_recalc_aggregates (struct ieee80211_sta *pubsta)
{
  vht_log.recalc_aggregates++;
  vht_log.recalc_sta = pubsta;
}

enum ieee80211_sta_rx_bandwidth
ieee80211_sta_current_bw (struct link_sta_info *link_sta,
                          struct cfg80211_chan_def *chandef,
                          enum ieee80211_sta_bw_direction direction)
{
  vht_log.cur_bw_calls++;
  vht_log.cur_bw_link_sta = link_sta;
  vht_log.cur_bw_chandef = chandef;
  vht_log.cur_bw_direction = direction;
  return link_sta->op_mode_bw < vht_log.usable_bw ? link_sta->op_mode_bw
                                                  : vht_log.usable_bw;
}

enum nl80211_chan_width
ieee80211_sta_rx_bw_to_chan_width (enum ieee80211_sta_rx_bandwidth bw)
{
  switch (bw) {
  case IEEE80211_STA_RX_BW_20:  return NL80211_CHAN_WIDTH_20;
  case IEEE80211_STA_RX_BW_40:  return NL80211_CHAN_WIDTH_40;
  case IEEE80211_STA_RX_BW_80:  return NL80211_CHAN_WIDTH_80;
  case IEEE80211_STA_RX_BW_160: return NL80211_CHAN_WIDTH_160;
  case IEEE80211_STA_RX_BW_320: return NL80211_CHAN_WIDTH_320;
  default:                      return NL80211_CHAN_WIDTH_20;
  }
}

void
cfg80211_sta_opmode_change_notify (struct net_device *dev, const u8 *mac,
                                   struct sta_opmode_info *sta_opmode, gfp_t gfp)
{
  (void) gfp;
  vht_log.opmode_notify++;
  vht_log.opmode_dev = dev;
  vht_log.opmode_mac = mac;
  vht_log.opmode_info = *sta_opmode;
}

void
ieee80211_link_info_change_notify (struct ieee80211_sub_if_data *sdata,
                                   struct ieee80211_link_data *link, u64 changed)
{
  vht_log.link_notify++;
  vht_log.link_notify_sdata = sdata;
  vht_log.link_notify_link = link;
  vht_log.link_notify_changed = changed;
}

void
ieee80211_recalc_min_chandef (struct ieee80211_sub_if_data *sdata, int link_id)
{
  (void) sdata;
  vht_log.min_chandef++;
  vht_log.min_chandef_link_id = link_id;
}

void
rate_control_rate_update (struct ieee80211_local *local,
                          struct ieee80211_supported_band *sband,
                          struct link_sta_info *link_sta, u32 changed)
{
  (void) local;
  vht_log.rc_update++;
  vht_log.rc_sband = sband;
  vht_log.rc_link_sta = link_sta;
  vht_log.rc_changed = changed;
}

/* ---- the code under test ------------------------------------------------ */

/* vht.c says #include "ieee80211_i.h" and "rate.h"; the compiler finds the
** real ones next to it first.  With their include guards already defined
** they expand to nothing, and shim/vht_internal.h (above) stands in. */
#define IEEE80211_I_H
#define IEEE80211_RATE_H

/* -DKERNEL_VHT_C='"<kernel>/net/mac80211/vht.c"' (Makefile) */
#include KERNEL_VHT_C

/* ---- a small wired-up world --------------------------------------------- */

struct vht_env {
  struct net_device               dev;
  struct wiphy                    wiphy;
  struct ieee80211_supported_band band5;
  struct ieee80211_local          local;
  struct ieee80211_sub_if_data    sdata;
  struct ieee80211_channel        oper_chan;
  struct ieee80211_bss_conf       conf;
  struct ieee80211_link_data      link;
  struct sta_info                 sta;
  struct ieee80211_link_sta       pub;
  struct link_sta_info            link_sta;
};

/* One interface of the given type on one hw, one link (id 0) on an 80 MHz
** channel, one station with one link station.  Everything else zero: no
** capability overrides, no hw flags, no TDLS, HT and VHT caps empty. */
static void
vht_env_init (struct vht_env *e, enum nl80211_iftype type)
{
  static const u8 sta_addr[ETH_ALEN] = { 0x02, 0x00, 0x00, 0x00, 0x00, 0x01 };

  memset (e, 0, sizeof (*e));

  e->wiphy.bands[NL80211_BAND_5GHZ] = &e->band5;
  e->local.hw.wiphy = &e->wiphy;

  e->sdata.dev = &e->dev;
  e->sdata.local = &e->local;
  e->sdata.vif.type = type;
  e->sdata.vif.link_conf[0] = &e->conf;
  e->sdata.link[0] = &e->link;

  e->link.sdata = &e->sdata;
  e->link.link_id = 0;
  e->link.conf = &e->conf;
  e->conf.chanreq.oper.chan = &e->oper_chan;
  e->conf.chanreq.oper.width = NL80211_CHAN_WIDTH_80;

  e->sta.sdata = &e->sdata;
  memcpy (e->sta.addr, sta_addr, ETH_ALEN);
  memcpy (e->sta.sta.addr, sta_addr, ETH_ALEN);

  e->pub.sta = &e->sta.sta;
  memcpy (e->pub.addr, sta_addr, ETH_ALEN);
  e->pub.link_id = 0;

  e->link_sta.sta = &e->sta;
  e->link_sta.pub = &e->pub;
  e->link_sta.link_id = 0;
  memcpy (e->link_sta.addr, sta_addr, ETH_ALEN);
  e->link_sta.op_mode_bw = IEEE80211_STA_RX_BW_MAX;   /* sta_info.c:596 */

  memset (&vht_log, 0, sizeof (vht_log));
  vht_log.usable_bw = IEEE80211_STA_RX_BW_MAX;
}

/* The 5 GHz band with one enabled channel that allows 80 MHz: a band on
** which ieee80211_vht_cap_ie_to_sta_vht_cap accepts VHT (vht.c:140). */
static struct ieee80211_supported_band *
vht_env_band (struct vht_env *e)
{
  e->oper_chan.flags = 0;
  e->band5.channels = &e->oper_chan;
  e->band5.n_channels = 1;
  return &e->band5;
}

/* ---- VHT field helpers (the test's own reading of the element) ---------- */

/* The 2-bit "Max VHT-MCS for n SS" subfield of stream i (0-based). */
static inline unsigned
mcs_field (u16 map, int i)
{
  return (map >> (2 * i)) & 3u;
}

/* How much a subfield supports, as a number that can be compared:
** 0 = stream not supported, 1 = MCS 0-7, 2 = MCS 0-8, 3 = MCS 0-9
** (enum ieee80211_vht_mcs_support, include/linux/ieee80211-vht.h). */
static inline unsigned
mcs_level (unsigned field)
{
  return field == IEEE80211_VHT_MCS_NOT_SUPPORTED ? 0u : field + 1u;
}

static inline unsigned
ampdu_exp (u32 cap)
{
  return (cap & IEEE80211_VHT_CAP_MAX_A_MPDU_LENGTH_EXPONENT_MASK)
         >> IEEE80211_VHT_CAP_MAX_A_MPDU_LENGTH_EXPONENT_SHIFT;
}

static inline unsigned
chan_width_set (u32 cap)
{
  return (cap & IEEE80211_VHT_CAP_SUPP_CHAN_WIDTH_MASK)
         >> IEEE80211_VHT_CAP_SUPP_CHAN_WIDTH_SHIFT;
}

/* The cap_info bits mac80211 tells userspace it can override
** (mac80211_vht_capa_mod_mask, net/mac80211/main.c:780; cfg80211 ANDs the
** user's mask with it, net/wireless/mlme.c:534 and sme.c:1496).  Both MCS
** maps are overridable in full; rx_highest / tx_highest are not. */
#define VHT_CAPA_MOD_MASK_INFO                                              \
  ((u32) (IEEE80211_VHT_CAP_RXLDPC | IEEE80211_VHT_CAP_SHORT_GI_80          \
          | IEEE80211_VHT_CAP_SHORT_GI_160 | IEEE80211_VHT_CAP_RXSTBC_MASK  \
          | IEEE80211_VHT_CAP_TXSTBC                                        \
          | IEEE80211_VHT_CAP_SU_BEAMFORMER_CAPABLE                         \
          | IEEE80211_VHT_CAP_SU_BEAMFORMEE_CAPABLE                         \
          | IEEE80211_VHT_CAP_TX_ANTENNA_PATTERN                            \
          | IEEE80211_VHT_CAP_RX_ANTENNA_PATTERN                            \
          | IEEE80211_VHT_CAP_MAX_A_MPDU_LENGTH_EXPONENT_MASK))

/* ---- generators --------------------------------------------------------- */

static u32
gen_u32 (hegel_testcase *tc)
{
  return (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFull);
}

static u16
gen_u16 (hegel_testcase *tc)
{
  return (u16) hegel_draw_int (tc, 0, 0xFFFF);
}

/* An MCS map: eight subfields, each any of the four values.  first_supported
** forces stream 1 to be supported (a map every real VHT device has, and the
** one that keeps vht_supported true, vht.c:296). */
static u16
gen_mcs_map (hegel_testcase *tc, bool first_supported)
{
  unsigned map = 0;
  int      i;

  for (i = 0; i < 8; i++) {
    int hi = (i == 0 && first_supported) ? 2 : 3;

    map |= (unsigned) hegel_draw_int (tc, 0, hi) << (2 * i);
  }
  return (u16) map;
}

/* Our own (driver) capabilities: any bits; callers narrow fields after. */
static void
gen_own_cap (hegel_testcase *tc, struct ieee80211_sta_vht_cap *own,
             bool first_supported)
{
  memset (own, 0, sizeof (*own));
  own->vht_supported = true;
  own->cap = gen_u32 (tc);
  own->vht_mcs.rx_mcs_map = cpu_to_le16 (gen_mcs_map (tc, first_supported));
  own->vht_mcs.rx_highest = cpu_to_le16 (gen_u16 (tc));
  own->vht_mcs.tx_mcs_map = cpu_to_le16 (gen_mcs_map (tc, first_supported));
  own->vht_mcs.tx_highest = cpu_to_le16 (gen_u16 (tc));
}

/* A peer's VHT Capabilities element as received: any 12 bytes.  malloc of
** exactly the element size, so ASan sees a read past it; the caller frees. */
static struct ieee80211_vht_cap *
gen_peer_ie (hegel_testcase *tc, bool first_supported)
{
  struct ieee80211_vht_cap *ie = malloc (sizeof (*ie));

  if (!ie)
    hegel_health_fail ("malloc failed");
  ie->vht_cap_info = cpu_to_le32 (gen_u32 (tc));
  ie->supp_mcs.rx_mcs_map = cpu_to_le16 (gen_mcs_map (tc, first_supported));
  ie->supp_mcs.rx_highest = cpu_to_le16 (gen_u16 (tc));
  ie->supp_mcs.tx_mcs_map = cpu_to_le16 (gen_mcs_map (tc, first_supported));
  ie->supp_mcs.tx_highest = cpu_to_le16 (gen_u16 (tc));
  return ie;
}

/* An interface type ieee80211_vht_cap_ie_to_sta_vht_cap is called for
** (mlme.c:6154 station, cfg.c:2689 AP, ibss.c:1013, mesh_plink.c:458);
** never NAN_DATA, which the function WARNs on (vht.c:137). */
static enum nl80211_iftype
gen_iftype (hegel_testcase *tc)
{
  static const enum nl80211_iftype types[] = {
    NL80211_IFTYPE_STATION, NL80211_IFTYPE_AP, NL80211_IFTYPE_ADHOC,
    NL80211_IFTYPE_MESH_POINT,
  };

  return types[hegel_draw_int (tc, 0, 3)];
}

#endif /* VHT_TEST_COMMON_H */
