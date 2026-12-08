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

    // The object with the number that is given, or NULL when there is none.
    const XTouchPrintObject *xtouch_objects_get(int index);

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
