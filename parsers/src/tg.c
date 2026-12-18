#include "../include/son_parsers.h"
#include "arrange.h"
#include "model.h"
#include "parsers.h"
#include "xml.h"
#include "zip.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int text_int(const char* s, int fallback) {
    if (!s) {
        return fallback;
    }
    while (*s && isspace((unsigned char)*s)) {
        s++;
    }
    if (!*s) {
        return fallback;
    }
    char* end = NULL;
    long v = strtol(s, &end, 10);
    if (end == s) {
        return fallback;
    }
    return (int)v;
}

static int text_long_long(const char* s, long long fallback) {
    if (!s) {
        return 0;
    }
    while (*s && isspace((unsigned char)*s)) {
        s++;
    }
    if (!*s) {
        return 0;
    }
    char* end = NULL;
    long long v = strtoll(s, &end, 10);
    if (end == s) {
        return fallback;
    }
    return v;
}

static const char* child_text_node(XmlNode* node, const char* name) {
    XmlNode* c = xml_child(node, name);
    return c ? c->text : NULL;
}

typedef struct TgChannelInfo {
    int id;
    int bank;
} TgChannelInfo;

static int tg_channel_is_percussion(const TgChannelInfo* channels, size_t count, int channel_id) {
    for (size_t i = 0; i < count; i++) {
        if (channels[i].id == channel_id) {
            return channels[i].bank == 128;
        }
    }
    return 0;
}

/* BLACKBOX */
static int parse_tg_content(const uint8_t* content, size_t content_size, SonSong* song, char** error) {
    XmlDoc doc;
    if (!xml_parse(content, content_size, &doc, error)) {
        return 0;
    }
    XmlNode* root = doc.root;
    if (!root) {
        xml_free(&doc);
        son_set_error(error, "empty TuxGuitar XML");
        return 0;
    }
    XmlNode* song_node = NULL;
    if (strcmp(root->name, "TuxGuitarFile") == 0) {
        song_node = xml_child(root, "TGSong");
    } else if (strcmp(root->name, "TGSong") == 0) {
        song_node = root;
    } else {
        song_node = xml_child(root, "TGSong");
    }
    if (!song_node) {
        xml_free(&doc);
        son_set_error(error, "TuxGuitar XML has no TGSong node");
        return 0;
    }

    ArrSong arr;
    arr_init(&arr);
    TgChannelInfo* channels = NULL;
    size_t channel_count = 0;
    size_t channel_cap = 0;
    const double precise_per_quarter = 2882880.0;
    double* measure_starts = NULL;
    int ok = 0;

    for (XmlNode* n = song_node->children; n; n = n->next) {
        if (strcmp(n->name, "TGChannel") != 0) {
            continue;
        }
        int id = text_int(child_text_node(n, "id"), 0);
        int bank = text_int(child_text_node(n, "bank"), 0);
        if (channel_count == channel_cap) {
            size_t cap = channel_cap ? channel_cap * 2 : 8;
            TgChannelInfo* grown = realloc(channels, cap * sizeof(TgChannelInfo));
            if (!grown) {
                son_set_error(error, "out of memory");
                goto cleanup;
            }
            channels = grown;
            channel_cap = cap;
        }
        channels[channel_count++] = (TgChannelInfo){id, bank};
    }

    size_t measure_count = 0;
    size_t measure_cap = 0;
    {
        int num = 4;
        int den = 4;
        int tempo_raw = 120;
        int tempo_base = 4;
        int tempo_dotted = 0;
        double cur_start = precise_per_quarter;
        for (XmlNode* h = song_node->children; h; h = h->next) {
            if (strcmp(h->name, "TGMeasureHeader") != 0) {
                continue;
            }
            XmlNode* ts = xml_child(h, "timeSignature");
            if (ts) {
                num = xml_attr_int(ts, "numerator", num);
                den = xml_attr_int(ts, "denominator", den);
            }
            if (num <= 0) num = 4;
            if (den <= 0) den = 4;
            XmlNode* tn = xml_child(h, "tempo");
            if (tn) {
                tempo_raw = text_int(tn->text, tempo_raw);
                tempo_base = xml_attr_int(tn, "base", 4);
                if (tempo_base <= 0) tempo_base = 4;
                const char* dotted = xml_attr(tn, "dotted");
                tempo_dotted = dotted && strcmp(dotted, "true") == 0;
            }
            int quarter_tempo = tempo_raw * 4 / tempo_base;
            if (tempo_dotted) {
                quarter_tempo = quarter_tempo * 3 / 2;
            }
            int repeat_open = xml_child(h, "repeatOpen") != NULL;
            int repeat_close = 0;
            XmlNode* rc = xml_child(h, "repeatClose");
            if (rc) {
                repeat_close = text_int(rc->text, 0);
            }
            unsigned repeat_alt = 0;
            XmlNode* ra = xml_child(h, "repeatAlternative");
            if (ra) {
                for (XmlNode* alt = ra->children; alt; alt = alt->next) {
                    if (strcmp(alt->name, "alternative") != 0) {
                        continue;
                    }
                    int a = text_int(alt->text, 0) - 1;
                    if (a >= 0 && a < 32) {
                        repeat_alt |= 1u << a;
                    }
                }
            }
            double len = (double)num * 4.0 / (double)den;
            size_t measure_index = arr_add_measure(&arr, len, repeat_open, repeat_close, repeat_alt);
            if (measure_index == SIZE_MAX) {
                son_set_error(error, "out of memory");
                goto cleanup;
            }
            if (quarter_tempo > 0) {
                arr_add_tempo(&arr, measure_index, 0.0, (double)quarter_tempo);
            }
            if (measure_count == measure_cap) {
                size_t cap = measure_cap ? measure_cap * 2 : 32;
                double* grown = realloc(measure_starts, cap * sizeof(double));
                if (!grown) {
                    son_set_error(error, "out of memory");
                    goto cleanup;
                }
                measure_starts = grown;
                measure_cap = cap;
            }
            measure_starts[measure_count++] = cur_start;
            cur_start += len * precise_per_quarter;
        }
    }
    if (measure_count == 0) {
        son_set_error(error, "TuxGuitar file contains no measures");
        goto cleanup;
    }

    for (XmlNode* t = song_node->children; t; t = t->next) {
        if (strcmp(t->name, "TGTrack") != 0) {
            continue;
        }
        const char* name = child_text_node(t, "name");
        const char* channel_s = child_text_node(t, "channelId");
        int channel_id = text_int(channel_s, 0);
        int tuning[7] = {0, 64, 59, 55, 50, 45, 40};
        int string_count = 0;
        for (XmlNode* s = t->children; s; s = s->next) {
            if (strcmp(s->name, "TGString") != 0) {
                continue;
            }
            string_count++;
            if (string_count <= SON_MAX_STRINGS) {
                tuning[string_count] = text_int(s->text, 0);
            }
        }
        if (string_count == 0) {
            string_count = 6;
        }
        ArrTrack* at = arr_add_track_tuning(&arr, name ? name : "", string_count, tuning);
        if (!at) {
            son_set_error(error, "out of memory");
            goto cleanup;
        }
        at->percussion = tg_channel_is_percussion(channels, channel_count, channel_id);

        size_t mi = 0;
        for (XmlNode* m = t->children; m; m = m->next) {
            if (strcmp(m->name, "TGMeasure") != 0) {
                continue;
            }
            if (mi >= measure_count) {
                son_set_error(error, "TuxGuitar track has more measures than the song header");
                goto cleanup;
            }
            double measure_start = measure_starts[mi];
            for (XmlNode* b = m->children; b; b = b->next) {
                if (strcmp(b->name, "TGBeat") != 0) {
                    continue;
                }
                long long precise = text_long_long(child_text_node(b, "preciseStart"), 0);
                double offset = ((double)precise - measure_start) / precise_per_quarter;
                int v = 0;
                for (XmlNode* voice = b->children; voice; voice = voice->next) {
                    if (strcmp(voice->name, "voice") != 0) {
                        continue;
                    }
                    for (XmlNode* note = voice->children; note; note = note->next) {
                        if (strcmp(note->name, "note") != 0) {
                            continue;
                        }
                        int string_num = xml_attr_int(note, "string", 0);
                        int fret = xml_attr_int(note, "value", 0);
                        unsigned flags = 0;
                        const char* tied = xml_attr(note, "tiedNote");
                        if (tied && strcmp(tied, "true") == 0) {
                            flags |= SON_NOTE_TIED;
                        }
                        if (xml_child(note, "deadNote")) {
                            flags |= SON_NOTE_DEAD;
                        }
                        if (xml_child(note, "ghostNote")) {
                            flags |= SON_NOTE_GHOST;
                        }
                        if (xml_child(note, "palmMute")) {
                            flags |= SON_NOTE_PALM_MUTE;
                        }
                        arr_track_add(&arr, at, mi, offset, string_num, fret, flags, v);
                    }
                    v++;
                }
            }
            mi++;
        }
        if (mi != measure_count) {
            son_set_error(error, "TuxGuitar track has %zu measures, expected %zu", mi, measure_count);
            goto cleanup;
        }
    }

    if (!arr_finalize(&arr, song, error)) {
        goto cleanup;
    }
    ok = 1;

cleanup:
    free(measure_starts);
    free(channels);
    arr_free(&arr);
    xml_free(&doc);
    return ok;
}

