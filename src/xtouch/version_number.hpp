#ifndef _XLCD_VERSION_NUMBER
#define _XLCD_VERSION_NUMBER

// The version of the software of the device.
//
// The build of the device takes it from version.json (scripts/version.py) and
// the build of the host takes it from the same file, so the page of the portal
// and the device always say the same number.
//
// A build that does not say which version it is says "0.0.0", and a build
// that says "0.0.0" is not the build that ships.
#ifndef XTOUCH_FIRMWARE_VERSION
#define XTOUCH_FIRMWARE_VERSION "0.0.0"
#endif

#endif
