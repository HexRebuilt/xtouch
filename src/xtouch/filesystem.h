#ifndef _XLCD_SD
#define _XLCD_SD

#include "FS.h"
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <Arduino.h>
#include "debug.h"

inline bool xtouch_filesystem_exist(fs::FS &fs, const char *path)
{
    return fs.exists(path);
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
    File file = fs.open(path, "a");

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
    File configFile = fs.open(filename, FILE_WRITE);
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