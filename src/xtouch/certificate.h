#ifndef _XLCD_CERTIFICATE
#define _XLCD_CERTIFICATE

// The certificate of the user.
//
// The device talks to the things of the user: to the printer, and to the
// instance of BambuBuddy that the user runs. Those things prove who they
// are with a certificate.
//
// The certificates of BambuLab are in the chip already (bbl-certs.h): they
// are the ones of the cloud and of the service of Bambu. They are the
// default of the device, and they stay there.
//
// The certificate here is the one of the user: the certificate of his own
// BambuBuddy, or the certificate of the printer that BambuBuddy fronts. The
// user gives it in the page of the setup.
//
// The certificate of the user is used INSTEAD OF the default where it is the
// right one: for the printer, that is the certificate that signs it. Where it
// is not the right one, the default is used, and the certificate of the user
// is not even tried.
//
// The certificate is not a secret: it is the public half of a promise. It
// lives in the file of the device and not in the store of the secrets.

#include <Arduino.h>
#include <WiFiClientSecure.h>

#include "certificate_policy.hpp"

// True when the device has a certificate of the user.
bool xtouch_certificate_present(void);

// Puts the certificate of the user on a connection of TLS.
//
// The connection is used for the thing that the use names. A connection to
// a thing that refused the certificate takes every certificate for the right
// one: the device keeps working, and the page of the setup says that the
// certificate is not used.
//
// A device without a certificate takes every certificate for the right one
// too. That is how the device was before the certificate could be given.
//
// The text of the certificate is kept in the memory of the chip, and the
// connection keeps the address of it. The text is read from the file of the
// device when it is needed, and it is given back when the certificate
// changes: a connection that is made after that asks for the certificate
// again.
void xtouch_certificate_apply(WiFiClientSecure &client, XTouchCertificateUse use);

// Puts one certificate on a connection of TLS.
//
// The slot says which certificate: the one of the house of certificates that
// everybody knows, the one of the user, or none at all.
void xtouch_certificate_apply_slot(WiFiClientSecure &client, XTouchCertificateSlot slot);

// True when the connection to this thing is checked.
//
// The connection is checked when a certificate is on it and the thing has
// not refused it. A connection that is not checked must not carry a secret:
// the key of BambuBuddy is the key of the account of the user, and it must
// not go over a connection that anybody may read.
bool xtouch_certificate_checked(XTouchCertificateUse use);

// True when this certificate on a connection to this thing is checked.
bool xtouch_certificate_checked_slot(XTouchCertificateUse use, XTouchCertificateSlot slot);

// Says what came of a handshake.
//
// A thing that does not take a certificate is asked without it from then on.
// Only a refusal of the certificate is remembered: a thing that is not there
// at all says nothing about the certificate.
//
// The number of the error is the one of the core of the chip.
void xtouch_certificate_note_handshake(XTouchCertificateUse use, XTouchCertificateSlot slot,
                                       int errorCode);

// Writes the certificate of the user.
//
// A text that is not a certificate is refused: the file of the device keeps
// the certificate it had, and the device keeps talking as it did before.
bool xtouch_certificate_store(const char *pem, size_t length);

// Forgets the certificate of the user.
//
// The device goes back to taking every certificate for the right one.
void xtouch_certificate_forget(void);

// The first line of the certificate the device has.
//
// The line is the name of the certificate in the file: the page of the portal
// may show it, so the user can tell which certificate the device has without
// reading the whole of it.
bool xtouch_certificate_first_line(char *out, size_t outLen);

// True when the thing refused this certificate.
bool xtouch_certificate_refused(XTouchCertificateUse use, XTouchCertificateSlot slot);

// Says that the thing refused this certificate.
void xtouch_certificate_set_refused(XTouchCertificateUse use, XTouchCertificateSlot slot,
                                    bool refused);

// True when the device has asked the thing and the thing took this
// certificate.
//
// The page of the setup says so: the user has to know whether the
// certificate protects anything.
bool xtouch_certificate_taken(XTouchCertificateUse use, XTouchCertificateSlot slot);

// Says that the thing took this certificate.
void xtouch_certificate_set_taken(XTouchCertificateUse use, XTouchCertificateSlot slot, bool taken);

// The order of the certificates for a thing.
//
// The order is the one of the policy, with what the device knows about the
// certificates: the order skips a certificate that the thing has already
// refused.
int xtouch_certificate_tries(XTouchCertificateUse use, XTouchCertificateSlot *tries);

#endif
