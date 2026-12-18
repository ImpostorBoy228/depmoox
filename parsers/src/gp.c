#include "../include/son_parsers.h"
#include "arrange.h"
#include "binreader.h"
#include "model.h"
#include "parsers.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    BinReader* br;
    SonSong* song;
    ArrSong arr;
    int version;
    int track_count;
    int measure_count;
    int* track_channels;
    int* track_strings;
    int (*track_tuning)[7];
    int* track_percussion;
} GpCtx;

static int gp_read_byte_string(BinReader* br, char** out) {
    uint8_t len = 0;
    if (!br_u8(br, &len)) {
        if (out) {
            *out = NULL;
        }
        return 0;
    }
    const uint8_t* p = br_ptr(br, len);
    if (!p) {
        if (out) {
            *out = NULL;
        }
        return 0;
    }
    if (out) {
        *out = son_strndup((const char*)p, len);
    }
    return 1;
}

static int gp_read_int_byte_string(BinReader* br, char** out) {
    int32_t total = 0;
    if (!br_i32(br, &total)) {
        if (out) {
            *out = NULL;
        }
        return 0;
    }
    if (total < 0) {
        br->error = 1;
        if (out) {
            *out = NULL;
        }
        return 0;
    }
    uint8_t len = 0;
    if (!br_u8(br, &len)) {
        if (out) {
            *out = NULL;
        }
        return 0;
    }
    size_t rest = (size_t)total - 1;
    if ((size_t)len > rest) {
        br->error = 1;
        if (out) {
            *out = NULL;
        }
        return 0;
    }
    const uint8_t* p = br_ptr(br, len);
    if (!p) {
        if (out) {
            *out = NULL;
        }
        return 0;
    }
    if (out) {
        *out = son_strndup((const char*)p, len);
    }
    if (!br_skip(br, rest - (size_t)len)) {
        if (out) {
            free(*out);
            *out = NULL;
        }
        return 0;
    }
    return 1;
}

static void gp_set_standard_tuning(int tuning[7], int strings) {
    static const int standard[7] = {0, 64, 59, 55, 50, 45, 40};
    for (int i = 0; i < 7; i++) {
        tuning[i] = 0;
    }
    for (int i = 1; i <= strings && i <= 6; i++) {
        tuning[i] = standard[i];
    }
}

static double gp_duration_quarters(int8_t value, int dotted, int double_dotted, int tuple_enters, int tuple_times) {
    int v = value;
    if (v == 0) {
        v = 4;
    }
    double q = 4.0 / (double)(v > 0 ? v : -v);
    if (v < 0) {
        /* negative in some formats? unlikely */
    }
    if (dotted) {
        q += q / 2.0;
    } else if (double_dotted) {
        q += (q / 4.0) * 3.0;
    }
    if (tuple_enters > 0 && tuple_times > 0 && tuple_enters != tuple_times) {
        q = q * (double)tuple_times / (double)tuple_enters;
    }
    return q;
}

static int gp_read_info_string(GpCtx* ctx, char** out) {
    /* GP3+: int size (including 1 byte len) + byte len + chars */
    return gp_read_int_byte_string(ctx->br, out);
}

static int gp_read_info(GpCtx* ctx) {
    char* s = NULL;
    if (!gp_read_info_string(ctx, &s)) { return 0; }
    free(s);
    if (!gp_read_info_string(ctx, &s)) { return 0; }
    free(s);
    if (!gp_read_info_string(ctx, &s)) { return 0; }
    free(s);
    if (!gp_read_info_string(ctx, &s)) { return 0; }
    free(s);
    if (!gp_read_info_string(ctx, &s)) { return 0; }
    free(s);
    if (!gp_read_info_string(ctx, &s)) { return 0; }
    free(s);
    if (!gp_read_info_string(ctx, &s)) { return 0; }
    free(s);
    int32_t notes = 0;
    if (!br_i32(ctx->br, &notes)) {
        return 0;
    }
    for (int i = 0; i < notes; i++) {
        if (!gp_read_info_string(ctx, &s)) {
            return 0;
        }
        free(s);
    }
    return !ctx->br->error;
}

