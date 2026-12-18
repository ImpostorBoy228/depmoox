#include "../include/son_parsers.h"
#include "arrange.h"
#include "binreader.h"
#include "model.h"
#include "parsers.h"

#include <stdlib.h>
#include <string.h>

static int ptb_read_string(BinReader* br, char** out) {
    uint8_t len = 0;
    if (!br_u8(br, &len)) {
        if (out) {
            *out = NULL;
        }
        return 0;
    }
    uint16_t real = len;
    if (len == 0xFF) {
        if (!br_u16(br, &real)) {
            if (out) {
                *out = NULL;
            }
            return 0;
        }
    }
    const uint8_t* p = br_ptr(br, real);
    if (!p) {
        if (out) {
            *out = NULL;
        }
        return 0;
    }
    if (out) {
        *out = son_strndup((const char*)p, real);
    }
    return 1;
}

static int ptb_skip_header_items(BinReader* br) {
    uint16_t count = 0;
    if (!br_u16(br, &count)) {
        return 0;
    }
    if (count == 0) {
        return 1;
    }
    uint16_t header = 0;
    if (!br_u16(br, &header)) {
        return 0;
    }
    if (header == 0xFFFF) {
        uint16_t unknown = 0;
        uint16_t len = 0;
        if (!br_u16(br, &unknown) || !br_u16(br, &len)) {
            return 0;
        }
        char* s = NULL;
        if (len > 0) {
            const uint8_t* p = br_ptr(br, len);
            if (!p) {
                return 0;
            }
            s = son_strndup((const char*)p, len);
            free(s);
        }
        (void)unknown;
    }
    return 1;
}

int parse_ptb(const uint8_t* data, size_t size, SonSong* song, char** error) {
    BinReader br;
    br_init(&br, data, size, 0);
    uint8_t magic[4];
    if (!br_bytes(&br, magic, 4) || memcmp(magic, "ptab", 4) != 0) {
        son_set_error(error, "invalid PTB file");
        return 0;
    }
    uint16_t version = 0;
    if (!br_u16(&br, &version)) {
        son_set_error(error, "invalid PTB version");
        return 0;
    }
    uint8_t cls = 0;
    if (!br_u8(&br, &cls)) {
        return 0;
    }
    if (cls == 0) {
        br_skip(&br, 1);
        br_skip(&br, 2);
    }
    uint8_t class_name_len = 0;
    if (!br_u8(&br, &class_name_len)) {
        return 0;
    }
    br_skip(&br, class_name_len);
    br_skip(&br, 1);

    if (!ptb_skip_header_items(&br)) {
        return 0;
    }

    char* title = NULL;
    char* artist = NULL;
    char* release = NULL;
    char* transcriber = NULL;
    char* comment = NULL;
    ptb_read_string(&br, &title);
    free(title);
    ptb_read_string(&br, &artist);
    free(artist);
    ptb_read_string(&br, &release);
    free(release);
    ptb_read_string(&br, &transcriber);
    free(transcriber);
    ptb_read_string(&br, &comment);
    free(comment);

    (void)song;
    (void)version;
    son_set_error(error, "PowerTab parser is not fully implemented yet");
    return 0;
}
