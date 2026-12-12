#ifndef _XLCD_INTERNET_CLIENT
#define _XLCD_INTERNET_CLIENT

// The connection of the device to the places of the internet.
//
// The device asks the instance of BambuBuddy for the state of the printer
// every ten seconds. Every one of those questions used to open a connection of
// its own, and every one of them closed it again: the handshake of TLS was
// made six times a minute, and each handshake wants a big piece of the memory
// of the chip in one piece (the certificate of the instance has a key of four
// thousand and ninety-six bits, and the library of the chip wants big pieces
// for the records of TLS).
//
// The pieces of the memory of the chip that are given back are smaller than
// the ones that were taken, and after a few questions the memory of the chip
// is in pieces: the handshake fails with "BIGNUM - Memory allocation failed",
// the question does not go out, and the device stops seeing the printer.
//
// One connection that is kept between the questions makes one handshake, and
// the memory of the chip is the same after every question.
//
// The connection is closed when the printer wants the room of the chip: the
// connection of the printer is there for hours, and the questions to the
// internet are here for a moment.

#include <Arduino.h>
#include <stdbool.h>

#include "certificate_policy.hpp"

// The room of the body of the answer.
//
// The body of the answer of a server is long: the state of a printer with
// one unit of the AMS is about four thousand bytes. The body of the answer
// of the device used to go into a String of its own, and a String that
// grows asks the memory of the chip for a bigger room every time it grows.
// After the handshake of TLS the memory of the chip is in pieces, and a room
// of two kilobytes is not found any more: the answer of the server is then
// cut short, and the device reads half of an answer and says that it did
// not understand it.
//
// The room of the answer is therefore taken when the device starts, while the
// memory of the chip is still in one piece, and every answer of the device
// goes into it.
//
// The room is shared by every question. The lock of the connection to the
// printer makes sure that two questions never write into it at the same
// time, and that the caller reads the room before another question writes
// over it.
#define XTOUCH_INTERNET_BODY_ROOM 4608

// Takes the room of the body of the answer.
//
// The room is taken once, when the device starts, and it is never given back:
// the memory of the chip is not a place where pieces are taken and given
// back all the time.
//
// Returns true when the room is there.
bool xtouch_internet_body_room_take(void);

// The room of the body of the answer.
//
// Every question of the device to the internet writes its answer into this
// room. The room is emptied at the beginning of every question.
String &xtouch_internet_body(void);

// The answer of a question of the internet.
struct XTouchInternetAnswer
{
    // The number that the server answered. Zero when the answer never came.
    int status;

    // The number of bytes of the body of the answer.
    int length;

    // True when the whole body came.
    bool complete;

    // True when the thing refused the certificate of the user.
    bool refused;

    // True when the server lets the connection stay open.
    bool keepAlive;
};

// Asks a thing of the internet and puts the body of the answer into the out.
//
// The connection of the printer is put on hold while the question is made:
// the room of a secure connection is about twenty kilobytes, and the memory
// of the chip does not have two of them.
//
// The certificate that is put on the connection is the one of the slot that is
// asked for: the certificate of the house of certificates for the places of
// the internet, and the certificate of the user for the things of the user.
//
// The question follows a move of the server once: the address of a thing
// without a bar at the end is the same address with one, and a move that is
// not followed is an answer that the caller cannot use.
//
// Returns true when the server answered with the number 200.
bool xtouch_internet_ask(const char *url, const char *apiKey, const char *method,
                         const char *body, size_t bodyLength, String &out, int &status,
                         int timeoutMs, XTouchCertificateSlot slot);

// Opens the connection with a thing of the internet, without asking anything.
//
// The handshake of TLS asks for its room from the memory of the chip, and the
// arithmetic of a key of four thousand and ninety-six bits asks for four
// pieces of a kilobyte in one piece each. The memory of the chip is in one
// piece only at the start of the device: the questions of the printer, the
// screen and the page of the setup cut it into small pieces, and a handshake
// that is made then fails with a certificate that is "not trusted" when the
// truth is that the chip had no room left.
//
// The connection is therefore opened as soon as the network of the user is
// there, and the questions that follow use the connection that is already
// open.
//
// Returns true when the connection is open.
bool xtouch_internet_warm_up(const char *url, XTouchCertificateSlot slot, int seconds);

// Closes the connection of the questions to the internet.
//
// The connection is closed when the printer wants the room of the chip, and
// when the device is asked to say that it does not want to talk to anybody
// for a while.
void xtouch_internet_close(void);

// True when the connection of the questions is open.
bool xtouch_internet_is_open(void);

// True when the last question was refused because of the certificate of the
// thing.
//
// A thing that does not take a certificate is asked without it from then on.
bool xtouch_internet_refused(void);

#endif
