#ifndef _XLCD_TLS_FRAG
#define _XLCD_TLS_FRAG

// The ask of the small pieces of TLS.
//
// The report of a printer is one piece of about nine kilobytes. The room of
// the chip for one piece of TLS is five kilobytes, so the report does not
// fit in it: the library of TLS says that the record is not good, the
// connection dies with it, and the device tries again every ten seconds for
// ever without ever reading a single word of the printer.
//
// The protocol of TLS has the answer. The client may ask the other side to
// cut the records in smaller pieces, and the broker of the printer does cut
// them when the client asks (proved with a probe against the broker itself:
// with the ask of two kilobytes it cuts its reports into pieces of 2 072
// bytes, and without the ask it sends them whole - 9 528 bytes).
//
// The ask of two kilobytes answers to two rules, and both of them were
// measured on the chip and on the broker:
//
// - the ask cannot be bigger than the smaller of the inward and the outward
//   length of the room, or the library refuses it in silence (the ask is
//   then not on the wire, and the broker sends its records whole);
// - the ask has to be bigger than the biggest message of the handshake of
//   the other side, or the library cannot read the handshake (the error is
//   -28 800). The certificate of the broker is 1 608 bytes.
//
// The ask is put on the connection of the printer only: the places of the
// internet do not answer the ask, and the ask is of no use to them.
//
// The ask is put on the room of the connection of TLS, and the room is known
// by its address: the connection of the printer and the connection of the
// bridge of BambuBuddy that stands in its place are the two rooms that ask
// for it.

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
