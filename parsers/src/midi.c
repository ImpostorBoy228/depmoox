#include "../include/son_parsers.h"
#include "binreader.h"
#include "model.h"
#include "parsers.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct RawNote {
    uint64_t start;
    int pitch;
    int velocity;
} RawNote;

typedef struct RawTrack {
    char* name;
    RawNote* notes;
    size_t note_count;
    size_t note_cap;
    int has_percussion;
} RawTrack;

typedef struct ActiveNote {
    int channel;
    int pitch;
    int velocity;
    uint64_t start;
} ActiveNote;

typedef struct MidiEvent {
    uint64_t tick;
    int kind;
    int channel;
    int data1;
    int data2;
    uint8_t* meta;
    size_t meta_len;
} MidiEvent;

enum {
    EV_NOTE_OFF,
    EV_NOTE_ON,
    EV_META_TRACK_NAME,
    EV_META_TEMPO,
    EV_META_TIME_SIG,
    EV_OTHER
};

typedef struct TempoPoint {
    uint64_t tick;
    double bpm;
} TempoPoint;

static void raw_track_add_note(RawTrack* t, uint64_t start, int pitch, int velocity) {
    if (t->note_count == t->note_cap) {
        size_t cap = t->note_cap ? t->note_cap * 2 : 32;
        RawNote* notes = realloc(t->notes, cap * sizeof(RawNote));
        if (!notes) {
            return;
        }
        t->notes = notes;
        t->note_cap = cap;
    }
    t->notes[t->note_count++] = (RawNote){start, pitch, velocity};
}

static int cmp_event_tick(const void* a, const void* b) {
    const MidiEvent* x = a;
    const MidiEvent* y = b;
    if (x->tick != y->tick) return x->tick < y->tick ? -1 : 1;
    return 0;
}

