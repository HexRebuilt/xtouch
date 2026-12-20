#ifndef _XLCD_SD
#define _XLCD_SD

#include "FS.h"
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <Arduino.h>
#include <string.h>
#include "debug.h"

inline bool xtouch_filesystem_exist(fs::FS &fs, const char *path)
{
    return fs.exists(path);
}

// Makes sure that the folder of a file is there.
//
// The core of the chip makes the folder of a file when the file is asked for
// and is not there yet, but the call that makes the folder fails when the
// folder is already there: the file is then never made, and the device keeps
// the file it had. The folder is therefore made here, before the file is
// asked for.
//
// The file is then asked for without the making of the folder: the core
// makes the file itself when it is asked for it in that way, and the folder
// is already there.
inline void xtouch_filesystem_make_folder(fs::FS &fs, const char *path)
{
    if (path == NULL)
    {
        return;
    }

    const char *slash = strrchr(path, '/');

    // A file at the root of the file system has no folder.
    if (slash == NULL || slash == path)
    {
        return;
    }

    char folder[64];
    size_t length = (size_t)(slash - path);

    if (length >= sizeof(folder))
    {
        return;
    }

    memcpy(folder, path, length);
    folder[length] = '\0';

    if (!fs.exists(folder))
    {
        fs.mkdir(folder);
    }
}

// Makes sure that a file of the device is there, with a document in it.
//
// The core of the chip complains in its log when it is asked for a file that
// is not there, and a file that the device expects but that was never written
// is not a mistake: it is a file that is empty. This writes an empty document
// in it, so the core does not complain and the reader of the file finds what
// it expects.
//
// The file is opened in the mode that adds to it and never cuts it, so a file
// that is already there is left alone.
inline void xtouch_filesystem_make_file(fs::FS &fs, const char *path, const char *content)
{
    xtouch_filesystem_make_folder(fs, path);

    File file = fs.open(path, "a", false);

    if (!file)
    {
        return;
    }

    // A file that was just made is empty. A file that was already there has
    // its own content, and that content is the right one.
    if (file.size() == 0 && content != NULL)
    {
        file.print(content);
    }

    file.close();
}

inline File xtouch_filesystem_open(fs::FS &fs, const char *path)
{
    return fs.open(path);
}

// Opens a file for reading, and says nothing when the file is not there.
//
// The core of the chip complains in its log when it is asked for a file that
// is not there. A file that the device expects but that is not there yet is
// not a mistake: it is a file that the user has not given. The file is
// therefore looked for before it is opened.
inline File xtouch_filesystem_open_read(fs::FS &fs, const char *path)
{
    if (path == NULL || !fs.exists(path))
    {
        return File();
    }

    return fs.open(path);
}

inline bool xtouch_filesystem_deleteFile(fs::FS &fs, const char *path)
{
    return fs.remove(path);
}

inline bool xtouch_filesystem_mkdir(fs::FS &fs, const char *path)
{
    if (!fs.exists(path))
    {
        return fs.mkdir(path);
    }
    return true;
}

inline bool xtouch_filesystem_rmdir(fs::FS &fs, const char *path)
{
    return fs.rmdir(path);
}

inline void xtouch_filesystem_writeJson(fs::FS &fs, const char *filename, DynamicJsonDocument json, bool defaultsToArray = false, int size = 1024)
{
    ConsoleDebug.print(F("[XTouch][SD] Writting JSON file: "));
    ConsoleDebug.println(filename);

    // The folder of the file is made here and the file is asked for without
    // the making of the folder: the core of the chip makes the file itself
    // in that way, and the folder is already there.
    xtouch_filesystem_make_folder(fs, filename);

    File configFile = fs.open(filename, FILE_WRITE, false);
    if (!configFile)
    {
        // The measure of the device says the open fails now and then right
        // after the store of the secrets is written: the flash of the chip is
        // busy with one write while the other asks for it. A moment of
        // patience and a second ask: the file is kept, and the settings of
        // the user do not go away with a busy flash.
        delay(150);
        configFile = fs.open(filename, FILE_WRITE, false);
    }
    if (!configFile)
    {
        ConsoleError.print(F("[XTouch][SD] Failed to write json file: "));
        ConsoleError.println(filename);
        return;
    }

    serializeJson(json, configFile);
    configFile.close();
}

inline DynamicJsonDocument xtouch_filesystem_readJson(fs::FS &fs, const char *filename, bool defaultsToArray = false, int size = 1024)
{
    ConsoleDebug.print(F("[XTouch][SD] Reading JSON file: "));
    ConsoleDebug.println(filename);
    DynamicJsonDocument doc(size); // Adjust the size as needed

    if (!fs.exists(filename))
    {
        ConsoleError.print(F("[XTouch][SD] Error Reading JSON File: "));
        ConsoleError.println(filename);
        if (defaultsToArray)
        {
            return doc.createNestedArray();
        }
        else
        {
            return doc;
        }
    }

    File configFile = fs.open(filename);
    DeserializationError error = deserializeJson(doc, configFile);

    if (error)
    {
        ConsoleError.print(F("[XTouch][SD] Error Parsing JSON File: "));
        ConsoleError.println(filename);
    }

    configFile.close();
    return doc;
}

#endif