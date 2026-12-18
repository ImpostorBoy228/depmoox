#include "binreader.h"
#include "model.h"

#include <string.h>

int br_seek(BinReader* br, size_t pos) {
    if (pos > br->size) {
        br->error = 1;
        return 0;
    }
    br->pos = pos;
    return 1;
}

int br_skip(BinReader* br, size_t n) {
    if (n > br_remaining(br)) {
        br->error = 1;
        br->pos = br->size;
        return 0;
    }
    br->pos += n;
    return 1;
}

static int need(BinReader* br, size_t n) {
    if (br->error || n > br_remaining(br)) {
        br->error = 1;
        return 0;
    }
    return 1;
}

int br_u8(BinReader* br, uint8_t* out) {
    if (!need(br, 1)) {
        if (out) *out = 0;
        return 0;
    }
    if (out) *out = br->data[br->pos];
    br->pos++;
    return 1;
}

int br_i8(BinReader* br, int8_t* out) {
    uint8_t v = 0;
    int ok = br_u8(br, &v);
    if (out) *out = (int8_t)v;
    return ok;
}

int br_u16(BinReader* br, uint16_t* out) {
    if (!need(br, 2)) {
        if (out) *out = 0;
        return 0;
    }
    const uint8_t* p = br->data + br->pos;
    uint16_t v = br->big_endian ? (uint16_t)((p[0] << 8) | p[1]) : (uint16_t)(p[0] | (p[1] << 8));
    br->pos += 2;
    if (out) *out = v;
    return 1;
}

int br_i16(BinReader* br, int16_t* out) {
    uint16_t v = 0;
    int ok = br_u16(br, &v);
    if (out) *out = (int16_t)v;
    return ok;
}

int br_u32(BinReader* br, uint32_t* out) {
    if (!need(br, 4)) {
        if (out) *out = 0;
        return 0;
    }
    const uint8_t* p = br->data + br->pos;
    uint32_t v;
    if (br->big_endian) {
        v = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    } else {
        v = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    }
    br->pos += 4;
    if (out) *out = v;
    return 1;
}

int br_i32(BinReader* br, int32_t* out) {
    uint32_t v = 0;
    int ok = br_u32(br, &v);
    if (out) *out = (int32_t)v;
    return ok;
}

int br_u64(BinReader* br, uint64_t* out) {
    if (!need(br, 8)) {
        if (out) *out = 0;
        return 0;
    }
    uint64_t v = 0;
    if (br->big_endian) {
        for (int i = 0; i < 8; i++) {
            v = (v << 8) | br->data[br->pos + (size_t)i];
        }
    } else {
        for (int i = 7; i >= 0; i--) {
            v = (v << 8) | br->data[br->pos + (size_t)i];
        }
    }
    br->pos += 8;
    if (out) *out = v;
    return 1;
}

int br_i64(BinReader* br, int64_t* out) {
    uint64_t v = 0;
    int ok = br_u64(br, &v);
    if (out) *out = (int64_t)v;
    return ok;
}

int br_bytes(BinReader* br, uint8_t* out, size_t n) {
    if (!need(br, n)) {
        if (out) memset(out, 0, n);
        return 0;
    }
    if (out) memcpy(out, br->data + br->pos, n);
    br->pos += n;
    return 1;
}

const uint8_t* br_ptr(BinReader* br, size_t n) {
    if (!need(br, n)) {
        return NULL;
    }
    const uint8_t* p = br->data + br->pos;
    br->pos += n;
    return p;
}

int br_float_le(BinReader* br, float* out) {
    uint32_t u = 0;
    if (!br_u32(br, &u)) {
        if (out) *out = 0.0f;
        return 0;
    }
    float f;
    memcpy(&f, &u, sizeof(f));
    if (out) *out = f;
    return 1;
}

int br_double_le(BinReader* br, double* out) {
    uint64_t u = 0;
    if (!br_u64(br, &u)) {
        if (out) *out = 0.0;
        return 0;
    }
    double d;
    memcpy(&d, &u, sizeof(d));
    if (out) *out = d;
    return 1;
}

int br_uleb128(BinReader* br, uint32_t* out) {
    uint32_t value = 0;
    int shift = 0;
    for (int i = 0; i < 5; i++) {
        uint8_t b = 0;
        if (!br_u8(br, &b)) {
            if (out) *out = 0;
            return 0;
        }
        value |= (uint32_t)(b & 0x7F) << shift;
        if ((b & 0x80) == 0) {
            if (out) *out = value;
            return 1;
        }
        shift += 7;
    }
    br->error = 1;
    if (out) *out = 0;
    return 0;
}

int br_cstr_nul(BinReader* br, char** out) {
    size_t start = br->pos;
    while (br->pos < br->size && br->data[br->pos] != 0) {
        br->pos++;
    }
    if (br->pos >= br->size) {
        br->error = 1;
        if (out) *out = NULL;
        return 0;
    }
    size_t len = br->pos - start;
    if (out) *out = son_strndup((const char*)br->data + start, len);
    br->pos++;
    return 1;
}

int br_str_u8(BinReader* br, char** out) {
    uint8_t len = 0;
    if (!br_u8(br, &len)) {
        if (out) *out = NULL;
        return 0;
    }
    const uint8_t* p = br_ptr(br, len);
    if (!p) {
        if (out) *out = NULL;
        return 0;
    }
    if (out) *out = son_strndup((const char*)p, len);
    return 1;
}

int br_str_u32le(BinReader* br, char** out) {
    uint32_t len = 0;
    if (!br_u32(br, &len)) {
        if (out) *out = NULL;
        return 0;
    }
    if (len > 64u * 1024u * 1024u) {
        br->error = 1;
        if (out) *out = NULL;
        return 0;
    }
    const uint8_t* p = br_ptr(br, len);
    if (!p) {
        if (out) *out = NULL;
        return 0;
    }
    if (out) *out = son_strndup((const char*)p, len);
    return 1;
}

int br_read_u8_checked(BinReader* br, uint8_t* out) {
    return br_u8(br, out);
}

char* br_utf16_string(BinReader* br, size_t bytes) {
    const uint8_t* p = br_ptr(br, bytes);
    if (!p) {
        return NULL;
    }
    return son_strdup_utf16le(p, bytes);
}
