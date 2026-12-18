#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct ZipEntry {
    char* name;
    uint16_t method;
    uint32_t comp_size;
    uint32_t uncomp_size;
    uint32_t local_offset;
} ZipEntry;

typedef struct ZipArchive {
    const uint8_t* data;
    size_t size;
    ZipEntry* entries;
    size_t count;
} ZipArchive;

int zip_open(const uint8_t* data, size_t size, ZipArchive* zip, char** error);
void zip_close(ZipArchive* zip);
const ZipEntry* zip_find(const ZipArchive* zip, const char* name);
int zip_extract(const ZipArchive* zip, const ZipEntry* entry, uint8_t** out, size_t* out_size, char** error);
int zip_extract_name(const ZipArchive* zip, const char* name, uint8_t** out, size_t* out_size, char** error);
