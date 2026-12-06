/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* _rtl92ee_write_fw(): splits a firmware image into 4096-byte pages and
** hands each to rtl_fw_page_write (which, on PCI, selects the page and
** writes its bytes one by one at 0x1000 + i).  The image is first padded
** to a multiple of 4 by rtl_fill_dummy.
**
** Differential, against the model "page p holds image bytes
** [p*4096, p*4096 + 4096)": every byte of the padded image lands at its
** page * 4096 + offset exactly once, the padding bytes are zero, and no
** byte past the padded image is written.  Boundaries: size 0, exact page
** multiples, +-1, and the firmware ceiling 0x8000.  (fw_mem in extra_fw.h
** reconstructs page*4096+offset from the page selected at each write.) */
#include "extra_fw.h"

#define MAXSZ 0x8000

static void test_write_fw(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = fw_new();
  u32 size = (u32)hegel_draw_int(tc, 0, MAXSZ);
  u8 *buf = hegel_alloc(tc, MAXSZ + 4);
  u32 padded = (size + 3) & ~3u;
  u32 i;
  char msg[48];

  /* Edge sizes get extra weight. */
  switch (hegel_draw_int(tc, 0, 8)) {
  case 0: size = 0; break;
  case 1: size = 4096; break;
  case 2: size = 4095; break;
  case 3: size = 4097; break;
  case 4: size = 8192; break;
  case 5: size = MAXSZ; break;
  default: break;
  }
  padded = (size + 3) & ~3u;
  hegel_draw_bytes(tc, (int)size, (int)size, buf, (int)size);
  snprintf(msg, sizeof msg, "size=%u padded=%u", size, padded);
  hegel_note(tc, msg);

  _rtl92ee_write_fw(hw, (enum version_8192e)0, buf, size);

  for (i = 0; i < padded; i++) {
    u8 want = i < size ? buf[i] : 0;

    HEGEL_ASSERT(fw_cnt[i] == 1, "image byte %u written %u times, expected once", i, fw_cnt[i]);
    HEGEL_ASSERT(fw_mem[i] == want, "image byte %u = 0x%02x, expected 0x%02x", i, fw_mem[i],
                 want);
  }
  for (i = padded; i < FW_IMG_MAX; i++)
    HEGEL_ASSERT(fw_cnt[i] == 0, "wrote past the padded image at offset %u", i);
  rh_free(hw);
}

int main(void)
{
  hegel_run_test_n(test_write_fw, 1000);
  return 0;
}
