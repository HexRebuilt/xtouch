#ifndef _XLCD_OBJECTS_H
#define _XLCD_OBJECTS_H

#include <stdbool.h>

// The objects of the plate of the running print.
//
// The printer does not tell the device which objects are on the plate: the
// list lives in the file of the sliced print, and the file is too big for
// the device to read it. The list therefore comes from the place that keeps
// the file - Bambuddy - while the command that skips an object goes to the
// printer itself, over its own MQTT connection.
//
// The ids are the ones the printer knows the objects by: the "identify_id"
// of the sliced file. The x and the y are the middle of the object, in
// millimetres from the front left corner of the plate.

// The most objects that can be on one plate.
//
// The printer does not skip more than sixty-four objects on a plate, and the
// studio that slices the file refuses a plate with more.
#define XTOUCH_OBJECTS_MAX 64

// The name of an object of the plate.
#define XTOUCH_OBJECT_NAME_MAX 24

#ifdef __cplusplus
extern "C" {
#endif

    typedef struct XTouchPrintObjectStruct
    {
        int id;                          // the id the printer knows the object by
        char name[XTOUCH_OBJECT_NAME_MAX];
        float x;                         // the middle of the object, in millimetres
        float y;
        bool placed;                     // false when the printer did not say where it is
        bool skipped;                    // the printer says it is skipped
    } XTouchPrintObject;

    // The number of objects the device knows.
    int xtouch_objects_count(void);

    // The object with the number that is given.
    //
    // The object is copied into the place of the caller: the list of the
    // objects is read in the task of the user interface and is written in the
    // task that reads the plate, and a pointer into that list would point at
    // memory that is not there any more.
    //
    // Returns false when there is no object with that number.
    bool xtouch_objects_get(int index, XTouchPrintObject *out);

    // True when the printer says the object is skipped.
    bool xtouch_objects_skipped(int id);

    // The width and the height of the plate of the printer, in millimetres.
    //
    // The plate is the one of the printer of the user; a printer that is not
    // known has the plate of the X1, which is the one of most of them.
    void xtouch_objects_bed(float *width, float *height);

    // True when the printer is printing.
    bool xtouch_objects_printing(void);

    // True when the printer can skip the objects of the plate.
    //
    // A plate with one object on it cannot be skipped: the print would end
    // at once. A plate with more objects than the printer can skip cannot
    // be skipped either. The bit forty-nine of what the printer says it can
    // do is the last word on it, but only when the printer says anything at
    // all about it.
    bool xtouch_objects_can_skip(void);

    // Asks Bambuddy for the objects of the running print.
    //
    // The reload asks Bambuddy to read the file of the printer again, which
    // takes a long time; the ordinary call reads the list Bambuddy already
    // has.
    //
    // Returns the number of objects, or -1 when the list could not be read.
    int xtouch_objects_fetch(bool reload);

    // Asks Bambuddy for the objects of the running print, in the background.
    //
    // The question takes seconds, and the screen of the device must go on
    // being drawn while it waits. The question is left for the task of the
    // portal, which reads the plate; the panel is told when the answer is
    // there.
    void xtouch_objects_fetch_async(bool reload);

    // Takes the question that is wanted.
    //
    // The task of the portal asks this before it waits for a browser, and it
    // reads the plate when the answer is yes. The question is taken once.
    //
    // The answer says whether the question is wanted, and the reload says
    // whether the file of the printer is to be read again.
    bool xtouch_objects_take_the_work(bool *reload);

    // Reads the plate and leaves the answer for the panel.
    //
    // The question is made by the task of the portal: the handshake of TLS to
    // the instance of BambuBuddy needs a stack of twelve kilobytes, and the
    // task of the portal has one.
    void xtouch_objects_read_the_plate(bool reload);

    // The answer of the plate that came in the background.
    //
    // Returns the number of objects, -1 when the list could not be read, and
    // XTOUCH_OBJECTS_FETCH_NONE when no answer has come yet. The answer is
    // taken: the next call says that nothing has come until the next answer.
    int xtouch_objects_fetch_result(void);

    // True while the plate is being read.
    bool xtouch_objects_fetching(void);

    // The value that says that no answer has come yet.
    #define XTOUCH_OBJECTS_FETCH_NONE (-2)

    // The value that says that the device had no room for the plate.
    //
    // It is not the same as "BambuBuddy did not answer": the instance was
    // never asked, and the panel has to say that the device was the one that
    // could not do it.
    #define XTOUCH_OBJECTS_FETCH_NO_ROOM (-3)

    // The value that says that the plate is wanted and not read yet.
    //
    // It is a mark in the answer of the plate, so that the memory of the
    // program does not grow: the memory of the program must not move, or the
    // radio of the chip breaks the memory of the chip in another way.
    #define XTOUCH_OBJECTS_WANTED (-4)

    // The value that says that the plate is wanted and that the file of the
    // printer is to be read again.
    #define XTOUCH_OBJECTS_WANTED_RELOAD (-5)

    // Gives the memory of the objects back.
    void xtouch_objects_free(void);

    // The printer says which objects are skipped.
    //
    // The list is the whole list: the printer replaces it every time, so an
    // object that is not in it any more is not skipped any more.
    void xtouch_objects_report_skipped(const int *ids, int count);

    // The selection of the user: the objects that are to be skipped.
    void xtouch_objects_select(int index, bool on);
    void xtouch_objects_clear_selection(void);
    bool xtouch_objects_selected(int index);

    // The ids of the objects that are chosen.
    //
    // Returns the number of ids that were written.
    int xtouch_objects_selection(int *out, int room);

    // What happened to the command of the skip.
    //
    // The command goes out to the printer over its own MQTT connection, and
    // that connection can be down. The panel tells the user what really
    // happened, so it has to be told.
    typedef void (*XTouchSkipResultCallback)(bool wentOut);

    // The call that is made when the command of the skip has gone out, or
    // has not gone out.
    //
    // The call is made in the task of the user interface, so it may touch
    // the objects of the panel.
    void xtouch_objects_on_skip_result(XTouchSkipResultCallback callback);

    // Says what happened to the command of the skip.
    void xtouch_objects_report_skip_result(bool wentOut);

    // The answer of a command that goes out late.
    //
    // The command may go out through the API of BambuBuddy, and the answer
    // of the server takes twenty seconds and more. The objects of the panel
    // may only be touched by the task that draws the screen, so the answer
    // is left here and the panel takes it when it is drawn again.
    //
    // This call is made in the task of the source of the status, so it may
    // not touch the screen.
    void xtouch_objects_set_skip_result_late(bool wentOut);

    // Takes the answer that came late.
    //
    // Returns true when there was an answer to take. The answer is taken
    // once: the panel says it and forgets it.
    bool xtouch_objects_take_skip_result_late(bool *wentOut);

    // The call that is made when the printer says something new about the
    // objects of the plate.
    //
    // The panel shows what the printer says, so it has to be told when the
    // printer says something new. The call is made in the task of the user
    // interface, so it may touch the objects of the panel.
    typedef void (*XTouchObjectsChangedCallback)(void);
    void xtouch_objects_on_changed(XTouchObjectsChangedCallback callback);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
