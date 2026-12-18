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
    int* channel_ids;
    int* channel_banks;
    size_t channel_n;
} TgCtx;

static char* tg_utf16be(BinReader* br, size_t chars) {
    size_t bytes = chars * 2;
    const uint8_t* p = br_ptr(br, bytes);
    if (!p) {
        return NULL;
    }
    size_t out_len = 0;
    char* out = malloc(chars * 3 + 1);
    if (!out) {
        return NULL;
    }
    for (size_t i = 0; i < chars; i++) {
        uint32_t cp = ((uint32_t)p[i * 2] << 8) | (uint32_t)p[i * 2 + 1];
        if (cp == 0) {
            break;
        }
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < chars) {
            uint32_t low = ((uint32_t)p[(i + 1) * 2] << 8) | (uint32_t)p[(i + 1) * 2 + 1];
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

static char* tg_read_ubyte_string(BinReader* br) {
    uint8_t len = 0;
    if (!br_u8(br, &len)) {
        return NULL;
    }
    return tg_utf16be(br, len);
}

static char* tg_read_int_string(BinReader* br) {
    int32_t len = 0;
    if (!br_i32(br, &len) || len < 0 || len > 1024 * 1024) {
        if (len < 0 || len > 1024 * 1024) {
            br->error = 1;
        }
        return NULL;
    }
    return tg_utf16be(br, (size_t)len);
}

static int tg_read_header(BinReader* br, int count) {
    int header = 0;
    for (int i = count - 1; i >= 0; i--) {
        uint8_t b = 0;
        if (!br_u8(br, &b)) {
            return 0;
        }
        header |= ((int)b & 0xFF) << (i * 8);
    }
    return header;
}

static double tg_quarters(int value, int dotted, int double_dotted, int enters, int times) {
    double q = 4.0 / (double)(value > 0 ? value : 4);
    if (dotted) {
        q += q / 2.0;
    } else if (double_dotted) {
        q += (q / 4.0) * 3.0;
    }
    if (enters > 0 && times > 0 && enters != times) {
        q = q * (double)times / (double)enters;
    }
    return q;
}

static int tg_add_channel(TgCtx* ctx, int id, int bank) {
    int* ids = realloc(ctx->channel_ids, (ctx->channel_n + 1) * sizeof(int));
    int* banks = realloc(ctx->channel_banks, (ctx->channel_n + 1) * sizeof(int));
    if (!ids || !banks) {
        free(ids);
        free(banks);
        return 0;
    }
    ctx->channel_ids = ids;
    ctx->channel_banks = banks;
    ctx->channel_ids[ctx->channel_n] = id;
    ctx->channel_banks[ctx->channel_n] = bank;
    ctx->channel_n++;
    return 1;
}

static int tg_is_percussion(TgCtx* ctx, int channel_id) {
    for (size_t i = 0; i < ctx->channel_n; i++) {
        if (ctx->channel_ids[i] == channel_id) {
            return ctx->channel_banks[i] == 128;
        }
    }
    return 0;
}

static int tg_read_duration_components(BinReader* br, int* out_value, double* out_quarters) {
    uint8_t header = 0;
    uint8_t value = 0;
    if (!br_u8(br, &header) || !br_u8(br, &value)) {
        return 0;
    }
    int dotted = (header & 0x01) != 0;
    int double_dotted = (header & 0x02) != 0;
    int enters = 1;
    int times = 1;
    if ((header & 0x04) != 0) {
        uint8_t e = 0;
        uint8_t t = 0;
        if (!br_u8(br, &e) || !br_u8(br, &t)) {
            return 0;
        }
        enters = e;
        times = t;
    }
    if (out_value) {
        *out_value = value;
    }
    if (out_quarters) {
        *out_quarters = tg_quarters(value, dotted, double_dotted, enters, times);
    }
    return 1;
}

static int tg_skip_bend(BinReader* br) {
    uint8_t count = 0;
    if (!br_u8(br, &count)) {
        return 0;
    }
    return br_skip(br, (size_t)count * 2);
}

static int tg_skip_tremolo_bar(BinReader* br) {
    uint8_t count = 0;
    if (!br_u8(br, &count)) {
        return 0;
    }
    return br_skip(br, (size_t)count * 2);
}

static int tg_skip_grace(BinReader* br) {
    uint8_t header = 0;
    if (!br_u8(br, &header)) {
        return 0;
    }
    (void)header;
    return br_skip(br, 4);
}

static unsigned tg_read_effect_common(BinReader* br, unsigned flags, int version) {
    int header = tg_read_header(br, 3);
    if (br->error) {
        return flags;
    }
    enum {
        E_BEND = 0x000001,
        E_TREMOLO_BAR = 0x000002,
        E_HARMONIC = 0x000004,
        E_GRACE = 0x000008,
        E_TRILL = 0x000010,
        E_TREMOLO_PICKING = 0x000020,
        E_VIBRATO = 0x000040,
        E_DEAD = 0x000080,
        E_SLIDE = 0x000100,
        E_HAMMER = 0x000200,
        E_GHOST = 0x000400,
        E_ACCENTUATED = 0x000800,
        E_HEAVY_ACCENTUATED = 0x001000,
        E_PALM_MUTE = 0x002000,
        E_STACCATO = 0x004000,
        E_TAPPING = 0x008000,
        E_SLAPPING = 0x010000,
        E_POPPING = 0x020000,
        E_FADE_IN = 0x040000,
        E_LET_RING = 0x080000
    };
    if (header & E_BEND) {
        tg_skip_bend(br);
    }
    if (header & E_TREMOLO_BAR) {
        tg_skip_tremolo_bar(br);
    }
    if (header & E_HARMONIC) {
        uint8_t type = 0;
        if (!br_u8(br, &type)) {
            return flags;
        }
        if (type != 1) {
            br_skip(br, 1);
        }
    }
    if (header & E_GRACE) {
        tg_skip_grace(br);
    }
    if (header & E_TRILL) {
        br_skip(br, 2);
    }
    if (header & E_TREMOLO_PICKING) {
        br_skip(br, 1);
    }
    if (header & E_DEAD) {
        flags |= SON_NOTE_DEAD;
    }
    if (header & E_GHOST) {
        flags |= SON_NOTE_GHOST;
    }
    if (header & E_PALM_MUTE) {
        flags |= SON_NOTE_PALM_MUTE;
    }
    (void)version;
    return flags;
}

static int tg_read_marker(BinReader* br) {
    char* title = tg_read_ubyte_string(br);
    free(title);
    if (br->error) {
        return 0;
    }
    return br_skip(br, 3);
}

static int tg_read_lyrics(BinReader* br) {
    int16_t from = 0;
    if (!br_i16(br, &from)) {
        return 0;
    }
    (void)from;
    char* text = tg_read_int_string(br);
    free(text);
    if (br->error) {
        return 0;
    }
    for (int i = 0; i < 5; i++) {
        int32_t bar = 0;
        char* line = NULL;
        if (!br_i32(br, &bar)) {
            return 0;
        }
        line = tg_read_int_string(br);
        free(line);
        if (br->error) {
            return 0;
        }
        (void)bar;
    }
    return 1;
}

static int tg_read_channel_v15(TgCtx* ctx) {
    BinReader* br = ctx->br;
    int16_t id = 0;
    uint8_t bank = 0;
    if (!br_i16(br, &id) || !br_u8(br, &bank)) {
        return 0;
    }
    /* program, volume, balance, chorus, reverb, phaser, tremolo */
    if (!br_skip(br, 7)) {
        return 0;
    }
    char* name = tg_read_ubyte_string(br);
    free(name);
    if (br->error) {
        return 0;
    }
    int16_t param_count = 0;
    if (!br_i16(br, &param_count)) {
        return 0;
    }
    for (int i = 0; i < param_count; i++) {
        char* key = tg_read_ubyte_string(br);
        char* val = tg_read_int_string(br);
        free(key);
        free(val);
        if (br->error) {
            return 0;
        }
    }
    return tg_add_channel(ctx, (int)id, (int)bank);
}

static int tg_read_chord_v15(BinReader* br, int string_count) {
    uint8_t strings = 0;
    if (!br_u8(br, &strings)) {
        return 0;
    }
    char* name = tg_read_ubyte_string(br);
    free(name);
    if (br->error) {
        return 0;
    }
    if (!br_skip(br, 1)) {
        return 0;
    }
    int count = strings > 0 ? (int)strings : string_count;
    if (count < 0) {
        count = 0;
    }
    return br_skip(br, (size_t)count);
}

static int tg_read_text_beat(BinReader* br) {
    char* text = tg_read_ubyte_string(br);
    free(text);
    return !br->error;
}

static int tg_parse_v15_like(TgCtx* ctx, char** error) {
    BinReader* br = ctx->br;
    enum {
        TRACK_SOLO = 0x01,
        TRACK_MUTE = 0x02,
        TRACK_LYRICS = 0x04,
        MEASURE_HEADER_TIMESIGNATURE = 0x01,
        MEASURE_HEADER_TEMPO = 0x02,
        MEASURE_HEADER_REPEAT_OPEN = 0x04,
        MEASURE_HEADER_REPEAT_CLOSE = 0x08,
        MEASURE_HEADER_REPEAT_ALTERNATIVE = 0x10,
        MEASURE_HEADER_MARKER = 0x20,
        MEASURE_HEADER_TRIPLET_FEEL = 0x40,
        MEASURE_CLEF = 0x01,
        MEASURE_KEYSIGNATURE = 0x02,
        BEAT_HAS_NEXT = 0x01,
        BEAT_HAS_STROKE = 0x02,
        BEAT_HAS_CHORD = 0x04,
        BEAT_HAS_TEXT = 0x08,
        BEAT_HAS_VOICE = 0x10,
        BEAT_HAS_VOICE_CHANGES = 0x20,
        VOICE_HAS_NOTES = 0x01,
        VOICE_NEXT_DURATION = 0x02,
        VOICE_DIRECTION_UP = 0x04,
        VOICE_DIRECTION_DOWN = 0x08,
        NOTE_HAS_NEXT = 0x01,
        NOTE_TIED = 0x02,
        NOTE_EFFECT = 0x04,
        NOTE_VELOCITY = 0x08
    };

    /* song properties */
    char* s;
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_int_string(br); free(s);
    if (br->error) {
        son_set_error(error, "invalid TuxGuitar legacy header");
        return 0;
    }

    uint8_t channel_count = 0;
    if (!br_u8(br, &channel_count)) {
        return 0;
    }
    for (uint8_t i = 0; i < channel_count; i++) {
        if (!tg_read_channel_v15(ctx)) {
            son_set_error(error, "invalid TuxGuitar channel data");
            return 0;
        }
    }

    int16_t header_count = 0;
    if (!br_i16(br, &header_count) || header_count < 0) {
        son_set_error(error, "invalid TuxGuitar measure count");
        return 0;
    }

    int ts_num = 4;
    int ts_den = 4;
    for (int i = 0; i < header_count; i++) {
        int header = tg_read_header(br, 1);
        if (br->error) {
            return 0;
        }
        if (header & MEASURE_HEADER_TIMESIGNATURE) {
            uint8_t num = 0;
            int den = 4;
            double dq = 0;
            if (!br_u8(br, &num)) {
                return 0;
            }
            if (!tg_read_duration_components(br, &den, &dq)) {
                return 0;
            }
            ts_num = num > 0 ? num : 4;
            ts_den = den > 0 ? den : 4;
            (void)dq;
        }
        int measure_tempo = 0;
        if (header & MEASURE_HEADER_TEMPO) {
            int16_t tempo = 0;
            if (!br_i16(br, &tempo)) {
                return 0;
            }
            measure_tempo = tempo > 0 ? tempo : 0;
        }
        int repeat_open = (header & MEASURE_HEADER_REPEAT_OPEN) != 0;
        int repeat_close = 0;
        if (header & MEASURE_HEADER_REPEAT_CLOSE) {
            uint8_t rc = 0;
            if (!br_u8(br, &rc)) {
                return 0;
            }
            repeat_close = rc;
        }
        unsigned repeat_alt = 0;
        if (header & MEASURE_HEADER_REPEAT_ALTERNATIVE) {
            uint8_t ra = 0;
            if (!br_u8(br, &ra)) {
                return 0;
            }
            repeat_alt = (unsigned)ra;
        }
        if (header & MEASURE_HEADER_MARKER) {
            if (!tg_read_marker(br)) {
                return 0;
            }
        }
        if (header & MEASURE_HEADER_TRIPLET_FEEL) {
            uint8_t tf = 0;
            if (!br_u8(br, &tf)) {
                return 0;
            }
            (void)tf;
        }
        double length = (double)ts_num * 4.0 / (double)ts_den;
        size_t measure_index = arr_add_measure(&ctx->arr, length, repeat_open, repeat_close, repeat_alt);
        if (measure_index == SIZE_MAX) {
            son_set_error(error, "out of memory");
            return 0;
        }
        if (measure_tempo > 0) {
            arr_add_tempo(&ctx->arr, measure_index, 0.0, (double)measure_tempo);
        }
    }

    uint8_t track_count = 0;
    if (!br_u8(br, &track_count)) {
        son_set_error(error, "invalid TuxGuitar track count");
        return 0;
    }
    for (uint8_t ti = 0; ti < track_count; ti++) {
        int theader = tg_read_header(br, 1);
        if (br->error) {
            return 0;
        }
        char* name = tg_read_ubyte_string(br);
        if (!name) {
            name = son_strdup("");
        }
        /* solo/mute in flags */
        (void)theader;
        int16_t channel_id = 0;
        if (!br_i16(br, &channel_id)) {
            free(name);
            return 0;
        }
        /* measures */
        double* measure_starts = NULL;
        double* measure_lengths = NULL;
        /* we don't need starts array; offsets are in quarters from measure start */
        (void)measure_starts;
        (void)measure_lengths;

        /* first pass: we need track object before reading measures */
        /* but need string count after measures; read measures into temp? */
        /* TG format stores measures then string count then strings then lyrics/offset */
        /* We must consume measures now. */
        /* Create track now with default tuning; fix after reading strings */
        ArrTrack* track = arr_add_track_tuning(&ctx->arr, name, 6, NULL);
        free(name);
        if (!track) {
            son_set_error(error, "out of memory");
            return 0;
        }
        track->percussion = tg_is_percussion(ctx, (int)channel_id);

        for (int mi = 0; mi < header_count; mi++) {
            double current_start = 0.0;
            double voice_starts[2] = {0.0, 0.0};
            int voice_flags_arr[2] = {0, 0};
            double voice_durations[2] = {1.0, 1.0};
            int mheader = tg_read_header(br, 1);
            if (br->error) {
                return 0;
            }
            int header = 0;
            do {
                header = tg_read_header(br, 1);
                if (br->error) {
                    return 0;
                }
                double beat_start = 1e30;
            for (int vi = 0; vi < 2; vi++) {
                if (voice_starts[vi] > current_start - 0.000001 && voice_starts[vi] < beat_start) {
                    beat_start = voice_starts[vi];
                }
            }
            if (beat_start > 1e20) {
                beat_start = current_start;
            }
            for (int vi = 0; vi < 2; vi++) {
                int shift = vi * 2;
                if ((header & (BEAT_HAS_VOICE << shift)) == 0) {
                    continue;
                }
                if ((header & (BEAT_HAS_VOICE_CHANGES << shift)) != 0) {
                    voice_flags_arr[vi] = tg_read_header(br, 1);
                    if (br->error) {
                        return 0;
                    }
                }
                int vflags = voice_flags_arr[vi];
                if ((vflags & VOICE_NEXT_DURATION) != 0) {
                    if (!tg_read_duration_components(br, NULL, &voice_durations[vi])) {
                        return 0;
                    }
                }
                if ((vflags & VOICE_HAS_NOTES) != 0) {
                    int nheader = NOTE_HAS_NEXT;
                    while ((nheader & NOTE_HAS_NEXT) != 0) {
                        nheader = tg_read_header(br, 1);
                        if (br->error) {
                            return 0;
                        }
                        uint8_t value = 0;
                        uint8_t string_num = 0;
                        if (!br_u8(br, &value) || !br_u8(br, &string_num)) {
                            return 0;
                        }
                        unsigned flags = 0;
                        if (nheader & NOTE_TIED) {
                            flags |= SON_NOTE_TIED;
                        }
                        if (nheader & NOTE_VELOCITY) {
                            uint8_t vel = 0;
                            if (!br_u8(br, &vel)) {
                                return 0;
                            }
                            (void)vel;
                        }
                        if (nheader & NOTE_EFFECT) {
                            flags = tg_read_effect_common(br, flags, ctx->version);
                            if (br->error) {
                                return 0;
                            }
                        }
                        arr_track_add(&ctx->arr, track, (size_t)mi, beat_start, (int)string_num, (int)value, flags, vi);
                    }
                }
                voice_starts[vi] = beat_start + voice_durations[vi];
            }
                if ((header & BEAT_HAS_STROKE) != 0) {
                    if (!br_skip(br, 2)) {
                        return 0;
                    }
                }
                if ((header & BEAT_HAS_CHORD) != 0) {
                    if (!tg_read_chord_v15(br, track->string_count)) {
                        return 0;
                    }
                }
                if ((header & BEAT_HAS_TEXT) != 0) {
                    if (!tg_read_text_beat(br)) {
                        return 0;
                    }
                }
                {
                    double next = 1e30;
                    for (int vi = 0; vi < 2; vi++) {
                        if (voice_starts[vi] > beat_start - 0.000001 && voice_starts[vi] < next) {
                            next = voice_starts[vi];
                        }
                    }
                    if (next < 1e20) {
                        current_start = next;
                    }
                }
            } while ((header & BEAT_HAS_NEXT) != 0);
            if (mheader & MEASURE_CLEF) {
                br_skip(br, 1);
            }
            if (mheader & MEASURE_KEYSIGNATURE) {
                br_skip(br, 1);
            }
        }

        uint8_t string_count = 0;
        if (!br_u8(br, &string_count)) {
            return 0;
        }
        if (string_count > 0 && string_count <= 32) {
            track->string_count = (int)string_count;
        }
        for (uint8_t si = 0; si < string_count; si++) {
            int8_t value = 0;
            if (!br_i8(br, &value)) {
                return 0;
            }
            int number = (int)si + 1;
            if (number >= 1 && number <= SON_MAX_STRINGS) {
                track->tuning[number] = (int)value;
            }
        }
        /* offset */
        uint8_t offset = 0;
        if (!br_u8(br, &offset)) {
            return 0;
        }
        (void)offset;
        /* color */
        if (!br_skip(br, 3)) {
            return 0;
        }
        if ((theader & TRACK_LYRICS) != 0) {
            if (!tg_read_lyrics(br)) {
                return 0;
            }
        }
    }

    if (!arr_finalize(&ctx->arr, ctx->song, error)) {
        return 0;
    }
    return 1;
}

static int tg_parse_v11_like(TgCtx* ctx, char** error) {
    /* v11/v12: similar to v15 but no channel list block; channel is read per-track */
    BinReader* br = ctx->br;
    enum {
        TRACK_SOLO = 0x01,
        TRACK_MUTE = 0x02,
        TRACK_LYRICS = 0x04,
        MEASURE_HEADER_TIMESIGNATURE = 0x01,
        MEASURE_HEADER_TEMPO = 0x02,
        MEASURE_HEADER_REPEAT_OPEN = 0x04,
        MEASURE_HEADER_REPEAT_CLOSE = 0x08,
        MEASURE_HEADER_REPEAT_ALTERNATIVE = 0x10,
        MEASURE_HEADER_MARKER = 0x20,
        MEASURE_HEADER_TRIPLET_FEEL = 0x40,
        MEASURE_CLEF = 0x01,
        MEASURE_KEYSIGNATURE = 0x02,
        BEAT_HAS_NEXT = 0x01,
        BEAT_HAS_STROKE = 0x02,
        BEAT_HAS_CHORD = 0x04,
        BEAT_HAS_TEXT = 0x08,
        BEAT_HAS_VOICE = 0x10,
        BEAT_HAS_VOICE_CHANGES = 0x20,
        VOICE_HAS_NOTES = 0x01,
        VOICE_NEXT_DURATION = 0x02,
        NOTE_HAS_NEXT = 0x01,
        NOTE_TIED = 0x02,
        NOTE_EFFECT = 0x04,
        NOTE_VELOCITY = 0x08
    };

    char* s;
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_ubyte_string(br); free(s);
    s = tg_read_int_string(br); free(s);
    if (br->error) {
        son_set_error(error, "invalid TuxGuitar legacy header");
        return 0;
    }

    int16_t header_count = 0;
    if (!br_i16(br, &header_count) || header_count < 0) {
        son_set_error(error, "invalid TuxGuitar measure count");
        return 0;
    }

    int ts_num = 4;
    int ts_den = 4;
    for (int i = 0; i < header_count; i++) {
        int header = tg_read_header(br, 1);
        if (br->error) {
            return 0;
        }
        if (header & MEASURE_HEADER_TIMESIGNATURE) {
            uint8_t num = 0;
            int den = 4;
            double dq = 0;
            if (!br_u8(br, &num) || !tg_read_duration_components(br, &den, &dq)) {
                return 0;
            }
            ts_num = num > 0 ? num : 4;
            ts_den = den > 0 ? den : 4;
        }
        int measure_tempo = 0;
        if (header & MEASURE_HEADER_TEMPO) {
            int16_t tempo = 0;
            if (!br_i16(br, &tempo)) {
                return 0;
            }
            measure_tempo = tempo > 0 ? tempo : 0;
        }
        int repeat_open = (header & MEASURE_HEADER_REPEAT_OPEN) != 0;
        int repeat_close = 0;
        if (header & MEASURE_HEADER_REPEAT_CLOSE) {
            uint8_t rc = 0;
            if (!br_u8(br, &rc)) {
                return 0;
            }
            repeat_close = rc;
        }
        unsigned repeat_alt = 0;
        if (header & MEASURE_HEADER_REPEAT_ALTERNATIVE) {
            uint8_t ra = 0;
            if (!br_u8(br, &ra)) {
                return 0;
            }
            repeat_alt = (unsigned)ra;
        }
        if (header & MEASURE_HEADER_MARKER) {
            if (!tg_read_marker(br)) {
                return 0;
            }
        }
        if (header & MEASURE_HEADER_TRIPLET_FEEL) {
            uint8_t tf = 0;
            if (!br_u8(br, &tf)) {
                return 0;
            }
            (void)tf;
        }
        double length = (double)ts_num * 4.0 / (double)ts_den;
        size_t measure_index = arr_add_measure(&ctx->arr, length, repeat_open, repeat_close, repeat_alt);
        if (measure_index == SIZE_MAX) {
            son_set_error(error, "out of memory");
            return 0;
        }
        if (measure_tempo > 0) {
            arr_add_tempo(&ctx->arr, measure_index, 0.0, (double)measure_tempo);
        }
    }

    uint8_t track_count = 0;
    if (!br_u8(br, &track_count)) {
        son_set_error(error, "invalid TuxGuitar track count");
        return 0;
    }
    for (uint8_t ti = 0; ti < track_count; ti++) {
        int theader = tg_read_header(br, 1);
        if (br->error) {
            return 0;
        }
        char* name = tg_read_ubyte_string(br);
        if (!name) {
            name = son_strdup("");
        }
        /* channel */
        int16_t channel_id = 0;
        if (ctx->version <= 12) {
            int16_t bank = 0;
            int16_t program = 0;
            if (!br_i16(br, &channel_id) || !br_i16(br, &bank) || !br_i16(br, &program)) {
                free(name);
                return 0;
            }
            if (!br_skip(br, 10)) { /* volume,balance,chorus,reverb,phaser */
                free(name);
                return 0;
            }
            /* v11/v12 channel in track: has name and params? differs. */
            /* This is approximate; better to use v15 path for v15 only. */
            (void)bank;
            (void)program;
            tg_add_channel(ctx, (int)channel_id, (int)bank);
        } else {
            if (!br_i16(br, &channel_id)) {
                free(name);
                return 0;
            }
        }
        ArrTrack* track = arr_add_track_tuning(&ctx->arr, name, 6, NULL);
        free(name);
        if (!track) {
            son_set_error(error, "out of memory");
            return 0;
        }
        track->percussion = tg_is_percussion(ctx, (int)channel_id);

        for (int mi = 0; mi < header_count; mi++) {
            double current_start = 0.0;
            int mheader = tg_read_header(br, 1);
            if (br->error) {
                return 0;
            }
            int bheader = 0;
            do {
                bheader = tg_read_header(br, 1);
                if (br->error) {
                    return 0;
                }
                double beat_start = current_start;
                for (int vi = 0; vi < 2; vi++) {
                    int shift = vi * 2;
                    int voice_flags = 0;
                    if ((bheader & (BEAT_HAS_VOICE << shift)) != 0) {
                        voice_flags = tg_read_header(br, 1);
                        if (br->error) {
                            return 0;
                        }
                    }
                    if ((bheader & (BEAT_HAS_VOICE << shift)) == 0) {
                        continue;
                    }
                    double duration_q = 0.0;
                    int has_duration = 0;
                    if ((voice_flags & VOICE_NEXT_DURATION) != 0) {
                        if (!tg_read_duration_components(br, NULL, &duration_q)) {
                            return 0;
                        }
                        has_duration = 1;
                    }
                    if ((voice_flags & VOICE_HAS_NOTES) != 0) {
                        int nheader = NOTE_HAS_NEXT;
                        while ((nheader & NOTE_HAS_NEXT) != 0) {
                            nheader = tg_read_header(br, 1);
                            if (br->error) {
                                return 0;
                            }
                            uint8_t value = 0;
                            uint8_t string_num = 0;
                            if (!br_u8(br, &value) || !br_u8(br, &string_num)) {
                                return 0;
                            }
                            unsigned flags = 0;
                            if (nheader & NOTE_TIED) {
                                flags |= SON_NOTE_TIED;
                            }
                            if (nheader & NOTE_VELOCITY) {
                                uint8_t vel = 0;
                                if (!br_u8(br, &vel)) {
                                    return 0;
                                }
                                (void)vel;
                            }
                            if (nheader & NOTE_EFFECT) {
                                flags = tg_read_effect_common(br, flags, ctx->version);
                                if (br->error) {
                                    return 0;
                                }
                            }
                            arr_track_add(&ctx->arr, track, (size_t)mi, beat_start, (int)string_num, (int)value, flags, vi);
                        }
                    }
                    if (has_duration) {
                        /* this is per-voice, but we don't track per-voice start; approximate */
                        if (vi == 0) {
                            current_start = beat_start + duration_q;
                        }
                    }
                }
                if ((bheader & BEAT_HAS_STROKE) != 0) {
                    br_skip(br, 2);
                }
                if ((bheader & BEAT_HAS_CHORD) != 0) {
                    tg_read_chord_v15(br, track->string_count);
                }
                if ((bheader & BEAT_HAS_TEXT) != 0) {
                    tg_read_text_beat(br);
                }
                if (br->error) {
                    return 0;
                }
            } while ((bheader & BEAT_HAS_NEXT) != 0);
            if (mheader & MEASURE_CLEF) {
                br_skip(br, 1);
            }
            if (mheader & MEASURE_KEYSIGNATURE) {
                br_skip(br, 1);
            }
        }

        uint8_t string_count = 0;
        if (!br_u8(br, &string_count)) {
            return 0;
        }
        if (string_count > 0 && string_count <= 32) {
            track->string_count = (int)string_count;
        }
        for (uint8_t si = 0; si < string_count; si++) {
            int8_t value = 0;
            if (!br_i8(br, &value)) {
                return 0;
            }
            int number = (int)si + 1;
            if (number >= 1 && number <= SON_MAX_STRINGS) {
                track->tuning[number] = (int)value;
            }
        }
        /* offset */
        uint8_t offset = 0;
        if (!br_u8(br, &offset)) {
            return 0;
        }
        (void)offset;
        /* color */
        if (!br_skip(br, 3)) {
            return 0;
        }
        if ((theader & TRACK_LYRICS) != 0) {
            if (!tg_read_lyrics(br)) {
                return 0;
            }
        }
    }

    if (!arr_finalize(&ctx->arr, ctx->song, error)) {
        return 0;
    }
    return 1;
}

static int tg_parse_dispatch(TgCtx* ctx, char** error) {
    if (ctx->version == 15 || ctx->version == 13) {
        return tg_parse_v15_like(ctx, error);
    }
    if (ctx->version == 12 || ctx->version == 11) {
        return tg_parse_v11_like(ctx, error);
    }
    son_set_error(error, "unsupported legacy TuxGuitar version: %d", ctx->version);
    return 0;
}

int parse_tg_legacy(const uint8_t* data, size_t size, SonSong* song, char** error) {
    BinReader br;
    br_init(&br, data, size, 1);
    char* version = tg_read_ubyte_string(&br);
    if (!version) {
        son_set_error(error, "invalid TuxGuitar legacy file");
        return 0;
    }
    TgCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.br = &br;
    ctx.song = song;
    ctx.version = 0;
    arr_init(&ctx.arr);

    if (strcmp(version, "TG_DEVEL-0.01") == 0) {
        ctx.version = 7;
    } else if (strcmp(version, "TG_DEVEL-0.8") == 0) {
        ctx.version = 8;
    } else if (strcmp(version, "TuxGuitar File Format - 0.9") == 0) {
        ctx.version = 9;
    } else if (strcmp(version, "TuxGuitar File Format - 1.0") == 0) {
        ctx.version = 10;
    } else if (strcmp(version, "TuxGuitar File Format - 1.1") == 0) {
        ctx.version = 11;
    } else if (strcmp(version, "TuxGuitar File Format - 1.2") == 0) {
        ctx.version = 12;
    } else if (strcmp(version, "TuxGuitar File Format - 1.3") == 0) {
        ctx.version = 13;
    } else if (strcmp(version, "TuxGuitar File Format - 1.5") == 0) {
        ctx.version = 15;
    } else {
        son_set_error(error, "unsupported TuxGuitar legacy version: %s", version);
        free(version);
        arr_free(&ctx.arr);
        return 0;
    }
    free(version);

    int ok = tg_parse_dispatch(&ctx, error);
    if (!ok && error && !*error) {
        son_set_error(error, "failed to parse TuxGuitar legacy file");
    }
    free(ctx.channel_ids);
    free(ctx.channel_banks);
    arr_free(&ctx.arr);
    return ok;
}
