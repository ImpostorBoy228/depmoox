#pragma once

#include "wav.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define son😭😭😭😭
#include "../../submodules/son/src/cSON.h"
#include "../../SONEVAL.ass"
#include "effect.h"

enum { MODES = 64 };

typedef struct {
    double L_open;
    double c;
    double x0;
    double h_default;
    double damping;
    double p_exp;
    int32_t n;

    double L;
    double x_pickup;
    double q[MODES];
    double qdot[MODES];
    double omega[MODES];
    double gamma[MODES];
} StringState;

typedef struct {
    double dt; // 1/sr
    double sin_xp[MODES];
    double e[MODES];
    double co[MODES];
    double si[MODES];
    double inv_wd[MODES];
    int32_t mode_crit[MODES];
    int32_t has_crit;
    int32_t active;
    double energy;
} StringCache;

extern void Fstring_pluck(StringState* s, double c, double x0, double h, double damping, double p_exp);
extern void Fstring_play_impulse(StringState* s, int fret, double J);
extern void Fstring_play_fret(StringState* s, int fret, double vel);
extern void Fstring_step(StringState* s, double dt);
extern double Fstring_output(const StringState* s);
extern void Fstring_mute(StringState* s, double mult);
extern void Fstring_cache_update(const StringState* s, StringCache* sc);
extern void Fstring_step_fast(StringState* s, StringCache* sc);
extern double Fstring_output_fast(const StringState* s, const StringCache* sc);

void string_init(StringState* s, int n, double L_open, double c, double x0, double h_default, double damping, double p_exp, double x_pickup) {
    memset(s, 0, sizeof *s);
    s->L_open = L_open;
    s->c = c;
    s->x0 = x0;
    s->h_default = h_default;
    s->damping = damping;
    s->p_exp = p_exp;
    s->n = (MODES < n) ? MODES : n;
    s->L = L_open;
    s->x_pickup = x_pickup;
}

static inline int16_t d2s16(double v) {
    if (v > 1.0) v = 1.0;
    if (v < -1.0) v = -1.0;
    return (int16_t)(v * 32767.0);
}

static cSON_Obj* instruments_root(void) {
    return cSON_evalpoint();
}

void load_guitar_strings(StringState out[6], DriveFx* fx, double sr) {
    cSON_Obj* root = instruments_root();
    const cSON_Obj* guitar = cSON_find(root, "guitar");

    const double L = atof(cSON_get(guitar, "L"));
    const double x0 = atof(cSON_get(guitar, "x0"));
    const double h = atof(cSON_get(guitar, "h"));
    const int n = atoi(cSON_get(guitar, "n"));
    const double p_exp = atof(cSON_get(guitar, "p_exp"));
    const double x_pickup = atof(cSON_get(guitar, "xp"));

    double drive = 10.0;
    double level = 0.95;
    double hpf_hz = 90.0;
    double lpf_hz = 5200.0;
    const char* v;
    v = cSON_get(guitar, "drive"); if (v && v[0]) drive = atof(v);
    v = cSON_get(guitar, "level"); if (v && v[0]) level = atof(v);
    v = cSON_get(guitar, "hpf"); if (v && v[0]) hpf_hz = atof(v);
    v = cSON_get(guitar, "lpf"); if (v && v[0]) lpf_hz = atof(v);
    if (fx) drivefx_init(fx, sr, drive, level, hpf_hz, lpf_hz);

    static const char* names[6] = {"6", "5", "4", "3", "2", "1"}; // low E -> high E
    for (int i = 0; i < 6; ++i) {
        const cSON_Obj* s = cSON_find(guitar, names[i]);
        const double freq = atof(cSON_get(s, "freq"));
        const double damping = atof(cSON_get(s, "d"));
        StringState* o = &out[i];
        double c = 2.0 * L * freq;
        string_init(o, n, L, c, x0, h, damping, p_exp, x_pickup);
        Fstring_pluck(o, c, x0, h, damping, p_exp);
    }
}

static inline int synth_buf_reserve(double** buf, size_t* cap, size_t need) {
    if (need <= *cap) return 0;
    size_t ncap = *cap ? *cap : 1024;
    while (ncap < need) ncap *= 2;
    double* nb = (double*)realloc(*buf, ncap * sizeof *nb);
    if (!nb) return -1;
    *buf = nb;
    *cap = ncap;
    return 0;
}

