#include "../include/son_parsers.h"
#include "model.h"
#include "parsers.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct OutNote {
    long long tick;
    int string;
    int fret;
    unsigned flags;
    int voice;
    int order;
} OutNote;

typedef struct TickGroup {
    long long tick;
    OutNote strings[SON_MAX_STRINGS];
    int present[SON_MAX_STRINGS];
    int duplicate_warned[SON_MAX_STRINGS];
} TickGroup;

typedef struct TempoTick {
    long long tick;
    double bpm;
    size_t order;
} TempoTick;

static int cmp_out_note(const void* a, const void* b) {
    const OutNote* x = a;
    const OutNote* y = b;
    if (x->tick != y->tick) return x->tick < y->tick ? -1 : 1;
    if (x->voice != y->voice) return x->voice < y->voice ? -1 : 1;
    if (x->string != y->string) return x->string < y->string ? -1 : 1;
    if (x->order != y->order) return x->order < y->order ? -1 : 1;
    return 0;
}

static void format_bpm(double bpm, char* out, size_t out_size) {
    if (fabs(bpm - round(bpm)) < 0.0005) {
        snprintf(out, out_size, "%.0f", round(bpm));
    } else {
        snprintf(out, out_size, "%.3f", bpm);
        size_t n = strlen(out);
        while (n > 0 && out[n - 1] == '0') {
            out[--n] = '\0';
        }
        if (n > 0 && out[n - 1] == '.') {
            out[--n] = '\0';
        }
    }
}

static int cmp_tempo_tick(const void* a, const void* b) {
    const TempoTick* x = a;
    const TempoTick* y = b;
    if (x->tick != y->tick) return x->tick < y->tick ? -1 : 1;
    if (x->order != y->order) return x->order < y->order ? -1 : 1;
    return 0;
}

static void write_tick_group(FILE* f, long long tick, const TickGroup* g, const char* bpm) {
    fprintf(f, "    \"%lld\": {\n", tick);
    if (bpm) {
        fprintf(f, "        \"special\": {\n");
        fprintf(f, "            \"bpm\": \"%s\"\n", bpm);
        fprintf(f, "        }\n");
    }
    fprintf(f, "        \"strings\": {\n");
    for (int s = 0; s < SON_MAX_STRINGS; s++) {
        fprintf(f, "            \"%d\": \"", s + 1);
        if (g && g->present[s]) {
            const OutNote* n = &g->strings[s];
            if (n->flags & (SON_NOTE_DEAD | SON_NOTE_MUTED | SON_NOTE_GHOST)) {
                fputc('x', f);
            } else {
                fprintf(f, "%d", n->fret);
            }
        }
        fprintf(f, "\"\n");
    }
    fprintf(f, "        }\n");
    fprintf(f, "    }\n");
}

static int has_strike(const SonTrack* track) {
    for (size_t i = 0; i < track->note_count; i++) {
        if ((track->notes[i].flags & SON_NOTE_TIED) == 0) {
            return 1;
        }
    }
    return 0;
}

