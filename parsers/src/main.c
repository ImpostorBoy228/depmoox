#include "../include/son_parsers.h"
#include "model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(const char* argv0) {
    fprintf(stderr, "usage: %s <input> <output.son> [--track N] [--format NAME] [--tpb N]\n", argv0);
    fprintf(stderr, "formats: auto, gp1, gp2, gp3, gp4, gp5, gpx, midi, tg, tg-legacy, ptb, tef2, tef3\n");
}

static SonFormat parse_format(const char* name) {
    if (son_str_ieq(name, "auto")) return SON_FORMAT_AUTO;
    if (son_str_ieq(name, "gp1")) return SON_FORMAT_GP1;
    if (son_str_ieq(name, "gp2")) return SON_FORMAT_GP2;
    if (son_str_ieq(name, "gp3")) return SON_FORMAT_GP3;
    if (son_str_ieq(name, "gp4")) return SON_FORMAT_GP4;
    if (son_str_ieq(name, "gp5")) return SON_FORMAT_GP5;
    if (son_str_ieq(name, "gpx") || son_str_ieq(name, "gp6") || son_str_ieq(name, "gp7") || son_str_ieq(name, "gp8")) return SON_FORMAT_GPX;
    if (son_str_ieq(name, "midi") || son_str_ieq(name, "mid")) return SON_FORMAT_MIDI;
    if (son_str_ieq(name, "tg")) return SON_FORMAT_TG;
    if (son_str_ieq(name, "tg-legacy")) return SON_FORMAT_TG_LEGACY;
    if (son_str_ieq(name, "ptb")) return SON_FORMAT_PTB;
    if (son_str_ieq(name, "tef2")) return SON_FORMAT_TEF2;
    if (son_str_ieq(name, "tef3")) return SON_FORMAT_TEF3;
    return SON_FORMAT_AUTO;
}

int main(int argc, char** argv) {
    const char* input = NULL;
    const char* output = NULL;
    int track = 0;
    int tpb = 0;
    SonFormat format = SON_FORMAT_AUTO;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--track") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            char* end = NULL;
            long v = strtol(argv[++i], &end, 10);
            if (!end || *end || v <= 0 || v > 100000) {
                fprintf(stderr, "invalid track number: %s\n", argv[i]);
                return 2;
            }
            track = (int)v;
        } else if (strcmp(argv[i], "--tpb") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            char* end = NULL;
            long v = strtol(argv[++i], &end, 10);
            if (!end || *end || v <= 0 || v > 100000) {
                fprintf(stderr, "invalid ticks per beat: %s\n", argv[i]);
                return 2;
            }
            tpb = (int)v;
        } else if (strcmp(argv[i], "--format") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            format = parse_format(argv[++i]);
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(argv[0]);
            return 0;
        } else if (!input) {
            input = argv[i];
        } else if (!output) {
            output = argv[i];
        } else {
            usage(argv[0]);
            return 2;
        }
    }
    if (!input || !output) {
        usage(argv[0]);
        return 2;
    }
    char* error = NULL;
    SonSong* song = NULL;
    if (!son_parse_file(input, format, &song, &error)) {
        fprintf(stderr, "error: %s\n", error ? error : "parse failed");
        free(error);
        return 1;
    }
    if (tpb > 0) {
        song->tpb = tpb;
    }
    if (!son_write_song(song, output, track, &error)) {
        fprintf(stderr, "error: %s\n", error ? error : "write failed");
        free(error);
        son_song_free(song);
        return 1;
    }
    for (size_t i = 0; i < song->warning_count; i++) {
        fprintf(stderr, "warning: %s\n", song->warnings[i]);
    }
    free(error);
    son_song_free(song);
    return 0;
}
