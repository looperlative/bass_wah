// Copyright (C) 2026 Robert Amstadt
// SPDX-License-Identifier: GPL-3.0-only

// Offline checks for Bass Wah. The plugin source is included rather than loaded,
// so that the tests can see where the filter is.

#include "../bass_wah.c"
#include <complex.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define SECONDS 6
#define MAX_LEN (96000 * SECONDS)

static float il[MAX_LEN], ir[MAX_LEN], ol[MAX_LEN], or_[MAX_LEN], swept[MAX_LEN];
static float p[NUM_PORTS];
static int rate = 48000, failures;

static void check(int ok, const char* what)
{
    printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    failures += !ok;
}

static void defaults(void)
{
    static const float d[] = { 1, 20, 60, 50, 400, 50, 80, 100, 0 };
    memcpy(p, d, sizeof d);
}

static BassWah* start(void)
{
    BassWah* s = instantiate(&descriptor, rate, "/", NULL);
    for (int i = 0; i < PORT_IN_L; i++) connect_port(s, i, &p[i]);
    activate(s);
    return s;
}

static void block(BassWah* s, const float* a, const float* b, float* x, float* y, int n)
{
    connect_port(s, PORT_IN_L, (void*)a); connect_port(s, PORT_IN_R, (void*)b);
    connect_port(s, PORT_OUT_L, x);       connect_port(s, PORT_OUT_R, y);
    run(s, n);
}

static void go(BassWah* s, int from, int to, int size)
{
    for (int i = from; i < to; i += size) {
        block(s, il + i, ir + i, ol + i, or_ + i, size < to - i ? size : to - i);
        for (int k = i; k < i + size && k < to; k++) swept[k] = s->swept;
    }
}

static void silence(void) { memset(il, 0, sizeof il); memset(ir, 0, sizeof ir); }
static float rnd(void) { return rand() / (float)RAND_MAX * 2 - 1; }

// A plucked string: harmonics that die away sooner the higher they are, and a
// short scrape of the finger.
static void note(int from, int to, double hz, double level, double decay)
{
    for (int i = from; i < to; i++) {
        const double t = (i - from) / (double)rate;
        double x = 0;
        for (int h = 1; h <= 12 && h * hz < rate / 3; h++)
            x += sin(2 * M_PI * h * hz * t + h) / h * exp(-t * h * 0.5);
        x += 0.4 * rnd() * exp(-t / 0.006);
        il[i] = ir[i] = level * x * exp(-t / decay) / 1.6;
    }
}

static float response(double hz)
{
    const double complex step = cexp(-2 * I * M_PI * hz / rate);
    double complex sum = 0, turn = 1;
    for (int i = 0; i < rate; i++, turn *= step) sum += ol[i] * turn;
    return 20 * log10(cabs(sum));
}

static void test_response(void)
{
    char what[120];
    silence(); il[0] = 1;
    for (int position = 0; position <= 100; position += 25) {
        defaults(); p[PORT_AUTO] = 0; p[PORT_POSITION] = position; p[PORT_LOWS] = 100;
        BassWah* s = start(); go(s, 0, rate, 64); cleanup(s);
        const double want = 150 * pow(1600 / 150.0, position / 100.0);
        double at = 0, best = -200, hole = 200;
        for (double hz = 25; hz < 8000; hz *= 1.01) {
            const double db = response(hz);
            if (db > best) { best = db; at = hz; }
            if (hz < want && db < hole) hole = db;
        }
        snprintf(what, sizeof what, "position %3d%%: peak at %4.0f Hz, %+.1f dB; 41 Hz %+.1f dB; "
                 "lowest below the peak %+.1f dB", position, at, best, response(41), hole);
        check(fabs(at / want - 1) < 0.06 && fabs(best - 10.8) < 0.5 &&
              fabs(response(41)) < 1 && hole > -0.1, what);
    }

    // Whatever the settings: no notch, which would be a dip deeper than both sides of it.
    int bad = 0;
    for (int n = 0; n < 60; n++) {
        defaults(); p[PORT_AUTO] = 0; p[PORT_POSITION] = rand() % 101; p[PORT_LOWS] = rand() % 101;
        p[PORT_MIX] = rand() % 101; p[PORT_PEAK] = rand() % 101;
        BassWah* s = start(); go(s, 0, rate, 64); cleanup(s);
        double db[60]; int m = 0;
        for (double hz = 25; hz < 15000; hz *= 1.12) db[m++] = response(hz);
        for (int i = 1; i < m - 1; i++) {
            double left = -200, right = -200;
            for (int k = 0; k < i; k++) left = fmax(left, db[k]);
            for (int k = i + 1; k < m; k++) right = fmax(right, db[k]);
            // Lows 0 and a low Mix leave a gentle dip at the bottom; a notch is far deeper.
            if (fmin(left, right) - db[i] > 6) { bad++; break; }
        }
    }
    snprintf(what, sizeof what, "no notch in 60 random settings (%d)", bad);
    check(!bad, what);

    float peak[2];
    for (int k = 0; k < 2; k++) {
        defaults(); p[PORT_AUTO] = 0; p[PORT_POSITION] = 60; p[PORT_LOWS] = k * 100;
        BassWah* s = start(); go(s, 0, rate, 64); cleanup(s);
        peak[k] = response(150 * pow(1600 / 150.0, 0.6));
    }
    check(fabs(peak[0] - peak[1]) < 0.5, "Lows does not change the height of the peak");
}

