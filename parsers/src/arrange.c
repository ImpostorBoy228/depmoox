#include "arrange.h"
#include "parsers.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void arr_init(ArrSong* arr) {
    memset(arr, 0, sizeof(*arr));
}

void arr_free(ArrSong* arr) {
    if (!arr) {
        return;
    }
    for (size_t i = 0; i < arr->track_count; i++) {
        ArrTrack* t = &arr->tracks[i];
        free(t->name);
        for (size_t c = 0; c < t->clip_count; c++) {
            free(t->clips[c].notes);
        }
        free(t->clips);
    }
    free(arr->tracks);
    free(arr->measures);
    free(arr->tempos);
    memset(arr, 0, sizeof(*arr));
}

static int ensure_measure_cap(ArrSong* arr, size_t need) {
    if (arr->measure_cap >= need) {
        return 1;
    }
    size_t cap = arr->measure_cap ? arr->measure_cap * 2 : 32;
    while (cap < need) {
        cap *= 2;
    }
    ArrMeasure* m = realloc(arr->measures, cap * sizeof(ArrMeasure));
    if (!m) {
        return 0;
    }
    arr->measures = m;
    arr->measure_cap = cap;
    return 1;
}

size_t arr_add_measure(ArrSong* arr, double length, int repeat_open, int repeat_close, unsigned repeat_alt) {
    if (!ensure_measure_cap(arr, arr->measure_count + 1)) {
        return SIZE_MAX;
    }
    size_t idx = arr->measure_count++;
    arr->measures[idx] = (ArrMeasure){length, repeat_open, repeat_close, repeat_alt};
    return idx;
}

void arr_measure_set(ArrSong* arr, size_t index, double length, int repeat_open, int repeat_close, unsigned repeat_alt) {
    if (index >= arr->measure_count) {
        return;
    }
    arr->measures[index] = (ArrMeasure){length, repeat_open, repeat_close, repeat_alt};
}

void arr_add_tempo(ArrSong* arr, size_t measure, double offset, double bpm) {
    if (bpm <= 0.0) {
        return;
    }
    for (size_t i = 0; i < arr->tempo_count; i++) {
        ArrTempo* t = &arr->tempos[i];
        if (t->measure == measure && fabs(t->offset - offset) < 1e-9 && fabs(t->bpm - bpm) < 1e-9) {
            return;
        }
    }
    if (arr->tempo_count == arr->tempo_cap) {
        size_t cap = arr->tempo_cap ? arr->tempo_cap * 2 : 16;
        ArrTempo* grown = realloc(arr->tempos, cap * sizeof(ArrTempo));
        if (!grown) {
            return;
        }
        arr->tempos = grown;
        arr->tempo_cap = cap;
    }
    arr->tempos[arr->tempo_count++] = (ArrTempo){measure, offset, bpm};
}

ArrTrack* arr_add_track_tuning(ArrSong* arr, const char* name, int string_count, const int* tuning) {
    if (arr->track_count == arr->track_cap) {
        size_t cap = arr->track_cap ? arr->track_cap * 2 : 4;
        ArrTrack* grown = realloc(arr->tracks, cap * sizeof(ArrTrack));
        if (!grown) {
            return NULL;
        }
        arr->tracks = grown;
        arr->track_cap = cap;
    }
    ArrTrack* t = &arr->tracks[arr->track_count++];
    memset(t, 0, sizeof(*t));
    t->name = son_strdup(name ? name : "");
    t->string_count = string_count > 0 ? string_count : 6;
    static const int standard[7] = {0, 64, 59, 55, 50, 45, 40};
    for (int i = 1; i <= SON_MAX_STRINGS; i++) {
        t->tuning[i] = tuning ? tuning[i] : standard[i];
    }
    return t;
}

ArrTrack* arr_add_track(ArrSong* arr, const char* name) {
    return arr_add_track_tuning(arr, name, 6, NULL);
}

static int ensure_clips(ArrTrack* track, size_t need) {
    if (track->clip_cap >= need) {
        return 1;
    }
    size_t cap = track->clip_cap ? track->clip_cap * 2 : 32;
    while (cap < need) {
        cap *= 2;
    }
    ArrClip* grown = realloc(track->clips, cap * sizeof(ArrClip));
    if (!grown) {
        return 0;
    }
    memset(grown + track->clip_cap, 0, (cap - track->clip_cap) * sizeof(ArrClip));
    track->clips = grown;
    track->clip_cap = cap;
    return 1;
}

