#ifndef _XLCD_TLS_FRAG
#define _XLCD_TLS_FRAG

// The ask of the small pieces of TLS.
//
// The ask is the size of the records that the other side is allowed to send.
// The library of the chip can put the ask on a connection, and the other side
// has to honour it.
//
// THE ASK IS NOT MADE TO THE BROKER OF THE PRINTER, and the reason was
// measured against the broker itself:
//
// - the report of a printer is one piece of about nine and a half kilobytes,
//   and the broker sends it in ONE record of TLS: 9 528 bytes for a report of
//   9 504 bytes;
// - when the device asked for records of 2 048 bytes, the broker did not
//   split the report into five records of 2 048 bytes. It wrote the report in
//   one record and kept only 2 048 bytes of it, and the rest of the report
//   never came. The reader of MQTT then waited for the rest of the report
//   for ten seconds on every message, the screen of the device was frozen for
//   those ten seconds, and the state of the printer was never read: the
//   message came short and the reader said "IncompleteInput (2014 bytes)".
//
// The room of the connection of the chip now holds the whole report (see
// include/mbedtls/esp_config.h), so the broker is left alone: it sends the
// report whole, and the device reads it whole.
//
// The ask is still here, because the library of the chip can do it and
// because a place of the internet may want it. The two rules of the library
// are the rules of the ask, and they were measured on the chip and on the
// broker:
//
// - the ask cannot be bigger than the smaller of the inward and the outward
//   length of the room, or the library refuses it in silence (the ask is
//   then not on the wire, and the other side sends its records whole);
// - the ask has to be bigger than the biggest message of the handshake of
//   the other side, or the library cannot read the handshake (the error is
//   -28 800). The certificate of the broker is 1 608 bytes.
//
// The ask is put on the connection of the printer only: the page of the setup
// is a server, and a server does not ask. The places of the internet do not
// answer the ask, and the ask is of no use to them.
//
// The ask is put on the room of the connection of TLS, and the room is known
// by its address: the connection of the printer and the connection of the
// bridge of BambuBuddy that stands in its place are the two rooms that could
// ask for it.

extern "C"
{

    // Puts the ask of the small pieces on a room of TLS.
    //
    // The room is the room of a connection of TLS. The ask is taken away
    // when the connection is thrown away, and the room is given back with
    // the ask turned off.
    void xtouch_tls_ask_small_pieces(void *room, int on);

    // True when the room asked for the small pieces.
    int xtouch_tls_wants_small_pieces(void *room);

    // True when the room must ask for the small pieces.
    //
    // The page of the setup is a server, and a server does not ask. The
    // places of the internet do not answer the ask, and the ask is of no use
    // to them.
    int xtouch_tls_must_ask(void *room, int endpoint);

    // Puts the ask of the small pieces in the room of TLS.
    //
    // The room is the room of a connection of TLS, and the answer of the
    // question is the answer of the library of TLS: zero when the ask is in
    // the room.
    int xtouch_tls_put_small_pieces(void *room);
}

#endif
