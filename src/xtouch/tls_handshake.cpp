// The reason why a certificate was not good.
//
// The core of the chip empties the room of a connection when the handshake
// fails: the flags of the verification and the chain that the other side sent
// are gone with it. The device therefore cannot say why a certificate was
// refused, and the page of the setup says only that the thing did not answer.
//
// The link puts this function in front of the handshake of the library of the
// chip, and the room is read while the handshake is still there: the flags of
// the verification say which part of the certificate was not good, and the
// chain says what the other side sent.
//
// The trace is only wanted when the build asks for it.

#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/pk.h>
#include <mbedtls/bignum.h>
#include <mbedtls/error.h>

#include "debug.h"
#include "heap.h"

#if defined(XTOUCH_TLS_WRAP)

extern "C" int __real_mbedtls_ssl_handshake(mbedtls_ssl_context *ssl);

extern "C" int __wrap_mbedtls_ssl_handshake(mbedtls_ssl_context *ssl)
{
    xtouch_heap_trace("before the handshake");

    int ret = __real_mbedtls_ssl_handshake(ssl);

    xtouch_heap_trace("after the handshake");

#if defined(XTOUCH_DEBUG_NET)
    // The trace of the handshake: every piece of the handshake says what it
    // answered, so that a handshake that goes round in circles is seen.
    ConsoleError.printf("[XTouch][Net] the handshake of TLS answered: %d\n", ret);
#endif

    // The answer of the handshake is said out loud when it is a refusal.
    //
    // The library of the chip says that the handshake failed and not what
    // failed: the device cannot tell the user whether the printer is not there
    // or whether its certificate was refused, and the two want different
    // things from the user.
    if (ret != 0 && ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE)
    {
        char text[96] = "";

        mbedtls_strerror(ret, text, sizeof(text));

        ConsoleError.printf("[XTouch][Net] the handshake of TLS did not finish: %d (%s)\n",
                            ret, text);
    }

    // The flags of the verification are said out loud when the handshake
    // fails.
    //
    // The core of the chip empties the room of the connection when the
    // handshake fails, and the flags go with it. This wrapper is the only
    // place where they can still be read, so the reason of a refusal is said
    // here and not somewhere else.
    //
    // The handshake of a socket that does not wait is made in many pieces, and
    // the pieces that are not ready yet are not a failure: the room says that
    // it wants to read or to write, and the handshake goes on.
    if (ret != 0 && ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE &&
        ssl != NULL && ssl->session_negotiate != NULL)
    {
        // The flags of the verification: 0x0100 is a certificate that is over,
        // 0x0200 is a certificate of the future, 0x08 is a certificate with
        // another name, 0x10 is a certificate that nobody signed, 0x20 is a
        // signature that does not fit, and 0x80 is a certificate that nobody
        // vouches for.
        uint32_t flags = ssl->session_negotiate->verify_result;

        char info[512];

        // The library writes nothing when there is nothing to write, and the
        // room of the text has to be empty before the text is read.
        info[0] = '\0';

        mbedtls_x509_crt_verify_info(info, sizeof(info), "  ! ", flags);

        ConsoleError.printf("[XTouch][Net] the flags of the verification: %08x: %s\n",
                            (unsigned)flags, info);
    }

    return ret;
}

// The certificates that the other side sent.
//
// The library of the chip frees the chain of the other side when the
// verification fails, so the chain is read while it is read: every
// certificate that comes is said out loud, with the one who signs it.
//
// The room of the connection is measured before and after: the memory of the
// chip is the reason why a certificate is refused more often than not, and the
// measurement says where the memory went.
extern "C" int __real_mbedtls_x509_crt_parse_der(mbedtls_x509_crt *chain,
                                                  const unsigned char *buf, size_t buflen);