void arr_track_add(ArrSong* arr, ArrTrack* track, size_t measure, double offset, int string, int fret, unsigned flags, int voice) {
    (void)arr;
    if (!track) {
        return;
    }
    if (!ensure_clips(track, measure + 1)) {
        return;
    }
    if (track->clip_count < measure + 1) {
        track->clip_count = measure + 1;
    }
    ArrClip* clip = &track->clips[measure];
    if (clip->count == clip->cap) {
        size_t cap = clip->cap ? clip->cap * 2 : 16;
        ArrNote* notes = realloc(clip->notes, cap * sizeof(ArrNote));
        if (!notes) {
            return;
        }
        clip->notes = notes;
        clip->cap = cap;
    }
    clip->notes[clip->count++] = (ArrNote){offset, string, fret, flags, voice};
}

static int build_sequence(const ArrSong* arr, size_t** out_seq, size_t* out_count, char** error) {
    size_t cap = arr->measure_count ? arr->measure_count * 2 : 1;
    size_t* seq = malloc(cap * sizeof(size_t));
    if (!seq) {
        son_set_error(error, "out of memory");
        return 0;
    }
    size_t count = 0;
    int repeat_open = 1;
    size_t repeat_start = 0;
    int repeat_number = 0;
    unsigned repeat_alt = 0;
    size_t i = 0;
    size_t guard = 0;
    while (i < arr->measure_count) {
        if (++guard > 1000000) {
            free(seq);
            son_set_error(error, "repeat expansion is too large");
            return 0;
        }
        const ArrMeasure* m = &arr->measures[i];
        if (m->repeat_open) {
            if (!(repeat_open && repeat_start == i)) {
                repeat_start = i;
                repeat_open = 1;
                repeat_number = 0;
                repeat_alt = 0;
            }
        } else {
            if (repeat_alt == 0 && m->repeat_alt > 0) {
                repeat_alt = m->repeat_alt;
            }
        }
        int play = 1;
        if (repeat_open && i != repeat_start && repeat_alt > 0) {
            unsigned bit = repeat_number < 31 ? (1u << repeat_number) : 0u;
            if ((repeat_alt & bit) == 0) {
                play = 0;
                if (m->repeat_close > 0) {
                    repeat_alt = 0;
                }
            }
        }
        if (play) {
            if (count == cap) {
                cap *= 2;
                size_t* grown = realloc(seq, cap * sizeof(size_t));
                if (!grown) {
                    free(seq);
                    son_set_error(error, "out of memory");
                    return 0;
                }
                seq = grown;
            }
            seq[count++] = i;
        }
        if (m->repeat_close > 0 && repeat_open && play) {
            if (repeat_number < m->repeat_close) {
                repeat_number++;
                i = repeat_start;
                repeat_alt = 0;
                continue;
            }
            repeat_open = 0;
            repeat_number = 0;
            repeat_alt = 0;
        }
        i++;
    }
    *out_seq = seq;
    *out_count = count;
    return 1;
}

static int cmp_arr_tempo(const void* a, const void* b) {
    const ArrTempo* x = a;
    const ArrTempo* y = b;
    if (x->measure != y->measure) return x->measure < y->measure ? -1 : 1;
    if (x->offset != y->offset) return x->offset < y->offset ? -1 : 1;
    return 0;
}

