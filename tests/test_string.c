#include "synth.h"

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

static struct StringParams make_params(double x, double L, double c, double x0, double h, int n, double damping, double p_exp) {
    struct StringParams p = {
        .L = L,
        .c = c,
        .x0 = x0,
        .h = h,
        .n = n,
        .damping = damping,
        .p_exp = p_exp,
        .x_pickup = x,
    };
    return p;
}

static void test_zero_modes(void) {
    struct StringParams p = make_params(0.1, 1.0, 2.0, 0.3, 0.1, 0, 0.0, 1.0);
    CHECK_NEAR(Fstring(0.0, &p), 0.0, 1e-12);
}

static void test_fixed_ends(void) {
    struct StringParams p0 = make_params(0.0, 1.0, 2.0, 0.3, 0.1, 10, 0.0, 1.0);
    struct StringParams pL = make_params(1.0, 1.0, 2.0, 0.3, 0.1, 10, 0.0, 1.0);
    CHECK_NEAR(Fstring(0.5, &p0), 0.0, 1e-12);
    CHECK_NEAR(Fstring(0.5, &pL), 0.0, 1e-12);
}

static void test_matches_reference(void) {
    const double L = 2.0, c = 3.0, x0 = 0.7, h = 0.2;
    const double xs[] = {0.1, 0.5, 1.0, 1.9};
    const double ts[] = {0.0, 0.1, 0.35};

    for (int n = 1; n <= 5; n++) {
        for (size_t i = 0; i < sizeof(xs) / sizeof(xs[0]); i++) {
            for (size_t j = 0; j < sizeof(ts) / sizeof(ts[0]); j++) {
                struct StringParams p = make_params(xs[i], L, c, x0, h, n, 0.0, 1.0);
                double got = Fstring(ts[j], &p);
                double want = reference(xs[i], ts[j], L, c, x0, h, n);
                CHECK_NEAR(got, want, 1e-12);
            }
        }
    }
}

static void test_initial_shape(void) {
    const double L = 1.0, c = 2.0, x0 = 0.3, h = 0.1;
    const int n = 1000;

    struct StringParams p0 = make_params(x0, L, c, x0, h, n, 0.0, 1.0);
    struct StringParams p1 = make_params(0.7, L, c, x0, h, n, 0.0, 1.0);
    struct StringParams p2 = make_params(0.1, L, c, x0, h, n, 0.0, 1.0);

    CHECK_NEAR(Fstring(0.0, &p0), h, 1e-3);
    CHECK_NEAR(Fstring(0.0, &p1), h * (L - 0.7) / (L - x0), 1e-3);
    CHECK_NEAR(Fstring(0.0, &p2), h * 0.1 / x0, 1e-3);
}

static void test_damping_decays_to_zero(void) {
    // With damping, displacement should decay toward zero over time.
    struct StringParams p = make_params(0.2, 1.0, 2.0, 0.3, 0.1, 16, 5.0, 1.0);
    double at_start = Fstring(0.0, &p);
    double at_late = Fstring(4.0, &p);
    CHECK(fabs(at_start) > 1e-6);
    CHECK(fabs(at_late) < 1e-6);
    CHECK(fabs(at_late) < fabs(at_start));
}

static void test_more_damping_means_faster_decay(void) {
    // Same point/time (t=1s, omega1=2*pi so cos(omega*t)=1 for mode 1).
    const double t = 1.0; // s, full period for L=1,c=2 fundamental
    struct StringParams light = make_params(0.25, 1.0, 2.0, 0.3, 0.1, 1, 0.5, 1.0);
    struct StringParams heavy = make_params(0.25, 1.0, 2.0, 0.3, 0.1, 1, 3.0, 1.0);
    double y_light = fabs(Fstring(t, &light));
    double y_heavy = fabs(Fstring(t, &heavy));
    CHECK(y_light > 1e-9);
    CHECK(y_heavy > 1e-12);
    CHECK(y_heavy < y_light);
}