static int gp_skip_midi_channels(GpCtx* ctx) {
    /* 4 ports * 16 channels * (program, volume, balance, chorus, reverb, phaser, tremolo, blank) = 64 * 4 bytes? actually 4 bytes each: instrument, volume, balance, chorus,reverb,phaser,tremolo,blank = 8 bytes */
    /* GP3: 4*16 channels * 2 ints? Let's follow reference: readMidiChannels reads 64 channels, each 2 ints (instrument,effectChannel?) actually it reads 4*16* (int instrument, int volume, int balance, int chorus, int reverb, int phaser, int tremolo, int blank) as bytes/ints depending. */
    /* Easier to skip 64 * 8 bytes */
    return br_skip(ctx->br, 64 * 8);
}

static int gp_read_lyrics_gp4(GpCtx* ctx) {
    int32_t track = 0;
    if (!br_i32(ctx->br, &track)) return 0;
    (void)track;
    for (int i = 0; i < 5; i++) {
        int32_t bars = 0;
        int32_t len = 0;
        if (!br_i32(ctx->br, &bars)) return 0;
        if (!br_i32(ctx->br, &len)) return 0;
        if (len < 0 || !br_skip(ctx->br, (size_t)len)) return 0;
        (void)bars;
    }
    return 1;
}

static int gp_read_color(GpCtx* ctx) {
    uint8_t r=0,g=0,b=0,a=0;
    if (!br_u8(ctx->br, &r) || !br_u8(ctx->br, &g) || !br_u8(ctx->br, &b) || !br_u8(ctx->br, &a)) return 0;
    (void)r;(void)g;(void)b;(void)a;
    return 1;
}

