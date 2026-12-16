// The cipher of the records of TLS.
//
// The device sent its MQTT CONNECT to the broker of the printer inside a
// record of TLS whose body was in the clear: the frame was right, the body
// was not encrypted, so the broker refused the connection and the device
// never heard of the printer. The cause was the cipher of the hardware of the
// chip, which the configuration of Espressif takes instead of the cipher of
// the software.
//
// The test says two things:
//
//   1. the cipher of the software is right for a body of 60 bytes, which is
//      the length of the MQTT CONNECT the device sends. The answer is the
//      published one of NIST (the case 17 of GCM, with a key of 256 bits).
//   2. the cipher of the software is the one that is used for the records,
//      and the program and the framework still agree on the shape of their
//      rooms: the configuration of the program keeps the cipher of the
//      hardware (the room of the numbers of the chip holds the room of the
//      cipher of AES by value), and the four files of the cipher of the
//      archive are built with a configuration of their own, which takes the
//      cipher of the hardware away.
//
// The first is checked with the host build of the release of mbedTLS, which
// is the very same code the archive of the chip is built from. The second is
// checked by reading the files of the project: the cipher of the hardware is
// only used when the configuration asks for it, so the reading of the
// configuration is the proof that the chip uses the software for its records
// without changing the shape of the rooms of the framework.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mbedtls/gcm.h>

#ifndef XTOUCH_REPO_ROOT
#error "the root of the project has to be told to the test"
#endif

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

// Reads a file of the project and returns its words. The room is the room of
// the caller, and the answer says how much was read.
static size_t read_file(const char *relative, char *out, size_t room)
{
    char path[512];

    snprintf(path, sizeof(path), "%s/%s", XTOUCH_REPO_ROOT, relative);

    FILE *file = fopen(path, "rb");

    if (file == NULL)
    {
        out[0] = '\0';
        return 0;
    }

    size_t read = fread(out, 1, room - 1, file);

    fclose(file);
    out[read] = '\0';

    return read;
}

