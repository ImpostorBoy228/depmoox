#pragma once
#include <math.h>

#ifndef M_PI
#define M_PI 3.141592653589793238462643383279502884
#endif

typedef struct {
    double drive;
    double level;
    double hp_a;
    double lp_a;
    double hp_x1;
    double hp_y1;
    double lp_y1;
} DriveFx;

static inline void drivefx_init(DriveFx* fx, double sr, double drive, double level, double hpf_hz, double lpf_hz) {
    fx->drive = drive;
    fx->level = level;
    double hp_rc = 1.0 / (2.0 * M_PI * hpf_hz);
    double hp_dt = 1.0 / sr;
    fx->hp_a = hp_rc / (hp_rc + hp_dt);
    double lp_rc = 1.0 / (2.0 * M_PI * lpf_hz);
    double lp_dt = 1.0 / sr;
    fx->lp_a = lp_dt / (lp_rc + lp_dt);
    fx->hp_x1 = 0.0;
    fx->hp_y1 = 0.0;
    fx->lp_y1 = 0.0;
}

static inline double drivefx_clip(double x) {
    if (x >= 0.0) {
        return tanh(x * 1.05);
    }
    return tanh(x * 1.45);
}

static inline double drivefx_process(DriveFx* fx, double x) {
    double hp = fx->hp_a * (fx->hp_y1 + x - fx->hp_x1);
    fx->hp_x1 = x;
    fx->hp_y1 = hp;

    double d = hp * fx->drive;
    double y = drivefx_clip(d);
    // crunchy second stage
    y = tanh(y * 1.35 + 0.18 * y);

    double lp = fx->lp_y1 + fx->lp_a * (y - fx->lp_y1);
    fx->lp_y1 = lp;
    return lp * fx->level;
}
