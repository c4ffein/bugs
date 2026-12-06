/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* rs780e-acpi.c probe error paths.  Properties:
**   1. no IO resource -> -ENODEV, no region requested, no port touched;
**   2. region busy -> -EBUSY, no port touched, acpi_iobase left as it was;
**   3. success -> the region requested is exactly the resource
**      (start, resource_size), acpi_iobase == start, and the accesses made
**      outside the PM index pairs all fall inside that region. */
#include "hegel_c.h"
#include "rs780e-acpi.c"

static void test_probe (hegel_testcase *tc)
{
  int which = hegel_draw_int (tc, 0, 2);
  unsigned long len = (unsigned long)hegel_draw_int (tc, 0x80, 0x100);
  unsigned long start = (unsigned long)hegel_draw_int (tc, 0, 0xC00 - 0x100);
  char buf[96];
  snprintf (buf, sizeof buf, "case=%d base=0x%lx size=0x%lx", which, start, len);
  hegel_note (tc, buf);

  struct resource res = { .start = start, .end = start + len - 1, .flags = IORESOURCE_IO };
  struct platform_device pdev = { .io_res = which == 0 ? NULL : &res };
  kshim_region_busy = which == 1;
  /* Mark the port space so a stray access shows up. */
  memset (kshim_ports, 0x5a, KSHIM_NPORTS);

  int rc = rs780e_acpi_probe (&pdev);
  if (which == 0) {
    HEGEL_ASSERT (rc == -ENODEV, "no resource: probe returned %d", rc);
    HEGEL_ASSERT (kshim_region_requests == 0, "requested a region without a resource");
    HEGEL_ASSERT (kshim_port_accesses == 0, "%d port accesses without a resource",
                  kshim_port_accesses);
    return;
  }
  if (which == 1) {
    HEGEL_ASSERT (rc == -EBUSY, "busy region: probe returned %d", rc);
    HEGEL_ASSERT (kshim_port_accesses == 0, "%d port accesses on a busy region",
                  kshim_port_accesses);
    HEGEL_ASSERT (acpi_iobase == 0, "acpi_iobase set to 0x%lx on failure", acpi_iobase);
    return;
  }
  HEGEL_ASSERT (rc == 0, "probe returned %d", rc);
  HEGEL_ASSERT (kshim_region_start == start && kshim_region_len == len,
                "requested 0x%llx+0x%llx, resource is 0x%lx+0x%lx",
                (unsigned long long)kshim_region_start, (unsigned long long)kshim_region_len,
                start, len);
  HEGEL_ASSERT (acpi_iobase == start, "acpi_iobase 0x%lx, expected 0x%lx", acpi_iobase, start);
  for (unsigned long p = 0; p < KSHIM_NPORTS; p++) {
    if (p >= start && p < start + len)
      continue;
    if (p >= 0xCD0 && p <= 0xCD7)
      continue;
    HEGEL_ASSERT (kshim_ports[p] == 0x5a, "port 0x%lx written outside the region", p);
  }
}

int main (void)
{
  return hegel_run_test_result_n (test_probe, 500);
}
