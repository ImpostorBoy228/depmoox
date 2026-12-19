#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>

float* mert_infer(const char* model_path, const int16_t* samples, size_t n_samples, size_t* out_len);
void mert_free(float* ptr, size_t len);

float cosine_similarity(const float* a, const float* b, size_t n) {
    float dot = 0.0f;
    float norm_a = 0.0f;
    float norm_b = 0.0f;

    for (size_t i = 0; i < n; i++) {
        dot += a[i] * b[i];
        norm_a += a[i] * a[i];
        norm_b += b[i] * b[i];
    }

    float denom = sqrtf(norm_a) * sqrtf(norm_b);
    if (denom < 1e-8f) {
        return 0.0f;
    }

    return dot / denom;
}

float* infer_s(const int16_t* pcm, size_t pcm_len) {
    size_t emb_len = 0;
    float* emb = mert_infer("/home/impostorboy/temp/MERT-v1-95M-onnx/mert-v1-95m.onnx", pcm, pcm_len, &emb_len);
    if (!emb) {
        printf("infer fucked");
        exit(5);
    }
    printf("dim=%zu\n", emb_len);
    for (size_t i = 0; i < 8 && i < emb_len; i++) {
        printf("%f ", emb[i]);
    }
    printf("\n");

    mert_free(emb, emb_len);
    exit(0);
}

typedef struct {

}

int stupid_ai(float* be) {

}
