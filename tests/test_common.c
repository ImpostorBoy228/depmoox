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

static void test_ortho2d_identity(void) {
    float mat[16];

    ortho2d(mat, -1.0f, 1.0f, -1.0f, 1.0f);
    CHECK_NEAR(mat[0], 1.0f, 1e-6);
    CHECK_NEAR(mat[5], 1.0f, 1e-6);
    CHECK_NEAR(mat[10], 0.0f, 1e-6);
    CHECK_NEAR(mat[12], 0.0f, 1e-6);
    CHECK_NEAR(mat[13], 0.0f, 1e-6);
    CHECK_NEAR(mat[15], 1.0f, 1e-6);
}

static void test_ortho2d_maps_corners(void) {
    const float left = -37.0f, right = 211.0f, bottom = -9.0f, top = 83.0f;
    float mat[16];

    ortho2d(mat, left, right, bottom, top);

    CHECK_NEAR(mat[0] * left + mat[12], -1.0f, 1e-5);
    CHECK_NEAR(mat[0] * right + mat[12], 1.0f, 1e-5);
    CHECK_NEAR(mat[5] * bottom + mat[13], -1.0f, 1e-5);
    CHECK_NEAR(mat[5] * top + mat[13], 1.0f, 1e-5);
}

static void test_ortho2d_y_down(void) {
    // screen space: y grows downwards, so y=0 is the top edge (+1 in NDC)
    float mat[16];

    ortho2d(mat, 0.0f, 800.0f, 600.0f, 0.0f);
    CHECK_NEAR(mat[5] * 0.0f + mat[13], 1.0f, 1e-6);
    CHECK_NEAR(mat[5] * 600.0f + mat[13], -1.0f, 1e-6);
    CHECK_NEAR(mat[0] * 0.0f + mat[12], -1.0f, 1e-6);
    CHECK_NEAR(mat[0] * 800.0f + mat[12], 1.0f, 1e-6);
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

static void test_read_file_empty(void) {
    const char* path = "/tmp/depmoox_read_file_empty_test.txt";

    FILE* f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) return;
    fclose(f);

    char* buf = read_file(path);
    CHECK(buf != NULL);
    if (buf) {
        CHECK(buf[0] == '\0');
        free(buf);
    }

    remove(path);
}

static void test_read_file_missing(void) {
    char* buf = read_file("/tmp/depmoox_file_that_does_not_exist_987654.txt");
    CHECK(buf == NULL);
}

static void test_read_file_binary(void) {
    const char* path = "/tmp/depmoox_read_file_binary_test.bin";
    const unsigned char data[] = {0x01, 0x00, 0x02, 0xff};

    FILE* f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) return;
    fwrite(data, 1, sizeof data, f);
    fclose(f);

    char* buf = read_file(path);
    CHECK(buf != NULL);
    if (buf) {
        CHECK(memcmp(buf, data, sizeof data) == 0);
        CHECK(buf[sizeof data] == '\0');
        free(buf);
    }

    remove(path);
}

static void test_read_file_large(void) {
    const char* path = "/tmp/depmoox_read_file_large_test.txt";
    enum { SIZE = 10000 };
    char* text = malloc(SIZE + 1);
    CHECK(text != NULL);
    if (!text) return;
    for (int i = 0; i < SIZE; i++) text[i] = (char)('a' + i % 26);
    text[SIZE] = '\0';

    FILE* f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) { free(text); return; }
    fwrite(text, 1, SIZE, f);
    fclose(f);

    char* buf = read_file(path);
    CHECK(buf != NULL);
    if (buf) {
        CHECK(strcmp(buf, text) == 0);
        free(buf);
    }

    free(text);
    remove(path);
}

int main(void) {
    test_ortho2d();
    test_ortho2d_identity();
    test_ortho2d_maps_corners();
    test_ortho2d_y_down();
    test_read_file();
    test_read_file_empty();
    test_read_file_missing();
    test_read_file_binary();
    test_read_file_large();

    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("test_common: all checks passed\n");
    return 0;
}