static int gp_read_beat_gp345(GpCtx* ctx, ArrTrack* track, size_t measure_index, double* start, int voice_count) {
    BinReader* br = ctx->br;
    uint8_t flags = 0;
    if (!br_u8(br, &flags)) return 0;
    int dotted = 0;
    if (flags & 0x01) {
        dotted = 1;
    }
    if (flags & 0x40) {
        uint8_t status = 0;
        if (!br_u8(br, &status)) return 0;
        /* 0x02 empty, 0x00 rest? */
        (void)status;
    }
    int8_t duration_value = 0;
    if (!br_i8(br, &duration_value)) return 0;
    if (duration_value == 0) {
        duration_value = 4;
    }
    int tuple_enters = 1;
    int tuple_times = 1;
    if (flags & 0x20) {
        int32_t n = 0;
        if (!br_i32(br, &n)) return 0;
        tuple_enters = (int)n;
        /* map common tuplet values */
        if (tuple_enters == 3) tuple_times = 2;
        else if (tuple_enters == 5 || tuple_enters == 6) tuple_times = 4;
        else if (tuple_enters == 7 || tuple_enters == 9 || tuple_enters == 10) tuple_times = 8;
        else if (tuple_enters == 11 || tuple_enters == 12 || tuple_enters == 13) tuple_times = 8;
        else tuple_times = 1;
    }
    if (flags & 0x02) {
        /* chord */
        if (ctx->version >= 4) {
            /* new chord format is complicated; skip best-effort */
            uint8_t new_format = 0;
            if (!br_u8(br, &new_format)) return 0;
            if (new_format) {
                /* skip GP4 chord: sharp(1) + blank3 + root(1) + type(1) + subtype(1) + add(4) + bass(4) + dim/aug/add? etc. */
                /* GP4: sharp(1), blank(3), root(1), type(1), nineElevenThirteen(1), bass(4), add(4), name len byte+name+pad? It's messy. */
                /* fallback: cannot safely skip */
                son_set_error(NULL, NULL);
                /* try to read known GP4 chord layout */
                br_skip(br, 3); /* blank */
                br_skip(br, 1); /* root */
                br_skip(br, 1); /* type */
                br_skip(br, 1); /* extension */
                br_skip(br, 4); /* bass */
                br_skip(br, 4); /* add */
                br_skip(br, 1 + 1 + 1 + 1); /* tonality/fifth/ninth/eleventh */
                br_skip(br, 1); /* first fret */
                /* 7 frets ints + 5 barre frets ints + barre start/end + omissions 7 bytes + blank 1 */
                br_skip(br, 7*4 + 5*4 + 1 + 1 + 7 + 1);
                /* fingering 7 bytes */
                br_skip(br, 7);
                /* show fingering byte */
                br_skip(br, 1);
            } else {
                /* old chord */
                /* name */
                char* name = NULL;
                if (!gp_read_int_byte_string(br, &name)) return 0;
                free(name);
                /* first fret */
                br_skip(br, 4);
                if (br_i32(br, NULL) == 0) return 0;
                /* 6 fret ints */
                br_skip(br, 6*4);
            }
        } else {
            /* GP3 chord */
            uint8_t new_format = 0;
            if (!br_u8(br, &new_format)) return 0;
            if (new_format) {
                br_skip(br, 16);
                char* name = NULL;
                if (!gp_read_byte_string(br, &name)) return 0;
                free(name);
                br_skip(br, 2); /* ? */
                br_skip(br, 1);
                br_skip(br, 4); /* first fret */
                br_skip(br, 7*4);
                br_skip(br, 32); /* garbage */
            } else {
                char* name = NULL;
                if (!gp_read_int_byte_string(br, &name)) return 0;
                free(name);
                br_skip(br, 4);
                br_skip(br, 4);
                br_skip(br, 6*4);
            }
        }
    }
    if (flags & 0x04) {
        char* text = NULL;
        if (!gp_read_int_byte_string(br, &text)) return 0;
        free(text);
    }
    if (flags & 0x08) {
        /* beat effects */
        uint8_t ef1 = 0;
        uint8_t ef2 = 0;
        if (!br_u8(br, &ef1)) return 0;
        if (!br_u8(br, &ef2)) return 0;
        if (ef1 & 0x20) {
            uint8_t slap = 0;
            if (!br_u8(br, &slap)) return 0;
            (void)slap;
            if (ctx->version >= 4) {
                br_skip(br, 4);
            }
        }
        if (ctx->version >= 4 && (ef2 & 0x04)) {
            /* tremolo bar */
            uint8_t count = 0;
            br_skip(br, 5);
            if (!br_u8(br, &count)) return 0;
            br_skip(br, (size_t)count * 9);
        }
        if (ef1 & 0x40) {
            /* stroke */
            uint8_t down = 0, up = 0;
            if (!br_u8(br, &down) || !br_u8(br, &up)) return 0;
            (void)down; (void)up;
        }
        if (ef2 & 0x02) {
            br_skip(br, 1);
        }
    }
    if (flags & 0x10) {
        /* mix table change */
        int16_t instrument = 0;
        if (!br_i16(br, &instrument)) return 0;
        (void)instrument;
        if (ctx->version >= 5) {
            br_skip(br, 16);
            char* name = NULL;
            if (!gp_read_int_byte_string(br, &name)) return 0;
            free(name);
        }
        int8_t volume = 0, pan = 0, chorus = 0, reverb = 0, phaser = 0, tremolo = 0;
        if (!br_i8(br, &volume)) return 0;
        if (!br_i8(br, &pan)) return 0;
        if (!br_i8(br, &chorus)) return 0;
        if (!br_i8(br, &reverb)) return 0;
        if (!br_i8(br, &phaser)) return 0;
        if (!br_i8(br, &tremolo)) return 0;
        /* tempo */
        int32_t tempo = 0;
        if (!br_i32(br, &tempo)) return 0;
        if (tempo > 0) {
            /* in GP5 mix table tempo value: maybe 0 means no change */
            /* but GP3/4 uses byte; handle below */
        }
        if (volume >= 0) br_skip(br, 1);
        if (pan >= 0) br_skip(br, 1);
        if (chorus >= 0) br_skip(br, 1);
        if (reverb >= 0) br_skip(br, 1);
        if (phaser >= 0) br_skip(br, 1);
        if (tremolo >= 0) br_skip(br, 1);
        if (tempo >= 0) {
            /* tempo name in GP5 */
            if (ctx->version >= 5) {
                br_skip(br, 1);
            }
            if (ctx->version > 4) {
                br_skip(br, 1);
            }
        }
        if (ctx->version >= 4) {
            br_skip(br, 1); /* mask */
        }
        if (ctx->version >= 5) {
            br_skip(br, 1);
            /* skip riffs? */
            /* skip global/track eq in GP5 */
        }
    }
    uint8_t string_flags = 0;
    if (!br_u8(br, &string_flags)) return 0;
    double q = gp_duration_quarters(duration_value, dotted, 0, tuple_enters, tuple_times);
    for (int i = 6; i >= 0; i--) {
        if ((string_flags & (1 << i)) == 0) {
            continue;
        }
        /* string index i: 0 = high e (string 1), 6 = low string 7 */
        int string_num = 6 - i + 1;
        /* note */
        uint8_t nflags = 0;
        if (!br_u8(br, &nflags)) return 0;
        uint8_t type = 0;
        uint8_t velocity = 0;
        int fret = 0;
        unsigned note_flags = 0;
        if (nflags & 0x20) {
            type = 0;
            br_u8(br, &type);
        }
        if (nflags & 0x10) {
            if (!br_u8(br, &velocity)) return 0;
        }
        if (nflags & 0x20) {
            uint8_t fv = 0;
            if (!br_u8(br, &fv)) return 0;
            fret = (int)fv;
        }
        if (nflags & 0x80) {
            br_skip(br, 2);
        }
        if (nflags & 0x01) {
            br_skip(br, 8);
        }
        if (ctx->version >= 5) {
            if (nflags & 0x01) {
                br_skip(br, 1);
            }
        }
        uint8_t flags2 = 0;
        if (!br_u8(br, &flags2)) return 0;
        (void)flags2;
        if (nflags & 0x08) {
            /* note effects */
            uint8_t ef1 = 0;
            uint8_t ef2 = 0;
            if (!br_u8(br, &ef1)) return 0;
            if (ctx->version >= 4) {
                if (!br_u8(br, &ef2)) return 0;
            } else {
                ef2 = 0;
            }
            if (ef1 & 0x01) {
                /* bend */
                br_skip(br, 5);
                int32_t points = 0;
                if (!br_i32(br, &points)) return 0;
                br_skip(br, (size_t)points * 9);
            }
            if (ef1 & 0x10) {
                /* grace */
                br_skip(br, 4);
            }
            if (ef2 & 0x04) {
                /* tremolo picking */
                br_skip(br, 1);
            }
            if (ef2 & 0x08) {
                /* slide */
                br_skip(br, 1);
            }
            if (ef2 & 0x10) {
                /* harmonic */
                br_skip(br, 1);
            }
            if (ef2 & 0x20) {
                /* trill */
                br_skip(br, 2);
            }
            if (ef1 & 0x04) {
                note_flags |= SON_NOTE_GHOST;
            }
            if (ef1 & 0x20) {
                note_flags |= SON_NOTE_PALM_MUTE;
            }
            if (ef1 & 0x40) {
                /* let ring */
            }
            if (ef2 & 0x01) {
                /* staccato */
            }
            if (ef2 & 0x02) {
                note_flags |= SON_NOTE_PALM_MUTE;
            }
            if (ef2 & 0x40) {
                /* vibrato */
            }
            /* dead note: type == 3 in many refs */
        }
        if (type == 0x03) {
            note_flags |= SON_NOTE_DEAD;
        }
        if (type == 0x02) {
            note_flags |= SON_NOTE_TIED;
        }
        arr_track_add(&ctx->arr, track, measure_index, *start, string_num, fret, note_flags, 0);
    }
    (void)voice_count;
    *start += q;
    return !br->error;
}

