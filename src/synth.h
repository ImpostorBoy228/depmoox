#pragma once

#include "wav.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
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

int synth_son(cSON_Obj* o, const char* filepath) { // BLACKBOX
    /// TODO
    FILE* f = fopen(filepath, "wb");

    StringState strings[6];
    load_guitar_strings(strings);

    const int SF = 48'000;
    const size_t N = (size_t)10 * SF;
    double* buf = calloc(N, sizeof *buf);

    for (size_t k = 0; k<N; ++k) {
        double mix = 0.0;
        for (int o = 0; o<6; ++o) {
            mix += Fstring_output(&strings[o]);
            Fstring_step(&strings[o], 1.0 / SF);
        }
        buf[k] = mix;
    }

    free(buf);
    fclose(f);
    return 0;
}
