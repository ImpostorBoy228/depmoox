#include "../include/son_parsers.h"
#include "parsers.h"
#include "zip.h"

#include <stdlib.h>
#include <string.h>

static int starts_with(const uint8_t* data, size_t size, const char* prefix) {
    size_t n = strlen(prefix);
    return size >= n && memcmp(data, prefix, n) == 0;
}

static int detect_gp(const uint8_t* data, size_t size, SonFormat* format) {
    if (size < 2) {
        return 0;
    }
    size_t len = data[0];
    if (len > 30 || 1 + 30 > size) {
        return 0;
    }
    char version[31];
    size_t copy = len < 30 ? len : 30;
    memcpy(version, data + 1, copy);
    version[copy] = '\0';
    if (strncmp(version, "FICHIER GUITARE PRO v1", 22) == 0) {
        *format = SON_FORMAT_GP1;
        return 1;
    }
    if (strncmp(version, "FICHIER GUITAR PRO v2", 21) == 0) {
        *format = SON_FORMAT_GP2;
        return 1;
    }
    if (strncmp(version, "FICHIER GUITAR PRO v3", 21) == 0) {
        *format = SON_FORMAT_GP3;
        return 1;
    }
    if (strncmp(version, "FICHIER GUITAR PRO v4", 21) == 0 ||
        strncmp(version, "FICHIER GUITAR PRO L4", 21) == 0) {
        *format = SON_FORMAT_GP4;
        return 1;
    }
    if (strncmp(version, "FICHIER GUITAR PRO v5", 21) == 0) {
        *format = SON_FORMAT_GP5;
        return 1;
    }
    return 0;
}

static int detect_legacy_tg(const uint8_t* data, size_t size) {
    if (size < 3) {
        return 0;
    }
    size_t len = data[0];
    if (len == 0 || len > 64 || 1 + len * 2 > size) {
        return 0;
    }
    char version[65];
    for (size_t i = 0; i < len; i++) {
        version[i] = (char)data[1 + i * 2 + 1];
    }
    version[len] = '\0';
    return strncmp(version, "TuxGuitar File Format", 21) == 0 ||
           strncmp(version, "TG_DEVEL", 8) == 0;
}

int son_detect_format(const uint8_t* data, size_t size, SonFormat* format) {
    if (!data || !format || size == 0) {
        return 0;
    }
    *format = SON_FORMAT_AUTO;
    if (starts_with(data, size, "MThd")) {
        *format = SON_FORMAT_MIDI;
        return 1;
    }
    if (size >= 6 && memcmp(data, "PTAB", 4) == 0) {
        uint16_t ver = (uint16_t)(data[4] | (data[5] << 8));
        if (ver == 4) {
            *format = SON_FORMAT_PTB;
            return 1;
        }
    }
    if (size >= 4 && (memcmp(data, "BCFS", 4) == 0 || memcmp(data, "BCFZ", 4) == 0)) {
        *format = SON_FORMAT_GPX;
        return 1;
    }
    if (size >= 4 && data[0] == 0x50 && data[1] == 0x4B && (data[2] == 0x03 || data[2] == 0x05)) {
        ZipArchive zip;
        char* err = NULL;
        if (zip_open(data, size, &zip, &err)) {
            int is_gpx = zip_find(&zip, "Content/score.gpif") != NULL ||
                         zip_find(&zip, "score.gpif") != NULL ||
                         zip_find(&zip, "VERSION") != NULL;
            int is_tg = zip_find(&zip, "content.xml") != NULL ||
                        zip_find(&zip, "version.txt") != NULL;
            zip_close(&zip);
            free(err);
            if (is_gpx) {
                *format = SON_FORMAT_GPX;
                return 1;
            }
            if (is_tg) {
                *format = SON_FORMAT_TG;
                return 1;
            }
        } else {
            free(err);
        }
    }
    if (detect_gp(data, size, format)) {
        return 1;
    }
    if (detect_legacy_tg(data, size)) {
        *format = SON_FORMAT_TG_LEGACY;
        return 1;
    }
    if (size >= 256 && data[3] == 3 && memcmp(data + 56, "tbed", 4) == 0 &&
        data[202] == 4 && data[203] == 0 && data[204] == 4 && data[205] == 10) {
        int zeros = 1;
        for (int i = 16; i < 24; i++) {
            if (data[i] != 0) {
                zeros = 0;
                break;
            }
        }
        if (zeros) {
            *format = SON_FORMAT_TEF3;
            return 1;
        }
    }
    return 0;
}