static void test_sweep(void)
{
    char what[120];
    // One steady note is one sweep: neither its waveform nor its harmonics set off another.
    const double notes[] = { 30.87, 41.2, 55, 98, 196 };
    for (int n = 0; n < 5; n++) {
        silence(); note(0, 4 * rate, notes[n], 0.3, 1e9);
        defaults(); p[PORT_POSITION] = 0; p[PORT_AUTO] = 100; p[PORT_SENSE] = 100;
        BassWah* s = start(); go(s, 0, 4 * rate, 1); cleanup(s);
        float top = 0, up = 0;
        int peak = 0;
        for (int i = 0; i < 4 * rate; i++) if (swept[i] > top) { top = swept[i]; peak = i; }
        for (int i = peak + 1; i < 4 * rate; i++) up = fmaxf(up, swept[i] - swept[i - 1]);
        snprintf(what, sizeof what, "%5.1f Hz held 4 s: opens to %.0f%% at %d ms, then only closes",
                 notes[n], top * 100, peak * 1000 / rate);
        check(top > 0.95f && peak < rate / 10 && up <= 0 && swept[rate] < 0.001f, what);
    }

    for (int down = 0; down < 2; down++) {
        silence(); note(rate / 2, 2 * rate, 41.2, 0.7, 1e9);
        defaults(); p[PORT_POSITION] = down ? 80 : 20; p[PORT_AUTO] = down ? -100 : 100;
        BassWah* s = start(); go(s, 0, 2 * rate, 1); cleanup(s);
        const float from = p[PORT_POSITION] / 100, way = down ? -0.8f : 0.8f;
        int most = 0, back = 0; float far = 0;
        for (int i = rate / 2; i < 2 * rate; i++) {
            const float part = (swept[i] - from) / way;
            far = fmaxf(far, part);
            if (!most && part > 0.9f) most = i - rate / 2;
            if (most && !back && part < 0.02f) back = i - rate / 2;
        }
        snprintf(what, sizeof what, "Auto %+.0f%%: goes %.0f%% of the way, 90%% in %d ms, back in %d ms",
                 p[PORT_AUTO], far * 100, most * 1000 / rate, back * 1000 / rate);
        check(far > 0.95f && most > 0 && most < rate / 25 && back > rate * 0.38 && back < rate * 0.5, what);
    }

    // A bass line: eighth notes, with hardly a gap, and none so quiet or loud that it fails.
    static const double line[] = { 41.2, 41.2, 55, 49, 41.2, 82.4, 61.7, 55 };
    for (int dbfs = 0; dbfs >= -40; dbfs -= 10) {
        silence();
        for (int n = 0; n < 20; n++)
            note(n * (rate / 4), n * (rate / 4) + rate * 0.235, line[n % 8],
                 pow(10, (dbfs - n % 3 * 2) / 20.0), 1.0);
        defaults(); p[PORT_AUTO] = 100; p[PORT_DECAY] = 250;
        BassWah* s = start(); go(s, 0, 5 * rate, 64); cleanup(s);
        float least = 1;
        for (int n = 4; n < 20; n++) {
            float lo = 1, hi = 0;
            for (int i = n * (rate / 4); i < (n + 1) * (rate / 4); i++) {
                lo = fminf(lo, swept[i]); hi = fmaxf(hi, swept[i]);
            }
            least = fminf(least, hi - lo);
        }
        snprintf(what, sizeof what, "bass line at %3d dBFS: every note sweeps at least %.0f%%", dbfs, least * 100);
        check(least > 0.5f, what);
    }

    // A chorus or vibrato in front swells the note. That is not a new note.
    silence(); note(0, 4 * rate, 55, 0.5, 1e9);
    for (int i = 0; i < 4 * rate; i++)
        il[i] = ir[i] = il[i] * (1 + 0.4 * sin(2 * M_PI * 1.0 * i / rate));
    defaults(); p[PORT_POSITION] = 0; p[PORT_AUTO] = 100;
    BassWah* q = start(); go(q, 0, 4 * rate, 64); cleanup(q);
    float again = 0;
    for (int i = rate; i < 4 * rate; i++) again = fmaxf(again, swept[i]);
    check(again < 0.01f, "a slow swell of the level is not taken for a note");

    // Playing harder sweeps further, after something loud to compare with.
    float at[4];
    const double levels[] = { 0.02, 0.06, 0.2, 0.6 };
    for (int n = 0; n < 4; n++) {
        silence(); note(0, rate / 2, 55, 0.6, 1e9); note(rate, 2 * rate, 55, levels[n], 1e9);
        defaults(); p[PORT_POSITION] = 0; p[PORT_AUTO] = 100;
        BassWah* s = start(); go(s, 0, 2 * rate, 64); cleanup(s);
        at[n] = 0;
        for (int i = rate; i < 2 * rate; i++) at[n] = fmaxf(at[n], swept[i]);
    }
    snprintf(what, sizeof what, "harder playing opens it further: %.0f, %.0f, %.0f, %.0f%%",
             at[0] * 100, at[1] * 100, at[2] * 100, at[3] * 100);
    check(at[0] < 0.2f && at[1] > at[0] + 0.1f && at[2] > at[1] + 0.2f && at[3] > at[2] + 0.1f, what);

    // Hiss alone does nothing.
    silence();
    for (int i = 0; i < 4 * rate; i++) il[i] = ir[i] = rnd() * 0.0007f;
    defaults(); p[PORT_SENSE] = 100;
    BassWah* h = start(); go(h, 0, 4 * rate, 64); cleanup(h);
    float moved = 0;
    for (int i = 0; i < 4 * rate; i++) moved = fmaxf(moved, fabsf(swept[i] - 0.2f));
    check(moved < 0.001f, "hiss at -63 dBFS does not set it off");

    defaults(); p[PORT_AUTO] = 0; p[PORT_POSITION] = 40;
    BassWah* s = start(); go(s, 0, rate, 64); cleanup(s);
    int ok = 1;
    for (int i = 0; i < rate; i++) ok &= fabsf(swept[i] - 0.4f) < 1e-6f;
    check(ok, "Auto 0: the playing does not move the filter");
}

