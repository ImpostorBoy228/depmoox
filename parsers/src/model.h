#pragma once

#include <stddef.h>
#include <stdint.h>

#define SON_TPB 16
#define SON_MAX_STRINGS 6
#define SON_QUARTER_TIME 960.0

enum {
    SON_NOTE_TIED = 1u << 0,
    SON_NOTE_DEAD = 1u << 1,
    SON_NOTE_MUTED = 1u << 2,
    SON_NOTE_GHOST = 1u << 3,
    SON_NOTE_PALM_MUTE = 1u << 4
};

typedef struct SonNote {
    double time;
    int string;
    int fret;
    unsigned flags;
    int voice;
    int order;
} SonNote;

typedef struct SonTrack {
    char* name;
    int percussion;
    int string_count;
    int tuning[7];
    SonNote* notes;
    size_t note_count;
    size_t note_cap;
} SonTrack;

typedef struct SonSong SonSong;

typedef struct SonWarning {
    char* text;
} SonWarning;

typedef struct SonTempo {
    double time;
    double bpm;
} SonTempo;

struct SonSong {
    double bpm;
    int tpb;
    SonTempo* tempos;
    size_t tempo_count;
    size_t tempo_cap;
    SonTrack* tracks;
    size_t track_count;
    size_t track_cap;
    char** warnings;
    size_t warning_count;
    size_t warning_cap;
};

SonSong* son_song_new(void);
void son_song_free(SonSong* song);
SonTrack* son_song_add_track(SonSong* song, const char* name);
void son_song_warn(SonSong* song, const char* fmt, ...);
void son_track_add_note(SonSong* song, SonTrack* track, double time_quarters, int string, int fret, unsigned flags, int voice);
void son_track_add_note_tg(SonSong* song, SonTrack* track, long tg_tick, int string, int fret, unsigned flags, int voice);
void son_song_set_tempo(SonSong* song, double bpm, const char* source);
void son_song_set_tempo_at(SonSong* song, double time_quarters, double bpm, const char* source);

char* son_strdup(const char* s);
char* son_strndup(const char* s, size_t n);
char* son_strdup_utf16le(const uint8_t* data, size_t byte_len);
char* son_trim_dup(const char* s);
int son_str_ieq(const char* a, const char* b);
