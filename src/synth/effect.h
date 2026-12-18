#pragma once
#include <math.h>

double soft_clip(double gaz, double x) {
    double y = x * gaz;
    if (y >= 0.0) {
        return tanh(y);
    }
    return tanh(y * 1.4);
}
