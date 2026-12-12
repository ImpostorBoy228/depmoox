#pragma once

#include "common.h"
#include "wav.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

struct StringParams {
    double L;        // string length (m)
    double c;        // wave speed sqrt(T/mu) (m/s)
    double x0;       // pluck position from bridge (m)
    double h;        // initial pluck displacement (m)
    int    n;        // number of vibration modes
    double damping;  // per-mode decay rate (1/s)
    double p_exp;    // damping exponent for mode dependence (dimensionless)
    double x_pickup; // pickup/evaluation position from bridge (m)
};

// Default: guitar low E string (E2), T ~ 70 N, mu ~ 0.005 kg/m
static const struct StringParams DEFAULT = {
    .L        = 0.65,  // m
    .c        = 118.0, // m/s, sqrt(T/mu); gives f1 = c/(2L) ~ 90.8 Hz
    .x0       = 0.13,  // m, pluck position from bridge
    .h        = 0.005, // m, initial pluck displacement
    .n        = 32,    // number of vibration modes
    .damping  = 1.5,   // 1/s, per-mode decay rate
    .p_exp    = 0.7,   // dimensionless, damping exponent for mode dependence
    .x_pickup = 0.065, // m, pickup position from bridge
};

// Fstring computes the string displacement at time t (s) for the given parameters.
// The evaluation position is p->x_pickup (m).
extern double Fstring(double t, const struct StringParams *p);

static inline int16_t d2s16(double v) {
    if (v >  1.0) v =  1.0;
    if (v < -1.0) v = -1.0;
    return (int16_t)(v * 32767.0);
}

static inline int synth(const char* filepath) {
    const int duration = 10;      // seconds
    const int sample_rate = 48000; // Hz
    const size_t pcm_size = (size_t)duration * (size_t)sample_rate;

    double *buf = (double *)malloc(pcm_size * sizeof(double));
    if (!buf) return -1;

    for (size_t i = 0; i < pcm_size; ++i) {
        double t = (double)i / (double)sample_rate; // s
        buf[i] = Fstring(t, &DEFAULT);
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

    int16_t *pcm = (int16_t *)malloc(pcm_size * sizeof(int16_t));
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
