#pragma once

#include "common.h"
#include "wav.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

// physical string parameters
const double L = 1.0; // string length
const double c = 20.0; // distance to pickup
const double x0 = 0.3; // pluck position
const double h = 0.5; // pluck height
const int n = 4; // number of modes
const double damping = 0.4; // decay rate
const double p_exp = 0.7; // exponential parameter for attenuation
const double x = 0.1 * L; // distance to pickup(а c это что тогда)

int16_t d2s16(double v) {
    if (v >  1.0) v =  1.0;
    if (v < -1.0) v = -1.0;
    return (int16_t)(v * 32767.0);
}

int synth(const char* filepath) {
    int duration = 10;
    size_t pcm_size = duration * 48000;

    double buf[pcm_size];
    for (size_t l = 0; l < pcm_size; ++l) {
        buf[l] = Fstring(x, (double)l / 48000.0f, L, c, x0, h, n, damping, p_exp);
    }

    // pickup reacting on velocity, not x
    for (size_t k = pcm_size - 1; k > 0; --k) {
        buf[k] = (buf[k] - buf[k - 1]) * 48000.0;
    }
    buf[0] = 0.0;

    double peak = 0.0;
    for (size_t l = 0; l < pcm_size; ++l) {
        double a = fabs(buf[l]);
        if (a > peak) peak = a;
    }

    int16_t pcm[pcm_size];
    double gain = (peak > 1e-12) ? 0.95 / peak : 0.0;
    for (size_t k = 0; k < pcm_size; ++k) {
        pcm[k] = d2s16(buf[k] * gain);
    }

    return wav_write(filepath, pcm, pcm_size);
}