int son_write_song(const SonSong* song, const char* path, int track_number, char** error) {
    if (!song) {
        son_set_error(error, "no song to write");
        return 0;
    }
    int selected = -1;
    if (track_number > 0) {
        if ((size_t)track_number > song->track_count) {
            son_set_error(error, "track %d does not exist (song has %zu tracks)", track_number, song->track_count);
            return 0;
        }
        selected = track_number - 1;
    } else {
        for (size_t i = 0; i < song->track_count; i++) {
            if (!song->tracks[i].percussion && has_strike(&song->tracks[i])) {
                selected = (int)i;
                break;
            }
        }
        if (selected < 0) {
            for (size_t i = 0; i < song->track_count; i++) {
                if (has_strike(&song->tracks[i])) {
                    selected = (int)i;
                    son_song_warn((SonSong*)song, "no non-percussion track with notes found; using track %zu", i + 1);
                    break;
                }
            }
        }
        if (selected < 0) {
            son_set_error(error, "no track with playable notes found");
            return 0;
        }
    }
    const SonTrack* track = &song->tracks[selected];
    if (track->percussion) {
        son_song_warn((SonSong*)song, "selected track %d is a percussion track", selected + 1);
    }
    int tpb = song->tpb > 0 ? song->tpb : SON_TPB;

    OutNote* notes = NULL;
    size_t note_count = 0;
    if (track->note_count > 0) {
        notes = malloc(track->note_count * sizeof(OutNote));
        if (!notes) {
            son_set_error(error, "out of memory");
            return 0;
        }
    }
    for (size_t i = 0; i < track->note_count; i++) {
        const SonNote* note = &track->notes[i];
        if (note->flags & SON_NOTE_TIED) {
            continue;
        }
        double units = note->time * (double)tpb;
        long long rounded = llround(units);
        if (fabs(units - (double)rounded) > 0.001) {
            son_song_warn((SonSong*)song, "note at non-integer tick position %.4f was rounded to %lld", units, rounded);
        }
        long long tick = rounded + 1;
        if (tick < 1) {
            son_song_warn((SonSong*)song, "note before the start of the timeline was moved to tick 1");
            tick = 1;
        }
        notes[note_count].tick = tick;
        notes[note_count].string = note->string;
        notes[note_count].fret = note->fret;
        notes[note_count].flags = note->flags;
        notes[note_count].voice = note->voice;
        notes[note_count].order = note->order;
        note_count++;
    }
    qsort(notes, note_count, sizeof(OutNote), cmp_out_note);

    size_t group_count = 0;
    size_t group_cap = 0;
    TickGroup* groups = NULL;
    for (size_t i = 0; i < note_count; i++) {
        OutNote* n = &notes[i];
        if (n->string < 1 || n->string > SON_MAX_STRINGS) {
            continue;
        }
        if (group_count == 0 || groups[group_count - 1].tick != n->tick) {
            if (group_count == group_cap) {
                size_t cap = group_cap ? group_cap * 2 : 128;
                TickGroup* grown = realloc(groups, cap * sizeof(TickGroup));
                if (!grown) {
                    free(groups);
                    free(notes);
                    son_set_error(error, "out of memory");
                    return 0;
                }
                groups = grown;
                group_cap = cap;
            }
            TickGroup* g = &groups[group_count++];
            memset(g, 0, sizeof(*g));
            g->tick = n->tick;
        }
        TickGroup* g = &groups[group_count - 1];
        int s = n->string - 1;
        if (g->present[s]) {
            if (!g->duplicate_warned[s]) {
                son_song_warn((SonSong*)song, "multiple notes on string %d at tick %lld; keeping the first voice", n->string, n->tick);
                g->duplicate_warned[s] = 1;
            }
            continue;
        }
        g->present[s] = 1;
        g->strings[s] = *n;
    }

    TempoTick* tempo_ticks = NULL;
    size_t tempo_tick_count = 0;
    if (song->tempo_count > 0) {
        tempo_ticks = malloc(song->tempo_count * sizeof(TempoTick));
        if (!tempo_ticks) {
            free(groups);
            free(notes);
            son_set_error(error, "out of memory");
            return 0;
        }
        for (size_t i = 0; i < song->tempo_count; i++) {
            long long tick = llround(song->tempos[i].time * (double)tpb) + 1;
            if (tick < 1) {
                tick = 1;
            }
            tempo_ticks[tempo_tick_count++] = (TempoTick){tick, song->tempos[i].bpm, i};
        }
        qsort(tempo_ticks, tempo_tick_count, sizeof(TempoTick), cmp_tempo_tick);
    }

    FILE* f = fopen(path, "wb");
    if (!f) {
        free(tempo_ticks);
        free(groups);
        free(notes);
        son_set_error(error, "cannot open output file '%s'", path);
        return 0;
    }
    char bpm[64];
    format_bpm(song->bpm, bpm, sizeof(bpm));
    fprintf(f, "{\n");
    fprintf(f, "\"info\": {\n");
    fprintf(f, "    \"bpm\": \"%s\"\n", bpm);
    fprintf(f, "    \"tpb\": \"%d\" ; ticks per beat\n", tpb);
    fprintf(f, "}\n\n");
    fprintf(f, "\"ticks\": {\n");
    size_t gi = 0;
    size_t ti = 0;
    double current_bpm = song->bpm;
    char tempo_bpm[64];
    while (gi < group_count || ti < tempo_tick_count) {
        long long group_tick = gi < group_count ? groups[gi].tick : LLONG_MAX;
        long long tempo_tick = ti < tempo_tick_count ? tempo_ticks[ti].tick : LLONG_MAX;
        if (tempo_tick < group_tick) {
            size_t next = ti;
            double event_bpm = tempo_ticks[next].bpm;
            while (next < tempo_tick_count && tempo_ticks[next].tick == tempo_tick) {
                event_bpm = tempo_ticks[next].bpm;
                next++;
            }
            if (tempo_tick > 1 && fabs(event_bpm - current_bpm) > 0.0005) {
                format_bpm(event_bpm, tempo_bpm, sizeof(tempo_bpm));
                write_tick_group(f, tempo_tick, NULL, tempo_bpm);
            }
            current_bpm = event_bpm;
            ti = next;
        } else if (group_tick < tempo_tick) {
            write_tick_group(f, group_tick, &groups[gi], NULL);
            gi++;
        } else {
            size_t next = ti;
            double event_bpm = current_bpm;
            while (next < tempo_tick_count && tempo_ticks[next].tick == tempo_tick) {
                event_bpm = tempo_ticks[next].bpm;
                next++;
            }
            if (tempo_tick > 1 && fabs(event_bpm - current_bpm) > 0.0005) {
                format_bpm(event_bpm, tempo_bpm, sizeof(tempo_bpm));
                write_tick_group(f, group_tick, &groups[gi], tempo_bpm);
            } else {
                write_tick_group(f, group_tick, &groups[gi], NULL);
            }
            current_bpm = event_bpm;
            gi++;
            ti = next;
        }
    }
    fprintf(f, "}\n");
    fprintf(f, "}\n");

    int ok = !ferror(f);
    if (fclose(f) != 0) {
        ok = 0;
    }
    free(tempo_ticks);
    free(groups);
    free(notes);
    if (!ok) {
        son_set_error(error, "failed writing output file '%s'", path);
        return 0;
    }
    return 1;
}

size_t son_song_track_count(const SonSong* song) {
    return song ? song->track_count : 0;
}

const char* son_song_track_name(const SonSong* song, size_t index) {
    if (!song || index >= song->track_count) {
        return "";
    }
    return song->tracks[index].name ? song->tracks[index].name : "";
}

const char* son_format_name(SonFormat format) {
    switch (format) {
        case SON_FORMAT_GP1: return "Guitar Pro 1";
        case SON_FORMAT_GP2: return "Guitar Pro 2";
        case SON_FORMAT_GP3: return "Guitar Pro 3";
        case SON_FORMAT_GP4: return "Guitar Pro 4";
        case SON_FORMAT_GP5: return "Guitar Pro 5";
        case SON_FORMAT_GPX: return "Guitar Pro 6+/GPX";
        case SON_FORMAT_MIDI: return "MIDI";
        case SON_FORMAT_TG: return "TuxGuitar 2.x";
        case SON_FORMAT_TG_LEGACY: return "TuxGuitar legacy";
        case SON_FORMAT_PTB: return "PowerTab";
        case SON_FORMAT_TEF2: return "TablEdit v2";
        case SON_FORMAT_TEF3: return "TablEdit v3";
        default: return "unknown";
    }
}
