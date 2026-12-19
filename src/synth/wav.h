#pragma once

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.141592653589793238462643383279502884
#endif

#pragma pack(push, 1)
typedef struct {
    char riff[4];
    uint32_t file_size;
    char wave[4];
    char fmt[4];
    uint32_t fmt_size;
    uint16_t audio_format;
    uint16_t num_channels;
    uint32_t sample_rate;
    uint32_t byte_rate;
    uint16_t block_align;
    uint16_t bits_per_sample;
    char data[4];
    uint32_t data_size;
} Header;
#pragma pack(pop)

int wav_write(const char* filepath, const int16_t* pcm, size_t pcm_size) {
    const uint32_t sample_rate = 24000;
    const uint8_t num_channels = 1;
    const uint16_t bits_per_sample = 16;

    uint32_t data_size = pcm_size * num_channels * (bits_per_sample / 8);

    Header header = {
        .riff = {'R', 'I', 'F', 'F'},
        .file_size = 36 + data_size,
        .wave = {'W', 'A', 'V', 'E'},
        .fmt = {'f', 'm', 't', ' '},
        .fmt_size = 16,
        .audio_format = 1,
        .num_channels = num_channels,
        .sample_rate = sample_rate,
        .byte_rate = sample_rate * num_channels * (bits_per_sample / 8),
        .block_align = num_channels * (bits_per_sample / 8),
        .bits_per_sample = bits_per_sample,
        .data = {'d', 'a', 't', 'a'},
        .data_size = data_size
    };

    FILE* f = fopen(filepath, "wb");
    if (!f) return 14;
    if (fwrite(&header, sizeof header, 1, f) != 1) {
        fclose(f);
        return 50;
    }

    if (fwrite(pcm, sizeof(int16_t), pcm_size, f) != pcm_size) {
        fclose(f);
        return 66;
    }

    if (fclose(f) != 0) return 5;
    return 0;
}

int wav_read_mono(const char* filepath, int16_t** out_pcm, size_t* out_len) {
    if (!filepath || !out_pcm || !out_len) return 2;
    *out_pcm = nullptr;
    *out_len = 0;

    FILE* f = fopen(filepath, "rb");
    if (!f) return 14;

    char id[4];
    uint32_t riff_size = 0;
    if (fread(id, 1, 4, f) != 4 || memcmp(id, "RIFF", 4) != 0) {
        fclose(f);
        return 15;
    }
    if (fread(&riff_size, 4, 1, f) != 1) {
        fclose(f);
        return 16;
    }
    (void)riff_size;
    if (fread(id, 1, 4, f) != 4 || memcmp(id, "WAVE", 4) != 0) {
        fclose(f);
        return 17;
    }

    uint16_t format = 0;
    uint16_t channels = 0;
    uint16_t bits = 0;
    uint32_t rate = 0;
    int have_fmt = 0;
    uint8_t* raw = nullptr;
    size_t raw_size = 0;

    for (;;) {
        uint32_t chunk_size = 0;
        if (fread(id, 1, 4, f) != 4) break;
        if (fread(&chunk_size, 4, 1, f) != 1) break;

        if (memcmp(id, "fmt ", 4) == 0) {
            if (chunk_size < 16) {
                free(raw);
                fclose(f);
                return 18;
            }
            uint8_t fb[16];
            if (fread(fb, 1, 16, f) != 16) {
                free(raw);
                fclose(f);
                return 18;
            }
            format = (uint16_t)(fb[0] | (fb[1] << 8));
            channels = (uint16_t)(fb[2] | (fb[3] << 8));
            rate = (uint32_t)fb[4] | ((uint32_t)fb[5] << 8) |
                   ((uint32_t)fb[6] << 16) | ((uint32_t)fb[7] << 24);
            bits = (uint16_t)(fb[14] | (fb[15] << 8));
            have_fmt = 1;
            size_t skip = (size_t)(chunk_size - 16) + (chunk_size & 1u);
            if (skip > 0 && fseek(f, (long)skip, SEEK_CUR) != 0) break;
        } else if (memcmp(id, "data", 4) == 0) {
            raw = (uint8_t*)malloc(chunk_size ? chunk_size : 1);
            if (!raw) {
                fclose(f);
                return 19;
            }
            if (fread(raw, 1, chunk_size, f) != chunk_size) {
                free(raw);
                fclose(f);
                return 19;
            }
            raw_size = chunk_size;
            break;
        } else {
            size_t skip = (size_t)chunk_size + (chunk_size & 1u);
            if (skip > 0 && fseek(f, (long)skip, SEEK_CUR) != 0) break;
        }
    }
    fclose(f);

    if (!have_fmt || !raw || channels == 0 || bits != 16 || format != 1 || rate == 0) {
        free(raw);
        return 20;
    }

    size_t bytes_per_frame = (size_t)channels * sizeof(int16_t);
    size_t frames = raw_size / bytes_per_frame;
    int16_t* pcm = (int16_t*)malloc((frames ? frames : 1) * sizeof *pcm);
    if (!pcm) {
        free(raw);
        return 21;
    }

    const int16_t* src = (const int16_t*)raw;
    for (size_t i = 0; i < frames; ++i) {
        if (channels == 1) {
            pcm[i] = src[i];
        } else {
            int32_t sum = 0;
            for (uint16_t c = 0; c < channels; ++c) {
                sum += src[i * channels + c];
            }
            pcm[i] = (int16_t)(sum / (int32_t)channels);
        }
    }

    free(raw);
    *out_pcm = pcm;
    *out_len = frames;
    return 0;
}
