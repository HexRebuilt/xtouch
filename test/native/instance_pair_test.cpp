// The address of the instance of BambuBuddy and its key.
//
// The two are settings of the device, and the settings are written while the
// device is running. A reader that takes the address and the key at two
// different moments can get the address of one instance and the key of
// another one, and the instance refuses the key of another instance.
//
// The test says that the pair is filled and taken as one piece, and that a
// value that is too long does not run into the one that comes after it.

#include <stdio.h>
#include <string.h>

#include "../../src/xtouch/instance_pair.hpp"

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

static void test_the_pair_is_filled(void)
{
    printf("the pair of the instance\n");

    XTouchInstancePair pair;

    xtouch_instance_pair_fill(&pair, "https://bambuddy.example", "the-key");

    check(strcmp(pair.url, "https://bambuddy.example") == 0, "the address is in the pair");
    check(strcmp(pair.key, "the-key") == 0, "the key is in the pair");
    check(xtouch_instance_pair_usable(&pair), "the pair can be asked");

    // The pair comes out as it went in.
    char url[XTOUCH_INSTANCE_URL_MAX];
    char key[XTOUCH_INSTANCE_KEY_MAX];

    xtouch_instance_pair_take(&pair, url, sizeof(url), key, sizeof(key));

    check(strcmp(url, "https://bambuddy.example") == 0, "the address comes out of the pair");
    check(strcmp(key, "the-key") == 0, "the key comes out of the pair");
}

static void test_an_empty_pair(void)
{
    printf("a pair that the device does not know\n");

    XTouchInstancePair pair;

    xtouch_instance_pair_fill(&pair, NULL, NULL);

    check(pair.url[0] == '\0', "the address of a pair that is not known is empty");
    check(pair.key[0] == '\0', "the key of a pair that is not known is empty");
    check(!xtouch_instance_pair_usable(&pair), "a pair that is not known cannot be asked");
}

static void test_a_value_that_is_too_long(void)
{
    printf("a value that is too long\n");

    XTouchInstancePair pair;

    char longUrl[XTOUCH_INSTANCE_URL_MAX + 40];

    memset(longUrl, 'u', sizeof(longUrl) - 1);
    longUrl[sizeof(longUrl) - 1] = '\0';

    xtouch_instance_pair_fill(&pair, longUrl, "the-key");

    check(strlen(pair.url) == XTOUCH_INSTANCE_URL_MAX - 1, "the address is cut and not longer");
    check(strcmp(pair.key, "the-key") == 0, "the key of the pair is not touched by the cut address");

    char longKey[XTOUCH_INSTANCE_KEY_MAX + 40];

    memset(longKey, 'k', sizeof(longKey) - 1);
    longKey[sizeof(longKey) - 1] = '\0';

    xtouch_instance_pair_fill(&pair, "https://bambuddy.example", longKey);

    check(strlen(pair.key) == XTOUCH_INSTANCE_KEY_MAX - 1, "the key is cut and not longer");
    check(strcmp(pair.url, "https://bambuddy.example") == 0,
          "the address of the pair is not touched by the cut key");
}

static void test_the_pair_is_taken_as_one_piece(void)
{
    printf("the pair is taken as one piece\n");

    XTouchInstancePair pair;

    xtouch_instance_pair_fill(&pair, "https://one.example", "key-of-one");

    char url[XTOUCH_INSTANCE_URL_MAX];
    char key[XTOUCH_INSTANCE_KEY_MAX];

    // The pair is taken, and then the pair is changed. The two that came out
    // belong to the same instance, because they came out of the same copy.
    xtouch_instance_pair_take(&pair, url, sizeof(url), key, sizeof(key));

    xtouch_instance_pair_fill(&pair, "https://two.example", "key-of-two");

    check(strcmp(url, "https://one.example") == 0, "the address that came out is the one that was asked for");
    check(strcmp(key, "key-of-one") == 0, "the key that came out belongs to the same instance");
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    test_the_pair_is_filled();
    test_an_empty_pair();
    test_a_value_that_is_too_long();
    test_the_pair_is_taken_as_one_piece();

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