static void test_p_exp_increases_damping_for_higher_modes(void) {
    // For mode u>1, damping term is d * u^p_exp, so larger p_exp damps high modes more.
    // Compare mode-2-only response at a full-period time of mode 2.
    // Mode 2: omega = 2*pi*c/L = 4*pi for L=1,c=2, period = 0.5s.
    const double t = 0.5; // s
    struct StringParams linear = make_params(0.2, 1.0, 2.0, 0.3, 0.1, 2, 1.0, 0.0);  // p_exp=0 => same damping per mode
    struct StringParams shaped = make_params(0.2, 1.0, 2.0, 0.3, 0.1, 2, 1.0, 1.0);  // p_exp=1 => mode 2 damped 2x

    // Isolate mode 2 by subtracting mode 1 contribution.
    struct StringParams linear1 = linear; linear1.n = 1;
    struct StringParams shaped1 = shaped; shaped1.n = 1;
    double mode2_linear = fabs(Fstring(t, &linear) - Fstring(t, &linear1));
    double mode2_shaped = fabs(Fstring(t, &shaped) - Fstring(t, &shaped1));

    CHECK(mode2_linear > 1e-9);
    CHECK(mode2_shaped > 1e-12);
    CHECK(mode2_shaped < mode2_linear);
}

static void test_default_params_values(void) {
    // Guard the agreed guitar E2 defaults.
    CHECK_NEAR(DEFAULT.L, 0.65, 1e-12);
    CHECK_NEAR(DEFAULT.c, 118.0, 1e-12);
    CHECK_NEAR(DEFAULT.x0, 0.13, 1e-12);
    CHECK_NEAR(DEFAULT.h, 0.005, 1e-12);
    CHECK(DEFAULT.n == 32);
    CHECK_NEAR(DEFAULT.damping, 1.5, 1e-12);
    CHECK_NEAR(DEFAULT.p_exp, 0.7, 1e-12);
    CHECK_NEAR(DEFAULT.x_pickup, 0.065, 1e-12);

    // Fundamental frequency f1 = c/(2L) should be ~90.77 Hz (E2 range).
    double f1 = DEFAULT.c / (2.0 * DEFAULT.L);
    CHECK(f1 > 80.0 && f1 < 100.0);
}

static void test_pickup_position_affects_signal(void) {
    struct StringParams a = DEFAULT;
    struct StringParams b = DEFAULT;
    a.x_pickup = 0.065; // m
    b.x_pickup = 0.200; // m
    // Same time, different pickup position => generally different displacement.
    double ya = Fstring(0.01, &a);
    double yb = Fstring(0.01, &b);
    CHECK(fabs(ya - yb) > 1e-9);
}

static void test_params_copy_is_independent(void) {
    // Mimics the render loop: copy params and change only x_pickup.
    struct StringParams p = DEFAULT;
    struct StringParams q = p;
    q.x_pickup = p.L * 0.5;
    CHECK_NEAR(p.x_pickup, 0.065, 1e-12); // original unchanged
    CHECK_NEAR(q.x_pickup, 0.325, 1e-12);
    CHECK_NEAR(q.L, p.L, 1e-12);
    CHECK(q.n == p.n);
}

static void test_d2s16_clamps_and_scales(void) {
    CHECK(d2s16(0.0) == 0);
    CHECK(d2s16(1.0) == 32767);
    CHECK(d2s16(-1.0) == -32767);
    CHECK(d2s16(2.0) == 32767);   // clamps high
    CHECK(d2s16(-2.0) == -32767); // clamps low
}

static void test_undamped_is_periodic(void) {
    // With no damping, the fundamental period is T1 = 2*L/c.
    struct StringParams p = DEFAULT;
    p.damping = 0.0;
    double T1 = 2.0 * p.L / p.c; // s
    double a = Fstring(0.001, &p);
    double b = Fstring(0.001 + T1, &p);
    CHECK_NEAR(a, b, 1e-9);
}

int main(void) {
    test_zero_modes();
    test_fixed_ends();
    test_matches_reference();
    test_initial_shape();
    test_damping_decays_to_zero();
    test_more_damping_means_faster_decay();
    test_p_exp_increases_damping_for_higher_modes();
    test_default_params_values();
    test_pickup_position_affects_signal();
    test_params_copy_is_independent();
    test_d2s16_clamps_and_scales();
    test_undamped_is_periodic();

    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("test_string: all checks passed\n");
    return 0;
}
