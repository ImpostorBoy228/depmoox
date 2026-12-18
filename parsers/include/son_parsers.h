#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct SonSong SonSong;

typedef enum {
    SON_FORMAT_AUTO = 0,
    SON_FORMAT_GP1,
    SON_FORMAT_GP2,
    SON_FORMAT_GP3,
    SON_FORMAT_GP4,
    SON_FORMAT_GP5,
    SON_FORMAT_GPX,
    SON_FORMAT_MIDI,
    SON_FORMAT_TG,
    SON_FORMAT_TG_LEGACY,
    SON_FORMAT_PTB,
    SON_FORMAT_TEF2,
    SON_FORMAT_TEF3
} SonFormat;

int son_parse_memory(const uint8_t* data, size_t size, SonFormat format, SonSong** out, char** error);
int son_parse_file(const char* path, SonFormat format, SonSong** out, char** error);
int son_detect_format(const uint8_t* data, size_t size, SonFormat* format);
int son_write_song(const SonSong* song, const char* path, int track_number, char** error);
void son_song_free(SonSong* song);
size_t son_song_track_count(const SonSong* song);
const char* son_song_track_name(const SonSong* song, size_t index);
const char* son_format_name(SonFormat format);
