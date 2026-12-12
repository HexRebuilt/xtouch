// The source that a fetch of the spools of the user uses.
//
// The page of the setup has a field of the address of BambuBuddy and a field
// of its key. The rule of what a fetch does with them is here, away from the
// network, and the native test tries it without a device.

#include <cstdio>
#include <cstring>

#include "xtouch/materials_source.hpp"

static int checks = 0;
static int failures = 0;

static void check(bool condition, const char *what)
{
    checks++;

    if (!condition)
    {
        failures++;
        printf("  FAILED: %s\n", what);
    }
}

static void check_text(const char *got, const char *wanted, const char *what)
{
    checks++;

    if (strcmp(got, wanted) != 0)
    {
        failures++;
        printf("  FAILED: %s (got \"%s\", wanted \"%s\")\n", what, got, wanted);
    }
}

int main(void)
{
    printf("the source of a fetch of the spools\n");

    char url[128];
    char key[128];

    // The address that is written is the address of the fetch.
    xtouch_materials_source_for_fetch("https://new.example", "thekey",
                                      "https://old.example", "theoldkey",
                                      url, sizeof(url), key, sizeof(key));
    check_text(url, "https://new.example", "the address that is written is used");
    check_text(key, "thekey", "the key that is written is used");

    // An empty address is the address that the device knows.
    xtouch_materials_source_for_fetch("", "thekey",
                                      "https://old.example", "theoldkey",
                                      url, sizeof(url), key, sizeof(key));
    check_text(url, "https://old.example", "an empty address is the stored address");
    check_text(key, "thekey", "the key that is written is still used");

    // A null address is an empty address.
    xtouch_materials_source_for_fetch(NULL, NULL,
                                      "https://old.example", "theoldkey",
                                      url, sizeof(url), key, sizeof(key));
    check_text(url, "https://old.example", "a null address is the stored address");
    check_text(key, "theoldkey", "a null key is the stored key");

    // The key is a secret and is never shown in the page: an empty key is
    // always the key that the device knows.
    xtouch_materials_source_for_fetch("https://new.example", "",
                                      "https://old.example", "theoldkey",
                                      url, sizeof(url), key, sizeof(key));
    check_text(url, "https://new.example", "the address that is written is used");
    check_text(key, "theoldkey", "an empty key is the stored key");

    // Nothing at all: the fetch has no source and says so.
    xtouch_materials_source_for_fetch("", "", "", "",
                                      url, sizeof(url), key, sizeof(key));
    check_text(url, "", "no address at all is no address");
    check_text(key, "", "no key at all is no key");

    // A long address is cut and not written past the room.
    char smallUrl[16];
    char smallKey[8];
    xtouch_materials_source_for_fetch("https://a-very-long-address.example", "a-long-key",
                                      "", "",
                                      smallUrl, sizeof(smallUrl), smallKey, sizeof(smallKey));
    check(strlen(smallUrl) == 15, "a long address is cut to the room");
    check(strlen(smallKey) == 7, "a long key is cut to the room");

    // A room of nothing leaves the room alone.
    xtouch_materials_source_for_fetch("https://new.example", "thekey",
                                      "", "",
                                      url, 0, key, sizeof(key));
    check_text(key, "", "a room of nothing takes nothing");

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
