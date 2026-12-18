#include "main.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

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

static double reference_damped(double x, double t, double L, double c, double x0, double h, int n, double damping, double p_exp) {
    const double PI = 3.14159265358979323846;
    double res = 0.0;

    for (int u = 1; u <= n; u++) {
        double A = (2.0 * h * L * L) / (PI * PI * u * u * x0 * (L - x0)) * sin(PI * u * x0 / L);
        double omega = u * PI * c / L;
        double g = damping * pow((double)u, p_exp);
        double wd = sqrt(omega * omega - g * g);
        res += A * sin(u * PI * x / L) * exp(-g * t) * (cos(wd * t) + g / wd * sin(wd * t));
    }
    return res;
}

static StringState make_state(double x, double L, double c, double x0, double h, int n, double damping, double p_exp) {
    StringState s;
    string_init(&s, n, L, c, x0, h, damping, p_exp, x);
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

static void test_matches_reference_damped(void) {
    const double L = 1.5, c = 4.0, x0 = 0.4, h = 0.15;
    const double damping = 0.3, p_exp = 0.7;
    const double xs[] = {0.2, 0.75, 1.3};
    const double ts[] = {0.05, 0.2, 0.6};

    for (int n = 1; n <= 6; n++) {
        for (size_t i = 0; i < sizeof(xs) / sizeof(xs[0]); i++) {
            for (size_t j = 0; j < sizeof(ts) / sizeof(ts[0]); j++) {
                StringState p = make_state(xs[i], L, c, x0, h, n, damping, p_exp);
                double got = displacement_after(p, ts[j]);
                double want = reference_damped(xs[i], ts[j], L, c, x0, h, n, damping, p_exp);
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

static void test_center_pluck_kills_even_modes(void) {
    StringState s = make_state(0.25, 1.0, 2.0, 0.5, 0.1, 8, 0.0, 1.0);

    for (int i = 1; i <= 8; i++) {
        if (i % 2 == 0) {
            CHECK_NEAR(s.q[i - 1], 0.0, 1e-14);
        } else {
            CHECK(fabs(s.q[i - 1]) > 1e-6);
        }
    }
}

static void test_pluck_sets_omega_and_gamma(void) {
    const double L = 2.0, c = 3.0, damping = 0.4, p_exp = 0.7;
    const int n = 5;
    StringState s = make_state(0.2, L, c, 0.7, 0.2, n, damping, p_exp);

    for (int i = 1; i <= n; i++) {
        CHECK_NEAR(s.omega[i - 1], i * M_PI * c / L, 1e-12);
        CHECK_NEAR(s.gamma[i - 1], damping * pow((double)i, p_exp), 1e-12);
    }
}

static void test_pluck_clears_higher_modes(void) {
    StringState s = make_state(0.2, 1.0, 2.0, 0.3, 0.1, 8, 1.0, 1.0);

    s.n = 4;
    s.q[10] = 123.0;
    s.qdot[10] = 456.0;
    s.omega[10] = 789.0;
    s.gamma[10] = 321.0;

    Fstring_pluck(&s, s.c, s.x0, s.h_default, s.damping, s.p_exp);

    CHECK_NEAR(s.q[10], 0.0, 0.0);
    CHECK_NEAR(s.qdot[10], 0.0, 0.0);
    CHECK_NEAR(s.omega[10], 0.0, 0.0);
    CHECK_NEAR(s.gamma[10], 0.0, 0.0);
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

static void test_string_init_sets_fields(void) {
    StringState s;
    string_init(&s, 3, 0.65, 118.0, 0.143, 0.0052, 1.15, 0.7, 0.065);

    CHECK(s.n == 3);
    CHECK_NEAR(s.L_open, 0.65, 1e-12);
    CHECK_NEAR(s.c, 118.0, 1e-12);
    CHECK_NEAR(s.x0, 0.143, 1e-12);
    CHECK_NEAR(s.h_default, 0.0052, 1e-12);
    CHECK_NEAR(s.damping, 1.15, 1e-12);
    CHECK_NEAR(s.p_exp, 0.7, 1e-12);
    CHECK_NEAR(s.L, 0.65, 1e-12);
    CHECK_NEAR(s.x_pickup, 0.065, 1e-12);
    for (int i = 0; i < MODES; i++) {
        CHECK_NEAR(s.q[i], 0.0, 0.0);
        CHECK_NEAR(s.qdot[i], 0.0, 0.0);
        CHECK_NEAR(s.omega[i], 0.0, 0.0);
        CHECK_NEAR(s.gamma[i], 0.0, 0.0);
    }
}

static void test_string_init_clamps_modes(void) {
    StringState s;
    string_init(&s, MODES + 100, 1.0, 2.0, 0.3, 0.1, 1.0, 1.0, 0.2);
    CHECK(s.n == MODES);

    string_init(&s, 0, 1.0, 2.0, 0.3, 0.1, 1.0, 1.0, 0.2);
    CHECK(s.n == 0);
}

static void test_load_guitar_strings(void) {
    StringState strings[6];
    DriveFx fx;
    load_guitar_strings(strings, &fx, 48000.0);

    CHECK(strings[0].n == 32);
    CHECK_NEAR(strings[0].L_open, 0.65, 1e-12);
    CHECK_NEAR(strings[0].L, 0.65, 1e-12);
    CHECK_NEAR(strings[0].x0, 0.143, 1e-12);
    CHECK_NEAR(strings[0].h_default, 0.0052, 1e-12);
    CHECK_NEAR(strings[0].damping, 1.15, 1e-12);
    CHECK_NEAR(strings[0].p_exp, 0.7, 1e-12);
    CHECK_NEAR(strings[0].x_pickup, 0.065, 1e-12);
    CHECK_NEAR(strings[0].c, 2.0 * 0.65 * 82.4069, 1e-9);
    CHECK_NEAR(strings[0].omega[0], 2.0 * M_PI * 82.4069, 1e-9);
    CHECK_NEAR(strings[0].gamma[0], 1.15, 1e-12);
    CHECK_NEAR(strings[5].gamma[0], 1.80, 1e-12);
    CHECK(fabs(strings[0].q[0]) > 1e-9);

    CHECK_NEAR(fx.drive, 10.0, 1e-12);
    CHECK_NEAR(fx.level, 0.95, 1e-12);
    CHECK(fx.hp_a > 0.0 && fx.hp_a < 1.0);
    CHECK(fx.lp_a > 0.0 && fx.lp_a < 1.0);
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

static void test_d2s16_truncates(void) {
    CHECK(d2s16(0.5) == 16383);
    CHECK(d2s16(-0.5) == -16383);
    CHECK(d2s16(0.25) == 8191);
}

static void test_undamped_is_periodic(void) {
    const double L = 0.65, c = 118.0;
    StringState p = make_state(0.065, L, c, 0.143, 0.0052, 32, 0.0, 0.7);
    double T1 = 2.0 * L / c; // s
    double a = Fstring_output(&p);
    double b = displacement_after(p, T1);
    CHECK_NEAR(a, b, 1e-9);
}

static void test_step_zero_dt(void) {
    StringState s = make_state(0.2, 1.0, 2.0, 0.3, 0.1, 6, 0.5, 0.8);
    StringState before = s;
    Fstring_step(&s, 0.0);

    for (int i = 0; i < 6; i++) {
        CHECK_NEAR(s.q[i], before.q[i], 1e-15);
        CHECK_NEAR(s.qdot[i], before.qdot[i], 1e-15);
    }
}

static void test_impulse_open(void) {
    StringState s = make_state(0.2, 1.0, 2.0, 0.25, 0.1, 1, 0.0, 1.0);
    s.qdot[0] = 0.0;

    Fstring_play_impulse(&s, 0, 1.0);

    CHECK_NEAR(s.L, 1.0, 1e-12);
    CHECK_NEAR(s.qdot[0], 2.0 * sin(M_PI * 0.25), 1e-12);
}

static void test_impulse_fret_shortens_string(void) {
    StringState s = make_state(0.2, 1.0, 2.0, 0.25, 0.1, 1, 0.0, 1.0);
    memset(s.qdot, 0, sizeof s.qdot);

    Fstring_play_impulse(&s, 12, 1.0);

    CHECK_NEAR(s.L, 0.5, 1e-12);
    CHECK_NEAR(s.omega[0], M_PI * 2.0 / 0.5, 1e-12);
    CHECK_NEAR(s.qdot[0], (2.0 * 1.0 / 0.5) * sin(M_PI * 0.125 / 0.5), 1e-12);
}

static void test_impulse_mute(void) {
    StringState s = make_state(0.2, 1.0, 2.0, 0.3, 0.1, 4, 1.0, 1.0);
    const double L = s.L;
    const double q0 = s.q[0];

    Fstring_play_impulse(&s, -1, 1.0);

    CHECK_NEAR(s.L, L, 1e-12);
    CHECK_NEAR(s.q[0], q0, 1e-12);
    CHECK_NEAR(s.gamma[0], 100.0, 1e-12);
    CHECK_NEAR(s.gamma[3], 400.0, 1e-12);
}

static void test_fret_halves_length_octave(void) {
    StringState s = make_state(0.2, 1.0, 2.0, 0.25, 0.1, 4, 0.0, 1.0);

    Fstring_play_fret(&s, 12, 1.0);

    CHECK_NEAR(s.L, 0.5, 1e-12);
    CHECK_NEAR(s.omega[0], M_PI * 2.0 / 0.5, 1e-12);
    CHECK_NEAR(s.omega[1], 2.0 * M_PI * 2.0 / 0.5, 1e-12);
}

static void test_fret_two_octaves(void) {
    StringState s = make_state(0.2, 1.0, 2.0, 0.25, 0.1, 4, 0.0, 1.0);

    Fstring_play_fret(&s, 24, 1.0);

    CHECK_NEAR(s.L, 0.25, 1e-12);
    CHECK_NEAR(s.omega[0], M_PI * 2.0 / 0.25, 1e-12);
}

static void test_fret_velocity_scales_pluck(void) {
    StringState soft = make_state(0.2, 1.0, 2.0, 0.25, 0.1, 4, 0.0, 1.0);
    StringState loud = soft;

    Fstring_play_fret(&soft, 12, 1.0);
    Fstring_play_fret(&loud, 12, 2.0);

    CHECK(fabs(soft.q[0]) > 1e-9);
    CHECK_NEAR(loud.q[0], 2.0 * soft.q[0], 1e-12);
}

static void test_fret_mute(void) {
    StringState s = make_state(0.2, 1.0, 2.0, 0.3, 0.1, 4, 1.0, 1.0);

    Fstring_play_fret(&s, -1, 1.0);

    CHECK_NEAR(s.gamma[0], 100.0, 1e-12);
    CHECK_NEAR(s.gamma[3], 400.0, 1e-12);
}

static void test_cache_matches_state(void) {
    const double dt = 1e-5;
    StringState s = make_state(0.2, 1.0, 2.0, 0.3, 0.1, 8, 1.0, 1.0);
    StringCache sc;
    memset(&sc, 0, sizeof sc);
    sc.dt = dt;

    Fstring_cache_update(&s, &sc);

    CHECK(sc.active == 1);
    CHECK(sc.has_crit == 0);
    double energy = 0.0;
    for (int i = 1; i <= 8; i++) {
        CHECK_NEAR(sc.sin_xp[i - 1], sin(i * M_PI * 0.2 / 1.0), 1e-12);
        CHECK_NEAR(sc.e[i - 1], exp(-s.gamma[i - 1] * dt), 1e-12);
        CHECK(sc.mode_crit[i - 1] == 0);
        CHECK(sc.co[i - 1] > -1.0001 && sc.co[i - 1] < 1.0001);
        energy += s.q[i - 1] * s.q[i - 1];
    }
    CHECK_NEAR(sc.energy, energy, 1e-12);

    for (int i = 8; i < MODES; i++) {
        CHECK_NEAR(sc.sin_xp[i], 0.0, 0.0);
        CHECK_NEAR(sc.e[i], 0.0, 0.0);
        CHECK_NEAR(sc.co[i], 0.0, 0.0);
        CHECK_NEAR(sc.si[i], 0.0, 0.0);
        CHECK_NEAR(sc.inv_wd[i], 0.0, 0.0);
        CHECK(sc.mode_crit[i] == 0);
    }
}

static void test_cache_critical_mode(void) {
    StringState s;
    string_init(&s, 1, 1.0, 2.0, 0.3, 0.1, 2.0, 1.0, 0.2);
    Fstring_pluck(&s, 2.0, 0.3, 0.1, 2.0, 1.0);
    s.omega[0] = 2.0;
    s.gamma[0] = 2.0;

    StringCache sc;
    memset(&sc, 0, sizeof sc);
    sc.dt = 1e-4;
    Fstring_cache_update(&s, &sc);

    CHECK(sc.has_crit == 1);
    CHECK(sc.mode_crit[0] == 1);
    CHECK_NEAR(sc.co[0], 1.0, 0.0);
    CHECK_NEAR(sc.si[0], 0.0, 0.0);
    CHECK_NEAR(sc.inv_wd[0], 0.0, 0.0);
}

static void test_cache_tracks_retune(void) {
    StringState s = make_state(0.2, 1.0, 2.0, 0.25, 0.1, 8, 0.0, 1.0);
    StringCache sc;
    memset(&sc, 0, sizeof sc);
    sc.dt = 1e-5;

    Fstring_cache_update(&s, &sc);
    double before = sc.sin_xp[0];

    Fstring_play_fret(&s, 12, 1.0);
    Fstring_cache_update(&s, &sc);

    CHECK_NEAR(sc.sin_xp[0], sin(M_PI * 0.2 / 0.5), 1e-12);
    CHECK(fabs(before - sc.sin_xp[0]) > 1e-6);
    CHECK_NEAR(sc.e[0], exp(-s.gamma[0] * sc.dt), 1e-12);
}

static void test_fast_step_matches_step(void) {
    const double dt = 1e-5;
    StringState slow = make_state(0.2, 1.0, 2.0, 0.3, 0.1, 8, 1.0, 0.8);
    for (int i = 0; i < 8; i++) slow.qdot[i] = 0.1 * (i + 1);
    StringState fast = slow;

    StringCache sc;
    memset(&sc, 0, sizeof sc);
    sc.dt = dt;
    Fstring_cache_update(&fast, &sc);

    for (int k = 0; k < 200; k++) {
        Fstring_step(&slow, dt);
        Fstring_step_fast(&fast, &sc);
    }

    double energy = 0.0;
    for (int i = 0; i < 8; i++) {
        CHECK_NEAR(slow.q[i], fast.q[i], 1e-9);
        CHECK_NEAR(slow.qdot[i], fast.qdot[i], 1e-9);
        energy += fast.q[i] * fast.q[i];
    }
    CHECK_NEAR(sc.energy, energy, 1e-9);
}

static void test_fast_step_matches_step_critical(void) {
    const double dt = 1e-4;
    StringState slow;
    string_init(&slow, 1, 1.0, 2.0, 0.3, 0.1, 2.0, 1.0, 0.2);
    slow.q[0] = 0.3;
    slow.qdot[0] = 0.1;
    slow.omega[0] = 2.0;
    slow.gamma[0] = 2.0;
    StringState fast = slow;

    StringCache sc;
    memset(&sc, 0, sizeof sc);
    sc.dt = dt;
    Fstring_cache_update(&fast, &sc);
    CHECK(sc.has_crit == 1);

    for (int k = 0; k < 100; k++) {
        Fstring_step(&slow, dt);
        Fstring_step_fast(&fast, &sc);
    }

    CHECK_NEAR(slow.q[0], fast.q[0], 1e-9);
    CHECK_NEAR(slow.qdot[0], fast.qdot[0], 1e-9);
}

static void test_fast_output_matches_output(void) {
    const double dt = 1e-5;
    StringState s = make_state(0.2, 1.0, 2.0, 0.3, 0.1, 8, 0.5, 0.8);
    StringCache sc;
    memset(&sc, 0, sizeof sc);
    sc.dt = dt;
    Fstring_cache_update(&s, &sc);

    for (int k = 0; k < 50; k++) {
        Fstring_step(&s, dt);
        Fstring_step_fast(&s, &sc);
    }

    CHECK_NEAR(Fstring_output(&s), Fstring_output_fast(&s, &sc), 1e-12);
}

static void test_fast_deactivates_when_silent(void) {
    StringState s;
    string_init(&s, 1, 1.0, 2.0, 0.3, 0.1, 1.0, 1.0, 0.2);
    StringCache sc;
    memset(&sc, 0, sizeof sc);
    sc.dt = 1e-4;

    Fstring_cache_update(&s, &sc);
    CHECK(sc.active == 1);

    Fstring_step_fast(&s, &sc);
    CHECK(sc.active == 0);
}

static void test_drivefx_init(void) {
    DriveFx fx;
    drivefx_init(&fx, 48000.0, 10.0, 0.95, 90.0, 5200.0);

    CHECK_NEAR(fx.drive, 10.0, 1e-12);
    CHECK_NEAR(fx.level, 0.95, 1e-12);
    CHECK(fx.hp_a > 0.0 && fx.hp_a < 1.0);
    CHECK(fx.lp_a > 0.0 && fx.lp_a < 1.0);
    CHECK_NEAR(fx.hp_x1, 0.0, 0.0);
    CHECK_NEAR(fx.hp_y1, 0.0, 0.0);
    CHECK_NEAR(fx.lp_y1, 0.0, 0.0);
}

static void test_drivefx_clip(void) {
    CHECK_NEAR(drivefx_clip(0.0), 0.0, 1e-15);
    CHECK(drivefx_clip(100.0) > 0.99 && drivefx_clip(100.0) <= 1.0);
    CHECK(drivefx_clip(-100.0) < -0.99 && drivefx_clip(-100.0) >= -1.0);
    // negative side clips harder than the positive one
    CHECK(fabs(drivefx_clip(-1.0)) > fabs(drivefx_clip(1.0)));
}

static void test_drivefx_silence(void) {
    DriveFx fx;
    drivefx_init(&fx, 48000.0, 10.0, 0.95, 90.0, 5200.0);

    for (int i = 0; i < 1000; i++) {
        CHECK_NEAR(drivefx_process(&fx, 0.0), 0.0, 0.0);
    }
}

static void test_drivefx_blocks_dc(void) {
    DriveFx fx;
    drivefx_init(&fx, 48000.0, 10.0, 0.95, 90.0, 5200.0);

    double first = 0.0;
    double last = 0.0;
    for (int i = 0; i < 48000; i++) {
        double y = drivefx_process(&fx, 1.0);
        if (i == 0) first = y;
        last = y;
    }

    CHECK(fabs(first) > 0.1);
    CHECK(fabs(last) < 1e-3);
}

int main(void) {
    test_zero_modes();
    test_fixed_ends();
    test_matches_reference();
    test_matches_reference_damped();
    test_initial_shape();
    test_center_pluck_kills_even_modes();
    test_pluck_sets_omega_and_gamma();
    test_pluck_clears_higher_modes();
    test_damping_decays_to_zero();
    test_more_damping_means_faster_decay();
    test_p_exp_increases_damping_for_higher_modes();
    test_string_init_sets_fields();
    test_string_init_clamps_modes();
    test_load_guitar_strings();
    test_pickup_position_affects_signal();
    test_state_copy_is_independent();
    test_d2s16_clamps_and_scales();
    test_d2s16_truncates();
    test_undamped_is_periodic();
    test_step_zero_dt();
    test_impulse_open();
    test_impulse_fret_shortens_string();
    test_impulse_mute();
    test_fret_halves_length_octave();
    test_fret_two_octaves();
    test_fret_velocity_scales_pluck();
    test_fret_mute();
    test_cache_matches_state();
    test_cache_critical_mode();
    test_cache_tracks_retune();
    test_fast_step_matches_step();
    test_fast_step_matches_step_critical();
    test_fast_output_matches_output();
    test_fast_deactivates_when_silent();
    test_drivefx_init();
    test_drivefx_clip();
    test_drivefx_silence();
    test_drivefx_blocks_dc();

    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("test_string: all checks passed\n");
    return 0;
}
