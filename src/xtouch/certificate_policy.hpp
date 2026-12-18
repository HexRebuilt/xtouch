#ifndef _XLCD_CERTIFICATE_POLICY_HPP
#define _XLCD_CERTIFICATE_POLICY_HPP

// Which certificate goes on a connection, and in which order.
//
// The device talks to three kinds of things:
//
//   - the printer of the user, or the printer that BambuBuddy fronts. That
//     printer is signed by the certificate that BambuBuddy hands out, and
//     that certificate is the one the user gives to the device.
//
//   - the instance of BambuBuddy that the user runs. That instance is a
//     place of the internet: it has a certificate of a house of certificates
//     that everybody knows.
//
//   - a place of the internet, such as the place of the updates.
//
// The certificate of the user is used INSTEAD OF the default where it is the
// right one. Where it is not the right one, the default is used and the
// certificate of the user is not even tried: a handshake that is bound to
// fail costs the memory of the chip and buys nothing. That is why the
// instance of BambuBuddy is asked with the certificate of the house of
// certificates and not with the certificate of the user.
//
// The last try is made without any certificate. A thing that does not take
// any certificate must not stop the device from working, and the page of the
// setup says that the certificate is not used for that thing.
//
// The order is here and not in the module of the certificate, so that it can
// be tried on the host.

// The device never talks to a thing without checking its certificate.
//
// A connection that is not checked is a connection that anybody may read and
// anybody may write to. The device has secrets to say (the key of BambuBuddy,
// the commands of the user) and it has things to show (the state of the
// printer), and none of them may go over a connection that is not checked.
//
// The last try of the policy is therefore made without a certificate only when
// the build says so, and the build that says so is the build of the test bench
// and not the build that ships. The firmware that ships refuses the connection
// and says why: the user gives the right certificate, and the device talks to
// the thing.
//
// The switch is here and not in the build of the device, so that the rule can
// be tried on the host.
#if defined(XTOUCH_ALLOW_UNCHECKED_TLS)
#define XTOUCH_UNCHECKED_TLS_IS_ALLOWED 1
#else
#define XTOUCH_UNCHECKED_TLS_IS_ALLOWED 0
#endif

// Who the connection goes to.
//
// The certificate of the user is not good for everybody: the certificate of
// the instance of BambuBuddy does not sign the certificate of the printer.
enum XTouchCertificateUse
{
    // The connection is not checked at all.
    XTOUCH_CERTIFICATE_NONE = 0,

    // The printer of the user, or the printer that BambuBuddy fronts.
    XTOUCH_CERTIFICATE_PRINTER = 1,

    // The instance of BambuBuddy that the user runs.
    XTOUCH_CERTIFICATE_BAMBUDDY = 2,

    // A place of the internet, such as the place of the updates.
    XTOUCH_CERTIFICATE_PUBLIC = 3,
};

// The certificate that is put on a connection.
enum XTouchCertificateSlot
{
    // No certificate: the connection is not checked.
    XTOUCH_CERTIFICATE_SLOT_NONE = 0,

    // The certificate of the house of certificates that everybody knows.
    // It is in the flash of the chip and costs nothing in the memory of the
    // chip.
    XTOUCH_CERTIFICATE_SLOT_PUBLIC = 1,

    // The certificate that the user gave to the device.
    XTOUCH_CERTIFICATE_SLOT_USER = 2,
};

// The number of tries that a question can make.
#define XTOUCH_CERTIFICATE_TRIES_MAX 3

// The certificate that goes on a connection to this thing by default.
//
// The default of the printer is the certificate of the user: that is the
// certificate that signs it. The default of the instance of BambuBuddy and of
// a place of the internet is the certificate of the house.
inline XTouchCertificateSlot xtouch_certificate_default_slot(int use)
{
    if (use == XTOUCH_CERTIFICATE_PRINTER)
    {
        return XTOUCH_CERTIFICATE_SLOT_USER;
    }

    if (use == XTOUCH_CERTIFICATE_BAMBUDDY || use == XTOUCH_CERTIFICATE_PUBLIC)
    {
        return XTOUCH_CERTIFICATE_SLOT_PUBLIC;
    }

    return XTOUCH_CERTIFICATE_SLOT_NONE;
}

// The order of the certificates for a thing.
//
// The arguments say what the device knows: whether the user has given a
// certificate, and whether the house of certificates or the certificate of
// the user was refused by this thing. A certificate that was refused is not
// tried again: the thing has already said that it does not take it, and a
// second handshake would cost the memory of the chip and buy nothing.
//
// The order is written into the array, and the number of tries is given back.
// The number of tries may be zero: the thing has no certificate that the
// device trusts, and the device does not talk to it.
inline int xtouch_certificate_order(int use, bool userPresent, bool publicRefused,
                                    bool userRefused, XTouchCertificateSlot *tries)
{
    if (tries == NULL)
    {
        return 0;
    }

    int count = 0;

    if (use == XTOUCH_CERTIFICATE_PRINTER)
    {
        // The printer: the certificate of the user, and then nothing. A
        // printer of Bambu proves who it is with a certificate of Bambu, and
        // that certificate is not in the chip of the device: the device goes
        // on without checking it, and the page of the setup says so.
        if (userPresent && !userRefused)
        {
            tries[count++] = XTOUCH_CERTIFICATE_SLOT_USER;
        }
    }
    else if (use == XTOUCH_CERTIFICATE_BAMBUDDY)
    {
        // The instance of BambuBuddy: the house of certificates first, and
        // the certificate of the user only when the house does not work.
        //
        // The certificate of the user is tried only when the house of
        // certificates was REFUSED: an instance that is on the internet has a
        // certificate that the house knows, and a handshake that is bound to
        // fail costs the memory of the chip and buys nothing. A failure that
        // is not a refusal says nothing about the certificate of the user:
        // the house of certificates is asked again the next time, and the
        // certificate of the user is not even tried.
        if (!publicRefused)
        {
            tries[count++] = XTOUCH_CERTIFICATE_SLOT_PUBLIC;
        }
        else if (userPresent && !userRefused)
        {
            tries[count++] = XTOUCH_CERTIFICATE_SLOT_USER;
        }
    }
    else if (use == XTOUCH_CERTIFICATE_PUBLIC)
    {
        // A place of the internet: the house of certificates.
        if (!publicRefused)
        {
            tries[count++] = XTOUCH_CERTIFICATE_SLOT_PUBLIC;
        }
    }

    // The last try is made without any certificate: the device has to go on
    // working with a thing that does not take any certificate.
    //
    // That try is the way of the test bench and not the way of the firmware
    // that ships: see the rule at the top of this file. The firmware that
    // ships makes no try at all when there is no certificate to make, and it
    // tells the user that the certificate is missing.
#if XTOUCH_UNCHECKED_TLS_IS_ALLOWED
    tries[count++] = XTOUCH_CERTIFICATE_SLOT_NONE;
#endif

    return count;
}

#endif
