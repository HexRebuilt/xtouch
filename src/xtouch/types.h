#ifndef _XLCD_TYPES
#define _XLCD_TYPES

#include <stdint.h>

#define XTOUCH_LCD_MIN_SLEEP_TIME 5

// Whether this build can update itself over the air. Only the build with
// two places for the program can: the other one has no place to put the
// new program in. The build decides; this is the answer for the builds
// that do not say.
#ifndef XTOUCH_OTA_SUPPORTED
#define XTOUCH_OTA_SUPPORTED 1
#endif

// AMS inventory limits. The 2.8 supports up to 4 AMS units with 4 trays each.
#define XTOUCH_AMS_MAX_UNITS 4
#define XTOUCH_AMS_MAX_TRAYS 4

// Room for the brand/profile name reported for a slot.
#define XTOUCH_AMS_TRAY_SUB_BRANDS_MAX 28

// Reserved ids of the external spool (the printer calls it the virtual tray).
// ams_id 255 is the main external spool, 254 the deputy one; both are sent
// with tray_id 254.
#define XTOUCH_AMS_EXTERNAL_MAIN_ID 255
#define XTOUCH_AMS_EXTERNAL_DEPUTY_ID 254
#define XTOUCH_AMS_EXTERNAL_TRAY_ID 254