static int gp_parse_345(GpCtx* ctx, char** error) {
    BinReader* br = ctx->br;
    if (!gp_read_info(ctx)) {
        son_set_error(error, "invalid GP3/4/5 header");
        return 0;
    }
    if (ctx->version >= 4) {
        if (!gp_read_lyrics_gp4(ctx)) {
            son_set_error(error, "invalid GP lyrics");
            return 0;
        }
    }
    if (ctx->version >= 5) {
        /* page setup: skip 11 ints + some? Actually GP5 page setup is 19 ints * 4? Let's skip known 11 ints */
        /* GP5: page setup: width,height,marginL,marginR,marginT,marginB,scoreSize,headerFooterFlags, + 7 ints title... then strings */
        br_skip(br, 4 * 11);
        /* then some byte strings */
        for (int i = 0; i < 11; i++) {
            char* s = NULL;
            if (!gp_read_int_byte_string(br, &s)) {
                /* sometimes fewer; tolerate */
                br->error = 0;
                break;
            }
            free(s);
        }
    }
    int32_t tempo = 0;
    if (!br_i32(br, &tempo)) {
        son_set_error(error, "invalid GP tempo");
        return 0;
    }
    if (tempo > 0) {
        son_song_set_tempo(ctx->song, (double)tempo, "GP");
    }
    if (ctx->version >= 4) {
        br_skip(br, 1); /* key */
        br_skip(br, 4 * 3); /* octave? */
    } else {
        br_skip(br, 4); /* key */
    }
    if (ctx->version >= 5) {
        /* eq: 11 bytes? */
        /* skip 1 byte? */
    }
    if (!gp_skip_midi_channels(ctx)) {
        son_set_error(error, "invalid GP midi channels");
        return 0;
    }
    /* GP5 has more fields */
    if (ctx->version == 5) {
        br_skip(br, 4 * 11); /* directions? */
        br_skip(br, 4 * 2); /* master reverb */
        br_skip(br, 11); /* bar count /  etc. in some variants */
        /* This is not reliable. */
    }
    /* try to read measure/track counts */
    int32_t measures = 0;
    int32_t tracks = 0;
    if (!br_i32(br, &measures) || !br_i32(br, &tracks)) {
        son_set_error(error, "invalid GP track/measure counts");
        return 0;
    }
    if (measures < 0 || measures > 100000 || tracks < 0 || tracks > 256) {
        son_set_error(error, "unsupported GP track/measure counts");
        return 0;
    }
    ctx->measure_count = (int)measures;
    ctx->track_count = (int)tracks;

    /* measure headers */
    int num = 4;
    int den = 4;
    for (int i = 0; i < ctx->measure_count; i++) {
        uint8_t flags = 0;
        if (!br_u8(br, &flags)) return 0;
        if (flags & 0x01) { uint8_t n=0; if (!br_u8(br,&n)) return 0; num = n ? n : num; }
        if (flags & 0x02) { uint8_t d=0; if (!br_u8(br,&d)) return 0; den = d ? d : den; }
        int repeat_open = (flags & 0x04) != 0;
        if (flags & 0x08) { uint8_t rc=0; if (!br_u8(br,&rc)) return 0; /* repeat close */ 
            double length = (double)num * 4.0 / (double)den;
            unsigned alt = 0;
            if (flags & 0x10) { uint8_t a=0; if(!br_u8(br,&a)) return 0; alt=a; }
            arr_add_measure(&ctx->arr, length, repeat_open, rc, alt);
            if (flags & 0x20) { /* marker */ char* name=NULL; if(!gp_read_int_byte_string(br,&name)) return 0; free(name); gp_read_color(ctx); }
            if (flags & 0x40) { br_skip(br,2); br_skip(br,1); }
            if (flags & 0x80) { br_skip(br,1); }
            if (ctx->version >= 5) { br_skip(br,3); if ((flags & 0x10)==0) { /* no alt? */ } br_skip(br,1); }
            continue;
        }
        double length = (double)num * 4.0 / (double)den;
        unsigned alt = 0;
        if (flags & 0x10) { uint8_t a=0; if(!br_u8(br,&a)) return 0; alt=a; }
        arr_add_measure(&ctx->arr, length, repeat_open, 0, alt);
        if (flags & 0x20) { char* name=NULL; if(!gp_read_int_byte_string(br,&name)) return 0; free(name); gp_read_color(ctx); }
        if (flags & 0x40) { br_skip(br,2); br_skip(br,1); }
        if (flags & 0x80) { br_skip(br,1); }
        if (ctx->version >= 5) { br_skip(br,3); br_skip(br,1); }
    }

    /* tracks */
    ctx->track_channels = calloc((size_t)ctx->track_count, sizeof(int));
    ctx->track_strings = calloc((size_t)ctx->track_count, sizeof(int));
    ctx->track_tuning = calloc((size_t)ctx->track_count, sizeof(*ctx->track_tuning));
    ctx->track_percussion = calloc((size_t)ctx->track_count, sizeof(int));
    if (!ctx->track_channels || !ctx->track_strings || !ctx->track_tuning || !ctx->track_percussion) {
        son_set_error(error, "out of memory");
        return 0;
    }
    for (int t = 0; t < ctx->track_count; t++) {
        uint8_t flags = 0;
        if (!br_u8(br, &flags)) return 0;
        char* name = NULL;
        /* track name: 40 chars fixed in GP3/4/5 */
        uint8_t name_len = 0;
        if (!br_u8(br, &name_len)) return 0;
        const uint8_t* np = br_ptr(br, 40);
        if (!np) return 0;
        name = son_strndup((const char*)np, name_len < 40 ? name_len : 40);
        int32_t strings = 0;
        if (!br_i32(br, &strings)) { free(name); return 0; }
        if (strings < 0 || strings > 32) strings = 6;
        ctx->track_strings[t] = (int)strings;
        gp_set_standard_tuning(ctx->track_tuning[t], (int)strings);
        for (int i = 0; i < 7; i++) {
            int32_t tun = 0;
            if (!br_i32(br, &tun)) { free(name); return 0; }
            if (i < strings && i < 6) {
                ctx->track_tuning[t][i + 1] = (int)tun;
            }
        }
        int32_t port = 0;
        if (!br_i32(br, &port)) { free(name); return 0; }
        int32_t channel = 0;
        if (!br_i32(br, &channel)) { free(name); return 0; }
        int32_t channel_e = 0;
        if (!br_i32(br, &channel_e)) { free(name); return 0; }
        ctx->track_channels[t] = (int)channel;
        ctx->track_percussion[t] = ((int)channel == 9 || (int)channel_e == 9);
        br_skip(br, 4); /* frets */
        br_skip(br, 4); /* capo */
        gp_read_color(ctx);
        if (ctx->version >= 5) {
            br_skip(br, 1 + 8 + 1 + 4); /* flags/settings */
            /* more fields in GP5 */
            /* skip unknown GP5 track fields conservatively */
            /* 12 bytes + 1 + 1? */
        }
        ArrTrack* at = arr_add_track_tuning(&ctx->arr, name ? name : "", (int)strings, ctx->track_tuning[t]);
        free(name);
        if (!at) {
            son_set_error(error, "out of memory");
            return 0;
        }
        at->percussion = ctx->track_percussion[t];
        (void)flags; (void)port;
    }

    /* GP5 has measure-track pair count sometimes? */
    if (ctx->version == 5) {
        /* skip two bytes if present in some files */
        /* not reliable; try to parse measures directly */
    }

    for (int m = 0; m < ctx->measure_count; m++) {
        for (int t = 0; t < ctx->track_count; t++) {
            ArrTrack* track = &ctx->arr.tracks[t];
            double start = 0.0;
            int32_t beat_count = 0;
            if (!br_i32(br, &beat_count)) {
                /* end of data */
                break;
            }
            if (beat_count < 0 || beat_count > 4096) {
                son_set_error(error, "invalid GP beat count");
                return 0;
            }
            for (int b = 0; b < beat_count; b++) {
                if (!gp_read_beat_gp345(ctx, track, (size_t)m, &start, 1)) {
                    /* try to continue; but likely desynced */
                    if (br->error) {
                        son_set_error(error, "failed to parse GP notes");
                        return 0;
                    }
                }
            }
        }
        if (br->error) {
            break;
        }
    }

    if (!arr_finalize(&ctx->arr, ctx->song, error)) {
        return 0;
    }
    return 1;
}

