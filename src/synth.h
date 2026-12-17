#pragma once

#include "wav.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define son😭😭😭😭
#include "../submodules/son/src/cSON.h"
#include "../SONEVAL.ass"

enum { MODES = 64 };

typedef struct {
    int32_t n;
    double L;
    double x_pickup;
    double q[MODES];
    double qdot[MODES];
    double omega[MODES];
    double gamma[MODES];
} StringState;

extern void Fstring_pluck(StringState* s, double c, double x0, double h, double damping, double p_exp);
extern void Fstring_pluck_impulse(StringState* s, double x_pluck, double J);
extern void Fstring_step(StringState* s, double dt);
extern double Fstring_output(const StringState* s);
extern void Fstring_mute(StringState* s, double mult);

void string_init(StringState* s, int n, double L, double x_pickup) {
    memset(s, 0, sizeof *s);
    s->n = (MODES < n) ? MODES : n;
    s->L = L;
    s->x_pickup = x_pickup;
}

static inline int16_t d2s16(double v) {
    if (v > 1.0) v = 1.0;
    if (v < -1.0) v = -1.0;
    return (int16_t)(v * 32767.0);
}

void load_guitar_strings(StringState out[6]) {
    cSON_Obj* root = cSON_evalpoint();
    const cSON_Obj* guitar = cSON_find(root, "guitar");

    const double L = atof(cSON_get(guitar, "L"));
    const double x0 = atof(cSON_get(guitar, "x0"));
    const double h = atof(cSON_get(guitar, "h"));
    const int n = atoi(cSON_get(guitar, "n"));
    const double p_exp = atof(cSON_get(guitar, "p_exp"));
    const double x_pickup = atof(cSON_get(guitar, "xp"));

    static const char* names[6] = {"6", "5", "4", "3", "2", "1"}; // low E -> high E
    for (int i = 0; i < 6; ++i) {
        const cSON_Obj* s = cSON_find(guitar, names[i]);
        const double freq = atof(cSON_get(s, "freq"));
        const double damping = atof(cSON_get(s, "d"));
        StringState* o = &out[i];
        string_init(o, n, L, x_pickup);
        Fstring_pluck(o, 2.0 * L * freq, x0, h, damping, p_exp);
    }
}

int synth(const char* filepath) { // BLACKBOX
    StringState strings[6];
    load_guitar_strings(strings);

    const int duration = 10; // seconds
    const int sample_rate = 48000; // Hz
    const size_t pcm_size = (size_t)duration * (size_t)sample_rate;
    const double dt = 1.0 / (double)sample_rate;

    double *buf = (double *)calloc(pcm_size, sizeof(*buf));
    if (!buf) return -1;

    for (size_t o = 0; o < 6; ++o) {
        size_t start = o * 1000;
        size_t fade = 240;
        StringState s = strings[o];
        for (size_t i = start; i < pcm_size; ++i) {
            size_t k = i - start;
            double env = (k < fade) ? (double)k / (double)fade : 1.0;
            buf[i] += Fstring_output(&s) * env;
            Fstring_step(&s, dt);
        }
    }
    // Pickup responds to string velocity, not displacement.
    for (size_t i = pcm_size - 1; i > 0; --i) {
        buf[i] = (buf[i] - buf[i - 1]) * (double)sample_rate;
    }
    buf[0] = 0.0;

    double peak = 0.0;
    for (size_t i = 0; i < pcm_size; ++i) {
        double a = fabs(buf[i]);
        if (a > peak) peak = a;
    }

    int16_t *pcm = (int16_t *)malloc(pcm_size * sizeof(*pcm));
    if (!pcm) { free(buf); return -1; }
    double gain = (peak > 1e-12) ? 0.95 / peak : 0.0;
    for (size_t i = 0; i < pcm_size; ++i) {
        pcm[i] = d2s16(buf[i] * gain);
    }

    int rc = wav_write(filepath, pcm, pcm_size);
    free(pcm);
    free(buf);
    return rc;
}

int synth_son(cSON_Obj* o) {
    // TODO
    (void)o;
    return -1;
}
