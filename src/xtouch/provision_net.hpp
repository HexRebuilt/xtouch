#ifndef _XLCD_PROVISION_NET
#define _XLCD_PROVISION_NET

// The names of the access point the device opens when it has no network yet.
//
// The module is free of Arduino, of the network stack and of mbedTLS, so the
// native test can check it on the host.

#include <stddef.h>
#include <string.h>

// The access point always starts with this, so it can be found in the list of
// the networks of a phone.
#define XTOUCH_AP_PREFIX "XTouch-"

// The longest name an access point may have.
#define XTOUCH_AP_SSID_MAX 32

// The shortest password an access point may have. Eight characters is the
// least WPA2 accepts.
#define XTOUCH_AP_PASSWORD_MIN 8

// The longest password an access point may have.
#define XTOUCH_AP_PASSWORD_MAX 63

// The address of the portal.
#define XTOUCH_PORTAL_URL "https://192.168.4.1/"

// The address the portal answers at.
#define XTOUCH_AP_IP "192.168.4.1"

// The alphabet of the password. It has no characters that are easy to tell
// apart, so it can be read from the screen and typed on a phone.
static const char xtouch_ap_alphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";

// The number of characters of the password.
#define XTOUCH_AP_PASSWORD_LEN 8

// The number of random bytes the password is built from. Five bytes are
// forty bits, which is what the eight characters of the alphabet carry.
#define XTOUCH_AP_PASSWORD_ENTROPY 5

// The number of characters of the name of the access point that follow the
// prefix.
#define XTOUCH_AP_NAME_LEN 4

// The number of random bytes the name is built from. Four bytes are
// thirty-two bits, which is more than the twenty bits the four characters
// of the alphabet carry.
#define XTOUCH_AP_NAME_ENTROPY 4

// Builds the name of the access point out of random bytes.
//
// The name is drawn when the device is set up for the first time and kept
// afterwards, so the name on the screen does not change from one boot to the
// next. It is not derived from the address of the chip, which everybody can
// read: the name of the access point of a device is a part of the secret of
// the device.
//
// Returns the number of characters written, or 0 when the name does not fit.
static size_t xtouch_ap_name(const unsigned char *entropy, size_t entropyLen, char *out, size_t outLen)
{
    if (entropy == NULL || entropyLen < XTOUCH_AP_NAME_ENTROPY || out == NULL || outLen == 0)
    {
        return 0;
    }

    size_t nameLen = strlen(XTOUCH_AP_PREFIX) + XTOUCH_AP_NAME_LEN;

    if (outLen < nameLen + 1)
    {
        return 0;
    }

    // The bytes are read as one number. Every character of the name takes
    // five of them.
    unsigned long long value = 0;

    for (size_t i = 0; i < XTOUCH_AP_NAME_ENTROPY; i++)
    {
        value = (value << 8) | (unsigned long long)entropy[i];
    }

    memcpy(out, XTOUCH_AP_PREFIX, strlen(XTOUCH_AP_PREFIX));

    for (size_t i = 0; i < XTOUCH_AP_NAME_LEN; i++)
    {
        out[strlen(XTOUCH_AP_PREFIX) + i] = xtouch_ap_alphabet[value & 0x1F];
        value >>= 5;
    }

    out[nameLen] = '\0';

    return nameLen;
}

// Builds the password of the access point out of random bytes.
//
// The bytes are the ones the device draws when it is set up for the first
// time. They are kept in the memory of the chip, so the password on the
// screen does not change from one boot to the next, and they are not derived
// from the name of the network, which everybody can read.
//
// Returns the number of characters written, or 0 when the password does not
// fit or when there is not enough random material.
static size_t xtouch_ap_password(const unsigned char *entropy, size_t entropyLen, char *out, size_t outLen)
{
    if (entropy == NULL || entropyLen < XTOUCH_AP_PASSWORD_ENTROPY || out == NULL || outLen < XTOUCH_AP_PASSWORD_LEN + 1)
    {
        return 0;
    }

    // The five bytes are read as one number of forty bits. Every character
    // of the password takes five of them.
    unsigned long long value = 0;

    for (size_t i = 0; i < XTOUCH_AP_PASSWORD_ENTROPY; i++)
    {
        value = (value << 8) | (unsigned long long)entropy[i];
    }

    for (size_t i = 0; i < XTOUCH_AP_PASSWORD_LEN; i++)
    {
        out[i] = xtouch_ap_alphabet[value & 0x1F];
        value >>= 5;
    }

    out[XTOUCH_AP_PASSWORD_LEN] = '\0';

    return XTOUCH_AP_PASSWORD_LEN;
}

// The characters that have to be escaped in the payload of the code that
// joins a network.
static bool xtouch_ap_needs_escape(char c)
{
    return c == '\\' || c == ';' || c == ',' || c == ':' || c == '"';
}

// Builds the payload of the code that joins the network:
//
//   WIFI:T:WPA;S:<name>;P:<password>;;
//
// The characters that would end a field are escaped, so a network with a
// strange name still produces a code a phone understands.
//
// Returns the number of characters written, or 0 when the payload does not
// fit.
static size_t xtouch_wifi_qr(const char *ssid, const char *password, char *out, size_t outLen)
{
    if (ssid == NULL || password == NULL || out == NULL || outLen == 0)
    {
        return 0;
    }

    // The longest payload: the fixed text, both fields and the escapes.
    //
    // Every character that ends a field takes two places in the payload: the
    // character itself and the escape in front of it. They have to be counted
    // here, or a name with strange characters is written past the end of the
    // buffer.
    size_t needed = strlen("WIFI:T:WPA;S:;P:;;");

    for (const char *p = ssid; *p != '\0'; p++)
    {
        needed += xtouch_ap_needs_escape(*p) ? 2 : 1;
    }

    for (const char *p = password; *p != '\0'; p++)
    {
        needed += xtouch_ap_needs_escape(*p) ? 2 : 1;
    }

    if (outLen < needed + 1)
    {
        return 0;
    }

    size_t written = 0;

    const char *prefix = "WIFI:T:WPA;S:";
    memcpy(out + written, prefix, strlen(prefix));
    written += strlen(prefix);

    for (const char *p = ssid; *p != '\0'; p++)
    {
        if (xtouch_ap_needs_escape(*p))
        {
            out[written++] = '\\';
        }
        out[written++] = *p;
    }

    out[written++] = ';';
    out[written++] = 'P';
    out[written++] = ':';

    for (const char *p = password; *p != '\0'; p++)
    {
        if (xtouch_ap_needs_escape(*p))
        {
            out[written++] = '\\';
        }
        out[written++] = *p;
    }

    out[written++] = ';';
    out[written++] = ';';
    out[written] = '\0';

    return written;
}

#endif
