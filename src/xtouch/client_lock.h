#ifndef _XLCD_CLIENT_LOCK
#define _XLCD_CLIENT_LOCK

// The lock of the connection to the printer.
//
// The connection of the printer and the questions of the device to the
// internet both want a great deal of memory at the same time: the handshake
// of TLS wants two pieces of sixteen kilobytes in one piece each, and the
// memory of the chip is not that big. The two of them must not be at it at
// the same time, or one of them is told that there is no room.
//
// The lock is made in the first moments of the device, before the scheduler
// of the system starts: the memory of the chip is in one piece there, and
// the lock itself wants a piece.
//
// The lock can be taken again by the task that has it: the task of the try
// makes the connection and then sends the commands of the start through the
// same connection, and that must not wait for itself.

#ifdef __cplusplus
extern "C" {
#endif

    // The functions that put the connection with the printer on hold.
    //
    // The connection with the printer is made in the task of the user
    // interface and in the task of the try, and the questions to the
    // internet are made in the tasks of the sources. The two of them are in
    // different files, so the task of the user interface gives these
    // functions to the lock when the device starts.
    typedef bool (*xtouch_printer_hold_fn)(void);
    typedef void (*xtouch_printer_resume_fn)(void);

    // Makes the lock. Safe to call more than once.
    void xtouch_client_lock_make(void);

    // Takes the lock without waiting.
    //
    // The task of the user interface does not wait for the lock: when the
    // task of the try is at the printer, the messages of the printer wait for
    // a moment and the screen keeps answering.
    //
    // Returns true when the lock was taken.
    bool xtouch_client_lock_try(void);

    // Takes the lock and waits for it.
    //
    // Only the tasks that ask the network of the user wait: the connection
    // itself is made there, and nothing else may touch the connection while
    // it is made.
    void xtouch_client_lock_wait(void);

    // Takes the lock and waits for it, but not longer than the time given.
    //
    // The page of the setup and the connection with the printer both want
    // the room of the chip. The page must not wait for ever: the connection
    // with the printer keeps the lock while it makes its handshake, and a
    // handshake to a printer that is not there takes its whole time. The
    // browser is told to come back a moment later instead of hanging there.
    //
    // Returns true when the lock was taken.
    bool xtouch_client_lock_wait_for(uint32_t milliseconds);

    // Gives the lock back.
    void xtouch_client_lock_give(void);

    // Takes the lock of the connection with the printer without waiting.
    //
    // The lock of the connection with the printer is not the lock of the room
    // of the chip. The two of them keep two different things apart:
    //
    // - the lock of the room of the chip is wanted by the handshakes of TLS:
    //   the connection with the printer, the questions to the internet and the
    //   browser of the page of the setup. They want a great deal of memory at
    //   the same time, and the memory of the chip does not have it.
    //
    // - the lock of the connection with the printer is wanted by the two
    //   tasks that use the connection: the task of the user interface reads
    //   the messages of the printer, and the task of the try makes the
    //   connection itself.
    //
    // The reading of the messages of the printer does not want the room of
    // the chip, and it must not wait for it. A page of the setup that holds
    // the room of the chip while the browser makes its handshake would stop
    // the printer from talking, and a printer that does not talk closes its
    // window: the page that is on its way then finds no room for its own
    // messages, and the printer is silent for as long as the page is there.
    //
    // Returns true when the lock was taken.
    bool xtouch_printer_client_lock_try(void);

    // Takes the lock of the connection with the printer and waits for it, but
    // not longer than the time given.
    //
    // Returns true when the lock was taken.
    bool xtouch_printer_client_lock_wait_for(uint32_t milliseconds);

    // Gives the lock of the connection with the printer back.
    void xtouch_printer_client_lock_give(void);

    // Gives the functions that put the connection with the printer on hold.
    //
    // The task of the user interface calls this when the device starts.
    void xtouch_client_lock_set_printer_hold(xtouch_printer_hold_fn hold,
                                             xtouch_printer_resume_fn resume);

    // Puts the connection with the printer on hold.
    //
    // The room of the chip is wanted by a question to the internet, and the
    // question cannot be made while the connection with the printer holds the
    // room of the handshake of TLS. The connection is closed and made again
    // after the question.
    //
    // The hold is counted, and not a yes or a no.
    //
    // A question that is made inside another question must not give the
    // printer back in the middle of the outer one: the connection would be
    // made again while the outer question is still asking, and the two of them
    // fight for the room of the chip. The device found it the hard way: the
    // reading of the plate of the objects asks the instance of BambuBuddy
    // twice - once for the list of the printers and once for the objects -
    // and the printer was made again in the middle of the two questions. The
    // connection of the printer then came and went every thirty seconds, and
    // the page of the setup did not come at all.
    //
    // Every hold adds one to the count, and every give takes one away. The
    // connection is given back when the last one gives it back.
    void xtouch_client_lock_hold_printer(void);

    // Gives the connection with the printer back.
    //
    // The connection is made again in the background when the last hold is
    // given back: the try takes seconds, and the screen of the device must go
    // on being drawn while it is made.
    void xtouch_client_lock_resume_printer(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