#ifdef __cplusplus
extern "C"
{
#endif

    typedef struct XTouchAmsTrayStruct
    {
        int id;
        int ams_id;      // the unit the tray belongs to
        bool exist;
        bool is_bbl;
        int remain;      // filament remaining, percent
        char tray_type[12];       // "PLA", "PETG", "ABS", ...
        char tray_color[10];      // "RRGGBB" or "RRGGBBAA"
        char tray_info_idx[16];   // Bambu filament id, e.g. "GFL99"
        char tray_sub_brands[XTOUCH_AMS_TRAY_SUB_BRANDS_MAX]; // brand/profile name
        int nozzle_temp_min;
        int nozzle_temp_max;

        // Which fields the status actually reported, and which family of
        // status reported them. The values are private to the inventory
        // helpers.
        unsigned char known_fields;
        unsigned char inventory_kind;
    } XTouchAmsTray;

    typedef struct XTouchAmsUnitStruct
    {
        int id;
        bool exist;
        int humidity;
        float temp;
        XTouchAmsTray trays[XTOUCH_AMS_MAX_TRAYS];
    } XTouchAmsUnit;

    enum XTouchPrinterSeries {
        SERIES_X1 = 0,
        SERIES_P1P,
        SERIES_UNKNOWN,
    };

    struct XTouchPanelConfig
    {
        float xCalM;
        float yCalM;
        float xCalC;
        float yCalC;
    };

    enum XTouchPrintStatus
    {
        XTOUCH_PRINT_STATUS_IDLE,
        XTOUCH_PRINT_STATUS_RUNNING,
        XTOUCH_PRINT_STATUS_PAUSED,
        XTOUCH_PRINT_STATUS_FINISHED,
        XTOUCH_PRINT_STATUS_PREPARE,
        XTOUCH_PRINT_STATUS_FAILED,
    };

    enum XTouchPrintingSpeedLevel
    {
        XTOUCH_SPEED_LEVEL_INVALID = 0,
        XTOUCH_SPEED_LEVEL_SILENCE = 1,
        XTOUCH_SPEED_LEVEL_NORMAL = 2,
        XTOUCH_SPEED_LEVEL_RAPID = 3,
        XTOUCH_SPEED_LEVEL_RAMPAGE = 4,
        XTOUCH_SPEED_LEVEL_COUNT
    };

    enum XTouchAmsStatusMain
    {
        AMS_STATUS_MAIN_IDLE = 0x00,
        AMS_STATUS_MAIN_FILAMENT_CHANGE = 0x01,
        AMS_STATUS_MAIN_RFID_IDENTIFYING = 0x02,
        AMS_STATUS_MAIN_ASSIST = 0x03,
        AMS_STATUS_MAIN_CALIBRATION = 0x04,
        AMS_STATUS_MAIN_SELF_CHECK = 0x10,
        AMS_STATUS_MAIN_DEBUG = 0x20,
        AMS_STATUS_MAIN_UNKNOWN = 0xFF,
    };

    typedef struct BambuMQTTPayload
    {
        char print_type[32];
        int home_flag;
        int hw_switch_state;
        int mc_left_time;
        int mc_print_percent;
        int mc_print_sub_stage;
        int mc_print_stage;
        int mc_print_error_code;
        int mc_print_line_number;
        int print_error;
        char printer_type[32];
        char subtask_name[32];
        int current_layer;
        int total_layers;
        int print_status;
        int queue_number;
        int gcode_file_prepare_percent;
        char obj_subtask_id[32];
        char project_id_[32];
        char profile_id_[32];
        char subtask_id_[32];
        char gcode_file[128];
        int plate_index;
        char task_id[32];
        double bed_temper;
        double bed_target_temper;
        double frame_temp;
        double nozzle_temper;
        double nozzle_target_temper;
        double chamber_temper;
        int wifi_signal;
        int cooling_fan_speed;
        int big_fan1_speed;
        int big_fan2_speed;
        int printing_speed_lvl;
        int printing_speed_mag;
        bool chamberLed;
        float nozzle_diameter;
        bool camera_recording_when_printing;
        bool camera_timelapse;
        bool has_ipcam;

        // The bits of what the printer can do.
        //
        // The bit forty-nine says that the printer can skip the objects of
        // the plate. A printer that does not say anything about it is a
        // printer that says nothing about many things, and the device does
        // not hold the door shut on it because of that.
        unsigned long long print_fun;
        bool print_fun_known;

        long int ams_exist_bits;
        bool ams;
        int ams_status_sub;
        int ams_status_main;
        long int ams_version;
        bool ams_support_use_ams;
        int ams_rfid_status;
        int ams_humidity;
        int ams_user_setting_hold_count;
        bool ams_insert_flag;
        bool ams_power_on_flag;
        bool ams_calibrate_remain_flag;
        bool ams_support_virtual_tray;
        bool is_ams_need_update;
        long tray_exist_bits;
        long tray_is_bbl_bits;
        long tray_read_done_bits;
        long tray_reading_bits;
        int m_ams_id;   // local ams  : "0" ~ "3"
        int m_tray_id;  // local tray id : "0" ~ "3"
        int m_tray_now; // tray_now : "0" ~ "15" or "254", "255"
        int m_tray_tar; // tray_tar : "0" ~ "15" or "255"

        // Full AMS inventory: one entry per AMS unit, each holding its trays.
        // Populated from the "print"."ams"."ams" array of push_status.
        XTouchAmsUnit ams_units[XTOUCH_AMS_MAX_UNITS];
        int ams_unit_count;

        // External spool(s). The printer reports these in "vt_tray" with the
        // reserved ids 254 (deputy) and 255 (main).
        XTouchAmsTray vt_tray[2];
        int vt_tray_count;

    } XTouchBambuStatus;

    // Payload of an "ams_filament_setting" command. The UI fills it in and the
    // device layer turns it into the MQTT message.
    typedef struct XTouchAmsFilamentSettingStruct
    {
        int ams_id;  // 0-3 for a physical AMS, 254/255 for the external spool
        int slot_id; // slot inside the unit, always 0 for the external spool
        char tray_info_idx[16];
        char tray_id_name[28];
        char tray_type[12];
        char tray_color[10];
        char setting_id[16];
        int nozzle_temp_min;
        int nozzle_temp_max;
    } XTouchAmsFilamentSetting;

    extern XTouchAmsFilamentSetting xTouchAmsFilamentSetting;

    // Slot a load/unload command applies to.
    typedef struct XTouchAmsSlotTargetStruct
    {
        int ams_id;
        int slot_id;
    } XTouchAmsSlotTarget;

    extern XTouchAmsSlotTarget xTouchAmsSlotTarget;

    extern XTouchBambuStatus bambuStatus;

    enum XTouchControlAxis
    {
        ControlAxisXY,
        ControlAxisZ,
    };

    typedef struct XTouchControlModeStruct
    {
        int inc;
        int axis;
        int target_bed_temper;
        int target_nozzle_temper;
    } XtouchControlMode;

    extern XtouchControlMode controlMode;

    typedef struct XTouchTouchConfigStruct
    {
        bool xTouchAuxFanEnabled;
        bool xTouchChamberFanEnabled;
        bool xTouchChamberSensorEnabled;
        int8_t xTouchChamberSensorReadingDiff;
        bool xTouchOTAEnabled;
        bool xTouchTFTFlip;
        bool xTouchTFTInvert;
        char xTouchHost[64];
        char xTouchAccessCode[9];
        char xTouchSerialNumber[16];
        char xTouchPrinterModel[32];
        char xTouchPrinterName[32];
        // The place where the device looks for the update of itself. It is
        // the place of the page that flashes the device, so the device and
        // the page are served from the same place.
        char xTouchOtaUrl[128];
        // Bambuddy instance used for the material library and, later, for the
        // printer status. Defaults to the mDNS name of a local instance.
        char xTouchBambuddyUrl[64];
        char xTouchBambuddyApiKey[64];

        // The account of the user in the Bambu Cloud. The account gives the
        // printers of the user, the code of the printer and the filaments of
        // the user, so the device can be paired without typing the code of
        // the printer by hand.
        char xTouchCloudRegion[8];
        char xTouchCloudEmail[48];
        char xTouchCloudPassword[48];

        // Status source and its credentials.
        int xTouchDataSource;
        char xTouchBrokerHost[64];
        int xTouchBrokerPort;
        char xTouchBrokerUser[32];
        char xTouchBrokerPassword[32];
        char xTouchTopicPrefix[24];
        char xTouchRemoteSerial[24];
        // The exact topic to subscribe to. It overrides the Bambuddy default
        // ("<prefix>/printers/<serial>/status"), which is what a Home
        // Assistant feed needs, because its layout is the user's own.
        char xTouchStatusTopic[96];
        // How many AMS units the printer has. It is remembered, so the editor
        // of the AMS is not empty when the printer is asleep or when the
        // status comes from somewhere else than the printer itself.
        int xTouchAmsUnits;
        int xTouchBacklightLevel;
        int xTouchTFTOFFValue;
        bool xTouchWakeOnPrint;
        int currentScreenIndex;
    } XTouchConfig;

    extern XTouchConfig xTouchConfig;

    // Where the printer status comes from. Commands always go to the printer
    // itself, over its own MQTT connection.
    enum XTouchDataSource
    {
        XTOUCH_DATASOURCE_PRINTER = 0, // the printer's own MQTT (LAN mode)
        XTOUCH_DATASOURCE_BAMBUDDY_MQTT = 1,
        XTOUCH_DATASOURCE_BAMBUDDY_REST = 2,
        XTOUCH_DATASOURCE_HA_MQTT = 3,
        XTOUCH_DATASOURCE_BAMBU_CLOUD = 4, // the cloud of Bambu, through the account
    };

    /* HMS */

    enum ModuleID
    {
        MODULE_UKNOWN = 0x00,
        MODULE_01 = 0x01,
        MODULE_02 = 0x02,
        MODULE_MC = 0x03,
        MODULE_04 = 0x04,
        MODULE_MAINBOARD = 0x05,
        MODULE_06 = 0x06,
        MODULE_AMS = 0x07,
        MODULE_TH = 0x08,
        MODULE_09 = 0x09,
        MODULE_10 = 0x0A,
        MODULE_11 = 0x0B,
        MODULE_XCAM = 0x0C,
        MODULE_13 = 0x0D,
        MODULE_14 = 0x0E,
        MODULE_15 = 0x0F,
        MODULE_MAX = 0x10
    };

    enum HMSMessageLevel
    {
        HMS_UNKNOWN = 0,
        HMS_FATAL = 1,
        HMS_SERIOUS = 2,
        HMS_COMMON = 3,
        HMS_INFO = 4,
        HMS_MSG_LEVEL_MAX,
    };

    typedef struct
    {
        int module_id;
        unsigned module_num;
        unsigned part_id;
        unsigned reserved;
        int msg_level;
        int msg_code;
    } HMSItem;

    typedef struct
    {
        char subtask_id[32];
        int print_error;
    } ClearErrorMessage;

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif