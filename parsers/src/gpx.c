#include "../include/son_parsers.h"
#include "arrange.h"
#include "model.h"
#include "parsers.h"
#include "xml.h"
#include "zip.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct Buf {
    uint8_t* data;
    size_t size;
    size_t cap;
} Buf;

static int buf_reserve(Buf* b, size_t need) {
    if (b->cap >= need) {
        return 1;
    }
    size_t cap = b->cap ? b->cap * 2 : 4096;
    while (cap < need) {
        cap *= 2;
    }
    uint8_t* grown = realloc(b->data, cap);
    if (!grown) {
        return 0;
    }
    b->data = grown;
    b->cap = cap;
    return 1;
}

static int buf_append(Buf* b, const uint8_t* src, size_t n) {
    if (!buf_reserve(b, b->size + n)) {
        return 0;
    }
    if (n > 0) {
        memcpy(b->data + b->size, src, n);
    }
    b->size += n;
    return 1;
}

static uint32_t rd32le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

typedef struct BitReader {
    const uint8_t* data;
    size_t size;
    size_t pos;
} BitReader;

static int br_bit(BitReader* br) {
    size_t byte_index = br->pos / 8;
    if (byte_index >= br->size) {
        return 0;
    }
    size_t byte_offset = 7 - (br->pos % 8);
    int bit = (br->data[byte_index] >> byte_offset) & 1;
    br->pos++;
    return bit;
}

static int br_bits(BitReader* br, int count) {
    int bits = 0;
    for (int i = count - 1; i >= 0; i--) {
        bits |= br_bit(br) << i;
    }
    return bits;
}

static int br_bits_rev(BitReader* br, int count) {
    int bits = 0;
    for (int i = 0; i < count; i++) {
        bits |= br_bit(br) << i;
    }
    return bits;
}

static int bcfs_get_file(const uint8_t* src, size_t src_size, uint8_t** out, size_t* out_size, char** error) {
    const size_t sector_size = 0x1000;
    size_t offset = 0;
    while (offset + sector_size + 3 < src_size) {
        offset += sector_size;
        if (rd32le(src + offset) != 2) {
            continue;
        }
        if (offset + 0x98 > src_size) {
            break;
        }
        char name[128];
        size_t name_len = 0;
        for (size_t i = 0; i < 127 && offset + 4 + i < src_size; i++) {
            uint8_t c = src[offset + 4 + i];
            if (c == 0) {
                break;
            }
            name[name_len++] = (char)c;
        }
        name[name_len] = '\0';
        uint32_t file_size = rd32le(src + offset + 0x8C);
        size_t list_pos = offset + 0x94;
        Buf built;
        memset(&built, 0, sizeof(built));
        int ok_blocks = 1;
        size_t guard = 0;
        while (list_pos + 4 <= src_size) {
            uint32_t block = rd32le(src + list_pos);
            list_pos += 4;
            if (block == 0) {
                break;
            }
            if (++guard > (src_size / sector_size) + 8) {
                ok_blocks = 0;
                break;
            }
            size_t block_off = (size_t)block * sector_size;
            if (block_off >= src_size) {
                ok_blocks = 0;
                break;
            }
            size_t avail = src_size - block_off;
            size_t copy = avail < sector_size ? avail : sector_size;
            if (!buf_reserve(&built, built.size + sector_size)) {
                ok_blocks = 0;
                break;
            }
            memset(built.data + built.size, 0, sector_size);
            memcpy(built.data + built.size, src + block_off, copy);
            built.size += sector_size;
        }
        int is_score = strcmp(name, "score.gpif") == 0 ||
                       (name_len >= 11 && strcmp(name + name_len - 11, "score.gpif") == 0);
        if (ok_blocks && is_score && built.size >= file_size) {
            uint8_t* result = malloc(file_size ? file_size : 1);
            if (!result) {
                free(built.data);
                son_set_error(error, "out of memory");
                return 0;
            }
            if (file_size > 0) {
                memcpy(result, built.data, file_size);
            }
            free(built.data);
            *out = result;
            *out_size = file_size;
            return 1;
        }
        free(built.data);
    }
    son_set_error(error, "GPX archive does not contain score.gpif");
    return 0;
}

