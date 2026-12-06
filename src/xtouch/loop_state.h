#ifndef _XLCD_LOOP_STATE
#define _XLCD_LOOP_STATE

#include <Arduino.h>

// The place the device is at, and the number of times it has been there.
//
// The numbers are here so the trace can say where the device was when the
// connection of the printer was being made: the handshake of TLS takes
// seconds, and the screen has to go on being drawn all that time.
//
// The stage says where the device is:
//   1 — the timers of the screen
//   2 — the tasks of the screen
//   3 — the connection of the printer
//   4 — the other sources of the status
//   5 — the page of the setup
//   0 — the device is going round again
extern volatile uint32_t xtouch_loop_stage;
extern volatile uint32_t xtouch_loop_beats;

#endif
