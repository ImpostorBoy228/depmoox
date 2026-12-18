#pragma once

#include <stddef.h>
#include "model.h"

typedef struct ArrNote {
    double offset;
    int string;
    int fret;
    unsigned flags;
    int voice;
} ArrNote;

typedef struct ArrClip {
    ArrNote* notes;
    size_t count;
    size_t cap;
} ArrClip;

typedef struct ArrTrack {
    char* name;
    int percussion;
    int string_count;
    int tuning[7];
    ArrClip* clips;
    size_t clip_count;
    size_t clip_cap;
} ArrTrack;

typedef struct ArrMeasure {
    double length;
    int repeat_open;
    int repeat_close;
    unsigned repeat_alt;
} ArrMeasure;

typedef struct ArrTempo {
    size_t measure;
    double offset;
    double bpm;
} ArrTempo;

typedef struct ArrSong {
    ArrMeasure* measures;
    size_t measure_count;
    size_t measure_cap;
    ArrTempo* tempos;
    size_t tempo_count;
    size_t tempo_cap;
    ArrTrack* tracks;
    size_t track_count;
    size_t track_cap;
} ArrSong;

void arr_init(ArrSong* arr);
void arr_free(ArrSong* arr);
size_t arr_add_measure(ArrSong* arr, double length, int repeat_open, int repeat_close, unsigned repeat_alt);
void arr_measure_set(ArrSong* arr, size_t index, double length, int repeat_open, int repeat_close, unsigned repeat_alt);
void arr_add_tempo(ArrSong* arr, size_t measure, double offset, double bpm);
ArrTrack* arr_add_track(ArrSong* arr, const char* name);
ArrTrack* arr_add_track_tuning(ArrSong* arr, const char* name, int string_count, const int* tuning);
void arr_track_add(ArrSong* arr, ArrTrack* track, size_t measure, double offset, int string, int fret, unsigned flags, int voice);
int arr_finalize(ArrSong* arr, SonSong* song, char** error);
int arr_parse_double_list(const char* text, char delim, double** out, size_t* out_count);
int arr_parse_int_list(const char* text, char delim, int** out, size_t* out_count);
