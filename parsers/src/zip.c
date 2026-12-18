#include "zip.h"
#include "model.h"
#include "parsers.h"

#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static uint16_t rd16(const uint8_t* p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void zip_close(ZipArchive* zip) {
    if (!zip) {
        return;
    }
    for (size_t i = 0; i < zip->count; i++) {
        free(zip->entries[i].name);
    }
    free(zip->entries);
    zip->entries = NULL;
    zip->count = 0;
}

int zip_open(const uint8_t* data, size_t size, ZipArchive* zip, char** error) {
    memset(zip, 0, sizeof(*zip));
    if (size < 22) {
        son_set_error(error, "not a ZIP archive");
        return 0;
    }
    size_t eocd = SIZE_MAX;
    size_t min_pos = size > 65557 ? size - 65557 : 0;
    for (size_t i = size - 22;; i--) {
        if (data[i] == 0x50 && data[i + 1] == 0x4B && data[i + 2] == 0x05 && data[i + 3] == 0x06) {
            eocd = i;
            break;
        }
        if (i == min_pos) {
            break;
        }
    }
    if (eocd == SIZE_MAX) {
        son_set_error(error, "ZIP end of central directory not found");
        return 0;
    }
    uint16_t disk = rd16(data + eocd + 4);
    uint16_t cd_disk = rd16(data + eocd + 6);
    uint16_t count_disk = rd16(data + eocd + 8);
    uint16_t count = rd16(data + eocd + 10);
    uint32_t cd_size = rd32(data + eocd + 12);
    uint32_t cd_offset = rd32(data + eocd + 16);
    (void)disk;
    (void)cd_disk;
    (void)cd_size;
    if (count_disk != count) {
        son_set_error(error, "multi-disk ZIP archives are not supported");
        return 0;
    }
    if ((size_t)cd_offset > size || (size_t)count > (size - cd_offset) / 46u) {
        son_set_error(error, "invalid ZIP central directory");
        return 0;
    }
    zip->data = data;
    zip->size = size;
    zip->entries = calloc(count ? count : 1, sizeof(ZipEntry));
    if (!zip->entries) {
        son_set_error(error, "out of memory");
        return 0;
    }
    size_t pos = cd_offset;
    for (uint32_t i = 0; i < count; i++) {
        if (pos + 46 > size || rd32(data + pos) != 0x02014B50u) {
            son_set_error(error, "corrupt ZIP central directory");
            zip_close(zip);
            return 0;
        }
        ZipEntry* e = &zip->entries[i];
        e->method = rd16(data + pos + 10);
        e->comp_size = rd32(data + pos + 20);
        e->uncomp_size = rd32(data + pos + 24);
        uint16_t name_len = rd16(data + pos + 28);
        uint16_t extra_len = rd16(data + pos + 30);
        uint16_t comment_len = rd16(data + pos + 32);
        e->local_offset = rd32(data + pos + 42);
        if (pos + 46 + name_len + extra_len + comment_len > size) {
            son_set_error(error, "corrupt ZIP entry name");
            zip_close(zip);
            return 0;
        }
        e->name = son_strndup((const char*)data + pos + 46, name_len);
        if (!e->name) {
            son_set_error(error, "out of memory");
            zip_close(zip);
            return 0;
        }
        zip->count++;
        pos += 46u + name_len + extra_len + comment_len;
    }
    return 1;
}

const ZipEntry* zip_find(const ZipArchive* zip, const char* name) {
    for (size_t i = 0; i < zip->count; i++) {
        if (strcmp(zip->entries[i].name, name) == 0) {
            return &zip->entries[i];
        }
    }
    return NULL;
}

int zip_extract(const ZipArchive* zip, const ZipEntry* entry, uint8_t** out, size_t* out_size, char** error) {
    if (!entry) {
        son_set_error(error, "ZIP entry not found");
        return 0;
    }
    const uint8_t* data = zip->data;
    size_t size = zip->size;
    if ((size_t)entry->local_offset + 30 > size || rd32(data + entry->local_offset) != 0x04034B50u) {
        son_set_error(error, "corrupt ZIP local header for '%s'", entry->name);
        return 0;
    }
    uint16_t name_len = rd16(data + entry->local_offset + 26);
    uint16_t extra_len = rd16(data + entry->local_offset + 28);
    size_t data_offset = (size_t)entry->local_offset + 30u + name_len + extra_len;
    if (data_offset > size || entry->comp_size > size - data_offset) {
        son_set_error(error, "truncated ZIP entry '%s'", entry->name);
        return 0;
    }
    const uint8_t* comp = data + data_offset;
    if (entry->method == 0) {
        if (entry->comp_size < entry->uncomp_size && entry->uncomp_size > 0) {
            son_set_error(error, "invalid stored ZIP entry '%s'", entry->name);
            return 0;
        }
        size_t n = entry->uncomp_size ? entry->uncomp_size : entry->comp_size;
        uint8_t* buf = malloc(n ? n : 1);
        if (!buf) {
            son_set_error(error, "out of memory");
            return 0;
        }
        memcpy(buf, comp, n);
        *out = buf;
        if (out_size) *out_size = n;
        return 1;
    }
    if (entry->method != 8) {
        son_set_error(error, "unsupported ZIP compression method %u for '%s'", entry->method, entry->name);
        return 0;
    }
    uLongf dest_len = entry->uncomp_size;
    uint8_t* buf = malloc(dest_len ? dest_len : 1);
    if (!buf) {
        son_set_error(error, "out of memory");
        return 0;
    }
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
        free(buf);
        son_set_error(error, "zlib initialization failed");
        return 0;
    }
    zs.next_in = (Bytef*)(uintptr_t)comp;
    zs.avail_in = entry->comp_size;
    zs.next_out = buf;
    zs.avail_out = (uInt)dest_len;
    int rc = inflate(&zs, Z_FINISH);
    uLong produced = zs.total_out;
    inflateEnd(&zs);
    if (rc != Z_STREAM_END && rc != Z_OK) {
        free(buf);
        son_set_error(error, "cannot inflate ZIP entry '%s'", entry->name);
        return 0;
    }
    if (dest_len == 0 && entry->uncomp_size == 0) {
        produced = 0;
    }
    *out = buf;
    if (out_size) *out_size = (size_t)produced;
    return 1;
}

int zip_extract_name(const ZipArchive* zip, const char* name, uint8_t** out, size_t* out_size, char** error) {
    const ZipEntry* e = zip_find(zip, name);
    if (!e) {
        son_set_error(error, "file '%s' not found in archive", name);
        return 0;
    }
    return zip_extract(zip, e, out, out_size, error);
}
