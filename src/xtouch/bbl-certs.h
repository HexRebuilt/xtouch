#ifndef _XLCD_CERRTS
#define _XLCD_CERRTS

// The certificates the device trusts.
//
// The certificates of the cloud of Bambu are used for the account of the
// user and for the place where the printers talk. The certificate of the
// project is used for the updates of the device.
//
// The certificates themselves are in bbl_certs.cpp, so a file that needs one
// of them does not carry a copy of it.

extern const char *api_bambulab_com_CA;
extern const char *api_bambulab_cn_CA;
extern const char *us_mqtt_bambulab_com;
extern const char *cn_mqtt_bambulab_com;
extern const char *xperiments_in;

#endif
