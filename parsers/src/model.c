#include "model.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char* dup_printf(const char* fmt, va_list ap) {
    va_list copy;
    va_copy(copy, ap);
    int n = vsnprintf(NULL, 0, fmt, copy);
    va_end(copy);
    if (n < 0) {
        return NULL;
    }
    char* out = malloc((size_t)n + 1);
    if (!out) {
        return NULL;
    }
    vsnprintf(out, (size_t)n + 1, fmt, ap);
    return out;
}

char* son_strdup(const char* s) {
    if (!s) {
        return NULL;
    }
    size_t n = strlen(s);
    char* out = malloc(n + 1);
    if (out) {
        memcpy(out, s, n + 1);
    }
    return out;
}

char* son_strndup(const char* s, size_t n) {
    char* out = malloc(n + 1);
    if (!out) {
        return NULL;
    }
    if (s) {
        memcpy(out, s, n);
    }
    out[n] = '\0';
    return out;
}

char* son_trim_dup(const char* s) {
    if (!s) {
        return son_strdup("");
    }
    const char* start = s;
    while (*start && isspace((unsigned char)*start)) {
        start++;
    }
    const char* end = start + strlen(start);
    while (end > start && isspace((unsigned char)end[-1])) {
        end--;
    }
    return son_strndup(start, (size_t)(end - start));
}

int son_str_ieq(const char* a, const char* b) {
    if (!a || !b) {
        return 0;
    }
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

char* son_strdup_utf16le(const uint8_t* data, size_t byte_len) {
    size_t units = byte_len / 2;
    size_t out_len = 0;
    char* out = malloc(units * 3 + 1);
    if (!out) {
        return NULL;
    }
    for (size_t i = 0; i < units; i++) {
        uint32_t cp = (uint32_t)data[i * 2] | ((uint32_t)data[i * 2 + 1] << 8);
        if (cp == 0) {
            break;
        }
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < units) {
            uint32_t low = (uint32_t)data[(i + 1) * 2] | ((uint32_t)data[(i + 1) * 2 + 1] << 8);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                i++;
            }
        }
        if (cp < 0x80) {
            out[out_len++] = (char)cp;
        } else if (cp < 0x800) {
            out[out_len++] = (char)(0xC0 | (cp >> 6));
            out[out_len++] = (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out[out_len++] = (char)(0xE0 | (cp >> 12));
            out[out_len++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[out_len++] = (char)(0x80 | (cp & 0x3F));
        } else {
            out[out_len++] = (char)(0xF0 | (cp >> 18));
            out[out_len++] = (char)(0x80 | ((cp >> 12) & 0x3F));
            out[out_len++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[out_len++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    out[out_len] = '\0';
    return out;
}

SonSong* son_song_new(void) {
    SonSong* song = calloc(1, sizeof(SonSong));
    if (!song) {
        return NULL;
    }
    song->bpm = 120.0;
    song->tpb = SON_TPB;
    return song;
}

void son_song_free(SonSong* song) {
    if (!song) {
        return;
    }
    for (size_t i = 0; i < song->track_count; i++) {
        free(song->tracks[i].name);
        free(song->tracks[i].notes);
    }
    free(song->tracks);
    free(song->tempos);
    for (size_t i = 0; i < song->warning_count; i++) {
        free(song->warnings[i]);
    }
    free(song->warnings);
    free(song);
}

SonTrack* son_song_add_track(SonSong* song, const char* name) {
    if (song->track_count == song->track_cap) {
        size_t cap = song->track_cap ? song->track_cap * 2 : 4;
        SonTrack* tracks = realloc(song->tracks, cap * sizeof(SonTrack));
        if (!tracks) {
            return NULL;
        }
        song->tracks = tracks;
        song->track_cap = cap;
    }
    SonTrack* track = &song->tracks[song->track_count++];
    memset(track, 0, sizeof(*track));
    track->name = son_strdup(name ? name : "");
    track->string_count = 6;
    for (int i = 1; i <= SON_MAX_STRINGS; i++) {
        static const int standard[7] = {0, 64, 59, 55, 50, 45, 40};
        track->tuning[i] = standard[i];
    }
    return track;
}

void son_song_warn(SonSong* song, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char* text = dup_printf(fmt, ap);
    va_end(ap);
    if (!text) {
        return;
    }
    if (song->warning_count == song->warning_cap) {
        size_t cap = song->warning_cap ? song->warning_cap * 2 : 8;
        char** warnings = realloc(song->warnings, cap * sizeof(char*));
        if (!warnings) {
            free(text);
            return;
        }
        song->warnings = warnings;
        song->warning_cap = cap;
    }
    song->warnings[song->warning_count++] = text;
}

void son_track_add_note(SonSong* song, SonTrack* track, double time_quarters, int string, int fret, unsigned flags, int voice) {
    if (!track) {
        return;
    }
    if (string < 1) {
        son_song_warn(song, "track '%s': note with invalid string %d skipped", track->name, string);
        return;
    }
    if (string > SON_MAX_STRINGS) {
        son_song_warn(song, "track '%s': string %d is outside the 6-string output and was dropped", track->name, string);
        return;
    }
    if (track->note_count == track->note_cap) {
        size_t cap = track->note_cap ? track->note_cap * 2 : 64;
        SonNote* notes = realloc(track->notes, cap * sizeof(SonNote));
        if (!notes) {
            return;
        }
        track->notes = notes;
        track->note_cap = cap;
    }
    SonNote* note = &track->notes[track->note_count];
    note->time = time_quarters;
    note->string = string;
    note->fret = fret < 0 ? 0 : fret;
    note->flags = flags;
    note->voice = voice;
    note->order = (int)track->note_count;
    track->note_count++;
}

void son_track_add_note_tg(SonSong* song, SonTrack* track, long tg_tick, int string, int fret, unsigned flags, int voice) {
    double q = ((double)tg_tick - SON_QUARTER_TIME) / SON_QUARTER_TIME;
    son_track_add_note(song, track, q, string, fret, flags, voice);
}

void son_song_set_tempo_at(SonSong* song, double time_quarters, double bpm, const char* source) {
    (void)source;
    if (!song || bpm <= 0.0) {
        return;
    }
    if (time_quarters <= 0.0) {
        song->bpm = bpm;
        return;
    }
    if (song->tempo_count == song->tempo_cap) {
        size_t cap = song->tempo_cap ? song->tempo_cap * 2 : 8;
        SonTempo* tempos = realloc(song->tempos, cap * sizeof(SonTempo));
        if (!tempos) {
            return;
        }
        song->tempos = tempos;
        song->tempo_cap = cap;
    }
    song->tempos[song->tempo_count++] = (SonTempo){time_quarters, bpm};
}

void son_song_set_tempo(SonSong* song, double bpm, const char* source) {
    son_song_set_tempo_at(song, 0.0, bpm, source);
}