static int read_track_events(BinReader* br, uint64_t end_pos, RawTrack* rt, uint64_t* out_end_tick, char** error) {
    uint64_t tick = 0;
    uint8_t running = 0;
    MidiEvent* events = NULL;
    size_t event_count = 0;
    size_t event_cap = 0;
    ActiveNote active[128];
    int active_count = 0;
    int status = 0;

    while (br->pos < end_pos && !br->error) {
        uint32_t delta = 0;
        if (!br_uleb128(br, &delta)) {
            son_set_error(error, "truncated MIDI delta time");
            goto fail;
        }
        tick += delta;
        uint8_t b = 0;
        if (!br_u8(br, &b)) {
            son_set_error(error, "truncated MIDI event");
            goto fail;
        }
        if (b == 0xFF) {
            running = 0;
            uint8_t type = 0;
            uint32_t len = 0;
            if (!br_u8(br, &type) || !br_uleb128(br, &len)) {
                son_set_error(error, "truncated MIDI meta event");
                goto fail;
            }
            const uint8_t* p = br_ptr(br, len);
            if (!p) {
                son_set_error(error, "truncated MIDI meta payload");
                goto fail;
            }
            if (type == 0x2F) {
                break;
            }
            if (type == 0x03 || type == 0x51 || type == 0x58) {
                if (event_count == event_cap) {
                    size_t cap = event_cap ? event_cap * 2 : 64;
                    MidiEvent* grown = realloc(events, cap * sizeof(MidiEvent));
                    if (!grown) {
                        son_set_error(error, "out of memory");
                        goto fail;
                    }
                    events = grown;
                    event_cap = cap;
                }
                MidiEvent* ev = &events[event_count++];
                memset(ev, 0, sizeof(*ev));
                ev->tick = tick;
                ev->kind = type == 0x03 ? EV_META_TRACK_NAME : (type == 0x51 ? EV_META_TEMPO : EV_META_TIME_SIG);
                if (type == 0x03) {
                    ev->meta = malloc((size_t)len + 1);
                    if (!ev->meta) {
                        son_set_error(error, "out of memory");
                        goto fail;
                    }
                    memcpy(ev->meta, p, len);
                    ev->meta[len] = 0;
                    ev->meta_len = len;
                } else if (type == 0x51 && len >= 3) {
                    ev->data1 = (p[0] << 16) | (p[1] << 8) | p[2];
                    ev->kind = EV_META_TEMPO;
                } else if (type == 0x58 && len >= 2) {
                    ev->data1 = p[0];
                    ev->data2 = p[1];
                }
            }
            continue;
        }
        if (b == 0xF0 || b == 0xF7) {
            running = 0;
            uint32_t len = 0;
            if (!br_uleb128(br, &len) || !br_ptr(br, len)) {
                son_set_error(error, "truncated MIDI sysex event");
                goto fail;
            }
            continue;
        }
        if (b >= 0x80 && b < 0xF0) {
            status = b;
            running = (uint8_t)b;
        } else if (b >= 0x80) {
            son_set_error(error, "unsupported MIDI status 0x%02X", b);
            goto fail;
        } else {
            if (!running) {
                son_set_error(error, "MIDI running status without previous status");
                goto fail;
            }
            status = running;
            br->pos--;
        }
        int cmd = status & 0xF0;
        int channel = status & 0x0F;
        int d1 = 0, d2 = 0;
        if (cmd == 0xC0 || cmd == 0xD0) {
            uint8_t x = 0;
            if (!br_u8(br, &x)) {
                son_set_error(error, "truncated MIDI channel message");
                goto fail;
            }
            d1 = x;
        } else {
            uint8_t x = 0, y = 0;
            if (!br_u8(br, &x) || !br_u8(br, &y)) {
                son_set_error(error, "truncated MIDI channel message");
                goto fail;
            }
            d1 = x;
            d2 = y;
        }
        if (cmd == 0x80 || (cmd == 0x90 && d2 == 0)) {
            if (event_count == event_cap) {
                size_t cap = event_cap ? event_cap * 2 : 64;
                MidiEvent* grown = realloc(events, cap * sizeof(MidiEvent));
                if (!grown) {
                    son_set_error(error, "out of memory");
                    goto fail;
                }
                events = grown;
                event_cap = cap;
            }
            events[event_count++] = (MidiEvent){tick, cmd == 0x80 ? EV_NOTE_OFF : EV_NOTE_OFF, channel, d1, 0, NULL, 0};
        } else if (cmd == 0x90) {
            if (event_count == event_cap) {
                size_t cap = event_cap ? event_cap * 2 : 64;
                MidiEvent* grown = realloc(events, cap * sizeof(MidiEvent));
                if (!grown) {
                    son_set_error(error, "out of memory");
                    goto fail;
                }
                events = grown;
                event_cap = cap;
            }
            events[event_count++] = (MidiEvent){tick, EV_NOTE_ON, channel, d1, d2, NULL, 0};
        }
    }
    if (br->error) {
        son_set_error(error, "truncated MIDI track");
        goto fail;
    }
    qsort(events, event_count, sizeof(MidiEvent), cmp_event_tick);

    size_t i = 0;
    while (i < event_count) {
        uint64_t t = events[i].tick;
        size_t j = i;
        while (j < event_count && events[j].tick == t) {
            j++;
        }
        for (size_t k = i; k < j; k++) {
            MidiEvent* ev = &events[k];
            if (ev->kind == EV_META_TRACK_NAME && !rt->name && ev->meta) {
                rt->name = son_strdup(ev->meta);
            }
        }
        for (size_t k = i; k < j; k++) {
            MidiEvent* ev = &events[k];
            if (ev->kind == EV_NOTE_OFF) {
                for (int a = 0; a < active_count; a++) {
                    if (active[a].channel == ev->channel && active[a].pitch == ev->data1) {
                        if (ev->channel == 9) {
                            rt->has_percussion = 1;
                        } else {
                            raw_track_add_note(rt, active[a].start, active[a].pitch, active[a].velocity);
                        }
                        active[a] = active[--active_count];
                        break;
                    }
                }
            }
        }
        for (size_t k = i; k < j; k++) {
            MidiEvent* ev = &events[k];
            if (ev->kind == EV_NOTE_ON) {
                int found = 0;
                for (int a = 0; a < active_count; a++) {
                    if (active[a].channel == ev->channel && active[a].pitch == ev->data1) {
                        found = 1;
                        break;
                    }
                }
                if (!found && active_count < (int)(sizeof(active) / sizeof(active[0]))) {
                    active[active_count++] = (ActiveNote){ev->channel, ev->data1, ev->data2, t};
                }
            }
        }
        i = j;
    }
    if (out_end_tick) {
        *out_end_tick = tick;
    }
    for (size_t k = 0; k < event_count; k++) {
        free(events[k].meta);
    }
    free(events);
    return 1;
fail:
    for (size_t k = 0; k < event_count; k++) {
        free(events[k].meta);
    }
    free(events);
    return 0;
}

typedef struct TempoCollect {
    TempoPoint* points;
    size_t count;
    size_t cap;
} TempoCollect;

static void collect_tempo(TempoCollect* tc, uint64_t tick, double bpm) {
    if (tc->count == tc->cap) {
        size_t cap = tc->cap ? tc->cap * 2 : 8;
        TempoPoint* p = realloc(tc->points, cap * sizeof(TempoPoint));
        if (!p) return;
        tc->points = p;
        tc->cap = cap;
    }
    tc->points[tc->count++] = (TempoPoint){tick, bpm};
}

