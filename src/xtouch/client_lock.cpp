// The lock of the connection to the printer.
//
// The lock is here, away from the MQTT, because the questions of the device
// to the internet need it too: the handshake of TLS wants two pieces of
// sixteen kilobytes in one piece each, and the memory of the chip does not
// have them twice.

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "client_lock.h"

static SemaphoreHandle_t xtouchClientLock = NULL;

// The lock of the connection with the printer.
//
// The lock of the room of the chip keeps the handshakes of TLS out of each
// other's way, and the lock of the connection keeps the two tasks that use
// the connection out of each other's way. The two of them are not the same
// lock: the reading of the messages of the printer does not want the room of
// the chip, and it must go on while the page of the setup holds the room.
static SemaphoreHandle_t xtouchPrinterClientLock = NULL;

// The functions that put the connection with the printer on hold.
//
// The lock itself does not know the printer: the connection with the printer
// lives in the file of the MQTT, and the questions of the device to the
// internet live in other files. The two of them talk through these two
// functions, which the file of the MQTT gives to the lock when the device
// starts.
static xtouch_printer_hold_fn xtouchPrinterHold = NULL;
static xtouch_printer_resume_fn xtouchPrinterResume = NULL;

// The number of holds on the connection with the printer.
//
// The connection is on hold while a question to the internet is made: the
// room of the connection of the printer is wanted by the question, and the
// two of them do not fit in the memory of the chip at the same time.
//
// The hold is counted, and not a yes or a no, because a question can be made
// inside another question: the reading of the plate of the objects asks the
// instance of BambuBuddy twice, and the printer must not be given back in the
// middle of the two questions. The device found it the hard way: the
// connection of the printer then came and went every thirty seconds, and the
// page of the setup did not come at all.
static int xtouchPrinterHeld = 0;

// Makes the lock.
//
// The lock is made in the first moments of the device, before the scheduler
// of the system starts: the memory of the chip is in one piece there, and
// the lock itself wants a piece of it.
void xtouch_client_lock_make(void)
{
    if (xtouchClientLock == NULL)
    {
        xtouchClientLock = xSemaphoreCreateRecursiveMutex();

        if (xtouchClientLock == NULL)
        {
            Serial.println(F("[XTouch][Lock] The lock of the connection could not be made"));
        }
    }

    if (xtouchPrinterClientLock == NULL)
    {
        xtouchPrinterClientLock = xSemaphoreCreateRecursiveMutex();

        if (xtouchPrinterClientLock == NULL)
        {
            Serial.println(F("[XTouch][Lock] The lock of the printer could not be made"));
        }
    }
}

// Takes the lock of the connection with the printer without waiting.
//
// Returns true when the lock was taken.
bool xtouch_printer_client_lock_try(void)
{
    if (xtouchPrinterClientLock == NULL)
    {
        return true;
    }

    return xSemaphoreTakeRecursive(xtouchPrinterClientLock, 0) == pdTRUE;
}

// Takes the lock of the connection with the printer and waits for it, but not
// longer than the time given.
//
// Returns true when the lock was taken.
bool xtouch_printer_client_lock_wait_for(uint32_t milliseconds)
{
    if (xtouchPrinterClientLock == NULL)
    {
        return true;
    }

    TickType_t ticks = milliseconds / portTICK_PERIOD_MS;

    if (ticks == 0)
    {
        ticks = 1;
    }

    return xSemaphoreTakeRecursive(xtouchPrinterClientLock, ticks) == pdTRUE;
}

// Gives the lock of the connection with the printer back.
void xtouch_printer_client_lock_give(void)
{
    if (xtouchPrinterClientLock != NULL)
    {
        xSemaphoreGiveRecursive(xtouchPrinterClientLock);
    }
}

// Takes the lock without waiting.
//
// The task of the user interface does not wait for the lock: when the task
// of the try is at the printer, the messages of the printer wait for a
// moment and the screen keeps answering.
//
// The lock can be taken again by the task that has it: the task of the try
// makes the connection and then sends the commands of the start through the
// same connection, and that must not wait for itself.
//
// Returns true when the lock was taken.
bool xtouch_client_lock_try(void)
{
    if (xtouchClientLock == NULL)
    {
        return true;
    }

    return xSemaphoreTakeRecursive(xtouchClientLock, 0) == pdTRUE;
}

// Gives the lock of the connection to the printer back.
void xtouch_client_lock_give(void)
{
    if (xtouchClientLock != NULL)
    {
        xSemaphoreGiveRecursive(xtouchClientLock);
    }
}

// Takes the lock of the connection to the printer and waits for it.
//
// Only the tasks that ask the network of the user wait: the connection
// itself is made there, and nothing else may touch the connection while it
// is made.
void xtouch_client_lock_wait(void)
{
    if (xtouchClientLock != NULL)
    {
        xSemaphoreTakeRecursive(xtouchClientLock, portMAX_DELAY);
    }
}

// Takes the lock of the connection to the printer and waits for it, but not
// longer than the time given.
//
// The page of the setup must always answer: the connection with the printer
// holds the lock while it makes its handshake, and a handshake to a printer
// that is not there takes seconds. A browser that waits for ever for the
// page thinks that the device is broken.
//
// Returns true when the lock was taken.
bool xtouch_client_lock_wait_for(uint32_t milliseconds)
{
    if (xtouchClientLock == NULL)
    {
        return true;
    }

    TickType_t ticks = milliseconds / portTICK_PERIOD_MS;

    if (ticks == 0)
    {
        ticks = 1;
    }

    return xSemaphoreTakeRecursive(xtouchClientLock, ticks) == pdTRUE;
}

// Gives the lock the functions that put the connection with the printer on
// hold.
void xtouch_client_lock_set_printer_hold(xtouch_printer_hold_fn hold,
                                         xtouch_printer_resume_fn resume)
{
    xtouchPrinterHold = hold;
    xtouchPrinterResume = resume;
}

// Puts the connection with the printer on hold.
//
// The room of the connection of the printer is wanted by a question to the
// internet, and the two of them do not fit in the memory of the chip at the
// same time: the question is told that there is no room for it, and the
// device says that BambuBuddy did not answer.
//
// The connection is therefore closed while the question is made, and made
// again after it.
//
// The hold is counted: a question that is made inside another question adds
// one to the count and does not close the connection again, and the connection
// is given back when the last one gives it back.
void xtouch_client_lock_hold_printer(void)
{
    if (xtouchPrinterHeld > 0)
    {
        // The connection is already on hold: there is nothing to do.
        xtouchPrinterHeld++;

        return;
    }

    if (xtouchPrinterHold == NULL)
    {
        return;
    }

    xtouchPrinterHold();

    xtouchPrinterHeld = 1;
}

// Gives the connection with the printer back.
//
// The connection is made again in the background when the last hold is given
// back: the try takes seconds, and the screen of the device must go on being
// drawn while it is made.
void xtouch_client_lock_resume_printer(void)
{
    if (xtouchPrinterHeld <= 0)
    {
        return;
    }

    xtouchPrinterHeld--;

    if (xtouchPrinterHeld > 0)
    {
        // Another question is still being made: the connection stays on hold.
        return;
    }

    if (xtouchPrinterResume != NULL)
    {
        xtouchPrinterResume();
    }
}