int16_t* synth_son(cSON_Obj* o, const char* filepath, size_t* out_len) { // BLACKBOX
    if (!o) exit(5);
        // return 8;
    cSON_Obj* root = o;

    const cSON_Obj* info = cSON_find(root, "info");
    const cSON_Obj* ticks = cSON_find(root, "ticks");
    if (!info || !ticks) {
        // return 7;
        exit(7);
    }

    int bpm = atoi(cSON_get(info, "bpm"));
    const int tpb = atoi(cSON_get(info, "tpb"));
    if (bpm <= 0 || tpb <= 0) {
        // return 6;
        exit(6);
    }

    const int sr = 24000;
    size_t spt = (size_t)((double)sr * 60.0 / ((double)bpm * (double)tpb));
    if (spt == 0) {
        // return 4;
        exit(4);
    }

    int max_tick = 0;
    for (const cSON_Obj* t = ticks->child; t; t = t->next) {
        if (t->key) {
            int n = atoi(t->key);
            if (n > max_tick) max_tick = n;
        }
    }

    const size_t tail = (size_t)sr * 2;
    size_t cap = (size_t)max_tick * spt + tail;
    double* buf = (double*)calloc(cap, sizeof *buf);
    if (!buf) {
        // return 9;
        exit(9);
    }

    StringState strings[6];
    StringCache sc[6];
    DriveFx fx;
    load_guitar_strings(strings, &fx, (double)sr);
    for (int i = 0; i < 6; ++i) {
        memset(&sc[i], 0, sizeof sc[i]);
        sc[i].dt = 1.0 / (double)sr;
        Fstring_cache_update(&strings[i], &sc[i]);
    }

    size_t fade[6] = {0};
    const size_t fade_len = 96;

    const double vel = 1.0;

    size_t pos = 0;
    for (int tick = 1; tick <= max_tick; ++tick) {
        size_t k = 0;
        char key[16];
        snprintf(key, sizeof key, "%d", tick);
        const cSON_Obj* t = cSON_find(ticks, key);
        const cSON_Obj* ss = t ? cSON_find(t, "strings") : nullptr;
        const cSON_Obj* sp = t ? cSON_find(t, "special") : nullptr;
        if (sp) {
            const char* b = cSON_get(sp, "bpm");
            int nbpm = b ? atoi(b) : 0;
            if (nbpm > 0) {
                bpm = nbpm;
                size_t nspt = (size_t)((double)sr * 60.0 / ((double)bpm * (double)tpb));
                if (nspt > 0) spt = nspt;
            }
        }
        if (synth_buf_reserve(&buf, &cap, pos + spt) != 0) {
            free(buf);
            // return 19;
            exit(19);
        }
        if (ss) {
            for (int s = 1; s <= 6; ++s) {
                char sk[4];
                snprintf(sk, sizeof sk, "%d", s);
                const char* v = cSON_get(ss, sk);
                if (!v || v[0] == '\0') continue;
                int idx = 6 - s;
                if (sc[idx].active) {
                    for (size_t fo = 0; fo < fade_len && k < spt; ++fo, ++k, ++pos) {
                        double mix = 0.0;
                        for (int i = 0; i < 6; ++i) {
                            if (!sc[i].active) continue;
                            double env;
                            if (i == idx) env = 1.0 - (double)fo / (double)fade_len;
                            else env = (fade[i] < fade_len) ? (double)fade[i] / (double)fade_len : 1.0;
                            mix += Fstring_output_fast(&strings[i], &sc[i]) * env;
                            Fstring_step_fast(&strings[i], &sc[i]);
                            if (i != idx && fade[i] < fade_len) fade[i]++;
                        }
                        buf[pos] = mix;
                    }
                }
                if (v[0] == 'x') {
                    Fstring_play_fret(&strings[idx], -1, 1.0);
                    memset(strings[idx].q, 0, sizeof strings[idx].q);
                    memset(strings[idx].qdot, 0, sizeof strings[idx].qdot);
                } else {
                    Fstring_play_fret(&strings[idx], atoi(v), 1.0);
                    Fstring_play_impulse(&strings[idx], atoi(v), 0.5 * vel);
                }
                fade[idx] = 0;
                Fstring_cache_update(&strings[idx], &sc[idx]);
            }
        }

        for (; k < spt; ++k, ++pos) {
            double mix = 0.0;
            for (int i = 0; i < 6; ++i) {
                if (!sc[i].active) continue;
                double env = (fade[i] < fade_len) ? (double)fade[i] / (double)fade_len : 1.0;
                mix += Fstring_output_fast(&strings[i], &sc[i]) * env;
                Fstring_step_fast(&strings[i], &sc[i]);
                if (fade[i] < fade_len) fade[i]++;
            }
            buf[pos] = mix;
        }
    }

    const size_t tail_end = pos + tail;
    if (synth_buf_reserve(&buf, &cap, tail_end) != 0) {
        free(buf);
        // return 29;
        exit(29);
    }
    while (pos < tail_end) {
        double mix = 0.0;
        for (int i = 0; i < 6; ++i) {
            if (!sc[i].active) continue;
            double env = (fade[i] < fade_len) ? (double)fade[i] / (double)fade_len : 1.0;
            mix += Fstring_output_fast(&strings[i], &sc[i]) * env;
            Fstring_step_fast(&strings[i], &sc[i]);
            if (fade[i] < fade_len) fade[i]++;
        }
        buf[pos++] = mix;
    }
    const size_t N = pos;

    double peak = 0.0;
    for (size_t i = 0; i < N; ++i) {
        double a = fabs(buf[i]);
        if (a > peak) peak = a;
    }

    int16_t* pcm = (int16_t*)malloc(N * sizeof *pcm);
    if (!pcm) {
        free(buf);
        // return 5;
        exit(5);
    }
    double ref = (peak > 1e-12) ? (0.35 / peak) : 0.0;

    double peak2 = 0.0;
    for (size_t i = 0; i < N; ++i) {
        double y = drivefx_process(&fx, buf[i] * ref);
        buf[i] = y;
        double a = fabs(y);
        if (a > peak2) peak2 = a;
    }
    double gain2 = (peak2 > 1.0) ? (0.95 / peak2) : 1.0;
    for (size_t i = 0; i < N; ++i) {
        pcm[i] = d2s16(buf[i] * gain2);
    }

    int rc = wav_write(filepath, pcm, N);
    // free(pcm);
    free(buf);
    // return rc;
    if (out_len) *out_len = N;
    return pcm;
}
