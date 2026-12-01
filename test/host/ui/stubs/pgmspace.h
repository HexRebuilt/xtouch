// The parts of the memory of the chip that the user interface needs, for the
// host.
//
// The device keeps strings in the flash and reads them through these
// functions. On the host everything is in the ordinary memory, so the
// functions read from it directly.

#ifndef _XLCD_HOST_PGMSPACE_H
#define _XLCD_HOST_PGMSPACE_H

#include <string.h>

#define PROGMEM
#define PSTR(text) (text)

#define pgm_read_byte(address) (*(const unsigned char *)(address))
#define pgm_read_word(address) (*(const unsigned short *)(address))
#define pgm_read_dword(address) (*(const unsigned int *)(address))
#define pgm_read_ptr(address) (*(void *const *)(address))

#define memcpy_P memcpy
#define memmove_P memmove
#define strcpy_P strcpy
#define strncpy_P strncpy
#define strcat_P strcat
#define strncat_P strncat
#define strcmp_P strcmp
#define strncmp_P strncmp
#define strstr_P strstr
#define strlen_P strlen
#define strcasecmp_P strcasecmp
#define strncasecmp_P strncasecmp
#define sprintf_P sprintf
#define snprintf_P snprintf
#define vsprintf_P vsprintf
#define vsnprintf_P vsnprintf

#endif
