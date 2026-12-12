#ifndef _XLCD_CERTIFICATE_PEM
#define _XLCD_CERTIFICATE_PEM

// The certificate of the user, in the text form.
//
// The things of the user prove who they are with a certificate that is
// signed by a certificate of a maker. The certificate of the maker of those
// things is not in the list of the chip, so the device either takes every
// certificate for the right one or is given the certificate of the user.
//
// The device does not read the certificate itself: the library of the chip
// does that. The device only makes sure that what the user gave is a
// certificate and not something else, so a file that is not a certificate is
// refused at the door instead of failing later, in the middle of a handshake.
//
// This part is free of Arduino, so the native test can check it on the host.

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

// The marks of a certificate in the text form.
#define XTOUCH_CERTIFICATE_BEGIN "-----BEGIN CERTIFICATE-----"
#define XTOUCH_CERTIFICATE_END "-----END CERTIFICATE-----"

// The largest certificate the device takes.
//
// The certificate of a maker is a couple of kilobytes. The room is enough
// for the chain of a maker and a little more.
#define XTOUCH_CERTIFICATE_MAX 4096
// Finds a mark in the text.
//
// The text is not a string: it is the body of a request, and it may hold a
// byte of zero in it. So the length comes with it.
inline const char *xtouch_certificate_find(const char *text, size_t length, const char *mark)
{
    if (text == NULL || mark == NULL)
    {
        return NULL;
    }

    size_t markLen = strlen(mark);

    if (markLen == 0 || length < markLen)
    {
        return NULL;
    }

    for (size_t i = 0; i + markLen <= length; i++)
    {
        if (memcmp(text + i, mark, markLen) == 0)
        {
            return text + i;
        }
    }

    return NULL;
}

// True when the text holds a certificate in the text form.
//
// A certificate that is cut short is refused here: the handshake would fail
// later, and the reason would be a long way from the mistake.
inline bool xtouch_certificate_pem_valid(const char *pem, size_t length)
{
    if (pem == NULL || length == 0)
    {
        return false;
    }

    const char *begin = xtouch_certificate_find(pem, length, XTOUCH_CERTIFICATE_BEGIN);

    if (begin == NULL)
    {
        return false;
    }

    size_t rest = length - (size_t)(begin - pem);

    return xtouch_certificate_find(begin, rest, XTOUCH_CERTIFICATE_END) != NULL;
}

// The first line of the certificate, without the mark of the beginning.
//
// The page of the portal shows it, so the user can tell which certificate the
// device has without reading the whole of it.
inline bool xtouch_certificate_pem_first_line(const char *pem, size_t length, char *out, size_t outLen)
{
    if (out == NULL || outLen == 0)
    {
        return false;
    }

    out[0] = '\0';

    if (pem == NULL || length == 0)
    {
        return false;
    }

    const char *begin = xtouch_certificate_find(pem, length, XTOUCH_CERTIFICATE_BEGIN);

    if (begin == NULL)
    {
        return false;
    }

    // The line of the mark itself is left out: the first line of the
    // certificate is the one behind it.
    size_t start = (size_t)(begin - pem) + strlen(XTOUCH_CERTIFICATE_BEGIN);

    while (start < length && (pem[start] == '\n' || pem[start] == '\r'))
    {
        start++;
    }

    size_t end = start;

    while (end < length && pem[end] != '\n' && pem[end] != '\r')
    {
        end++;
    }

    size_t take = end - start;

    if (take > outLen - 1)
    {
        take = outLen - 1;
    }

    memcpy(out, pem + start, take);
    out[take] = '\0';

    return take > 0;
}

#endif