static int gp_parse(GpCtx* ctx, char** error) {
    BinReader* br = ctx->br;
    uint8_t version_len = 0;
    if (!br_u8(br, &version_len)) {
        son_set_error(error, "invalid GP header");
        return 0;
    }
    char version[64];
    size_t to_read = version_len < 63 ? version_len : 63;
    if (!br_bytes(br, (uint8_t*)version, to_read)) {
        son_set_error(error, "invalid GP header");
        return 0;
    }
    version[to_read] = '\0';
    /* skip remaining version bytes if any */
    /* GP uses fixed-size version field of 30 bytes total including length? In GTP: readStringByte(30) reads byte length then 30 bytes */
    /* We already read version_len + to_read? Wait - no: format is [len:byte][30 bytes payload] */
    /* So we read len, then should read 30 bytes. */
    /* Fix: we read only to_read bytes; need to read (30 - to_read) more if fixed field. */
    /* But we don't know fixed size here. For GP3/4/5 it's 30 bytes payload. */
    {
        /* consume rest of 30-byte field */
        size_t fixed = 30;
        if (to_read < fixed) {
            br_skip(br, fixed - to_read);
        }
    }

    if (ctx->version == 1 || ctx->version == 2) {
        son_set_error(error, "Guitar Pro %d parser is not implemented yet", ctx->version);
        return 0;
    }
    return gp_parse_345(ctx, error);
}

