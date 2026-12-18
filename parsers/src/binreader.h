#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct BinReader {
    const uint8_t* data;
    size_t size;
    size_t pos;
    int error;
    int big_endian;
} BinReader;

static inline void br_init(BinReader* br, const uint8_t* data, size_t size, int big_endian) {
    br->data = data;
    br->size = size;
    br->pos = 0;
    br->error = 0;
    br->big_endian = big_endian;
}

static inline size_t br_remaining(const BinReader* br) {
    return br->pos <= br->size ? br->size - br->pos : 0;
}

int br_seek(BinReader* br, size_t pos);
int br_skip(BinReader* br, size_t n);
int br_u8(BinReader* br, uint8_t* out);
int br_i8(BinReader* br, int8_t* out);
int br_u16(BinReader* br, uint16_t* out);
int br_i16(BinReader* br, int16_t* out);
int br_u32(BinReader* br, uint32_t* out);
int br_i32(BinReader* br, int32_t* out);
int br_u64(BinReader* br, uint64_t* out);
int br_i64(BinReader* br, int64_t* out);
int br_bytes(BinReader* br, uint8_t* out, size_t n);
const uint8_t* br_ptr(BinReader* br, size_t n);
int br_float_le(BinReader* br, float* out);
int br_double_le(BinReader* br, double* out);
int br_uleb128(BinReader* br, uint32_t* out);
int br_cstr_nul(BinReader* br, char** out);
int br_str_u8(BinReader* br, char** out);
int br_str_u32le(BinReader* br, char** out);
int br_read_u8_checked(BinReader* br, uint8_t* out);
char* br_utf16_string(BinReader* br, size_t bytes);
