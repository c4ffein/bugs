/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* sysfs "format" visibility (drivers/perf/amlogic):
** meson_ddr_perf_format_attr_visible shows a configN:<bit> attribute iff
** the SoC's capability[N-1] has <bit>, everything else (config:0-7) always.
** Checked for each SoC and each attribute of g12_pmu_format_attrs:
**  - the decision matches capability for the bit the attribute names;
**  - the source comments hold: nna only on sm1 and g12b; gdc, mipi_isp,
**    arm1, sd_emmc_a only on g12b; "event" everywhere;
**  - every capability[0] bit is reachable through some visible attribute
**    (a port the SoC supports but userspace cannot name is a table bug);
**  - the show() output fits the 20-byte buffer the callback uses. */
#include "h24_ddr.h"

static int only_on (const char *name, int soc)
{
  /* soc: 0 g12a, 1 g12b, 2 sm1 */
  if (strcmp (name, "nna") == 0)
    return soc == 1 || soc == 2;
  if (!strcmp (name, "gdc") || !strcmp (name, "mipi_isp") || !strcmp (name, "arm1") ||
      !strcmp (name, "sd_emmc_a"))
    return soc == 1;
  return 1;
}

static void test_visible (hegel_testcase *tc)
{
  int soc = hegel_draw_int (tc, 0, 2), i;
  const struct dmc_hw_info *hw = h_socs[soc];
  struct device pmudev;
  u64 reach = 0;
  char note[48];

  HEGEL_ASSERT (h_create (hw) == 0, "probe failed");
  memset (&pmudev, 0, sizeof pmudev);
  pmudev.drvdata = &h_pmu ()->pmu;
  snprintf (note, sizeof note, "soc %d", soc);
  hegel_note (tc, note);

  for (i = 0; g12_pmu_format_attrs[i]; i++) {
    struct attribute *at = g12_pmu_format_attrs[i];
    struct device_attribute *da = container_of (at, struct device_attribute, attr);
    char buf[PAGE_SIZE];
    int bit = -1, len;
    umode_t m;

    len = (int) da->show (NULL, NULL, buf);
    HEGEL_ASSERT (len + 1 <= 20, "format '%s' needs %d bytes, the callback has 20", at->name,
                  len + 1);
    if (sscanf (buf, "config1:%d", &bit) != 1)
      bit = -1;
    m = meson_ddr_perf_format_attr_visible (&pmudev.kobj, at, i);
    if (bit >= 0) {
      int cap = (hw->capability[0] >> bit) & 1;
      HEGEL_ASSERT ((m != 0) == cap, "soc %d: '%s' (config1:%d) visible=%d, capability bit %d",
                    soc, at->name, bit, m != 0, cap);
      HEGEL_ASSERT ((m != 0) == only_on (at->name, soc),
                    "soc %d: '%s' visible=%d contradicts the source comments", soc, at->name,
                    m != 0);
      if (m)
        reach |= 1ull << bit;
    } else {
      HEGEL_ASSERT (m == at->mode, "soc %d: non-port attribute '%s' hidden", soc, at->name);
    }
  }
  HEGEL_ASSERT ((hw->capability[0] & ~reach) == 0,
                "soc %d: capability bits 0x%llx have no visible format attribute", soc,
                (unsigned long long) (hw->capability[0] & ~reach));
}

int main (void)
{
  hegel_run_test_n (test_visible, 30);
  return 0;
}