static int cmp_tempo(const void* a, const void* b) {
    const TempoPoint* x = a;
    const TempoPoint* y = b;
    if (x->tick != y->tick) return x->tick < y->tick ? -1 : 1;
    return 0;
}

static void allocate_track_notes(SonSong* song, SonTrack* track, const RawTrack* rt, uint16_t division) {
    if (rt->note_count == 0) {
        return;
    }
    RawNote* sorted = malloc(rt->note_count * sizeof(RawNote));
    if (!sorted) {
        return;
    }
    memcpy(sorted, rt->notes, rt->note_count * sizeof(RawNote));
    for (size_t i = 1; i < rt->note_count; i++) {
        RawNote key = sorted[i];
        size_t j = i;
        while (j > 0 && (sorted[j - 1].start > key.start || (sorted[j - 1].start == key.start && sorted[j - 1].pitch < key.pitch))) {
            sorted[j] = sorted[j - 1];
            j--;
        }
        sorted[j] = key;
    }
    size_t i = 0;
    while (i < rt->note_count) {
        size_t j = i;
        while (j < rt->note_count && sorted[j].start == sorted[i].start) {
            j++;
        }
        int used[7] = {0};
        int last_pitch = -1;
        for (size_t k = i; k < j; k++) {
            if (sorted[k].pitch == last_pitch) {
                continue;
            }
            last_pitch = sorted[k].pitch;
            int best_string = 0;
            int best_fret = 0;
            for (int s = 1; s <= SON_MAX_STRINGS; s++) {
                int open = track->tuning[s];
                if (used[s]) {
                    continue;
                }
                int fret = sorted[k].pitch - open;
                if (fret < 0 || fret > 29) {
                    continue;
                }
                if (best_string == 0 || fret < best_fret) {
                    best_string = s;
                    best_fret = fret;
                }
            }
            if (best_string == 0) {
                son_song_warn(song, "track '%s': MIDI note %d cannot be placed on a 6-string guitar and was dropped", track->name, sorted[k].pitch);
            } else {
                used[best_string] = 1;
                son_track_add_note(song, track, (double)sorted[k].start / (double)division, best_string, best_fret, 0, 0);
            }
        }
        i = j;
    }
    free(sorted);
}

