/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  ksmbd_smb_request(),
**            ksmbd_negotiate_smb_dialect() (static), next_dialect(),
**            ksmbd_lookup_dialect_by_name(), ksmbd_lookup_dialect_by_id()
** Property:  for ANY bytes a client can put in its first PDU, dialect
**            selection reads nothing outside the request buffer, does not
**            modify it, and returns only a dialect the protocol of the PDU can
**            select (SMB1: 0x0210 / 0x02ff / 0xffff, and only if that
**            dialect's name occurs in the array; SMB2: exactly the greatest
**            admitted dialect of Dialects[0..DialectCount), 0xffff when the
**            array does not fit in the PDU).  ksmbd_smb_request () accepts
**            exactly the three protocol ids with a zero RFC 1002 type byte.
** Contract:  MS-SMB2 2.2.3 / 3.3.5.4, MS-CIFS 2.2.4.52.1; the buffer is what
**            connection.c:762-773 allocates (pdu_size + 4 + 1 bytes, the last
**            one zero) and the sizes are those connection.c:698-699,762,806
**            let through.  This is the pre-authentication parser: the bytes
**            come straight off the socket (server.c:407, smb_common.c:645,655).
** Inputs:    pdu_size from the protocol's minimum to 600; every PDU byte
**            arbitrary; then, on purpose, DialectCount / ByteCount set to fit
**            exactly, to overshoot by one, or left arbitrary, and known
**            dialect ids / names planted at drawn offsets.
** Would catch: an off-by-one in the DialectCount or ByteCount bound; a
**            dialect string scan running past ByteCount or past the PDU; a
**            count loop reading Dialects[count]; selecting a dialect the
**            configuration excludes.
** Artifact risk: for SMB2 the kernel only reaches this code after
**            ksmbd_smb2_check_message (); this test does not apply those
**            extra checks.  ksmbd_negotiate_smb_dialect () repeats the length
**            checks it needs (smb_common.c:301-306), so a red SMB2 case that
**            smb2misc.c would have rejected should be confirmed there first.
**            The SMB1 path has no such filter (smb_common.c:164-166). */

#include "common.h"

_Static_assert (offsetof (struct smb2_negotiate_req, DialectCount) == 66,
                "MS-SMB2 2.2.3: DialectCount follows the 64-byte header and StructureSize");
_Static_assert (offsetof (struct smb2_negotiate_req, Dialects) == 100,
                "MS-SMB2 2.2.3: Dialects follow the 36-byte fixed part");
_Static_assert (offsetof (struct smb_negotiate_req, ByteCount) == 33,
                "MS-CIFS 2.2.4.52.1: WordCount is 0, ByteCount follows the 32-byte header");
_Static_assert (offsetof (struct smb_negotiate_req, DialectsArray) == 35,
                "MS-CIFS 2.2.4.52.1: the dialects follow ByteCount");

static const unsigned planted_ids[] = { 0x0202, 0x0210, 0x02ff, 0x0300, 0x0302, 0x0311 };
static const char name_2x[] = "\2SMB 2.???";     /* 10 bytes + NUL */
static const char name_21[] = "\2SMB 2.1";       /*  8 bytes + NUL */

/* Does the len-byte string s occur in hay[0..n)? */
static bool
occurs_in (const uint8_t * hay, size_t n, const char * s, size_t len)
{
  size_t i;

  for (i = 0; i + len <= n; i++)
    if (memcmp (hay + i, s, len) == 0)
      return true;
  return false;
}