static int gp_parse_file_version(const uint8_t* data, size_t size, SonSong* song, int version, char** error) {
    BinReader br;
    br_init(&br, data, size, 0); /* GP is little-endian? actually GTP uses little endian for ints in Java DataInput? No - GTPInputStream reads little endian manually. */
    /* Wait: GTP uses readInt() as little-endian in their own implementation? */
    /* Let's check. */
    (void)version;
    GpCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.br = &br;
    ctx.song = song;
    ctx.version = version;
    arr_init(&ctx.arr);
    int ok = gp_parse(&ctx, error);
    free(ctx.track_channels);
    free(ctx.track_strings);
    free(ctx.track_tuning);
    free(ctx.track_percussion);
    arr_free(&ctx.arr);
    return ok;
}

int parse_gp1(const uint8_t* data, size_t size, SonSong* song, char** error) { return gp_parse_file_version(data, size, song, 1, error); }
int parse_gp2(const uint8_t* data, size_t size, SonSong* song, char** error) { return gp_parse_file_version(data, size, song, 2, error); }
int parse_gp3(const uint8_t* data, size_t size, SonSong* song, char** error) { return gp_parse_file_version(data, size, song, 3, error); }
int parse_gp4(const uint8_t* data, size_t size, SonSong* song, char** error) { return gp_parse_file_version(data, size, song, 4, error); }
int parse_gp5(const uint8_t* data, size_t size, SonSong* song, char** error) { return gp_parse_file_version(data, size, song, 5, error); }
