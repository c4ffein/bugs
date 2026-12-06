/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Modified for hegel-c (2026-11-30): a userspace stand-in for
 * include/linux/sunrpc/xdr.h of Linux v7.4-rc2.  Kept from the original:
 * the names of struct kvec, struct xdr_buf and struct xdr_stream and of the
 * members a head-only buffer needs, XDR_QUADLEN, the pre-xdr'ed constants
 * the AUTH_UNIX code uses, xdr_buf_init() and the prototypes of the stream
 * functions.
 *
 * The stream functions themselves are NOT net/sunrpc/xdr.c: they are a
 * linear-buffer model written for the tests.  It covers the one layout the
 * RPC client hands to the credential ops: everything in head[0], no pages,
 * no tail, no scratch buffer (rpc_xdr_encode() and call_decode() in
 * net/sunrpc/clnt.c).  For that layout the model answers as xdr.c does:
 *   - xdr_reserve_space(): rounds nbytes up to a multiple of 4; NULL when
 *     the rounded size does not fit before xdr->end, otherwise advances
 *     xdr->p and adds the size to iov_len and to buf->len;
 *   - xdr_inline_decode(): nbytes == 0 returns xdr->p; NULL when
 *     XDR_QUADLEN(nbytes) words are not left, otherwise advances xdr->p and
 *     decrements xdr->nwords.
 *
 * SPDX-FileCopyrightText: 1995-1997 Olaf Kirch <okir@monad.swb.de>
 * SPDX-FileCopyrightText: 2026 c4ffein
 */
#ifndef SHIM_LINUX_SUNRPC_XDR_H
#define SHIM_LINUX_SUNRPC_XDR_H

#include "kshim.h"

struct rpc_rqst;

#define XDR_UNIT       sizeof (__be32)
#define XDR_QUADLEN(l) (((l) + 3) >> 2)

struct kvec {
  void * iov_base;
  size_t iov_len;
};

struct xdr_buf {
  struct kvec  head[1];   /* RPC header + non-page data */
  struct kvec  tail[1];   /* always empty here */
  unsigned int page_len;  /* always 0 here */
  unsigned int buflen;    /* total length of the storage buffer */
  unsigned int len;       /* length of the XDR encoded message */
};

static inline void xdr_buf_init (struct xdr_buf *buf, void *start, size_t len)
{
  buf->head[0].iov_base = start;
  buf->head[0].iov_len = len;
  buf->tail[0].iov_base = NULL;
  buf->tail[0].iov_len = 0;
  buf->page_len = 0;
  buf->len = 0;
  buf->buflen = len;
}

#define xdr_zero       cpu_to_be32 (0)
#define rpc_auth_null  cpu_to_be32 (RPC_AUTH_NULL)
#define rpc_auth_unix  cpu_to_be32 (RPC_AUTH_UNIX)
#define rpc_auth_short cpu_to_be32 (RPC_AUTH_SHORT)

struct xdr_stream {
  __be32 *        p;       /* start of available buffer */
  struct xdr_buf *buf;     /* XDR buffer to read/write */
  __be32 *        end;     /* end of available buffer space */
  struct kvec *   iov;     /* pointer to the current kvec */
  unsigned int    nwords;  /* remaining decode buffer length */
  struct rpc_rqst *rqst;
};

static inline size_t xdr_align_size (size_t n)
{
  return (n + 3) & ~(size_t) 3;
}

/* ---- encode side ---- */

/* As rpc_xdr_encode() calls it: head[0].iov_len is the length already
** encoded (0), @p is head[0].iov_base + head[0].iov_len. */
static inline void xdr_init_encode (struct xdr_stream *xdr, struct xdr_buf *buf,
                                    __be32 *p, struct rpc_rqst *rqst)
{
  struct kvec *iov = buf->head;

  (void) p;
  xdr->buf = buf;
  xdr->iov = iov;
  xdr->p = (__be32 *) ((char *) iov->iov_base + iov->iov_len);
  xdr->end = (__be32 *) ((char *) iov->iov_base + buf->buflen);
  xdr->nwords = 0;
  xdr->rqst = rqst;
}

static inline __be32 *xdr_reserve_space (struct xdr_stream *xdr, size_t nbytes)
{
  __be32 *p = xdr->p;
  size_t room = (size_t) ((char *) xdr->end - (char *) xdr->p);

  nbytes = xdr_align_size (nbytes);
  if (nbytes > room)
    return NULL;
  xdr->p = p + (nbytes >> 2);
  xdr->iov->iov_len += nbytes;
  xdr->buf->len += nbytes;
  return p;
}

/* A length word, the bytes, zero padding to the next word. */
static inline __be32 *xdr_encode_opaque (__be32 *p, const void *ptr, unsigned int nbytes)
{
  unsigned int quadlen = XDR_QUADLEN (nbytes);

  *p++ = cpu_to_be32 (nbytes);
  if (nbytes != 0) {
    if (ptr != NULL)
      memcpy (p, ptr, nbytes);
    memset ((char *) p + nbytes, 0, (quadlen << 2) - nbytes);
  }
  return p + quadlen;
}

static inline ssize_t xdr_stream_encode_opaque (struct xdr_stream *xdr, const void *ptr,
                                                size_t len)
{
  size_t count = sizeof (__u32) + xdr_align_size (len);
  __be32 *p = xdr_reserve_space (xdr, count);

  if (unlikely (!p))
    return -EMSGSIZE;
  xdr_encode_opaque (p, ptr, len);
  return count;
}

/* ---- decode side ---- */

/* As call_decode() calls it: the whole reply (buf->len bytes) is in head[0],
** @p is head[0].iov_base. */
static inline void xdr_init_decode (struct xdr_stream *xdr, struct xdr_buf *buf,
                                    __be32 *p, struct rpc_rqst *rqst)
{
  size_t len = buf->len;

  (void) p;
  if (len > buf->head[0].iov_len)
    len = buf->head[0].iov_len;
  xdr->buf = buf;
  xdr->iov = buf->head;
  xdr->nwords = XDR_QUADLEN (buf->len);
  xdr->p = (__be32 *) buf->head[0].iov_base;
  xdr->end = (__be32 *) ((char *) buf->head[0].iov_base + len);
  xdr->rqst = rqst;
}

static inline __be32 *xdr_inline_decode (struct xdr_stream *xdr, size_t nbytes)
{
  size_t nwords = XDR_QUADLEN (nbytes);
  __be32 *p = xdr->p;

  if (nbytes == 0)
    return p;
  if (nwords > xdr->nwords || nwords > (size_t) (xdr->end - p))
    return NULL;
  xdr->p = p + nwords;
  xdr->nwords -= nwords;
  return p;
}

#endif /* SHIM_LINUX_SUNRPC_XDR_H */