// The place of a word in the file, or -1 when the word is not there.
static long place_of(const char *text, const char *word)
{
    const char *found = strstr(text, word);

    return found == NULL ? -1 : (long)(found - text);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    // The answer of NIST for the case 17 of GCM: the key of 256 bits, the
    // body of 60 bytes and the tag of 16 bytes.
    static const unsigned char key[32] = {
        0xfe, 0xff, 0xe9, 0x92, 0x86, 0x65, 0x73, 0x1c,
        0x6d, 0x6a, 0x8f, 0x94, 0x67, 0x30, 0x83, 0x08,
        0xfe, 0xff, 0xe9, 0x92, 0x86, 0x65, 0x73, 0x1c,
        0x6d, 0x6a, 0x8f, 0x94, 0x67, 0x30, 0x83, 0x08};
    static const unsigned char iv[12] = {
        0xca, 0xfe, 0xba, 0xbe, 0xfa, 0xce, 0xdb, 0xad,
        0xde, 0xca, 0xf8, 0x88};
    static const unsigned char aad[20] = {
        0xfe, 0xed, 0xfa, 0xce, 0xde, 0xad, 0xbe, 0xef,
        0xfe, 0xed, 0xfa, 0xce, 0xde, 0xad, 0xbe, 0xef,
        0xab, 0xad, 0xda, 0xd2};
    static const unsigned char plain[60] = {
        0xd9, 0x31, 0x32, 0x25, 0xf8, 0x84, 0x06, 0xe5,
        0xa5, 0x59, 0x09, 0xc5, 0xaf, 0xf5, 0x26, 0x9a,
        0x86, 0xa7, 0xa9, 0x53, 0x15, 0x34, 0xf7, 0xda,
        0x2e, 0x4c, 0x30, 0x3d, 0x8a, 0x31, 0x8a, 0x72,
        0x1c, 0x3c, 0x0c, 0x95, 0x95, 0x68, 0x09, 0x53,
        0x2f, 0xcf, 0x0e, 0x24, 0x49, 0xa6, 0xb5, 0x25,
        0xb1, 0x6a, 0xed, 0xf5, 0xaa, 0x0d, 0xe6, 0x57,
        0xba, 0x63, 0x7b, 0x39
};
    static const unsigned char cipher[60] = {
        0x52, 0x2d, 0xc1, 0xf0, 0x99, 0x56, 0x7d, 0x07,
        0xf4, 0x7f, 0x37, 0xa3, 0x2a, 0x84, 0x42, 0x7d,
        0x64, 0x3a, 0x8c, 0xdc, 0xbf, 0xe5, 0xc0, 0xc9,
        0x75, 0x98, 0xa2, 0xbd, 0x25, 0x55, 0xd1, 0xaa,
        0x8c, 0xb0, 0x8e, 0x48, 0x59, 0x0d, 0xbb, 0x3d,
        0xa7, 0xb0, 0x8b, 0x10, 0x56, 0x82, 0x88, 0x38,
        0xc5, 0xf6, 0x1e, 0x63, 0x93, 0xba, 0x7a, 0x0a,
        0xbc, 0xc9, 0xf6, 0x62
};
    static const unsigned char tag[16] = {
        0x76, 0xfc, 0x6e, 0xce, 0x0f, 0x4e, 0x17, 0x68,
        0xcd, 0xdf, 0x88, 0x53, 0xbb, 0x2d, 0x55, 0x1b
};

    // The cipher of the software is asked to do the work of NIST.
    mbedtls_gcm_context gcm;
    unsigned char out[60];
    unsigned char outTag[16];

    mbedtls_gcm_init(&gcm);

    int result = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256);

    check(result == 0, "the key of the cipher is taken");

    result = mbedtls_gcm_crypt_and_tag(&gcm,
                                       MBEDTLS_GCM_ENCRYPT,
                                       sizeof(plain),
                                       iv, sizeof(iv),
                                       aad, sizeof(aad),
                                       plain,
                                       out,
                                       sizeof(outTag),
                                       outTag);

    check(result == 0, "the body of 60 bytes is encrypted");

    check(memcmp(out, cipher, sizeof(cipher)) == 0,
          "the body of 60 bytes is encrypted to the answer of NIST");
    check(memcmp(outTag, tag, sizeof(tag)) == 0,
          "the tag of the body of 60 bytes is the answer of NIST");

    // The body of the MQTT CONNECT is in the clear when the cipher of the
    // hardware is used. The test says that the software does not do that.
    check(memcmp(out, plain, sizeof(plain)) != 0,
          "the body of the record is not in the clear");

    mbedtls_gcm_free(&gcm);

    // The configuration of the program must keep the cipher of the hardware
    // of the chip.
    //
    // The room of the numbers of the chip (mbedtls_ctr_drbg_context) holds
    // the room of the cipher of AES by value, and the room of the connection
    // of the framework (sslclient_context) holds that room of the numbers.
    // The room of the cipher of the hardware is 34 bytes long and the room of
    // the cipher of the software is 280 bytes long: if the program and the
    // framework did not agree on the shape, the core of the chip would empty
    // the times of the connection every time the connection was closed, and
    // the handshake of the printer would fail on its first question.
    //
    // So the configuration of the program says nothing about the cipher of
    // AES and of GCM, and the cipher of the software lives in the archive
    // that is built again for the chip, with a configuration of its own.
    char config[8192];
    size_t configSize = read_file("include/mbedtls/esp_config.h", config, sizeof(config));

    check(configSize > 0, "the configuration of the project is read");

    long includeOfFramework = place_of(config, "esp_config.h");
    long undefOfAes = place_of(config, "#undef MBEDTLS_AES_ALT");
    long undefOfGcm = place_of(config, "#undef MBEDTLS_GCM_ALT");

    check(includeOfFramework >= 0, "the configuration of the framework is included");
    check(undefOfAes < 0, "the configuration of the program keeps the cipher of the hardware of AES");
    check(undefOfGcm < 0, "the configuration of the program keeps the cipher of the hardware of GCM");

    // The configuration of the cipher of the software takes the cipher of the
    // hardware away, and it is the one that the four files of the cipher of
    // the archive are built with.
    char cipherConfig[8192];
    size_t cipherConfigSize = read_file("tools/mbedtls/include/mbedtls/software_cipher.h",
                                        cipherConfig,
                                        sizeof(cipherConfig));

    check(cipherConfigSize > 0, "the configuration of the cipher of the software is read");

    if (cipherConfigSize > 0)
    {
        long includeOfProgram = place_of(cipherConfig, "mbedtls/esp_config.h");
        long cipherUndefOfAes = place_of(cipherConfig, "#undef MBEDTLS_AES_ALT");
        long cipherUndefOfGcm = place_of(cipherConfig, "#undef MBEDTLS_GCM_ALT");

        check(includeOfProgram >= 0, "the configuration of the cipher takes the configuration of the program");
        check(cipherUndefOfAes >= 0, "the cipher of the hardware of AES is taken away for the cipher");
        check(cipherUndefOfGcm >= 0, "the cipher of the hardware of GCM is taken away for the cipher");
        check(cipherUndefOfAes > includeOfProgram,
              "the cipher of the hardware of AES is taken away after the program is included");
        check(cipherUndefOfGcm > includeOfProgram,
              "the cipher of the hardware of GCM is taken away after the program is included");
    }

    // The archive that is built again for the chip must carry the cipher of
    // the software, or the chip would use the cipher of the hardware.
    // The room is big enough for the whole script: the script is longer than
    // 8 192 bytes, and the parts that matter are at its end.
    char script[32768];
    size_t scriptSize = read_file("tools/mbedtls/build.sh", script, sizeof(script));

    check(scriptSize > 0, "the script of the build of the archive is read");
    check(scriptSize < sizeof(script), "the whole script of the build of the archive is read");

    long sources = place_of(script, "SOURCES=");

    check(sources >= 0, "the script of the build says what it builds");

    if (sources >= 0)
    {
        const char *line = script + sources;
        const char *end = strchr(line, '\n');

        if (end == NULL)
        {
            end = line + strlen(line);
        }

        char sourcesLine[512];
        size_t lineSize = (size_t)(end - line);

        if (lineSize >= sizeof(sourcesLine))
        {
            lineSize = sizeof(sourcesLine) - 1;
        }

        memcpy(sourcesLine, line, lineSize);
        sourcesLine[lineSize] = '\0';

        check(strstr(sourcesLine, "aes") != NULL, "the archive carries the cipher of AES");
        check(strstr(sourcesLine, "gcm") != NULL, "the archive carries the cipher of GCM");
        check(strstr(sourcesLine, "cipher") != NULL, "the archive carries the rooms of the ciphers");
    }

    // The four files of the cipher must be built with the configuration of
    // the cipher of the software, and the other files with the configuration
    // of the program.
    check(place_of(script, "SOFTWARE_CIPHER_DEFINE") >= 0,
          "the script of the build names the configuration of the cipher of the software");
    check(place_of(script, "mbedtls/software_cipher.h") >= 0,
          "the script of the build uses the configuration of the cipher of the software");
    check(place_of(script, "aes|gcm") >= 0,
          "the script of the build gives the configuration of the cipher to AES and to GCM");
    check(place_of(script, "cipher|cipher_wrap") >= 0,
          "the script of the build gives the configuration of the cipher to the table and to the rooms");

    printf("the cipher of the software: %d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
