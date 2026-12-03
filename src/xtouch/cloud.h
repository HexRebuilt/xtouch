#ifndef _XLCD_CLOUD
#define _XLCD_CLOUD

// The Bambu Cloud.
//
// The device can be paired with a printer through the account of the user,
// without typing the code of the printer by hand. The account also knows the
// filaments of the user, so the picker of the material can offer the spools
// that are really on the shelf.
//
// The places of the cloud depend on the region of the account: the accounts
// of China live on another address than the others.
//
// The module has two halves:
//
//   cloud.h        this file: what the rest of the firmware talks to
//   cloud_core.hpp the parts that need no network: the places of the cloud,
//                  what its answers look like and how they are read
//
// The second half is free of Arduino and of the network, so the native test
// can check it on the host.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

// The regions of the cloud.
#define XTOUCH_CLOUD_REGION_WORLD 0
#define XTOUCH_CLOUD_REGION_CHINA 1

// The token of the account. It is the password of the connection to the
// cloud of the printers, so it never goes into a log.
#define XTOUCH_CLOUD_TOKEN_MAX 768
#define XTOUCH_CLOUD_USER_MAX 32

// The printers of the account.
#define XTOUCH_CLOUD_DEVICE_MAX 8
#define XTOUCH_CLOUD_DEVICE_ID_MAX 16
#define XTOUCH_CLOUD_DEVICE_NAME_MAX 24
#define XTOUCH_CLOUD_DEVICE_MODEL_MAX 24
#define XTOUCH_CLOUD_ACCESS_CODE_MAX 9

typedef struct XTouchCloudDeviceStruct
{
    char id[XTOUCH_CLOUD_DEVICE_ID_MAX];         // the serial of the printer
    char name[XTOUCH_CLOUD_DEVICE_NAME_MAX];     // the name the user gave it
    char model[XTOUCH_CLOUD_DEVICE_MODEL_MAX];   // "X1 Carbon", "P1S", ...
    char accessCode[XTOUCH_CLOUD_ACCESS_CODE_MAX]; // the code of the printer
    bool online;
} XTouchCloudDevice;

// Why the last sign in did not work.
typedef enum XTouchCloudError
{
    XTOUCH_CLOUD_ERROR_NONE = 0,
    XTOUCH_CLOUD_ERROR_NO_ACCOUNT,   // no account is set up
    XTOUCH_CLOUD_ERROR_WRONG_PASSWORD,
    XTOUCH_CLOUD_ERROR_CODE_NEEDED,   // the account wants a code by mail
    XTOUCH_CLOUD_ERROR_TFA_NEEDED,    // the account wants a second factor
    XTOUCH_CLOUD_ERROR_NO_NETWORK,
    XTOUCH_CLOUD_ERROR_REFUSED,       // the cloud refused the request
} XTouchCloudError;

// Signs in with the account of the device and keeps the token. Returns true
// when the cloud gave a token.
bool xtouch_cloud_sign_in(void);

// True when the device has a token.
bool xtouch_cloud_signed_in(void);

// The name of the user of the account.
const char *xtouch_cloud_username(void);

// The place where the printer of a cloud account listens for commands.
//
// A printer that is watched through the cloud is reached through the broker
// of the cloud, because that is where the printer itself is. A printer on the
// network of the user is reached on its own address.
const char *xtouch_cloud_printer_host(void);

// The token of the account.
const char *xtouch_cloud_token(void);

// Throws the token of the account away, so the device signs in again the
// next time it needs one.
void xtouch_cloud_sign_out(void);

// Why the last sign in did not work.
XTouchCloudError xtouch_cloud_error(void);

// The printers of the account. Returns the number of printers found, or a
// negative value when the cloud could not be asked.
int xtouch_cloud_devices(XTouchCloudDevice *out, int max);

// Puts the filaments of the account into the material library. Returns the
// number of filaments added.
int xtouch_cloud_filaments(void);

// The printer the device is paired with. The pair is remembered on the disk
// of the device, so the device does not have to ask the cloud again for it.
bool xtouch_cloud_paired(void);
const char *xtouch_cloud_paired_id(void);
const char *xtouch_cloud_paired_name(void);
bool xtouch_cloud_pair(const XTouchCloudDevice *device);
void xtouch_cloud_unpair(void);

// Puts the printer of the pair back into the configuration of the device.
//
// The pair is remembered on the disk of the device, so the device knows its
// printer again after a restart, even when the account has more than one
// printer and the user does not choose one again. The code of the printer is
// a secret: it comes from the store of the secrets.
//
// Returns true when the device watches the printer of the pair.
bool xtouch_cloud_restore_pair(void);

// Whether the user has asked the device to forget the printer of the
// account. The account stays, so the user can pair again later, but the
// device does not pick a printer of the account by itself any more.
bool xtouch_cloud_unpaired(void);

// The printers of the account, as they were kept the last time the device
// asked the cloud. The portal offers them, so the user can choose the
// printer the device watches. Returns the number of printers found.
int xtouch_cloud_cached_devices(XTouchCloudDevice *out, int max);

// Finds one printer of the account by its serial.
bool xtouch_cloud_find_device(const char *id, XTouchCloudDevice *out);

// Puts the device in the state the account of the user asks for: it signs in,
// keeps the printers of the account and pairs with them when there is only
// one. Returns true when the account was used.
bool xtouch_cloud_setup(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
