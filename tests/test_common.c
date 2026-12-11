#include "common.h"

#include <math.h>
#include <stdio.h>

static int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
        failures++; \
    } \
} while (0)

#define CHECK_NEAR(a, b, eps) CHECK(fabs((double)(a) - (double)(b)) <= (eps))

static void check_matrix(const float* mat, float left, float right, float bottom, float top) {
    float expected[16] = {0};
    expected[0]  = 2.0f / (right - left);
    expected[5]  = 2.0f / (top - bottom);
    expected[12] = -(right + left) / (right - left);
    expected[13] = -(top + bottom) / (top - bottom);
    expected[15] = 1.0f;

    for (int i = 0; i < 16; i++) {
        if (fabsf(mat[i] - expected[i]) > 1e-6f) {
            fprintf(stderr, "%s:%d: mat[%d] = %f, expected %f\n", __FILE__, __LINE__, i, mat[i], expected[i]);
            failures++;
        }
    }
}

static void test_ortho2d(void) {
    float mat[16];

    ortho2d(mat, 0.0f, 800.0f, 600.0f, 0.0f);
    check_matrix(mat, 0.0f, 800.0f, 600.0f, 0.0f);

    ortho2d(mat, -1.0f, 1.0f, -1.0f, 1.0f);
    check_matrix(mat, -1.0f, 1.0f, -1.0f, 1.0f);

    ortho2d(mat, -100.0f, 50.0f, -20.0f, 80.0f);
    check_matrix(mat, -100.0f, 50.0f, -20.0f, 80.0f);
}

static void test_read_file(void) {
    const char* path = "/tmp/depmoox_read_file_test.txt";
    const char* text = "hello\nworld\n";

    FILE* f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) return;
    fwrite(text, 1, strlen(text), f);
    fclose(f);

    char* buf = read_file(path);
    CHECK(buf != NULL);
    if (buf) {
        CHECK(strcmp(buf, text) == 0);
        free(buf);
    }

    remove(path);
}

int main(void) {
    test_ortho2d();
    test_read_file();

    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("test_common: all checks passed\n");
    return 0;
}
