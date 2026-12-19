#pragma once
#include "../synth/main.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MERT_MODEL_PATH "/home/impostorboy/temp/MERT-v1-95M-onnx/mert-v1-95m.onnx"
#define STUPID_AI_ITERS 100
#define STUPID_AI_WAV "stupid_ai.wav"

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
    float* emb = mert_infer(MERT_MODEL_PATH, pcm, pcm_len, &emb_len);
    if (!emb) {
        printf("infer fucked");
        exit(5);
    }
    printf("dim=%zu\n", emb_len);
    for (size_t i = 0; i < 8 && i < emb_len; i++) {
        printf("%f ", emb[i]);
    }
    printf("\n");

    return emb;
}

typedef struct {
    double L;
    double xp;
    double x0;
    double h;
    int32_t n;
    double p_exp;
    double drive;
    double level;
    double hpf;
    double lpf;
    double freq[6];
    double damping[6];
    float similarity;
} StupidAIResult;

static const char* stupid_string_keys[6] = { "6", "5", "4", "3", "2", "1" };
static uint32_t stupid_rng_state = 1;

static double stupid_rand01(void) {
    stupid_rng_state = stupid_rng_state * 1664525u + 1013904223u;
    return (double)(stupid_rng_state >> 8) / (double)(1u << 24);
}