int parse_tg_zip(const uint8_t* data, size_t size, SonSong* song, char** error) {
    ZipArchive zip;
    if (!zip_open(data, size, &zip, error)) {
        return 0;
    }
    const ZipEntry* version = zip_find(&zip, "version.txt");
    if (version) {
        uint8_t* vb = NULL;
        size_t vs = 0;
        if (zip_extract(&zip, version, &vb, &vs, NULL)) {
            if (vs < 5 || memcmp(vb, "TuxGuitar_file_format", 21) != 0) {
                free(vb);
                zip_close(&zip);
                son_set_error(error, "unsupported TuxGuitar file version");
                return 0;
            }
            if (vs >= 24 && (vb[22] != '2' || vb[23] != '.')) {
                char vbuf[64];
                size_t copy = vs < sizeof(vbuf) - 1 ? vs : sizeof(vbuf) - 1;
                memcpy(vbuf, vb, copy);
                vbuf[copy] = '\0';
                free(vb);
                zip_close(&zip);
                son_set_error(error, "unsupported TuxGuitar 2.x version: %s", vbuf);
                return 0;
            }
            free(vb);
        }
    }
    const ZipEntry* content = zip_find(&zip, "content.xml");
    if (!content) {
        zip_close(&zip);
        son_set_error(error, "TuxGuitar archive has no content.xml");
        return 0;
    }
    uint8_t* xml_data = NULL;
    size_t xml_size = 0;
    if (!zip_extract(&zip, content, &xml_data, &xml_size, error)) {
        zip_close(&zip);
        return 0;
    }
    zip_close(&zip);
    int ok = parse_tg_content(xml_data, xml_size, song, error);
    free(xml_data);
    return ok;
}
