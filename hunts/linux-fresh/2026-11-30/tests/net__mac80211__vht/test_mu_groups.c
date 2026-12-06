/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/mac80211/vht.c  ieee80211_process_mu_groups(),
**            ieee80211_update_mu_groups()
** Property:  a received Group ID Management frame updates the link's MU
**            group data only on the interface that owns MU-MIMO; then the
**            stored membership and user positions equal the frame's, and the
**            driver is notified (BSS_CHANGED_MU_GROUPS, for this interface
**            and link) exactly when either of the two arrays differs from
**            what was stored; a frame that repeats the stored data, or
**            arrives on a non-owner, changes nothing and notifies nobody.
**            ieee80211_update_mu_groups() (the driver's own update) stores
**            exactly the 8 + 16 bytes it is given on the link asked for,
**            without notifying the driver back
** Contract:  include/net/mac80211.h:529-539 (struct ieee80211_mu_group_data),
**            :741 (@mu_mimo_owner), :7584-7594 (ieee80211_update_mu_groups:
**            "the position and membership data is of the correct size");
**            caller iface.c:1750 after rx.c:3744 checked the frame holds the
**            whole vht_group_notif body
** Inputs:    frame: a heap block ending exactly at the end of
**            u.action.vht_group_notif (what rx.c guarantees), membership and
**            position each either equal to the stored ones or any bytes;
**            owner flag either way; for the driver update: link id 0..14,
**            arrays in heap blocks of exactly 8 and 16 bytes
** Would catch: "changed" decided on one array only (a position-only update
**            dropped); the two lengths swapped (ASan on the 8-byte block);
**            a non-owner interface accepting group data; a notification
**            for an unchanged frame
** Artifact risk: struct ieee80211_mgmt is a reduced shim; the members kept
**            are at the kernel's offsets (packed, same order), so the frame
**            block ends where the real minimum-size frame ends */

#include "hegel_c.h"
#include "common.h"

static void
prop_mu_groups (hegel_testcase *tc)
{
  struct vht_env                 e;
  struct ieee80211_mu_group_data stored, sent;
  struct ieee80211_mgmt *        mgmt;
  u8 *   membership;
  u8 *   position;
  bool   owner = hegel_draw_int (tc, 0, 4) != 0;
  bool   same_membership = hegel_draw_bool (tc);
  bool   same_position = hegel_draw_bool (tc);
  bool   differs;
  int    link_id;
  size_t frame_len = offsetof (struct ieee80211_mgmt, u.action.vht_group_notif)
                     + WLAN_MEMBERSHIP_LEN + WLAN_USER_POSITION_LEN;

  vht_env_init (&e, NL80211_IFTYPE_STATION);
  e.conf.mu_mimo_owner = owner;
  hegel_draw_bytes (tc, WLAN_MEMBERSHIP_LEN, WLAN_MEMBERSHIP_LEN,
                    e.conf.mu_group.membership, WLAN_MEMBERSHIP_LEN);
  hegel_draw_bytes (tc, WLAN_USER_POSITION_LEN, WLAN_USER_POSITION_LEN,
                    e.conf.mu_group.position, WLAN_USER_POSITION_LEN);
  memcpy (&stored, &e.conf.mu_group, sizeof (stored));

  memcpy (&sent, &stored, sizeof (sent));
  if (!same_membership)
    hegel_draw_bytes (tc, WLAN_MEMBERSHIP_LEN, WLAN_MEMBERSHIP_LEN,
                      sent.membership, WLAN_MEMBERSHIP_LEN);
  if (!same_position)
    hegel_draw_bytes (tc, WLAN_USER_POSITION_LEN, WLAN_USER_POSITION_LEN,
                      sent.position, WLAN_USER_POSITION_LEN);
  differs = memcmp (&sent, &stored, sizeof (sent)) != 0;

  mgmt = malloc (frame_len);
  if (!mgmt)
    hegel_health_fail ("malloc failed");
  memset (mgmt, 0, frame_len);
  mgmt->u.action.category = 21;                         /* WLAN_CATEGORY_VHT */
  mgmt->u.action.action_code = WLAN_VHT_ACTION_GROUPID_MGMT;
  memcpy (mgmt->u.action.vht_group_notif.membership, sent.membership, WLAN_MEMBERSHIP_LEN);
  memcpy (mgmt->u.action.vht_group_notif.position, sent.position, WLAN_USER_POSITION_LEN);

  ieee80211_process_mu_groups (&e.sdata, &e.link, mgmt);

  if (!owner || !differs) {
    HEGEL_ASSERT_BYTES_EQ (&e.conf.mu_group, &stored, sizeof (stored),
                           "group data changed (owner %d, frame differs %d)",
                           (int) owner, (int) differs);
    HEGEL_ASSERT_EQ (vht_log.link_notify, 0,
                     "driver notified (owner %d, frame differs %d)", (int) owner, (int) differs);
  } else {
    HEGEL_ASSERT_BYTES_EQ (e.conf.mu_group.membership, sent.membership, WLAN_MEMBERSHIP_LEN,
                           "membership not taken from the frame");
    HEGEL_ASSERT_BYTES_EQ (e.conf.mu_group.position, sent.position, WLAN_USER_POSITION_LEN,
                           "user positions not taken from the frame");
    HEGEL_ASSERT_EQ (vht_log.link_notify, 1, "driver notifications for a changed frame");
    HEGEL_ASSERT (vht_log.link_notify_sdata == &e.sdata && vht_log.link_notify_link == &e.link,
                  "notification for the wrong interface or link");
    HEGEL_ASSERT_EQ (vht_log.link_notify_changed, (u64) BSS_CHANGED_MU_GROUPS);
  }
  free (mgmt);

  /* The driver's own update; it WARNs unless the link exists and the
  ** interface owns MU-MIMO (vht.c:444), so only then. */
  if (!owner)
    return;

  link_id = hegel_draw_int (tc, 0, IEEE80211_MLD_MAX_NUM_LINKS - 1);
  e.sdata.vif.link_conf[0] = NULL;
  e.sdata.vif.link_conf[link_id] = &e.conf;

  membership = malloc (WLAN_MEMBERSHIP_LEN);
  position = malloc (WLAN_USER_POSITION_LEN);
  if (!membership || !position)
    hegel_health_fail ("malloc failed");
  hegel_draw_bytes (tc, WLAN_MEMBERSHIP_LEN, WLAN_MEMBERSHIP_LEN, membership,
                    WLAN_MEMBERSHIP_LEN);
  hegel_draw_bytes (tc, WLAN_USER_POSITION_LEN, WLAN_USER_POSITION_LEN, position,
                    WLAN_USER_POSITION_LEN);

  vht_log_reset ();
  ieee80211_update_mu_groups (&e.sdata.vif, (unsigned int) link_id, membership, position);

  HEGEL_ASSERT_BYTES_EQ (e.conf.mu_group.membership, membership, WLAN_MEMBERSHIP_LEN,
                         "driver update: membership (link %d)", link_id);
  HEGEL_ASSERT_BYTES_EQ (e.conf.mu_group.position, position, WLAN_USER_POSITION_LEN,
                         "driver update: user positions (link %d)", link_id);
  HEGEL_ASSERT_EQ (vht_log.link_notify, 0, "driver update notified the driver back");

  free (position);
  free (membership);
}

int
main (void)
{
  hegel_run_test_n (prop_mu_groups, 2000);
  return 0;
}