static int apply_tempos(ArrSong* arr, const size_t* seq, size_t seq_count, const double* starts, SonSong* song, char** error) {
    if (arr->tempo_count == 0 || arr->measure_count == 0) {
        return 1;
    }
    qsort(arr->tempos, arr->tempo_count, sizeof(ArrTempo), cmp_arr_tempo);
    double* start_bpm = malloc(arr->measure_count * sizeof(double));
    size_t* tempo_begin = malloc((arr->measure_count + 1) * sizeof(size_t));
    if (!start_bpm || !tempo_begin) {
        free(start_bpm);
        free(tempo_begin);
        son_set_error(error, "out of memory");
        return 0;
    }
    double running = song->bpm;
    size_t ti = 0;
    for (size_t i = 0; i < arr->measure_count; i++) {
        start_bpm[i] = running;
        tempo_begin[i] = ti;
        while (ti < arr->tempo_count && arr->tempos[ti].measure == i) {
            running = arr->tempos[ti].bpm;
            ti++;
        }
    }
    tempo_begin[arr->measure_count] = ti;

    double current = song->bpm;
    for (size_t k = 0; k < seq_count; k++) {
        size_t mi = seq[k];
        if (fabs(start_bpm[mi] - current) > 1e-9) {
            son_song_set_tempo_at(song, starts[k], start_bpm[mi], "arrangement");
            current = start_bpm[mi];
        }
        for (size_t e = tempo_begin[mi]; e < tempo_begin[mi + 1]; e++) {
            const ArrTempo* ev = &arr->tempos[e];
            double time = starts[k] + ev->offset;
            if (time < 0.0) {
                time = 0.0;
            }
            if (fabs(ev->bpm - current) > 1e-9 || time <= 0.0) {
                son_song_set_tempo_at(song, time, ev->bpm, "arrangement");
                current = ev->bpm;
            }
        }
    }
    free(start_bpm);
    free(tempo_begin);
    return 1;
}

int arr_finalize(ArrSong* arr, SonSong* song, char** error) {
    size_t* seq = NULL;
    size_t seq_count = 0;
    if (arr->measure_count > 0) {
        if (!build_sequence(arr, &seq, &seq_count, error)) {
            return 0;
        }
    }
    double* starts = calloc(seq_count ? seq_count : 1, sizeof(double));
    if (!starts) {
        free(seq);
        son_set_error(error, "out of memory");
        return 0;
    }
    double t = 0.0;
    for (size_t k = 0; k < seq_count; k++) {
        starts[k] = t;
        t += arr->measures[seq[k]].length;
    }
    if (!apply_tempos(arr, seq, seq_count, starts, song, error)) {
        free(starts);
        free(seq);
        return 0;
    }
    for (size_t ti = 0; ti < arr->track_count; ti++) {
        ArrTrack* src = &arr->tracks[ti];
        SonTrack* dst = son_song_add_track(song, src->name ? src->name : "");
        if (!dst) {
            free(starts);
            free(seq);
            son_set_error(error, "out of memory");
            return 0;
        }
        dst->percussion = src->percussion;
        dst->string_count = src->string_count;
        for (int s = 1; s <= SON_MAX_STRINGS; s++) {
            dst->tuning[s] = src->tuning[s];
        }
        for (size_t k = 0; k < seq_count; k++) {
            size_t mi = seq[k];
            if (mi >= src->clip_count) {
                continue;
            }
            ArrClip* clip = &src->clips[mi];
            for (size_t ni = 0; ni < clip->count; ni++) {
                ArrNote* n = &clip->notes[ni];
                son_track_add_note(song, dst, starts[k] + n->offset, n->string, n->fret, n->flags, n->voice);
            }
        }
    }
    free(starts);
    free(seq);
    return 1;
}

int arr_parse_double_list(const char* text, char delim, double** out, size_t* out_count) {
    *out = NULL;
    *out_count = 0;
    if (!text) {
        return 1;
    }
    size_t cap = 0;
    size_t count = 0;
    double* vals = NULL;
    const char* p = text;
    while (*p) {
        while (*p && (*p == delim || *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) {
            p++;
        }
        if (!*p) {
            break;
        }
        char* end = NULL;
        double v = strtod(p, &end);
        if (end == p) {
            if (*p == delim) {
                p++;
                continue;
            }
            break;
        }
        if (count == cap) {
            cap = cap ? cap * 2 : 8;
            double* grown = realloc(vals, cap * sizeof(double));
            if (!grown) {
                free(vals);
                return 0;
            }
            vals = grown;
        }
        vals[count++] = v;
        p = end;
    }
    *out = vals;
    *out_count = count;
    return 1;
}

int arr_parse_int_list(const char* text, char delim, int** out, size_t* out_count) {
    double* vals = NULL;
    size_t count = 0;
    if (!arr_parse_double_list(text, delim, &vals, &count)) {
        return 0;
    }
    int* ints = NULL;
    if (count > 0) {
        ints = malloc(count * sizeof(int));
        if (!ints) {
            free(vals);
            return 0;
        }
        for (size_t i = 0; i < count; i++) {
            ints[i] = (int)llround(vals[i]);
        }
    }
    free(vals);
    *out = ints;
    *out_count = count;
    return 1;
}