// The largest second difference: what a click has and a low tone has not.
static float roughness(const float* x, int from, int to)
{
    float most = 0;
    for (int i = from + 2; i < to; i++) most = fmaxf(most, fabsf(x[i] - 2 * x[i - 1] + x[i - 2]));
    return most;
}

static void test_clicks(void)
{
    char what[120];
    silence();
    for (int i = 0; i < 4 * rate; i++) il[i] = ir[i] = 0.5 * sin(2 * M_PI * 57.3 * i / rate);     // the flips hit it at any phase
    const float plain = roughness(il, 0, 4 * rate);
    struct { const char* name; int port; float a, b; } c[] = {
        { "bypass", PORT_ENABLED, 0, 1 },   { "Position", PORT_POSITION, 0, 100 },
        { "Auto", PORT_AUTO, -100, 100 },   { "Peak", PORT_PEAK, 0, 100 },
        { "Lows", PORT_LOWS, 0, 100 },      { "Mix", PORT_MIX, 0, 100 },
        { "Level", PORT_LEVEL, -20, 12 },
    };
    for (unsigned n = 0; n < sizeof c / sizeof *c; n++) {
        defaults();
        BassWah* s = start();
        for (int i = 0; i < 4 * rate; i += 64) {
            p[c[n].port] = (i / (rate / 5)) & 1 ? c[n].a : c[n].b;
            go(s, i, i + 64, 64);
        }
        cleanup(s);
        const float rough = roughness(ol, rate / 2, 4 * rate - 64) / plain;
        snprintf(what, sizeof what, "flipping %s end to end: no click (%.1f)", c[n].name, rough);
        check(rough < 20, what);
    }

    // A MIDI pedal: 128 steps, one per block at most, against a perfectly smooth sweep.
    static float smooth[MAX_LEN];
    defaults(); p[PORT_AUTO] = 0;
    for (int steps = 0; steps < 2; steps++) {
        BassWah* s = start();
        for (int i = 0; i < 2 * rate; i++) {
            const float at = 50 - 50 * cosf(M_PI * i / rate);
            if (!steps || i % 64 == 0) p[PORT_POSITION] = steps ? roundf(at * 1.27f) / 1.27f : at;
            go(s, i, i + 1, 1);
        }
        cleanup(s);
        if (!steps) memcpy(smooth, ol, sizeof smooth);
    }
    float off = 0;
    for (int i = 0; i < 2 * rate; i++) off = fmaxf(off, fabsf(ol[i] - smooth[i]));
    snprintf(what, sizeof what, "128 MIDI steps are within %.0f dB of a smooth sweep", 20 * log10(off));
    check(off < 0.02f, what);
}