extern "C" int __wrap_mbedtls_x509_crt_parse_der(mbedtls_x509_crt *chain,
                                                  const unsigned char *buf, size_t buflen)
{
    xtouch_heap_trace("before a certificate is read");

    int ret = __real_mbedtls_x509_crt_parse_der(chain, buf, buflen);

#ifdef XTOUCH_DEBUG_NET
    if (ret == 0 && chain != NULL)
    {
        const mbedtls_x509_crt *last = chain;

        while (last->next != NULL)
        {
            last = last->next;
        }

        // The name of a certificate is not a string in the library of the
        // chip: it is a list of the parts of the name. The library knows how
        // to write it out, and the library is asked.
        char owner[256] = "";
        char maker[256] = "";

        mbedtls_x509_dn_gets(owner, sizeof(owner), &last->subject);
        mbedtls_x509_dn_gets(maker, sizeof(maker), &last->issuer);

        ConsoleError.printf("[XTouch][Net] a certificate came: the owner is \"%s\", the maker is \"%s\"\n",
                            owner, maker);
    }
#endif

    xtouch_heap_trace("after a certificate is read");

    return ret;
}

// The check of a signature.
//
// The library of the chip says that a certificate is "not correctly signed by
// the trusted CA" when the check of a signature gives any answer that is not
// zero. A signature that does not fit and a room of the chip that is too
// small look the same from the outside, so the answer of the check is said
// out loud here.
extern "C" int __real_mbedtls_pk_verify_ext(mbedtls_pk_type_t type, const void *options,
                                             const mbedtls_pk_context *ctx,
                                             mbedtls_md_type_t md_alg,
                                             const unsigned char *hash, size_t hash_len,
                                             const unsigned char *sig, size_t sig_len);

extern "C" int __wrap_mbedtls_pk_verify_ext(mbedtls_pk_type_t type, const void *options,
                                             const mbedtls_pk_context *ctx,
                                             mbedtls_md_type_t md_alg,
                                             const unsigned char *hash, size_t hash_len,
                                             const unsigned char *sig, size_t sig_len)
{
    int bits = (ctx != NULL) ? mbedtls_pk_get_bitlen(ctx) : 0;

    xtouch_heap_trace("before the check of a signature");

    int ret = __real_mbedtls_pk_verify_ext(type, options, ctx, md_alg, hash, hash_len,
                                           sig, sig_len);

#ifdef XTOUCH_DEBUG_NET
    ConsoleError.printf("[XTouch][Net] the check of a signature with a key of %d bits: the answer is %d (0x%04x)\n",
                        bits, ret, (unsigned)(-ret));
#endif

    xtouch_heap_trace("after the check of a signature");

    return ret;
}

// The power of a number under another.
//
// This is where the work of a key of four thousand and ninety-six bits is
// done. The answer says whether the room of the chip was enough.
extern "C" int __real_mbedtls_mpi_exp_mod(mbedtls_mpi *X, const mbedtls_mpi *A,
                                          const mbedtls_mpi *E, const mbedtls_mpi *N,
                                          mbedtls_mpi *prec_RR);

extern "C" int __wrap_mbedtls_mpi_exp_mod(mbedtls_mpi *X, const mbedtls_mpi *A,
                                          const mbedtls_mpi *E, const mbedtls_mpi *N,
                                          mbedtls_mpi *prec_RR)
{
    int bits = (N != NULL) ? mbedtls_mpi_bitlen(N) : 0;

    // The room of the Montgomery: when it is already there, it is used as it
    // is. When it was made for another number, the answer is wrong.
    bool cached = (prec_RR != NULL && prec_RR->p != NULL);

    int ret = __real_mbedtls_mpi_exp_mod(X, A, E, N, prec_RR);

#ifdef XTOUCH_DEBUG_NET
    int answer = (X != NULL) ? mbedtls_mpi_bitlen(X) : 0;

    ConsoleError.printf("[XTouch][Net] the power under a number of %d bits (%d limbs): the answer is %d (0x%04x), the result is %d bits (%d limbs), the room was %s\n",
                        bits, (N != NULL) ? (int)N->n : 0, ret, (unsigned)(-ret),
                        answer, (X != NULL) ? (int)X->n : 0,
                        cached ? "there already" : "made now");
#endif

    return ret;
}

#endif
