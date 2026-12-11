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

static double reference(double x, double t, double L, double c, double x0, double h, int n) {
    const double PI = 3.14159265358979323846;
    double res = 0.0;

    for (int u = 1; u <= n; u++) {
        double A = (2.0 * h * L * L) / (PI * PI * u * u * x0 * (L - x0)) * sin(PI * u * x0 / L);
        double omega = u * PI * c / L;
        res += A * sin(u * PI * x / L) * cos(omega * t);
    }
    return res;
}

static void test_zero_modes(void) {
    CHECK_NEAR(Fstring_get_cordinates(0.1, 0.0, 1.0, 2.0, 0.3, 0.1, 0), 0.0, 1e-12);
}

static void test_fixed_ends(void) {
    CHECK_NEAR(Fstring_get_cordinates(0.0, 0.5, 1.0, 2.0, 0.3, 0.1, 10), 0.0, 1e-12);
    CHECK_NEAR(Fstring_get_cordinates(1.0, 0.5, 1.0, 2.0, 0.3, 0.1, 10), 0.0, 1e-12);
}

static void test_matches_reference(void) {
    const double L = 2.0, c = 3.0, x0 = 0.7, h = 0.2;
    const double xs[] = {0.1, 0.5, 1.0, 1.9};
    const double ts[] = {0.0, 0.1, 0.35};

    for (int n = 1; n <= 5; n++) {
        for (size_t i = 0; i < sizeof(xs) / sizeof(xs[0]); i++) {
            for (size_t j = 0; j < sizeof(ts) / sizeof(ts[0]); j++) {
                double got = Fstring_get_cordinates(xs[i], ts[j], L, c, x0, h, n);
                double want = reference(xs[i], ts[j], L, c, x0, h, n);
                CHECK_NEAR(got, want, 1e-12);
            }
        }
    }
}

static void test_initial_shape(void) {
    const double L = 1.0, c = 2.0, x0 = 0.3, h = 0.1;
    const int n = 1000;

    CHECK_NEAR(Fstring_get_cordinates(x0, 0.0, L, c, x0, h, n), h, 1e-3);
    CHECK_NEAR(Fstring_get_cordinates(0.7, 0.0, L, c, x0, h, n), h * (L - 0.7) / (L - x0), 1e-3);
    CHECK_NEAR(Fstring_get_cordinates(0.1, 0.0, L, c, x0, h, n), h * 0.1 / x0, 1e-3);
}

int main(void) {
    test_zero_modes();
    test_fixed_ends();
    test_matches_reference();
    test_initial_shape();

    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("test_string: all checks passed\n");
    return 0;
}