static int bcfz_decode(const uint8_t* src, size_t src_size, Buf* out) {
    if (src_size < 4) {
        return 0;
    }
    uint32_t expect_length = rd32le(src);
    BitReader br = {src + 4, src_size - 4, 0};
    while ((br.pos / 8) + 4 < expect_length && (br.pos / 8) < br.size) {
        int flag = br_bit(&br);
        if (flag == 1) {
            int bits = br_bits(&br, 4);
            int offs = br_bits_rev(&br, bits);
            int size = br_bits_rev(&br, bits);
            size_t copy = (size_t)size;
            if (offs <= 0 || (size_t)offs > out->size) {
                return 0;
            }
            if (copy > (size_t)offs) {
                copy = (size_t)offs;
            }
            size_t start = out->size - (size_t)offs;
            if (!buf_reserve(out, out->size + copy)) {
                return 0;
            }
            for (size_t i = 0; i < copy; i++) {
                out->data[out->size + i] = out->data[start + i];
            }
            out->size += copy;
        } else {
            int size = br_bits_rev(&br, 2);
            for (int i = 0; i < size; i++) {
                uint8_t byte = (uint8_t)br_bits(&br, 8);
                if (!buf_append(out, &byte, 1)) {
                    return 0;
                }
            }
        }
    }
    return out->size > 0;
}

static int extract_gpx_xml(const uint8_t* data, size_t size, uint8_t** out, size_t* out_size, int* version, char** error) {
    if (size >= 4 && memcmp(data, "BCFS", 4) == 0) {
        *version = 6;
        return bcfs_get_file(data + 4, size - 4, out, out_size, error);
    }
    if (size >= 4 && memcmp(data, "BCFZ", 4) == 0) {
        Buf decoded;
        memset(&decoded, 0, sizeof(decoded));
        if (!bcfz_decode(data + 4, size - 4, &decoded)) {
            free(decoded.data);
            son_set_error(error, "cannot decompress BCFZ GPX container");
            return 0;
        }
        *version = 6;
        int ok = bcfs_get_file(decoded.data, decoded.size, out, out_size, error);
        free(decoded.data);
        return ok;
    }
    if (size >= 4 && data[0] == 0x50 && data[1] == 0x4B) {
        ZipArchive zip;
        if (!zip_open(data, size, &zip, error)) {
            return 0;
        }
        int ver = 6;
        const ZipEntry* e = zip_find(&zip, "Content/score.gpif");
        if (!e) {
            e = zip_find(&zip, "score.gpif");
        }
        if (zip_find(&zip, "VERSION") || zip_find(&zip, "Content/score.gpif")) {
            ver = 7;
        }
        if (!e) {
            zip_close(&zip);
            son_set_error(error, "GPX archive does not contain score.gpif");
            return 0;
        }
        int ok = zip_extract(&zip, e, out, out_size, error);
        zip_close(&zip);
        if (ok) {
            *version = ver;
        }
        return ok;
    }
    son_set_error(error, "not a GPX file");
    return 0;
}

typedef struct GpxNote {
    int id;
    int string_idx;
    int fret;
    int midi;
    int tone;
    int octave;
    int element;
    int variation;
    unsigned flags;
} GpxNote;

typedef struct GpxRhythm {
    int id;
    double quarters;
} GpxRhythm;

typedef struct GpxBeat {
    int id;
    int rhythm_id;
    int* note_ids;
    size_t note_count;
    int has_grace;
} GpxBeat;

typedef struct GpxVoice {
    int id;
    int* beat_ids;
    size_t beat_count;
} GpxVoice;

typedef struct GpxBar {
    int id;
    int* voice_ids;
    size_t voice_count;
    char simile[32];
    int has_simile;
} GpxBar;

typedef struct GpxMasterBar {
    int* bar_ids;
    size_t bar_count;
    int time_num;
    int time_den;
    int repeat_open;
    int repeat_close;
    unsigned repeat_alt;
} GpxMasterBar;

typedef struct IdEntry {
    int id;
    size_t index;
} IdEntry;

typedef struct IdMap {
    IdEntry* entries;
    size_t count;
} IdMap;

static int cmp_id_entry(const void* a, const void* b) {
    const IdEntry* x = a;
    const IdEntry* y = b;
    if (x->id != y->id) {
        return x->id < y->id ? -1 : 1;
    }
    return 0;
}

static void idmap_build(IdMap* map, const int* ids, size_t count) {
    map->entries = NULL;
    map->count = count;
    if (count == 0) {
        return;
    }
    map->entries = malloc(count * sizeof(IdEntry));
    if (!map->entries) {
        map->count = 0;
        return;
    }
    for (size_t i = 0; i < count; i++) {
        map->entries[i] = (IdEntry){ids[i], i};
    }
    qsort(map->entries, count, sizeof(IdEntry), cmp_id_entry);
}

static size_t idmap_find(const IdMap* map, int id) {
    if (!map || !map->entries || map->count == 0) {
        return SIZE_MAX;
    }
    size_t lo = 0;
    size_t hi = map->count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (map->entries[mid].id == id) {
            return map->entries[mid].index;
        }
        if (map->entries[mid].id < id) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return SIZE_MAX;
}