static void
test_negotiate_bytes (hegel_testcase * tc)
{
  struct ksmbd_conn conn;
  uint8_t * buf, * msg, * copy;
  size_t min_pdu, pdu_size, total;
  int kind, type_byte, mode, plants, i, d;
  bool is_req, want_req;
  char note[160];

  shim_reset ();
  shim_draw_server_conf (tc);

  kind = hegel_draw_int (tc, 0, 2);     /* 0: SMB1, 1: SMB2, 2: transform or unknown id */
  min_pdu = kind == 1 ? SHIM_SMB2_MIN_PDU : SHIM_SMB1_MIN_PDU;
  pdu_size = (size_t) hegel_draw_int (tc, (int) min_pdu, 600);
  total = pdu_size + 4 + 1;

  buf = shim_alloc_request (pdu_size);
  msg = buf + 4;
  hegel_draw_bytes (tc, (int) pdu_size - 4, (int) pdu_size - 4, msg + 4, (int) pdu_size - 4);

  if (kind == 0)
    memcpy (msg, shim_smb1_magic, 4);
  else if (kind == 1)
    memcpy (msg, shim_smb2_magic, 4);
  else if (hegel_draw_bool (tc))
    memcpy (msg, shim_smb2_transform_magic, 4);
  else
    hegel_draw_bytes (tc, 4, 4, msg, 4);

  /* the RFC 1002 type byte: 0 is a session message, anything else is not SMB */
  type_byte = hegel_draw_bool (tc) ? 0 : hegel_draw_int (tc, 0, 255);
  buf[0] = (uint8_t) type_byte;

  mode = hegel_draw_int (tc, 0, 3);
  if (kind == 1)
    {
      size_t slots = pdu_size >= 100 ? (pdu_size - 100) / 2 : 0;

      /* DialectCount is bytes 66..67: a PDU shorter than 68 has none to set */
      if (pdu_size < 68)
        mode = 0;
      if (mode == 1)
        shim_put_le16 (msg + 66, (unsigned) slots);                 /* fits exactly */
      else if (mode == 2)
        shim_put_le16 (msg + 66, (unsigned) slots + 1);             /* one too many */
      else if (mode == 3)
        shim_put_le16 (msg + 66, (unsigned) hegel_draw_int (tc, 0, 8));
      plants = slots ? hegel_draw_int (tc, 0, 4) : 0;
      for (i = 0; i < plants; i++)
        {
          size_t slot = (size_t) hegel_draw_int (tc, 0, (int) slots - 1);
          unsigned id = planted_ids[hegel_draw_int (tc, 0, 5)];

          shim_put_le16 (msg + 100 + 2 * slot, id);
        }
    }
  else if (kind == 0)
    {
      size_t room = pdu_size - 35;

      if (mode == 1)
        shim_put_le16 (msg + 33, (unsigned) room);                  /* fits exactly */
      else if (mode == 2)
        shim_put_le16 (msg + 33, (unsigned) room + 1);              /* one too many */
      else if (mode == 3)
        shim_put_le16 (msg + 33, (unsigned) hegel_draw_int (tc, 0, 3));
      plants = room ? hegel_draw_int (tc, 0, 3) : 0;
      for (i = 0; i < plants; i++)
        {
          size_t at = (size_t) hegel_draw_int (tc, 0, (int) room - 1);
          const char * name = hegel_draw_bool (tc) ? name_2x : name_21;
          size_t len = strlen (name) + 1;                           /* with its NUL */

          if (len > room - at)
            len = room - at;                                        /* cut at the PDU end */
          memcpy (msg + 35 + at, name, len);
        }
    }

  copy = hegel_alloc (tc, total);
  memcpy (copy, buf, total);

  snprintf (note, sizeof (note), "kind=%d type=0x%02x pdu_size=%zu min=%d max=%d",
            kind, type_byte, pdu_size, server_conf.min_protocol, server_conf.max_protocol);
  hegel_note (tc, note);

  memset (&conn, 0, sizeof (conn));
  conn.request_buf = (char *) buf;

  want_req = type_byte == 0
             && (memcmp (msg, shim_smb1_magic, 4) == 0
                 || memcmp (msg, shim_smb2_magic, 4) == 0
                 || memcmp (msg, shim_smb2_transform_magic, 4) == 0);
  is_req = ksmbd_smb_request (&conn);
  HEGEL_ASSERT_EQ (is_req, want_req, "ksmbd_smb_request, id %02x %02x %02x %02x",
                   msg[0], msg[1], msg[2], msg[3]);

  if (is_req && kind == 1)
    {
      /* read DialectCount only where the PDU has one (it needs 100 bytes anyway) */
      size_t count = pdu_size >= 100 ? shim_get_le16 (msg + 66) : 0;

      d = ksmbd_negotiate_smb_dialect (buf);
      if (pdu_size < 100)
        HEGEL_ASSERT_EQ (d, 0xffff, "a %zu-byte PDU is shorter than the fixed part", pdu_size);
      else if (100 + 2 * count > pdu_size)
        HEGEL_ASSERT_EQ (d, 0xffff, "DialectCount %zu does not fit in a %zu-byte PDU",
                         count, pdu_size);
      else
        HEGEL_ASSERT_EQ (d, model_best_smb2_dialect (msg + 100, count),
                         "DialectCount %zu, PDU %zu bytes", count, pdu_size);
    }
  else if (is_req && kind == 0)
    {
      size_t bc = shim_get_le16 (msg + 33);

      d = ksmbd_negotiate_smb_dialect (buf);
      HEGEL_ASSERT (d == 0x0210 || d == 0x02ff || d == 0xffff,
                    "SMB1 negotiate selected 0x%x", d);
      if (bc < 2 || 35 + bc > pdu_size)
        HEGEL_ASSERT_EQ (d, 0xffff, "ByteCount %zu in a %zu-byte PDU", bc, pdu_size);
      if (d == 0x02ff)
        HEGEL_ASSERT (occurs_in (msg + 35, bc, name_2x, strlen (name_2x)),
                      "0x02ff selected, but \"SMB 2.???\" is not in the %zu-byte array", bc);
      if (d == 0x0210)
        {
          HEGEL_ASSERT (occurs_in (msg + 35, bc, name_21, strlen (name_21)),
                        "0x0210 selected, but \"SMB 2.1\" is not in the %zu-byte array", bc);
          HEGEL_ASSERT (model_conf_admits (2), "0x0210 selected with min=%d max=%d",
                        server_conf.min_protocol, server_conf.max_protocol);
        }
    }

  HEGEL_ASSERT_BYTES_EQ (buf, copy, total);
  free (buf);
}

int
main (void)
{
  hegel_run_test_n (test_negotiate_bytes, 3000);
  return 0;
}
