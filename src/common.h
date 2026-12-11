#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern double Fstring_gety(double x, double t, double L, double c, double x0, double h, int n);
extern double Fstring_gety_damped(double x, double t, double L, double c, double x0, double h, int n, double d);

char* read_file(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "Failed to open '%s'\n", path);
        return NULL;
    }

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (size < 0) {
        fprintf(stderr, "Failed to read '%s'\n", path);
        fclose(f);
        return NULL;
    }

    char* buf = malloc((size_t)size + 1);
    if (!buf) {
        fprintf(stderr, "Out of memory reading '%s'\n", path);
        fclose(f);
        return NULL;
    }

    size_t n = fread(buf, 1, (size_t)size, f);
    fclose(f);

    buf[n] = '\0';
    return buf;
}

void ortho2d(float* mat, float left, float right, float bottom, float top) {
    memset(mat, 0, 16 * sizeof(float));

    mat[0]  = 2.0f / (right - left);
    mat[5]  = 2.0f / (top - bottom);
    mat[10] = 0.0f;

    mat[12] = -(right + left) / (right - left);
    mat[13] = -(top + bottom) / (top - bottom);
    mat[14] = 0.0f;
    mat[15] = 1.0f;
}