static double stupid_clamp(double v, double lo, double hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double stupid_jitter(double v, double amount) {
    return v * (1.0 + amount * (stupid_rand01() * 2.0 - 1.0));
}

static double stupid_read_double(const cSON_Obj* obj, const char* key, double fallback) {
    const char* v = cSON_get(obj, key);
    if (!v || v[0] == '\0') return fallback;
    return atof(v);
}

static void stupid_write_value(const cSON_Obj* obj, const char* key, const char* value) {
    cSON_Obj* c = (cSON_Obj*)cSON_find(obj, key);
    if (!c) return;
    size_t len = strlen(value) + 1;
    char* copy = (char*)malloc(len);
    if (!copy) return;
    memcpy(copy, value, len);
    free(c->value);
    c->value = copy;
}

static void stupid_write_double(const cSON_Obj* obj, const char* key, double value) {
    char buf[64];
    snprintf(buf, sizeof buf, "%.17g", value);
    stupid_write_value(obj, key, buf);
}

static void stupid_read_params(const cSON_Obj* guitar, StupidAIResult* p) {
    p->L = stupid_read_double(guitar, "L", 0.65);
    p->xp = stupid_read_double(guitar, "xp", 0.065);
    p->x0 = stupid_read_double(guitar, "x0", 0.143);
    p->h = stupid_read_double(guitar, "h", 0.0052);
    p->n = (int32_t)stupid_read_double(guitar, "n", 32.0);
    p->p_exp = stupid_read_double(guitar, "p_exp", 0.7);
    p->drive = stupid_read_double(guitar, "drive", 10.0);
    p->level = stupid_read_double(guitar, "level", 0.95);
    p->hpf = stupid_read_double(guitar, "hpf", 90.0);
    p->lpf = stupid_read_double(guitar, "lpf", 5200.0);
    for (int i = 0; i < 6; ++i) {
        const cSON_Obj* s = cSON_find(guitar, stupid_string_keys[i]);
        p->freq[i] = stupid_read_double(s, "freq", 0.0);
        p->damping[i] = stupid_read_double(s, "d", 1.0);
    }
    p->similarity = -2.0f;
}

static void stupid_apply_params(const cSON_Obj* guitar, const StupidAIResult* p) {
    stupid_write_double(guitar, "L", p->L);
    stupid_write_double(guitar, "xp", p->xp);
    stupid_write_double(guitar, "x0", p->x0);
    stupid_write_double(guitar, "h", p->h);
    char nbuf[16];
    snprintf(nbuf, sizeof nbuf, "%d", (int)p->n);
    stupid_write_value(guitar, "n", nbuf);
    stupid_write_double(guitar, "p_exp", p->p_exp);
    stupid_write_double(guitar, "drive", p->drive);
    stupid_write_double(guitar, "level", p->level);
    stupid_write_double(guitar, "hpf", p->hpf);
    stupid_write_double(guitar, "lpf", p->lpf);
    for (int i = 0; i < 6; ++i) {
        const cSON_Obj* s = cSON_find(guitar, stupid_string_keys[i]);
        stupid_write_double(s, "freq", p->freq[i]);
        stupid_write_double(s, "d", p->damping[i]);
    }
}

static StupidAIResult stupid_randomize_params(const StupidAIResult* base) {
    StupidAIResult p = *base;
    p.L = stupid_clamp(stupid_jitter(base->L, 0.05), 0.1, 2.0);
    double xp_frac = (base->L > 0.0) ? (base->xp / base->L) : 0.1;
    double x0_frac = (base->L > 0.0) ? (base->x0 / base->L) : 0.2;
    p.xp = stupid_clamp(stupid_jitter(xp_frac, 0.2), 0.01, 0.5) * p.L;
    p.x0 = stupid_clamp(stupid_jitter(x0_frac, 0.2), 0.01, 0.5) * p.L;
    p.h = stupid_clamp(stupid_jitter(base->h, 0.2), 1e-5, 0.05);
    int32_t dn = (int32_t)(stupid_rand01() * 9.0) - 4;
    p.n = base->n + dn;
    if (p.n < 1) p.n = 1;
    if (p.n > MODES) p.n = MODES;
    p.p_exp = stupid_clamp(stupid_jitter(base->p_exp, 0.2), 0.1, 2.0);
    p.drive = stupid_clamp(stupid_jitter(base->drive, 0.2), 0.1, 100.0);
    p.level = stupid_clamp(stupid_jitter(base->level, 0.2), 0.05, 2.0);
    p.hpf = stupid_clamp(stupid_jitter(base->hpf, 0.2), 10.0, 2000.0);
    p.lpf = stupid_clamp(stupid_jitter(base->lpf, 0.2), 200.0, 11500.0);
    for (int i = 0; i < 6; ++i) {
        p.freq[i] = stupid_clamp(stupid_jitter(base->freq[i], 0.02), 20.0, 8000.0);
        p.damping[i] = stupid_clamp(stupid_jitter(base->damping[i], 0.2), 0.05, 5.0);
    }
    p.similarity = -2.0f;
    return p;
}

StupidAIResult stupid_ai(float* be) {
    StupidAIResult best;
    memset(&best, 0, sizeof best);
    best.similarity = -2.0f;

    cSON_Obj* song = nullptr;
    if (!cSON_parse(&song, "target.son")) {
        return best;
    }

    cSON_Obj* root = instruments_root();
    cSON_Obj* guitar = (cSON_Obj*)cSON_find(root, "guitar");
    if (!guitar) {
        cSON_free(song);
        return best;
    }

    StupidAIResult base;
    stupid_read_params(guitar, &base);
    best = base;

    uint32_t seed = (uint32_t)time(nullptr);
    stupid_rng_state = seed ? seed : 1u;

    for (int iter = 0; iter < STUPID_AI_ITERS; ++iter) {
        StupidAIResult cand = stupid_randomize_params(&base);
        stupid_apply_params(guitar, &cand);

        size_t pcm_len = 0;
        int16_t* pcm = synth_son(song, STUPID_AI_WAV, &pcm_len);
        if (!pcm) continue;

        size_t emb_len = 0;
        float* emb = mert_infer(MERT_MODEL_PATH, pcm, pcm_len, &emb_len);
        free(pcm);
        if (!emb) continue;

        float sim = cosine_similarity(be, emb, emb_len);
        mert_free(emb, emb_len);
        printf("stupid_ai iter %d: similarity %.6f\n", iter + 1, sim);
        if (sim > best.similarity) {
            best = cand;
            best.similarity = sim;
            printf("stupid_ai best: %.6f\n", sim);
        }
    }

    stupid_apply_params(guitar, &base);
    remove(STUPID_AI_WAV);
    cSON_free(song);
    return best;
}
