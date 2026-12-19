#pragma once

#include <stdio.h>
#include <stdint.h>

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