static void test_host(void)
{
    char what[120];
    int ok;
    const int n = 2 * rate;
    for (int i = 0; i < n; i++) { il[i] = rnd() * 0.5f; ir[i] = rnd() * 0.3f; }

    defaults(); p[PORT_ENABLED] = 0;
    BassWah* s = start(); go(s, 0, n, 64);
    check(!memcmp(ol, il, n * 4) && !memcmp(or_, ir, n * 4), "bypassed: an exact copy");
    cleanup(s);

    static float ref[MAX_LEN];
    defaults();
    s = start(); go(s, 0, n, 64); cleanup(s); memcpy(ref, ol, sizeof ref);
    ok = 1;
    for (int size = 1; size < 300; size += 37) {
        s = start(); go(s, 0, n, size); cleanup(s);
        for (int i = 0; i < n; i++) ok &= fabsf(ref[i] - ol[i]) < 1e-6f;
    }
    check(ok, "the block size makes no difference");

    ok = 1;
    s = start(); BassWah* t = start();
    for (int i = 0; i + 64 <= n; i += 64) {
        float a[64], b[64];
        p[PORT_ENABLED] = (i / 9600) % 3 != 1;
        memcpy(a, il + i, sizeof a); memcpy(b, ir + i, sizeof b);
        block(s, il + i, ir + i, ol + i, or_ + i, 64);
        block(t, a, b, b, a, 64);
        ok &= !memcmp(b, ol + i, sizeof a) && !memcmp(a, or_ + i, sizeof b);
    }
    cleanup(s); cleanup(t);
    check(ok, "works when outputs share the input buffers");

    defaults();
    il[100] = NAN; ir[200] = INFINITY; il[300] = 3e38f; p[PORT_PEAK] = NAN; p[PORT_AUTO] = 1e9f;
    s = start(); go(s, 0, n, 64); cleanup(s);
    ok = 1;
    for (int i = 0; i < n; i++) ok &= isfinite(ol[i]) && isfinite(or_[i]);
    check(ok, "bad samples and settings do not get stuck in it");

    // Loudest settings, filter thrown about by noise.
    defaults(); p[PORT_PEAK] = 100; p[PORT_DECAY] = 50; p[PORT_AUTO] = 100; p[PORT_POSITION] = 0;
    s = start();
    float most = 0;
    for (int i = 0; i + 64 <= n; i += 64) {
        p[PORT_POSITION] = rand() % 101; p[PORT_AUTO] = rand() % 201 - 100;
        for (int k = 0; k < 64; k++) il[i + k] = ir[i + k] = rnd();
        go(s, i, i + 64, 64);
        for (int k = i; k < i + 64; k++) most = fmaxf(most, fabsf(ol[k]));
    }
    cleanup(s);
    snprintf(what, sizeof what, "stable when thrown about (largest output %.1f)", most);
    check(most < 10, what);

    defaults();
    double total = 0, worst = 0; int blocks = 0;
    s = start();
    for (int round = 0; round < 2; round++) {     // the second one is silence
        for (int i = 0; i + 64 <= n; i += 64, blocks++) {
            struct timespec a, b;
            clock_gettime(CLOCK_MONOTONIC, &a);
            block(s, il + i, ir + i, ol + i, or_ + i, 64);
            clock_gettime(CLOCK_MONOTONIC, &b);
            const double us = (b.tv_sec - a.tv_sec) * 1e6 + (b.tv_nsec - a.tv_nsec) / 1e3;
            total += us; worst = fmax(worst, us);
        }
        silence();
    }
    cleanup(s);
    printf("        load: mean %.1f us, worst %.1f us of a %.0f us period\n",
           total / blocks, worst, 64e6 / rate);
}

int main(int argc, char** argv)
{
    if (argc > 1) rate = atoi(argv[1]);
    printf("%d Hz\n", rate);
    test_response(); test_sweep(); test_clicks(); test_host();
    printf("%s\n", failures ? "FAILED" : "all checks passed");
    return failures != 0;
}
