#include "../include/son_parsers.h"
#include "model.h"
#include "parsers.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void son_set_error(char** error, const char* fmt, ...) {
    if (!error || *error) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    va_list copy;
    va_copy(copy, ap);
    int n = vsnprintf(NULL, 0, fmt, copy);
    va_end(copy);
    char* msg = NULL;
    if (n >= 0) {
        msg = malloc((size_t)n + 1);
        if (msg) {
            vsnprintf(msg, (size_t)n + 1, fmt, ap);
        }
    }
    va_end(ap);
    *error = msg;
}

char* son_read_all_file(const char* path, size_t* out_size, char** error) {
    FILE* f = fopen(path, "rb");
    if (!f) {
        son_set_error(error, "cannot open '%s': %s", path, strerror(errno));
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        son_set_error(error, "cannot seek '%s'", path);
        return NULL;
    }
    long len = ftell(f);
    if (len < 0) {
        fclose(f);
        son_set_error(error, "cannot determine size of '%s'", path);
        return NULL;
    }
    rewind(f);
    char* data = malloc((size_t)len + 1);
    if (!data) {
        fclose(f);
        son_set_error(error, "out of memory");
        return NULL;
    }
    size_t got = fread(data, 1, (size_t)len, f);
    fclose(f);
    if (got != (size_t)len) {
        free(data);
        son_set_error(error, "short read from '%s'", path);
        return NULL;
    }
    data[len] = '\0';
    if (out_size) {
        *out_size = (size_t)len;
    }
    return data;
}

int son_write_all_file(const char* path, const char* data, size_t size, char** error) {
    FILE* f = fopen(path, "wb");
    if (!f) {
        son_set_error(error, "cannot open '%s': %s", path, strerror(errno));
        return 0;
    }
    size_t written = fwrite(data, 1, size, f);
    int ok = written == size && fclose(f) == 0;
    if (!ok) {
        son_set_error(error, "failed to write '%s'", path);
        return 0;
    }
    return 1;
}

static int has_suffix_ci(const char* s, const char* suffix) {
    size_t n = strlen(s);
    size_t m = strlen(suffix);
    if (n < m) {
        return 0;
    }
    return son_str_ieq(s + n - m, suffix);
}

int son_parse_memory(const uint8_t* data, size_t size, SonFormat format, SonSong** out, char** error) {
    if (!out) {
        son_set_error(error, "invalid output pointer");
        return 0;
    }
    *out = NULL;
    if (!data || size == 0) {
        son_set_error(error, "empty input");
        return 0;
    }
    if (format == SON_FORMAT_AUTO) {
        if (!son_detect_format(data, size, &format)) {
            son_set_error(error, "unsupported or unrecognized file format");
            return 0;
        }
    }
    SonSong* song = son_song_new();
    if (!song) {
        son_set_error(error, "out of memory");
        return 0;
    }
    int ok = 0;
    switch (format) {
        case SON_FORMAT_GP1: ok = parse_gp1(data, size, song, error); break;
        case SON_FORMAT_GP2: ok = parse_gp2(data, size, song, error); break;
        case SON_FORMAT_GP3: ok = parse_gp3(data, size, song, error); break;
        case SON_FORMAT_GP4: ok = parse_gp4(data, size, song, error); break;
        case SON_FORMAT_GP5: ok = parse_gp5(data, size, song, error); break;
        case SON_FORMAT_GPX: ok = parse_gpx(data, size, song, error); break;
        case SON_FORMAT_MIDI: ok = parse_midi(data, size, song, error); break;
        case SON_FORMAT_TG: ok = parse_tg_zip(data, size, song, error); break;
        case SON_FORMAT_TG_LEGACY: ok = parse_tg_legacy(data, size, song, error); break;
        case SON_FORMAT_PTB: ok = parse_ptb(data, size, song, error); break;
        case SON_FORMAT_TEF2: ok = parse_tef2(data, size, song, error); break;
        case SON_FORMAT_TEF3: ok = parse_tef3(data, size, song, error); break;
        default:
            son_set_error(error, "unsupported format");
            break;
    }
    if (!ok) {
        son_song_free(song);
        return 0;
    }
    *out = song;
    return 1;
}

int son_parse_file(const char* path, SonFormat format, SonSong** out, char** error) {
    size_t size = 0;
    char* data = son_read_all_file(path, &size, error);
    if (!data) {
        return 0;
    }
    if (format == SON_FORMAT_AUTO) {
        SonFormat detected = SON_FORMAT_AUTO;
        if (!son_detect_format((const uint8_t*)data, size, &detected)) {
            if (has_suffix_ci(path, ".tef")) {
                format = SON_FORMAT_TEF2;
            } else if (has_suffix_ci(path, ".ptb")) {
                format = SON_FORMAT_PTB;
            } else if (has_suffix_ci(path, ".gp3")) {
                format = SON_FORMAT_GP3;
            } else if (has_suffix_ci(path, ".gp4")) {
                format = SON_FORMAT_GP4;
            } else if (has_suffix_ci(path, ".gp5")) {
                format = SON_FORMAT_GP5;
            } else if (has_suffix_ci(path, ".gp") || has_suffix_ci(path, ".gpx")) {
                format = SON_FORMAT_GPX;
            } else if (has_suffix_ci(path, ".mid") || has_suffix_ci(path, ".midi")) {
                format = SON_FORMAT_MIDI;
            } else if (has_suffix_ci(path, ".tg")) {
                format = SON_FORMAT_TG;
            } else {
                free(data);
                son_set_error(error, "unsupported or unrecognized file format");
                return 0;
            }
        } else {
            format = detected;
        }
    }
    int ok = son_parse_memory((const uint8_t*)data, size, format, out, error);
    free(data);
    return ok;
}