int parse_midi(const uint8_t* data, size_t size, SonSong* song, char** error) {
    (void)song;
    BinReader br;
    br_init(&br, data, size, 1);
    uint8_t magic[4];
    if (!br_bytes(&br, magic, 4) || memcmp(magic, "MThd", 4) != 0) {
        son_set_error(error, "not a MIDI file");
        return 0;
    }
    uint32_t header_len = 0;
    if (!br_u32(&br, &header_len) || header_len < 6) {
        son_set_error(error, "invalid MIDI header length");
        return 0;
    }
    uint16_t format = 0, ntracks = 0, division = 0;
    if (!br_u16(&br, &format) || !br_u16(&br, &ntracks) || !br_u16(&br, &division)) {
        son_set_error(error, "truncated MIDI header");
        return 0;
    }
    if (division & 0x8000) {
        son_set_error(error, "SMPTE MIDI timing is not supported");
        return 0;
    }
    if (division == 0) {
        son_set_error(error, "MIDI division is zero");
        return 0;
    }
    if (format > 2) {
        son_set_error(error, "unsupported MIDI format %u", format);
        return 0;
    }
    if (br_skip(&br, header_len - 6) == 0) {
        son_set_error(error, "truncated MIDI header");
        return 0;
    }

    RawTrack* raw = calloc(ntracks ? ntracks : 1, sizeof(RawTrack));
    if (!raw) {
        son_set_error(error, "out of memory");
        return 0;
    }
    TempoCollect tempo = {0};
    int time_sig_variant = 0;
    int first_num = 0, first_den = 0;
    int have_time_sig = 0;
    int tempos_different = 0;
    double first_bpm = 0.0;

    for (uint16_t t = 0; t < ntracks; t++) {
        uint8_t id[4];
        if (!br_bytes(&br, id, 4) || memcmp(id, "MTrk", 4) != 0) {
            son_set_error(error, "missing MIDI track chunk %u", t + 1);
            goto fail;
        }
        uint32_t track_len = 0;
        if (!br_u32(&br, &track_len)) {
            son_set_error(error, "truncated MIDI track header");
            goto fail;
        }
        if (track_len > br_remaining(&br)) {
            son_set_error(error, "truncated MIDI track %u", t + 1);
            goto fail;
        }
        size_t track_end = br.pos + track_len;
        BinReader sub;
        br_init(&sub, data + br.pos, track_len, 1);
        uint64_t end_tick = 0;
        if (!read_track_events(&sub, track_len, &raw[t], &end_tick, error)) {
            br.pos = track_end;
            goto fail;
        }
        br.pos = track_end;
        (void)end_tick;
        /* Scan meta events again in memory order for tempo/time signature. */
        BinReader mb;
        br_init(&mb, data + track_end - track_len, track_len, 1);
        uint64_t tick = 0;
        uint8_t running = 0;
        while (mb.pos < track_len && !mb.error) {
            uint32_t delta = 0;
            if (!br_uleb128(&mb, &delta)) break;
            tick += delta;
            uint8_t b = 0;
            if (!br_u8(&mb, &b)) break;
            if (b == 0xFF) {
                running = 0;
                uint8_t type = 0;
                uint32_t len = 0;
                if (!br_u8(&mb, &type) || !br_uleb128(&mb, &len)) break;
                const uint8_t* p = br_ptr(&mb, len);
                if (!p) break;
                if (type == 0x2F) break;
                if (type == 0x51 && len >= 3) {
                    uint32_t us = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
                    if (us > 0) {
                        double bpm = 60000000.0 / (double)us;
                        if (first_bpm == 0.0) {
                            first_bpm = bpm;
                        } else if (fabs(bpm - first_bpm) > 0.0001) {
                            tempos_different = 1;
                        }
                        collect_tempo(&tempo, tick, bpm);
                    }
                } else if (type == 0x58 && len >= 2) {
                    if (!have_time_sig) {
                        have_time_sig = 1;
                        first_num = p[0];
                        first_den = p[1];
                    } else if (p[0] != first_num || p[1] != first_den) {
                        time_sig_variant = 1;
                    }
                }
            } else if (b == 0xF0 || b == 0xF7) {
                running = 0;
                uint32_t len = 0;
                if (!br_uleb128(&mb, &len) || !br_ptr(&mb, len)) break;
            } else if (b >= 0x80 && b < 0xF0) {
                running = (uint8_t)b;
                if ((b & 0xF0) == 0xC0 || (b & 0xF0) == 0xD0) {
                    if (!br_skip(&mb, 1)) break;
                } else {
                    if (!br_skip(&mb, 2)) break;
                }
            } else if (b < 0x80 && running) {
                int cmd = running & 0xF0;
                if (cmd != 0xC0 && cmd != 0xD0) {
                    if (!br_skip(&mb, 1)) break;
                }
            } else {
                break;
            }
        }
    }

    if (tempo.count > 0) {
        qsort(tempo.points, tempo.count, sizeof(TempoPoint), cmp_tempo);
        double bpm0 = tempo.points[0].bpm;
        son_song_set_tempo(song, bpm0, "MIDI");
        if (tempos_different) {
            son_song_warn(song, "MIDI contains tempo changes; only the initial %.3f bpm is kept", bpm0);
        }
    }
    if (time_sig_variant) {
        son_song_warn(song, "MIDI contains time signature changes; they are not represented in SON");
    }
    (void)song;

    int any_notes = 0;
    for (uint16_t t = 0; t < ntracks; t++) {
        if (raw[t].note_count > 0 || raw[t].has_percussion) {
            any_notes = 1;
        }
    }
    if (!any_notes) {
        son_song_warn(song, "MIDI file contains no note events");
    }

    for (uint16_t t = 0; t < ntracks; t++) {
        RawTrack* rt = &raw[t];
        if (rt->note_count == 0 && !rt->has_percussion) {
            continue;
        }
        if (rt->has_percussion && rt->note_count == 0) {
            SonTrack* track = son_song_add_track(song, rt->name ? rt->name : "Percussion");
            if (track) {
                track->percussion = 1;
            }
            continue;
        }
        if (rt->has_percussion) {
            son_song_warn(song, "MIDI track %u: percussion channel 10 notes were dropped", t + 1);
        }
        char default_name[64];
        if (!rt->name) {
            snprintf(default_name, sizeof(default_name), "Track %u", t + 1);
        }
        SonTrack* track = son_song_add_track(song, rt->name ? rt->name : default_name);
        if (!track) {
            son_set_error(error, "out of memory");
            goto fail;
        }
        allocate_track_notes(song, track, rt, division);
    }

    for (uint16_t t = 0; t < ntracks; t++) {
        free(raw[t].name);
        free(raw[t].notes);
    }
    free(raw);
    free(tempo.points);
    return 1;
fail:
    for (uint16_t t = 0; t < ntracks; t++) {
        free(raw[t].name);
        free(raw[t].notes);
    }
    free(raw);
    free(tempo.points);
    return 0;
}
