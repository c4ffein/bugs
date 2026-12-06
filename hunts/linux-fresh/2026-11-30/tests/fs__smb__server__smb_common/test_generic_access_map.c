/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  smb_map_generic_desired_access()
** Property:  the result carries no GENERIC_* bit; it keeps every other bit of
**            the input; each generic bit that was set contributes exactly the
**            file-specific rights MS-DTYP / MS-SMB2 assign to it; mapping is
**            idempotent.
** Contract:  MS-SMB2 2.2.13.1.1 (File_Pipe_Printer_Access_Mask: GENERIC_READ
**            = FILE_READ_DATA | FILE_READ_EA | FILE_READ_ATTRIBUTES |
**            READ_CONTROL | SYNCHRONIZE, and so on), i.e. Windows'
**            FILE_GENERIC_READ 0x00120089, FILE_GENERIC_WRITE 0x00120116,
**            FILE_GENERIC_EXECUTE 0x001200a0, FILE_ALL_ACCESS 0x001f01ff.
**            Callers smb2pdu.c:4854 (the open's granted access, later checked
**            bit by bit against the DACL and by ksmbd_smb_check_shared_mode)
**            and smbacl.c:478 rely on no generic bit surviving.
** Inputs:    any 32-bit access mask, as the client sends it; half the cases
**            force at least one generic bit.
** Would catch: a generic bit left set (then no specific-right check ever
**            sees it); a generic bit mapped to the wrong set (e.g. execute
**            granting write); clearing non-generic bits such as
**            MAXIMUM_ALLOWED or ACCESS_SYSTEM_SECURITY.
** Artifact risk: none known.  The expected masks are typed here as numbers
**            from the specification, not taken from smb_common.h. */

#include "common.h"

#define GEN_READ    0x80000000u
#define GEN_WRITE   0x40000000u
#define GEN_EXECUTE 0x20000000u
#define GEN_ALL     0x10000000u
#define GEN_MASK    0xf0000000u

static void
test_generic_access_map (hegel_testcase * tc)
{
  uint32_t in, out, again, want;
  char note[64];

  shim_reset ();
  in = (uint32_t) hegel_draw_u64 (tc, 0, 0xffffffffu);
  if (hegel_draw_bool (tc))
    in |= (uint32_t) hegel_draw_int (tc, 1, 15) << 28;

  snprintf (note, sizeof (note), "DesiredAccess 0x%08x", in);
  hegel_note (tc, note);

  out = le32_to_cpu (smb_map_generic_desired_access (cpu_to_le32 (in)));

  want = in & ~GEN_MASK;
  if (in & GEN_READ)
    want |= 0x00120089u;
  if (in & GEN_WRITE)
    want |= 0x00120116u;
  if (in & GEN_EXECUTE)
    want |= 0x001200a0u;
  if (in & GEN_ALL)
    want |= 0x001f01ffu;

  HEGEL_ASSERT_EQ (out & GEN_MASK, 0, "a generic bit survived: 0x%08x -> 0x%08x", in, out);
  HEGEL_ASSERT_EQ (out & (in & ~GEN_MASK), in & ~GEN_MASK,
                   "a non-generic bit was lost: 0x%08x -> 0x%08x", in, out);
  HEGEL_ASSERT_EQ (out, want, "0x%08x", in);

  again = le32_to_cpu (smb_map_generic_desired_access (cpu_to_le32 (out)));
  HEGEL_ASSERT_EQ (again, out, "mapping twice changed the result");
}

int
main (void)
{
  hegel_run_test_n (test_generic_access_map, 2000);
  return 0;
}
