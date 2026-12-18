#pragma once
#include <math.h>

double soft_clip(double gaz, double x) {
    return tanh(x * gaz);
}
