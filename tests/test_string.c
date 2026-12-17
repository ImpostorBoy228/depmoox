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

static double reference(double x, double t, double L, double c, double x0, double h, int n, double damping, double p_exp) {
    const double PI = 3.14159265358979323846;
    double res = 0.0;

    for (int u = 1; u <= n; u++) {
        double A = (2.0 * h * L * L) / (PI * PI * u * u * x0 * (L - x0)) * sin(PI * u * x0 / L);
        double omega = u * PI * c / L;
        double dn = damping * pow((double)u, p_exp);
        res += A * sin(u * PI * x / L) * cos(omega * t) * exp(-dn * t);
    }
    return res;
}

static StringState make_state(double x, double L, double c, double x0, double h, int n, double damping, double p_exp) {
    StringState s;
    string_init(&s, n, L, x);
    Fstring_pluck(&s, c, x0, h, damping, p_exp);
    return s;
}

static double displacement_after(StringState s, double t) {
    if (t > 0.0) Fstring_step(&s, t);
    return Fstring_output(&s);
}

static void test_zero_modes(void) {
    StringState s = make_state(0.1, 1.0, 2.0, 0.3, 0.1, 0, 0.0, 1.0);
    CHECK_NEAR(Fstring_output(&s), 0.0, 1e-12);
}

static void test_fixed_ends(void) {
    StringState p0 = make_state(0.0, 1.0, 2.0, 0.3, 0.1, 10, 0.0, 1.0);
    StringState pL = make_state(1.0, 1.0, 2.0, 0.3, 0.1, 10, 0.0, 1.0);
    CHECK_NEAR(displacement_after(p0, 0.5), 0.0, 1e-12);
    CHECK_NEAR(displacement_after(pL, 0.5), 0.0, 1e-12);
}

static void test_matches_reference(void) {
    const double L = 2.0, c = 3.0, x0 = 0.7, h = 0.2;
    const double xs[] = {0.1, 0.5, 1.0, 1.9};
    const double ts[] = {0.0, 0.1, 0.35};

    for (int n = 1; n <= 5; n++) {
        for (size_t i = 0; i < sizeof(xs) / sizeof(xs[0]); i++) {
            for (size_t j = 0; j < sizeof(ts) / sizeof(ts[0]); j++) {
                StringState p = make_state(xs[i], L, c, x0, h, n, 0.0, 1.0);
                double got = displacement_after(p, ts[j]);
                double want = reference(xs[i], ts[j], L, c, x0, h, n, 0.0, 1.0);
                CHECK_NEAR(got, want, 1e-12);
            }
        }
    }
}

static void test_initial_shape(void) {
    const double L = 1.0, c = 2.0, x0 = 0.3, h = 0.1;
    const int n = 64;

    StringState p0 = make_state(x0, L, c, x0, h, n, 0.0, 1.0);
    StringState p1 = make_state(0.7, L, c, x0, h, n, 0.0, 1.0);
    StringState p2 = make_state(0.1, L, c, x0, h, n, 0.0, 1.0);

    CHECK_NEAR(Fstring_output(&p0), h, 1e-2);
    CHECK_NEAR(Fstring_output(&p1), h * (L - 0.7) / (L - x0), 1e-2);
    CHECK_NEAR(Fstring_output(&p2), h * 0.1 / x0, 1e-2);
}

static void test_damping_decays_to_zero(void) {
    StringState p = make_state(0.2, 1.0, 2.0, 0.3, 0.1, 16, 5.0, 1.0);
    double at_start = Fstring_output(&p);
    double at_late = displacement_after(p, 4.0);
    CHECK(fabs(at_start) > 1e-6);
    CHECK(fabs(at_late) < 1e-6);
    CHECK(fabs(at_late) < fabs(at_start));
}

static void test_more_damping_means_faster_decay(void) {
    const double t = 1.0; // s, full period for L=1,c=2 fundamental
    StringState light = make_state(0.25, 1.0, 2.0, 0.3, 0.1, 1, 0.5, 1.0);
    StringState heavy = make_state(0.25, 1.0, 2.0, 0.3, 0.1, 1, 3.0, 1.0);
    double y_light = fabs(displacement_after(light, t));
    double y_heavy = fabs(displacement_after(heavy, t));
    CHECK(y_light > 1e-9);
    CHECK(y_heavy > 1e-12);
    CHECK(y_heavy < y_light);
}

