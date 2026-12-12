#ifndef _XLCD_CHECKS
#define _XLCD_CHECKS

// The testing of the sections of the page of the setup.
//
// Every section of the page can be tried on its own: the user asks the
// device to look at what he has written in that section, and the device says
// what it found. The user does not have to store the settings and wait for
// the device to fall over to know that something is not right.
//
// The test is made in the background: the server of BambuBuddy takes twenty
// seconds and more to answer, and the page of the setup must not be stuck
// while it waits.

#include <stdbool.h>

#include "provision_fields.h"

#ifdef __cplusplus
extern "C" {
#endif

// The sections of the page that can be tried.
#define XTOUCH_CHECK_NETWORK "network"
#define XTOUCH_CHECK_PRINTER "printer"
#define XTOUCH_CHECK_STATUS "status"
#define XTOUCH_CHECK_FILAMENT "filament"
#define XTOUCH_CHECK_UPDATES "updates"

// True when the name is the name of a section that can be tried.
bool xtouch_check_section_known(const char *section);

// Starts the test of a section.
//
// The fields are the ones the user has written: the test is about what is
// on the page, not about what the device has stored.
//
// Returns false when the test did not start: one test at a time, because the
// tests ask the network of the user and the network does not like being
// asked many things at once. The reason is in xtouch_check_problem(), and the
// page of the setup says it instead of waiting for an answer that will never
// come.
bool xtouch_check_start(const char *section, const XTouchFormFields &fields);

// Why the last test did not start.
//
// The words are there until the next test starts. An empty text means that
// the last test started.
const char *xtouch_check_problem(void);

// The state of the test of a section: idle, running or done.
//
// A section that has not been tried is idle: the page of the setup asks for
// the result of the test of its own section, and it never reads the result of
// another section.
int xtouch_check_state(const char *section);

// True when the test of a section found no problem.
bool xtouch_check_ok(const char *section);

// The words of the result of the test of a section, one line at a time.
int xtouch_check_count(const char *section);
const char *xtouch_check_line(const char *section, int index);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
