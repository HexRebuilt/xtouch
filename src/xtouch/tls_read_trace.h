#ifndef _XLCD_TLS_READ_TRACE_H
#define _XLCD_TLS_READ_TRACE_H

// The reason why a record of TLS was refused.
//
// The library of the chip says that a record is not good, and it does not say
// which part of it is not good. The device therefore cannot say why the
// connection with the printer died, and the user is left with a number.
//
// The link puts this function in front of the reading of the library, and the
// room is read while the record is still there: the type of the record, its
// length and the state of the room say what was wrong.
//
// Nothing of the trace of mbedTLS is used here. The trace of mbedTLS changes
// the shape of the structures of the library, and the parts of the framework
// of Espressif that were built before would not agree with it: the device
// would walk a room that is not the shape it thinks it is.

#ifdef __cplusplus
extern "C" {
#endif

    // The number of the rooms that are named.
    //
    // The device has two secure connections that are worth naming: the one
    // with the printer and the one with the instance of BambuBuddy. The name
    // is what the user reads in the log.
    #define XTOUCH_TLS_NAMED_ROOMS 4

    // Gives a name to a room of TLS.
    //
    // The room is the room of a connection: the address of the room of the
    // library of the chip. The name is kept as long as the room is the same,
    // and the room of a connection keeps its address for as long as the
    // connection lives.
    void xtouch_tls_name_the_room(void *room, const char *name);

    // The name of a room of TLS, or NULL when the room has no name.
    const char *xtouch_tls_name_of_the_room(void *room);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