static void test_p_exp_increases_damping_for_higher_modes(void) {
    const double t = 0.5; // s, full period of mode 2
    StringState linear = make_state(0.2, 1.0, 2.0, 0.3, 0.1, 2, 1.0, 0.0);
    StringState shaped = make_state(0.2, 1.0, 2.0, 0.3, 0.1, 2, 1.0, 1.0);
    StringState linear1 = linear;
    StringState shaped1 = shaped;
    linear1.n = 1;
    shaped1.n = 1;

    double mode2_linear = fabs(displacement_after(linear, t) - displacement_after(linear1, t));
    double mode2_shaped = fabs(displacement_after(shaped, t) - displacement_after(shaped1, t));

    CHECK(mode2_linear > 1e-9);
    CHECK(mode2_shaped > 1e-12);
    CHECK(mode2_shaped < mode2_linear);
}

static void test_load_guitar_strings(void) {
    StringState strings[6];
    load_guitar_strings(strings);

    CHECK(strings[0].n == 32);
    CHECK_NEAR(strings[0].L, 0.65, 1e-12);
    CHECK_NEAR(strings[0].x_pickup, 0.065, 1e-12);
    CHECK_NEAR(strings[0].omega[0], 2.0 * M_PI * 82.4069, 1e-9);
    CHECK_NEAR(strings[0].gamma[0], 1.15, 1e-12);
    CHECK_NEAR(strings[5].gamma[0], 1.80, 1e-12);
}

static void test_pickup_position_affects_signal(void) {
    StringState a = make_state(0.065, 0.65, 2.0 * 0.65 * 82.4069, 0.143, 0.0052, 32, 1.15, 0.7);
    StringState b = a;
    b.x_pickup = 0.200; // m
    double ya = displacement_after(a, 0.01);
    double yb = displacement_after(b, 0.01);
    CHECK(fabs(ya - yb) > 1e-9);
}

static void test_state_copy_is_independent(void) {
    StringState p = make_state(0.065, 0.65, 2.0 * 0.65 * 82.4069, 0.143, 0.0052, 32, 1.15, 0.7);
    StringState q = p;
    q.x_pickup = p.L * 0.5;
    CHECK_NEAR(p.x_pickup, 0.065, 1e-12);
    CHECK_NEAR(q.x_pickup, 0.325, 1e-12);
    CHECK_NEAR(q.L, p.L, 1e-12);
    CHECK(q.n == p.n);
}

static void test_d2s16_clamps_and_scales(void) {
    CHECK(d2s16(0.0) == 0);
    CHECK(d2s16(1.0) == 32767);
    CHECK(d2s16(-1.0) == -32767);
    CHECK(d2s16(2.0) == 32767);
    CHECK(d2s16(-2.0) == -32767);
}

static void test_undamped_is_periodic(void) {
    const double L = 0.65, c = 118.0;
    StringState p = make_state(0.065, L, c, 0.143, 0.0052, 32, 0.0, 0.7);
    double T1 = 2.0 * L / c; // s
    double a = Fstring_output(&p);
    double b = displacement_after(p, T1);
    CHECK_NEAR(a, b, 1e-9);
}

static void test_impulse(void) {
    StringState s;
    string_init(&s, 1, 1.0, 0.25);
    Fstring_pluck_impulse(&s, 0.5, 1.0);
    CHECK_NEAR(s.qdot[0], 2.0, 1e-12);
}

static void test_mute(void) {
    StringState s = make_state(0.2, 1.0, 2.0, 0.3, 0.1, 4, 1.0, 1.0);
    Fstring_mute(&s, 2.0);
    CHECK_NEAR(s.gamma[0], 2.0, 1e-12);
    CHECK_NEAR(s.gamma[3], 8.0, 1e-12);
}

int main(void) {
    test_zero_modes();
    test_fixed_ends();
    test_matches_reference();
    test_initial_shape();
    test_damping_decays_to_zero();
    test_more_damping_means_faster_decay();
    test_p_exp_increases_damping_for_higher_modes();
    test_load_guitar_strings();
    test_pickup_position_affects_signal();
    test_state_copy_is_independent();
    test_d2s16_clamps_and_scales();
    test_undamped_is_periodic();
    test_impulse();
    test_mute();

    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("test_string: all checks passed\n");
    return 0;
}