static int parse_int_str(const char* s, int fallback) {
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

static int child_int(XmlNode* node, const char* name, int fallback) {
    XmlNode* c = xml_child(node, name);
    if (!c) {
        return fallback;
    }
    return parse_int_str(c->text, fallback);
}

static const char* child_text(XmlNode* node, const char* name) {
    XmlNode* c = xml_child(node, name);
    return c ? c->text : NULL;
}

static int read_int_array(XmlNode* node, const char* name, char delim, int** out, size_t* out_count) {
    *out = NULL;
    *out_count = 0;
    XmlNode* c = xml_child(node, name);
    if (!c || !c->text) {
        return 1;
    }
    return arr_parse_int_list(c->text, delim, out, out_count);
}

static int contains_ci(const char* s, const char* needle) {
    if (!s) {
        return 0;
    }
    size_t n = strlen(needle);
    for (const char* p = s; *p; p++) {
        if (strncasecmp(p, needle, n) == 0) {
            return 1;
        }
    }
    return 0;
}

static int xml_has_child(XmlNode* node, const char* name) {
    return xml_child(node, name) != NULL;
}

static void parse_properties_notes(XmlNode* note_node, GpxNote* note) {
    XmlNode* props = xml_child(note_node, "Properties");
    if (!props) {
        return;
    }
    for (XmlNode* prop = props->children; prop; prop = prop->next) {
        if (strcmp(prop->name, "Property") != 0) {
            continue;
        }
        const char* name = xml_attr(prop, "name");
        if (!name) {
            continue;
        }
        if (strcmp(name, "String") == 0) {
            note->string_idx = child_int(prop, "String", note->string_idx);
        } else if (strcmp(name, "Fret") == 0) {
            note->fret = child_int(prop, "Fret", note->fret);
        } else if (strcmp(name, "Midi") == 0) {
            note->midi = child_int(prop, "Number", note->midi);
        } else if (strcmp(name, "Tone") == 0) {
            note->tone = child_int(prop, "Step", note->tone);
        } else if (strcmp(name, "Octave") == 0) {
            note->octave = child_int(prop, "Number", note->octave);
        } else if (strcmp(name, "Element") == 0) {
            note->element = child_int(prop, "Element", note->element);
        } else if (strcmp(name, "Variation") == 0) {
            note->variation = child_int(prop, "Variation", note->variation);
        } else if (strcmp(name, "Muted") == 0) {
            if (xml_has_child(prop, "Enable")) {
                note->flags |= SON_NOTE_DEAD;
            }
        } else if (strcmp(name, "PalmMuted") == 0) {
            if (xml_has_child(prop, "Enable")) {
                note->flags |= SON_NOTE_PALM_MUTE;
            }
        }
    }
}

static void parse_properties_track(XmlNode* track_node, int version, int* tuning, int* string_count, int* percussion) {
    XmlNode* properties = NULL;
    if (version == 6) {
        properties = xml_child(track_node, "Properties");
    } else {
        XmlNode* staves = xml_child(track_node, "Staves");
        if (staves) {
            XmlNode* staff = xml_child(staves, "Staff");
            if (staff) {
                properties = xml_child(staff, "Properties");
            }
        }
    }
    if (!properties) {
        properties = xml_child(track_node, "Properties");
    }
    if (properties) {
        for (XmlNode* prop = properties->children; prop; prop = prop->next) {
            if (strcmp(prop->name, "Property") != 0) {
                continue;
            }
            const char* name = xml_attr(prop, "name");
            if (!name) {
                continue;
            }
            if (strcmp(name, "Tuning") == 0) {
                int* pitches = NULL;
                size_t count = 0;
                if (read_int_array(prop, "Pitches", ' ', &pitches, &count) && count > 0) {
                    *string_count = (int)count;
                    for (int s = 1; s <= SON_MAX_STRINGS; s++) {
                        size_t idx = count - (size_t)s;
                        if (idx < count) {
                            tuning[s] = pitches[idx];
                        }
                    }
                }
                free(pitches);
            }
        }
    }
    if (version == 6) {
        XmlNode* gm = xml_child(track_node, "GeneralMidi");
        if (gm) {
            int ch = child_int(gm, "PrimaryChannel", -1);
            if (ch == 9) {
                *percussion = 1;
            }
        }
    } else {
        int primary = -1;
        XmlNode* midi = xml_child(track_node, "MidiConnection");
        if (midi) {
            primary = child_int(midi, "PrimaryChannel", -1);
        }
        if (primary == 9) {
            *percussion = 1;
        } else if (primary < 0) {
            XmlNode* inst = xml_child(track_node, "InstrumentSet");
            if (inst) {
                const char* iname = child_text(inst, "Name");
                const char* itype = child_text(inst, "Type");
                if (contains_ci(iname, "drum") || contains_ci(itype, "drum")) {
                    *percussion = 1;
                }
            }
        }
    }
}

static double rhythm_duration(const GpxRhythm* r) {
    if (!r) {
        return 1.0;
    }
    return r->quarters;
}

static int note_gm_value(const GpxNote* n) {
    if (n->midi >= 0) {
        return n->midi;
    }
    if (n->tone >= 0 && n->octave >= 0) {
        return n->tone + 12 * n->octave - 12;
    }
    if (n->element >= 0) {
        static const int drum[][3] = {
            {36, 0, 0}, {36, 0, 0}, {37, 1, 2}, {38, 1, 0}, {41, 5, 0},
            {42, 10, 0}, {43, 6, 0}, {44, 11, 0}, {45, 7, 0}, {46, 10, 2},
            {47, 8, 0}, {48, 9, 0}, {49, 12, 0}, {50, 9, 0}, {51, 15, 0},
            {52, 16, 0}, {53, 15, 2}, {55, 14, 0}, {56, 3, 0}, {57, 13, 0},
            {59, 15, 1}
        };
        for (size_t i = 0; i < sizeof(drum) / sizeof(drum[0]); i++) {
            if (drum[i][1] == n->element && drum[i][2] == n->variation) {
                return drum[i][0];
            }
        }
    }
    return -1;
}

static int find_string_for_note(const ArrTrack* track, int gm_value, unsigned used_theory, int* out_fret) {
    int limit = track->string_count;
    if (limit > SON_MAX_STRINGS) {
        limit = SON_MAX_STRINGS;
    }
    for (int s = 1; s <= limit; s++) {
        if (used_theory & (1u << (s - 1))) {
            continue;
        }
        if (gm_value >= track->tuning[s]) {
            *out_fret = gm_value - track->tuning[s];
            return s;
        }
    }
    return 0;
}

static void shift_clip(ArrTrack* track, size_t measure, double delta) {
    if (measure >= track->clip_count) {
        return;
    }
    ArrClip* clip = &track->clips[measure];
    for (size_t i = 0; i < clip->count; i++) {
        clip->notes[i].offset += delta;
    }
}

typedef struct GpxTempoAutomation {
    int bar;
    int* value;
    size_t value_count;
} GpxTempoAutomation;

static int parse_gpx_doc(const uint8_t* xml_data, size_t xml_size, int version, SonSong* song, char** error) {
    XmlDoc doc;
    if (!xml_parse(xml_data, xml_size, &doc, error)) {
        return 0;
    }
    XmlNode* root = doc.root;
    if (!root) {
        xml_free(&doc);
        son_set_error(error, "empty GPX XML");
        return 0;
    }
    XmlNode* scope = root;
    if (strcmp(root->name, "GPIF") == 0) {
        scope = root;
    }
    if (xml_child(scope, "Score") == NULL && strcmp(root->name, "Score") == 0) {
        scope = root;
    }

    ArrSong arr;
    arr_init(&arr);

    /* Tempo automations */
    GpxTempoAutomation* tempo_autos = NULL;
    size_t tempo_auto_count = 0;
    XmlNode* master_track = xml_child(scope, "MasterTrack");
    if (master_track) {
        XmlNode* autos = xml_child(master_track, "Automations");
        if (autos) {
            for (XmlNode* a = autos->children; a; a = a->next) {
                if (strcmp(a->name, "Automation") != 0) {
                    continue;
                }
                const char* type = child_text(a, "Type");
                if (!type || strcmp(type, "Tempo") != 0) {
                    continue;
                }
                int bar = child_int(a, "Bar", 0);
                int* vals = NULL;
                size_t vc = 0;
                if (!read_int_array(a, "Value", ' ', &vals, &vc)) {
                    continue;
                }
                GpxTempoAutomation* grown = realloc(tempo_autos, (tempo_auto_count + 1) * sizeof(GpxTempoAutomation));
                if (!grown) {
                    free(vals);
                    continue;
                }
                tempo_autos = grown;
                tempo_autos[tempo_auto_count++] = (GpxTempoAutomation){bar, vals, vc};
            }
        }
    }

    /* Tracks */
    GpxBeat* beats = NULL;
    size_t beat_count = 0;
    GpxNote* notes = NULL;
    size_t note_count = 0;
    GpxRhythm* rhythms = NULL;
    size_t rhythm_count = 0;
    GpxVoice* voices = NULL;
    size_t voice_count = 0;
    GpxBar* bars = NULL;
    size_t bar_count = 0;
    GpxMasterBar* master_bars = NULL;
    size_t master_bar_count = 0;
    IdMap beat_map = {0}, note_map = {0}, rhythm_map = {0}, voice_map = {0}, bar_map = {0};
    int* beat_ids = NULL;
    int* note_ids_all = NULL;
    int* rhythm_ids = NULL;
    int* voice_ids_all = NULL;
    int* bar_ids_all = NULL;
    int ok = 0;

    XmlNode* tracks_node = xml_child(scope, "Tracks");
    size_t track_count = 0;
    if (tracks_node) {
        for (XmlNode* t = tracks_node->children; t; t = t->next) {
            if (strcmp(t->name, "Track") == 0) {
                track_count++;
            }
        }
    }
    if (track_count == 0) {
        xml_free(&doc);
        arr_free(&arr);
        for (size_t i = 0; i < tempo_auto_count; i++) {
            free(tempo_autos[i].value);
        }
        free(tempo_autos);
        son_set_error(error, "GPX file contains no tracks");
        return 0;
    }
    {
        for (XmlNode* t = tracks_node->children; t; t = t->next) {
            if (strcmp(t->name, "Track") != 0) {
                continue;
            }
            const char* name = child_text(t, "Name");
            char* clean = son_trim_dup(name ? name : "");
            if (clean) {
                for (char* p = clean; *p; p++) {
                    if (*p == '\n' || *p == '\r') {
                        *p = ' ';
                    }
                }
            }
            int tuning[7] = {0, 64, 59, 55, 50, 45, 40};
            int string_count = 6;
            int percussion = 0;
            parse_properties_track(t, version, tuning, &string_count, &percussion);
            ArrTrack* at = arr_add_track_tuning(&arr, clean ? clean : "", string_count, tuning);
            free(clean);
            if (!at) {
                son_set_error(error, "out of memory");
                goto cleanup_doc;
            }
            at->percussion = percussion;
        }
    }

    /* Rhythms */
    XmlNode* rhythms_node = xml_child(scope, "Rhythms");
    if (rhythms_node) {
        for (XmlNode* r = rhythms_node->children; r; r = r->next) {
            if (strcmp(r->name, "Rhythm") == 0) {
                rhythm_count++;
            }
        }
    }
    if (rhythm_count > 0) {
        rhythms = calloc(rhythm_count, sizeof(GpxRhythm));
        rhythm_ids = malloc(rhythm_count * sizeof(int));
        if (!rhythms || !rhythm_ids) {
            son_set_error(error, "out of memory");
            goto cleanup_doc;
        }
        size_t ri = 0;
        for (XmlNode* r = rhythms_node->children; r; r = r->next) {
            if (strcmp(r->name, "Rhythm") != 0) {
                continue;
            }
            int id = xml_attr_int(r, "id", -1);
            const char* nv = child_text(r, "NoteValue");
            double base = 1.0;
            if (nv) {
                if (strcmp(nv, "Whole") == 0) base = 4.0;
                else if (strcmp(nv, "Half") == 0) base = 2.0;
                else if (strcmp(nv, "Quarter") == 0) base = 1.0;
                else if (strcmp(nv, "Eighth") == 0) base = 0.5;
                else if (strcmp(nv, "16th") == 0) base = 0.25;
                else if (strcmp(nv, "32nd") == 0) base = 0.125;
                else if (strcmp(nv, "64th") == 0) base = 0.0625;
            }
            int dots = 0;
            XmlNode* dot = xml_child(r, "AugmentationDot");
            if (dot) {
                dots = xml_attr_int(dot, "count", 0);
            }
            double dot_factor = 1.0;
            if (dots == 1) dot_factor = 1.5;
            else if (dots == 2) dot_factor = 1.75;
            int num = 1, den = 1;
            XmlNode* tuplet = xml_child(r, "PrimaryTuplet");
            if (tuplet) {
                num = xml_attr_int(tuplet, "num", 1);
                den = xml_attr_int(tuplet, "den", 1);
            }
            if (num <= 0) num = 1;
            if (den <= 0) den = 1;
            double quarters = base * dot_factor * (double)den / (double)num;
            rhythms[ri] = (GpxRhythm){id, quarters};
            rhythm_ids[ri] = id;
            ri++;
        }
        idmap_build(&rhythm_map, rhythm_ids, rhythm_count);
    }

    /* Notes */
    XmlNode* notes_node = xml_child(scope, "Notes");
    if (notes_node) {
        for (XmlNode* n = notes_node->children; n; n = n->next) {
            if (strcmp(n->name, "Note") == 0) {
                note_count++;
            }
        }
    }
    if (note_count > 0) {
        notes = calloc(note_count, sizeof(GpxNote));
        note_ids_all = malloc(note_count * sizeof(int));
        if (!notes || !note_ids_all) {
            son_set_error(error, "out of memory");
            goto cleanup_doc;
        }
        size_t ni = 0;
        for (XmlNode* n = notes_node->children; n; n = n->next) {
            if (strcmp(n->name, "Note") != 0) {
                continue;
            }
            GpxNote note;
            memset(&note, 0, sizeof(note));
            note.id = xml_attr_int(n, "id", -1);
            note.string_idx = -1;
            note.fret = -1;
            note.midi = -1;
            note.tone = -1;
            note.octave = -1;
            note.element = -1;
            note.variation = -1;
            XmlNode* tie = xml_child(n, "Tie");
            if (tie) {
                const char* dest = xml_attr(tie, "destination");
                if (dest && strcmp(dest, "true") == 0) {
                    note.flags |= SON_NOTE_TIED;
                }
            }
            const char* anti = child_text(n, "AntiAccent");
            if (anti && strcmp(anti, "Normal") == 0) {
                note.flags |= SON_NOTE_GHOST;
            }
            parse_properties_notes(n, &note);
            notes[ni] = note;
            note_ids_all[ni] = note.id;
            ni++;
        }
        idmap_build(&note_map, note_ids_all, note_count);
    }

    /* Beats */
    XmlNode* beats_node = xml_child(scope, "Beats");
    if (beats_node) {
        for (XmlNode* b = beats_node->children; b; b = b->next) {
            if (strcmp(b->name, "Beat") == 0) {
                beat_count++;
            }
        }
    }
    if (beat_count > 0) {
        beats = calloc(beat_count, sizeof(GpxBeat));
        beat_ids = malloc(beat_count * sizeof(int));
        if (!beats || !beat_ids) {
            son_set_error(error, "out of memory");
            goto cleanup_doc;
        }
        size_t bi = 0;
        for (XmlNode* b = beats_node->children; b; b = b->next) {
            if (strcmp(b->name, "Beat") != 0) {
                continue;
            }
            GpxBeat beat;
            memset(&beat, 0, sizeof(beat));
            beat.id = xml_attr_int(b, "id", -1);
            XmlNode* rhythm = xml_child(b, "Rhythm");
            beat.rhythm_id = rhythm ? xml_attr_int(rhythm, "ref", -1) : -1;
            read_int_array(b, "Notes", ' ', &beat.note_ids, &beat.note_count);
            beat.has_grace = xml_child(b, "GraceNotes") != NULL;
            beats[bi] = beat;
            beat_ids[bi] = beat.id;
            bi++;
        }
        idmap_build(&beat_map, beat_ids, beat_count);
    }

    /* Voices */
    XmlNode* voices_node = xml_child(scope, "Voices");
    if (voices_node) {
        for (XmlNode* v = voices_node->children; v; v = v->next) {
            if (strcmp(v->name, "Voice") == 0) {
                voice_count++;
            }
        }
    }
    if (voice_count > 0) {
        voices = calloc(voice_count, sizeof(GpxVoice));
        voice_ids_all = malloc(voice_count * sizeof(int));
        if (!voices || !voice_ids_all) {
            son_set_error(error, "out of memory");
            goto cleanup_doc;
        }
        size_t vi = 0;
        for (XmlNode* v = voices_node->children; v; v = v->next) {
            if (strcmp(v->name, "Voice") != 0) {
                continue;
            }
            GpxVoice voice;
            memset(&voice, 0, sizeof(voice));
            voice.id = xml_attr_int(v, "id", -1);
            read_int_array(v, "Beats", ' ', &voice.beat_ids, &voice.beat_count);
            voices[vi] = voice;
            voice_ids_all[vi] = voice.id;
            vi++;
        }
        idmap_build(&voice_map, voice_ids_all, voice_count);
    }

    /* Bars */
    XmlNode* bars_node = xml_child(scope, "Bars");
    if (bars_node) {
        for (XmlNode* b = bars_node->children; b; b = b->next) {
            if (strcmp(b->name, "Bar") == 0) {
                bar_count++;
            }
        }
    }
    if (bar_count > 0) {
        bars = calloc(bar_count, sizeof(GpxBar));
        bar_ids_all = malloc(bar_count * sizeof(int));
        if (!bars || !bar_ids_all) {
            son_set_error(error, "out of memory");
            goto cleanup_doc;
        }
        size_t bi = 0;
        for (XmlNode* b = bars_node->children; b; b = b->next) {
            if (strcmp(b->name, "Bar") != 0) {
                continue;
            }
            GpxBar bar;
            memset(&bar, 0, sizeof(bar));
            bar.id = xml_attr_int(b, "id", -1);
            read_int_array(b, "Voices", ' ', &bar.voice_ids, &bar.voice_count);
            const char* simile = child_text(b, "SimileMark");
            if (simile && *simile) {
                snprintf(bar.simile, sizeof(bar.simile), "%s", simile);
                bar.has_simile = 1;
            }
            bars[bi] = bar;
            bar_ids_all[bi] = bar.id;
            bi++;
        }
        idmap_build(&bar_map, bar_ids_all, bar_count);
    }

    /* MasterBars */
    XmlNode* mbs_node = xml_child(scope, "MasterBars");
    if (mbs_node) {
        for (XmlNode* m = mbs_node->children; m; m = m->next) {
            if (strcmp(m->name, "MasterBar") == 0) {
                master_bar_count++;
            }
        }
    }
    if (master_bar_count == 0) {
        son_set_error(error, "GPX file contains no measures");
        goto cleanup_doc;
    }
    master_bars = calloc(master_bar_count, sizeof(GpxMasterBar));
    if (!master_bars) {
        son_set_error(error, "out of memory");
        goto cleanup_doc;
    }
    {
        size_t mi = 0;
        for (XmlNode* m = mbs_node->children; m; m = m->next) {
            if (strcmp(m->name, "MasterBar") != 0) {
                continue;
            }
            GpxMasterBar mb;
            memset(&mb, 0, sizeof(mb));
            read_int_array(m, "Bars", ' ', &mb.bar_ids, &mb.bar_count);
            int time_vals[2] = {4, 4};
            int* times = NULL;
            size_t tc = 0;
            if (read_int_array(m, "Time", '/', &times, &tc)) {
                if (tc >= 1) time_vals[0] = times[0];
                if (tc >= 2) time_vals[1] = times[1];
            }
            free(times);
            mb.time_num = time_vals[0] > 0 ? time_vals[0] : 4;
            mb.time_den = time_vals[1] > 0 ? time_vals[1] : 4;
            XmlNode* rep = xml_child(m, "Repeat");
            if (rep) {
                const char* start = xml_attr(rep, "start");
                if (start && strcmp(start, "true") == 0) {
                    mb.repeat_open = 1;
                }
                const char* end = xml_attr(rep, "end");
                if (end && strcmp(end, "true") == 0) {
                    int count = xml_attr_int(rep, "count", 0);
                    mb.repeat_close = count > 1 ? count - 1 : 0;
                }
            }
            int* alt = NULL;
            size_t alt_count = 0;
            if (read_int_array(m, "AlternateEndings", ' ', &alt, &alt_count)) {
                for (size_t k = 0; k < alt_count; k++) {
                    int ae = alt[k] - 1;
                    if (ae >= 0 && ae < 32) {
                        mb.repeat_alt |= 1u << ae;
                    }
                }
            }
            free(alt);
            master_bars[mi++] = mb;
            double length = (double)mb.time_num * 4.0 / (double)mb.time_den;
            arr_add_measure(&arr, length, mb.repeat_open, mb.repeat_close, mb.repeat_alt);
        }
    }

    /* Tempo */
    for (size_t i = 0; i < master_bar_count; i++) {
        const GpxTempoAutomation* chosen = NULL;
        for (size_t a = 0; a < tempo_auto_count; a++) {
            if (tempo_autos[a].bar <= (int)i &&
                (!chosen || tempo_autos[a].bar > chosen->bar)) {
                chosen = &tempo_autos[a];
            }
        }
        if (chosen && chosen->value_count >= 1) {
            int tempo = chosen->value[0];
            if (chosen->value_count >= 2) {
                int unit = chosen->value[1];
                if (unit == 1) {
                    tempo = tempo / 2;
                } else if (unit == 3) {
                    tempo = tempo + (tempo / 2);
                } else if (unit == 4) {
                    tempo = tempo * 2;
                } else if (unit == 5) {
                    tempo = tempo * 3;
                }
            }
            if (tempo > 0) {
                son_song_set_tempo(song, (double)tempo, "GPX");
            }
        }
    }

    /* Process each track and measure */
    for (size_t track_idx = 0; track_idx < track_count; track_idx++) {
        ArrTrack* at = &arr.tracks[track_idx];
        if (!at) {
            continue;
        }
        int string_count = at->string_count;
        for (size_t mi = 0; mi < master_bar_count; mi++) {
            GpxMasterBar* mb = &master_bars[mi];
            GpxBar* bar = NULL;
            int src_mb_idx = (int)mi;
            if (track_idx < mb->bar_count) {
                int bar_id = mb->bar_ids[track_idx];
                size_t bidx = idmap_find(&bar_map, bar_id);
                if (bidx != SIZE_MAX) {
                    bar = &bars[bidx];
                }
            }
            size_t simile_guard = 0;
            while (bar && bar->has_simile) {
                if (++simile_guard > master_bar_count + 4) {
                    bar = NULL;
                    break;
                }
                if (strcmp(bar->simile, "Simple") == 0) {
                    src_mb_idx -= 1;
                } else if (strcmp(bar->simile, "FirstOfDouble") == 0 ||
                           strcmp(bar->simile, "SecondOfDouble") == 0) {
                    src_mb_idx -= 2;
                } else {
                    break;
                }
                if (src_mb_idx < 0) {
                    bar = NULL;
                    break;
                }
                GpxMasterBar* copy = &master_bars[src_mb_idx];
                if (track_idx >= copy->bar_count) {
                    bar = NULL;
                    break;
                }
                int bar_id = copy->bar_ids[track_idx];
                size_t bidx = idmap_find(&bar_map, bar_id);
                bar = bidx != SIZE_MAX ? &bars[bidx] : NULL;
            }
            if (!bar) {
                continue;
            }
            double track_max_end = 0.0;
            int voice_limit = (int)bar->voice_count;
            if (voice_limit > 2) {
                voice_limit = 2;
            }
            for (int v = 0; v < voice_limit; v++) {
                int vid = bar->voice_ids[v];
                if (vid < 0) {
                    continue;
                }
                size_t vi = idmap_find(&voice_map, vid);
                if (vi == SIZE_MAX) {
                    continue;
                }
                GpxVoice* voice = &voices[vi];
                double offset = 0.0;
                int has_regular_beat = 0;
                for (size_t b = 0; b < voice->beat_count; b++) {
                    size_t bi = idmap_find(&beat_map, voice->beat_ids[b]);
                    if (bi == SIZE_MAX) {
                        continue;
                    }
                    GpxBeat* beat = &beats[bi];
                    size_t ri = idmap_find(&rhythm_map, beat->rhythm_id);
                    GpxRhythm* rhythm = ri != SIZE_MAX ? &rhythms[ri] : NULL;
                    double dur = rhythm_duration(rhythm);
                    if (beat->has_grace) {
                        continue;
                    }
                    has_regular_beat = 1;
                    unsigned used = 0;
                    for (size_t ni = 0; ni < beat->note_count; ni++) {
                        size_t nidx = idmap_find(&note_map, beat->note_ids[ni]);
                        if (nidx == SIZE_MAX) {
                            continue;
                        }
                        GpxNote* gn = &notes[nidx];
                        int tg_string = -1;
                        int tg_fret = -1;
                        if (gn->string_idx >= 0 && gn->fret >= 0) {
                            tg_fret = gn->fret;
                            tg_string = string_count - gn->string_idx;
                        } else {
                            int gm = note_gm_value(gn);
                            if (gm >= 0) {
                                tg_string = find_string_for_note(at, gm, used, &tg_fret);
                            }
                        }
                        if (tg_string > 0 && tg_fret >= 0) {
                            used |= 1u << ((tg_string - 1) & 31);
                            arr_track_add(&arr, at, mi, offset, tg_string, tg_fret, gn->flags, v);
                        }
                    }
                    offset += dur;
                }
                if (has_regular_beat && offset > track_max_end) {
                    track_max_end = offset;
                }
            }
            if (mi == 0) {
                double measure_len = arr.measures[0].length;
                if (track_max_end < measure_len) {
                    shift_clip(at, 0, measure_len - track_max_end);
                }
            }
        }
    }

    if (!arr_finalize(&arr, song, error)) {
        goto cleanup_doc;
    }
    ok = 1;

cleanup_doc:
    for (size_t i = 0; i < master_bar_count; i++) {
        free(master_bars[i].bar_ids);
    }
    free(master_bars);
    for (size_t i = 0; i < bar_count; i++) {
        free(bars[i].voice_ids);
    }
    free(bars);
    for (size_t i = 0; i < voice_count; i++) {
        free(voices[i].beat_ids);
    }
    free(voices);
    for (size_t i = 0; i < beat_count; i++) {
        free(beats[i].note_ids);
    }
    free(beats);
    free(notes);
    free(rhythms);
    free(beat_ids);
    free(note_ids_all);
    free(rhythm_ids);
    free(voice_ids_all);
    free(bar_ids_all);
    free(beat_map.entries);
    free(note_map.entries);
    free(rhythm_map.entries);
    free(voice_map.entries);
    free(bar_map.entries);
    arr_free(&arr);
    for (size_t i = 0; i < tempo_auto_count; i++) {
        free(tempo_autos[i].value);
    }
    free(tempo_autos);
    xml_free(&doc);
    return ok;
}

int parse_gpx(const uint8_t* data, size_t size, SonSong* song, char** error) {
    uint8_t* xml_data = NULL;
    size_t xml_size = 0;
    int version = 6;
    if (!extract_gpx_xml(data, size, &xml_data, &xml_size, &version, error)) {
        return 0;
    }
    int ok = parse_gpx_doc(xml_data, xml_size, version, song, error);
    free(xml_data);
    return ok;
}
