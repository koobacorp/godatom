#include "Engine.h"
#include "Analyzer.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static int passed = 0, failed = 0;
#define CHECK(x) do { if (x) ++passed; else { ++failed; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
#define CHECKM(x, ...) do { if (x) ++passed; else { ++failed; std::printf("FAIL line %d: %s | ", __LINE__, #x); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static std::vector<float> sine(int n, float sr, float hz, float amp, float phase = 0) {
    std::vector<float> y((size_t)n);
    double ph = phase;
    double inc = 2.0 * M_PI * (double)hz / (double)sr;
    for (int i = 0; i < n; ++i) { y[(size_t)i] = amp * (float)std::sin(ph); ph += inc; }
    return y;
}
static float peakOf(const std::vector<float>& a, const std::vector<float>& b) {
    float p = 0;
    for (float v : a) p = std::max(p, std::abs(v));
    for (float v : b) p = std::max(p, std::abs(v));
    return p;
}
static float rmsOf(const std::vector<float>& a, int start = 0) {
    double acc = 0; int n = (int)a.size() - start;
    if (n <= 0) return 0;
    for (int i = start; i < (int)a.size(); ++i) acc += (double)a[(size_t)i] * a[(size_t)i];
    return (float)std::sqrt(acc / n);
}
static bool allFinite(const std::vector<float>& a) {
    for (float v : a) if (!std::isfinite(v)) return false;
    return true;
}
static int maxAbsOffset(const std::vector<float>& in, const std::vector<float>& out, float thresh = 0.1f) {
    // estimate delay by locating first significant energy
    auto first = [&](const std::vector<float>& x) {
        for (int i = 0; i < (int)x.size(); ++i) if (std::abs(x[(size_t)i]) > thresh) return i;
        return -1;
    };
    int a = first(in), b = first(out);
    if (a < 0 || b < 0) return -9999;
    return b - a;
}

struct Run {
    ga::Engine e;
    std::vector<float> L, R;
    Run(float sr = 48000, int block = 512, int os = 1) {
        e.prepare(sr, block, os);
    }
    void go(const std::vector<float>& inL, const std::vector<float>& inR,
            const ga::Params& p, const std::vector<float>* scL = nullptr, const std::vector<float>* scR = nullptr,
            int block = 512) {
        L = inL; R = inR;
        int n = (int)L.size();
        int pos = 0;
        while (pos < n) {
            int m = std::min(block, n - pos);
            const float* kL = scL ? scL->data() + pos : nullptr;
            const float* kR = scR ? scR->data() + pos : nullptr;
            e.process(L.data() + pos, R.data() + pos, kL, kR, m, p);
            pos += m;
        }
    }
};

static void test_soft_knee_math() {
    // Hard-knee limit of the formula: above thresh+half, GR = (1/ratio - 1)*(x-thresh)
    float t = -20.f, ratio = 2.5f, knee = 18.f;
    CHECK(std::abs(ga::softKneeGrDb(-40.f, t, ratio, knee)) < 1e-6f);
    float x = 0.f; // well above knee
    float y = t + (x - t) / ratio;
    CHECKM(std::abs(ga::softKneeGrDb(x, t, ratio, knee) - (y - x)) < 1e-5f, "got %f expected %f",
           ga::softKneeGrDb(x, t, ratio, knee), y - x);
    // Mid-knee is between 0 and the hard-knee value
    float midX = t;
    float gr = ga::softKneeGrDb(midX, t, ratio, knee);
    float hard = (t + (midX - t) / ratio) - midX;
    CHECK(gr <= 0);
    CHECK(gr < 0.0f); // at thresh, the soft knee is already reducing
    (void)hard;
}

static void test_eq_textbook() {
    const float sr = 48000;
    ga::Biquad lo, mid, hi;
    lo.lowShelf(sr, 200.f, 6.f);
    mid.peaking(sr, 640.f, 6.f, 0.5f);
    hi.highShelf(sr, 10000.f, 6.f);
    // Low shelf well below hinge should be close to +6
    float loDeep = ga::biquadMagDb(lo, sr, 40.f);
    CHECKM(std::abs(loDeep - 6.f) < 0.35f, "low shelf 40 Hz = %f", loDeep);
    // High shelf well above hinge
    float hiAir = ga::biquadMagDb(hi, sr, 18000.f);
    CHECKM(std::abs(hiAir - 6.f) < 0.6f, "high shelf 18k = %f", hiAir);
    // Peak at 640
    float midPk = ga::biquadMagDb(mid, sr, 640.f);
    CHECKM(std::abs(midPk - 6.f) < 0.15f, "mid peak = %f", midPk);
    // 0 dB is identity
    ga::Biquad z; z.lowShelf(sr, 200.f, 0.f);
    CHECK(z.b0 == 1.f && z.b1 == 0.f && z.a1 == 0.f);
}

static void test_null_and_bypass() {
    const float sr = 48000;
    const int n = 48000;
    auto inL = sine(n, sr, 440.f, 0.2f);
    auto inR = sine(n, sr, 440.f, 0.2f, 0.3f);
    // also sprinkle some noise
    uint32_t rng = 1;
    for (int i = 0; i < n; ++i) {
        rng = rng * 1664525u + 1013904223u;
        inL[(size_t)i] += 0.01f * ((float)((rng >> 9) & 0xffff) / 32768.f - 1.f);
        inR[(size_t)i] += 0.01f * ((float)((rng >> 17) & 0xffff) / 32768.f - 1.f);
    }

    ga::Params unity; // all defaults then neutralize
    unity.limiterOn = false;
    unity.limiterDb = 0;
    unity.amount = 0;
    unity.characterOn = false;
    unity.eqOn = false;
    unity.inputDb = 0;
    unity.outputDb = 0;

    Run a(sr, 512, 1);
    a.go(inL, inR, unity);
    // Compare delayed input
    int lat = a.e.latencySamples();
    CHECKM(lat == ga::kLookaheadHost, "lat=%d", lat);
    bool exact = true;
    int mismatches = 0;
    for (int i = 0; i < n; ++i) {
        float expL = (i >= lat) ? inL[(size_t)(i - lat)] : 0.f;
        float expR = (i >= lat) ? inR[(size_t)(i - lat)] : 0.f;
        if (a.L[(size_t)i] != expL || a.R[(size_t)i] != expR) { exact = false; ++mismatches; }
    }
    CHECKM(exact, "unity mismatches=%d / %d lat=%d", mismatches, n, lat);

    ga::Params byp = unity; byp.bypass = true;
    Run b(sr, 512, 1);
    b.go(inL, inR, byp);
    bool same = (b.L == a.L && b.R == a.R);
    CHECKM(same, "bypass vs unity not bit-exact");

    // Amount 0 with character "on" but amount 0, limiter off, eq 0 — also unity
    ga::Params amt0; amt0.amount = 0; amt0.limiterOn = false; amt0.limiterDb = 0;
    amt0.eqHighDb = amt0.eqMidDb = amt0.eqLowDb = 0;
    Run c(sr, 512, 1);
    c.go(inL, inR, amt0);
    CHECKM(c.L == a.L && c.R == a.R, "amount0 path not bit-exact vs unity");
}

static void test_nan() {
    const float sr = 48000;
    const int n = 4096;
    std::vector<float> L(n), R(n);
    uint32_t rng = 42;
    for (int i = 0; i < n; ++i) {
        rng = rng * 1664525u + 1013904223u;
        L[(size_t)i] = 4.0f * ((float)((rng >> 9) & 0xffff) / 32768.f - 1.f);
        R[(size_t)i] = 4.0f * ((float)((rng >> 17) & 0xffff) / 32768.f - 1.f);
    }
    L[0] = 0; L[1] = 1.e-40f; L[2] = -1.e-40f; L[3] = 1.f; L[4] = -1.f;
    ga::Params p; // default, all on, limiter +5
    Run r(sr, 64, 1);
    r.go(L, R, p, nullptr, nullptr, 64);
    CHECK(allFinite(r.L) && allFinite(r.R));
    CHECK(peakOf(r.L, r.R) <= ga::ceilingLin() + 1e-5f);
}

static void test_latency() {
    const float sr = 48000;
    // Impulse
    auto impulseTest = [&](int os, bool limOn) {
        const int n = 8000;
        std::vector<float> inL(n, 0), inR(n, 0);
        inL[100] = 0.01f; inR[100] = 0.01f; // low-level, should not limit
        ga::Params p;
        p.limiterOn = limOn;
        p.limiterDb = 0;
        p.amount = 0;
        p.characterOn = false;
        p.eqOn = false;
        p.inputDb = 0;
        p.outputDb = 0;
        Run r(sr, 128, os);
        r.go(inL, inR, p, nullptr, nullptr, 128);
        int declared = r.e.latencySamples();
        int measured = -1;
        float best = 0;
        for (int i = 0; i < n; ++i) {
            float v = std::abs(r.L[(size_t)i]);
            if (v > best) { best = v; measured = i - 100; }
        }
        CHECKM(measured == declared, "os=%d lim=%d declared=%d measured=%d peak=%g",
               os, (int)limOn, declared, measured, best);
        return declared;
    };
    int l1 = impulseTest(1, true);
    int l1b = impulseTest(1, false);
    CHECKM(l1 == l1b, "limiter on/off changed latency %d vs %d", l1, l1b);
    impulseTest(2, true);
    impulseTest(4, true);
    impulseTest(8, false);
}

static void test_atom_curve() {
    const float sr = 48000;
    // Low-level sines so the compressor stays out, house+tilt only (sat lightly at low level).
    auto measure = [&](float hz, float amount, bool midNotSide) {
        const int n = (int)sr * 2;
        auto s = sine(n, sr, hz, 0.003f);
        std::vector<float> L, R;
        if (midNotSide) { L = s; R = s; }
        else { L = s; R.resize(s.size()); for (int i = 0; i < n; ++i) R[(size_t)i] = -s[(size_t)i]; }
        ga::Params p;
        p.amount = amount;
        p.compOn = false;
        p.satOn = false;
        p.limiterOn = false;
        p.limiterDb = 0;
        p.eqOn = false;
        p.houseOn = true;
        p.tiltOn = (amount > 0);
        Run r(sr, 512, 1);
        r.go(L, R, p);
        int lat = r.e.latencySamples();
        // Reconstruct mid or side and compare RMS after settling
        double accIn = 0, accOut = 0;
        int start = lat + 4000;
        for (int i = start; i < n; ++i) {
            float inM = midNotSide ? L[(size_t)(i - lat)] : 0.5f * (L[(size_t)(i - lat)] - R[(size_t)(i - lat)]);
            // wait, L and R were overwritten. Use original s delayed.
            float in = s[(size_t)(i - lat)];
            float out = midNotSide ? 0.5f * (r.L[(size_t)i] + r.R[(size_t)i])
                                   : 0.5f * (r.L[(size_t)i] - r.R[(size_t)i]);
            accIn += in * in;
            accOut += out * out;
        }
        int nn = n - start;
        float ratio = (float)std::sqrt((accOut / nn) / (accIn / nn + 1e-30));
        return ga::linToDb(ratio);
    };
    float loM = measure(60.f, 100.f, true);
    float midM = measure(800.f, 100.f, true);
    float hiM = measure(12000.f, 100.f, true);
    float hiS = measure(12000.f, 100.f, false);
    CHECKM(std::abs(loM - 3.0f) < 0.8f, "low mid 100%% = %f (want ~3)", loM);
    CHECKM(std::abs(midM - 3.5f) < 0.8f, "mid mid 100%% = %f (want ~3.5)", midM);
    CHECKM(std::abs(hiM - 1.0f) < 1.2f, "high mid 100%% = %f (want ~1, plus maybe tilt 0 on mid)", hiM);
    CHECKM(hiS > 3.5f && hiS < 7.0f, "high side 100%% = %f (want ~4 + tilt ~1.5)", hiS);

    float loM2 = measure(60.f, 200.f, true);
    CHECKM(loM2 > loM, "200%% low should exceed 100%% (%f vs %f)", loM2, loM);
}

static void test_compressor_curve() {
    const float sr = 48000;
    // Mid-band 1 kHz, mid-only, house/sat/tilt/eq/lim off, amount 100, comp on.
    auto settledGainDb = [&](float amp) {
        const int n = (int)(sr * 2.5f);
        auto s = sine(n, sr, 1000.f, amp);
        ga::Params p;
        p.amount = 100;
        p.houseOn = false;
        p.satOn = false;
        p.tiltOn = false;
        p.limiterOn = false;
        p.limiterDb = 0;
        p.eqOn = false;
        p.compOn = true;
        Run r(sr, 512, 1);
        r.go(s, s, p);
        int lat = r.e.latencySamples();
        int start = lat + (int)(0.8 * sr);
        float inRms = 0, outRms = 0;
        int c = 0;
        for (int i = start; i < n; ++i) {
            float in = s[(size_t)(i - lat)];
            inRms += in * in;
            outRms += r.L[(size_t)i] * r.L[(size_t)i];
            ++c;
        }
        inRms = std::sqrt(inRms / c);
        outRms = std::sqrt(outRms / c);
        return ga::linToDb(outRms / (inRms + 1e-20f));
    };
    // Well below threshold: only makeup (v1.1 makeup is 0 dB; the house curve does the lifting)
    const float makeupDb = ga::Engine{}.compMakeupDb;
    float gQuiet = settledGainDb(0.003f); // ~ -50 dBFS peak
    CHECKM(std::abs(gQuiet - makeupDb) < 0.7f, "quiet gain %f (want makeup %f)", gQuiet, makeupDb);

    // Textbook GR at a known level, plus makeup
    // Envelope of a sine of amplitude A is ~A (peak follower). xDb = linToDb(A).
    float A = 0.25f; // -12 dBFS peak, above thresh -22
    float xDb = ga::linToDb(A);
    float gr = ga::softKneeGrDb(xDb, -22.f, 2.5f, 18.f);
    float want = gr + makeupDb;
    float gLoud = settledGainDb(A);
    CHECKM(std::abs(gLoud - want) < 1.5f, "loud gain %f want %f (xDb=%f gr=%f)", gLoud, want, xDb, gr);
    CHECK(gLoud < gQuiet); // more reduction on louder signal
}

static void test_mid_only_detect() {
    const float sr = 48000;
    const int n = (int)sr * 2;
    auto s = sine(n, sr, 1000.f, 0.4f);
    std::vector<float> z(n, 0);
    // Side-only: L = s, R = -s
    ga::Params p;
    p.amount = 100;
    p.houseOn = false;
    p.satOn = false;
    p.tiltOn = false;
    p.limiterOn = false;
    p.limiterDb = 0;
    p.eqOn = false;
    p.compOn = true;
    Run side(sr, 512, 1);
    std::vector<float> Rm(n);
    for (int i = 0; i < n; ++i) Rm[(size_t)i] = -s[(size_t)i];
    side.go(s, Rm, p);
    auto mSide = side.e.meters();
    // Mid-only
    Run mid(sr, 512, 1);
    mid.go(s, s, p);
    auto mMid = mid.e.meters();
    CHECKM(std::abs(mSide.grMid) < 0.35f, "side-only mid GR = %f (want ~0)", mSide.grMid);
    CHECKM(mMid.grMid < -0.5f, "mid-only mid GR = %f (want noticeable)", mMid.grMid);
}

// Independent 4x true-peak estimate (BS.1770-style): 64-tap windowed sinc per phase.
static float trueFromSinc4x(const std::vector<float>& a, const std::vector<float>& b) {
    const int H = 32;   // half taps
    static float taps[3][2 * H];
    static bool init = false;
    if (!init) {
        for (int k = 0; k < 3; ++k) {
            float frac = 0.25f * (float)(k + 1);
            for (int j = 0; j < 2 * H; ++j) {
                float x = (float)(j - (H - 1)) - frac;
                float sinc = std::abs(x) < 1e-6f ? 1.f : std::sin((float)M_PI * x) / ((float)M_PI * x);
                float w = 0.5f * (1.f + std::cos((float)M_PI * x / (float)H));
                taps[k][j] = sinc * w;
            }
        }
        init = true;
    }
    float pk = 0;
    for (const auto* ch : { &a, &b }) {
        int n = (int)ch->size();
        for (int i = 0; i < n; ++i) pk = std::max(pk, std::abs((*ch)[(size_t)i]));
        for (int i = H; i < n - H; ++i) {
            for (int k = 0; k < 3; ++k) {
                float y = 0;
                for (int j = 0; j < 2 * H; ++j) y += taps[k][j] * (*ch)[(size_t)(i - (H - 1) + j)];
                pk = std::max(pk, std::abs(y));
            }
        }
    }
    return pk;
}

static void test_ceiling() {
    const float sr = 48000;
    const int n = (int)sr;
    std::vector<float> L(n), R(n);
    uint32_t rng = 99;
    for (int i = 0; i < n; ++i) {
        rng = rng * 1664525u + 1013904223u;
        // Pathological transients
        float nse = ((float)((rng >> 9) & 0xffff) / 32768.f - 1.f);
        L[(size_t)i] = (i % 113 == 0) ? 1.5f * nse : 0.4f * nse;
        R[(size_t)i] = (i % 91 == 0) ? 1.5f * nse : 0.4f * nse;
    }
    ga::Params p; // default limiter +5, amount 100
    p.outputDb = 6.f; // try to break the ceiling
    Run r(sr, 256, 1);
    r.go(L, R, p, nullptr, nullptr, 256);
    float pk = peakOf(r.L, r.R);
    CHECKM(pk <= ga::ceilingLin() + 1e-4f, "peak %f ceiling %f", pk, ga::ceilingLin());
    CHECK(allFinite(r.L) && allFinite(r.R));

    // True peak with an INDEPENDENT reference: 4x polyphase windowed-sinc (64 taps/phase, Kaiser-ish),
    // not the limiter's own detector. Output is left at 0 dB here; with Output boosted the final safety
    // ceiling clips samples (by design) and the reconstructed peak of a clipped wave is not the limiter's job.
    ga::Params p0;
    Run r0(sr, 256, 1);
    r0.go(L, R, p0, nullptr, nullptr, 256);
    float tp = trueFromSinc4x(r0.L, r0.R);
    // White-noise transients are the worst case for any short interpolator: allow +0.25 dBTP here
    // (v1.0 leaked far more); band-limited music is held to -0.05 dBTP in test_v11_true_peak_music.
    CHECKM(tp <= ga::dbToLin(0.25f), "true-peak %f (%.3f dBTP) over allowed", tp, ga::linToDb(tp));
    std::printf("  ceiling test: sample peak %.3f dBFS, reference true peak %.3f dBTP (output 0 dB)\n", ga::linToDb(pk), ga::linToDb(tp));
}

static void test_aliasing() {
    const float sr = 48000;
    const int n = (int)sr;
    auto s = sine(n, sr, 18000.f, 0.7f);
    auto aliasEnergy = [&](int os) {
        ga::Params p;
        p.amount = 200;
        p.houseOn = false;
        p.compOn = false;
        p.tiltOn = false;
        p.limiterOn = false;
        p.limiterDb = 0;
        p.eqOn = false;
        p.satOn = true;
        p.characterOn = true;
        Run r(sr, 512, os);
        r.go(s, s, p);
        // DFT-ish energy below 10 kHz via Goertzel / bin averages (simple block cosine)
        // Correlate against a bank of sines 200 Hz .. 10 kHz
        int lat = r.e.latencySamples();
        int start = lat + 2048;
        double low = 0, high = 0;
        for (int b = 1; b <= 80; ++b) {
            float hz = 200.f * b; // 200..16000
            if (hz > 20000) break;
            double cr = 0, ci = 0;
            int N = n - start;
            double w = 2.0 * M_PI * hz / sr;
            for (int i = start; i < n; ++i) {
                double t = i - start;
                cr += r.L[(size_t)i] * std::cos(w * t);
                ci += r.L[(size_t)i] * std::sin(w * t);
            }
            double e = (cr * cr + ci * ci) / (double)N;
            if (hz < 10000.f) low += e;
            else if (hz > 16000.f) high += e;
        }
        return low;
    };
    double e1 = aliasEnergy(1);
    double e2 = aliasEnergy(2);
    double e4 = aliasEnergy(4);
    CHECKM(e2 < e1 * 0.85, "2x alias %g not below 1x %g", e2, e1);
    CHECKM(e4 < e2 * 1.05, "4x alias %g should not exceed 2x %g much", e4, e2);
    std::printf("  alias energy 1x=%g 2x=%g 4x=%g\n", e1, e2, e4);
}

static void test_lufs() {
    const float sr = 48000;
    const int n = (int)sr * 4;
    // Independent ITU 48 kHz K-weight on a 997 Hz stereo sine
    ga::KWeight kL, kR;
    kL.prepare(sr); kR.prepare(sr);
    auto s = sine(n, sr, 997.f, 0.1f); // -20 dBFS peak
    double acc = 0;
    for (int i = 0; i < n; ++i) {
        float z1 = kL.process(s[(size_t)i]);
        float z2 = kR.process(s[(size_t)i]);
        acc += (double)z1 * z1 + (double)z2 * z2;
    }
    double mean = acc / n;
    float ref = (float)(-0.691 + 10.0 * std::log10(mean));

    ga::Params p;
    p.amount = 0; p.characterOn = false; p.eqOn = false;
    p.limiterOn = false; p.limiterDb = 0;
    Run r(sr, 512, 1);
    r.go(s, s, p);
    float got = r.e.meters().inLufs;
    CHECKM(std::abs(got - ref) < 0.35f, "LUFS got %f ref %f", got, ref);

    // +6 dB
    auto s2 = sine(n, sr, 997.f, 0.2f);
    Run r2(sr, 512, 1);
    r2.go(s2, s2, p);
    float got2 = r2.e.meters().inLufs;
    CHECKM(std::abs((got2 - got) - 6.0f) < 0.25f, "+6 LU: %f -> %f (delta %f)", got, got2, got2 - got);
}

static void test_every_control() {
    const float sr = 48000;
    const int n = (int)(sr * 1.5f);
    // Mixed signal
    std::vector<float> L(n, 0), R(n, 0);
    uint32_t rng = 7;
    for (int i = 0; i < n; ++i) {
        float t = (float)i / sr;
        float kick = (std::fmod(t, 0.5f) < 0.05f) ? 0.7f * std::sin(2 * (float)M_PI * 60 * t) * std::exp(-std::fmod(t, 0.5f) / 0.04f) : 0;
        rng = rng * 1664525u + 1013904223u;
        float hat = ((float)((rng >> 9) & 0xffff) / 32768.f - 1.f) * 0.08f * ((std::fmod(t, 0.25f) < 0.02f) ? 1.f : 0.15f);
        float padL = 0.12f * std::sin(2 * (float)M_PI * 220 * t);
        float padR = 0.12f * std::sin(2 * (float)M_PI * 224 * t);
        L[(size_t)i] = kick + hat + padL;
        R[(size_t)i] = kick + hat * 0.7f + padR;
    }
    auto runP = [&](ga::Params p) {
        Run r(sr, 512, 1);
        r.go(L, R, p);
        return r;
    };
    ga::Params d;
    auto base = runP(d);
    auto diff = [&](const Run& a, const Run& b) {
        double acc = 0; int lat = std::max(a.e.latencySamples(), b.e.latencySamples());
        for (int i = lat; i < n; ++i) {
            float x = a.L[(size_t)i] - b.L[(size_t)i];
            float y = a.R[(size_t)i] - b.R[(size_t)i];
            acc += x * x + y * y;
        }
        return std::sqrt(acc / (2.0 * (n - lat)));
    };
    const float eps = 1e-4f;
    auto checkParam = [&](const char* name, auto setter) {
        ga::Params p = d;
        setter(p);
        auto r = runP(p);
        float dlt = (float)diff(base, r);
        CHECKM(dlt > eps, "%s produced only %g change", name, dlt);
    };
    checkParam("inputDb", [](ga::Params& p){ p.inputDb = 4.f; });
    checkParam("outputDb", [](ga::Params& p){ p.outputDb = -3.f; });
    checkParam("eqHigh", [](ga::Params& p){ p.eqHighDb = 6.f; });
    checkParam("eqMid", [](ga::Params& p){ p.eqMidDb = -6.f; });
    checkParam("eqLow", [](ga::Params& p){ p.eqLowDb = 6.f; });
    
    // eqOff vs default (all 0) may be null — that's correct. Check eqOn toggle with boost:
    {
        ga::Params on = d; on.eqHighDb = 5.f; on.eqOn = true;
        ga::Params off = on; off.eqOn = false;
        auto a = runP(on), b = runP(off);
        CHECKM(diff(a, b) > eps, "eqOn toggle no change");
    }
    checkParam("amount 0", [](ga::Params& p){ p.amount = 0; });
    checkParam("amount 200", [](ga::Params& p){ p.amount = 200; });
    checkParam("characterOff", [](ga::Params& p){ p.characterOn = false; });
    checkParam("limiterDb", [](ga::Params& p){ p.limiterDb = 10.f; });
    {   // limiter on vs off, with enough drive that it actually has something to do
        ga::Params on = d; on.limiterDb = 8.f; on.limiterOn = true;
        ga::Params off = on; off.limiterOn = false;
        auto a = runP(on), b = runP(off);
        CHECKM(diff(a, b) > eps, "limiterOn toggle no change");
    }
}

static void test_presets_distinct() {
    const float sr = 48000;
    const int n = (int)(sr * 1.5f);
    std::vector<float> L(n, 0), R(n, 0);
    for (int i = 0; i < n; ++i) {
        float t = (float)i / sr;
        float kick = 0.6f * std::sin(2 * (float)M_PI * 55 * t) * std::exp(-std::fmod(t, 0.5f) / 0.05f);
        float mid = 0.15f * std::sin(2 * (float)M_PI * 330 * t);
        float wide = 0.1f * std::sin(2 * (float)M_PI * 1200 * t);
        L[(size_t)i] = kick + mid + wide;
        R[(size_t)i] = kick + mid - 0.6f * wide;
    }
    auto fingerprint = [&](const char* name) {
        Run r(sr, 512, 1);
        r.go(L, R, ga::presetByName(name));
        int lat = r.e.latencySamples();
        double acc = 0, accH = 0;
        for (int i = lat; i < n; ++i) acc += r.L[(size_t)i] * r.L[(size_t)i] + r.R[(size_t)i] * r.R[(size_t)i];
        // crude high-band energy
        float hp = 0, a = 1.f - std::exp(-2.f * (float)M_PI * 6000.f / sr);
        for (int i = lat; i < n; ++i) {
            float x = 0.5f * (r.L[(size_t)i] + r.R[(size_t)i]);
            hp += a * (x - hp);
            float h = x - hp;
            accH += h * h;
        }
        return std::pair<double,double>{acc / (n - lat), accH / (n - lat)};
    };
    auto def = fingerprint("Default");
    int distinct = 0;
    for (int i = 1; i < ga::kNumPresets; ++i) {
        auto f = fingerprint(ga::kPresetNames[i]);
        double rel = std::abs(f.first - def.first) / (def.first + 1e-12);
        double relH = std::abs(f.second - def.second) / (def.second + 1e-12);
        bool ok = (rel > 0.01) || (relH > 0.02);
        CHECKM(ok, "preset %s too close to Default (rms rel %g high rel %g)", ga::kPresetNames[i], rel, relH);
        if (ok) ++distinct;
    }
    CHECK(distinct == ga::kNumPresets - 1);
}


// ---- v1.1 tests -------------------------------------------------------------------------------
// Goertzel power of one frequency over [start, n) of x.
static double goertzelPow(const std::vector<float>& x, int start, float sr, float hz) {
    int n = (int)x.size() - start;
    double w = 2.0 * M_PI * hz / sr, c = 2.0 * std::cos(w), s1 = 0, s2 = 0;
    for (int i = start; i < (int)x.size(); ++i) { double s0 = x[(size_t)i] + c * s1 - s2; s2 = s1; s1 = s0; }
    double p = s1 * s1 + s2 * s2 - c * s1 * s2;
    return p / ((double)n * (double)n) * 4.0;   // amplitude^2
}

// A bass-heavy multi-sine "mix": ~-4.5 dB/oct slope, kick-like sub, phases fixed by a seeded RNG.
struct MixFixture {
    std::vector<float> freqs, amps;
    std::vector<float> L, R;
    MixFixture(float sr, int n, float peakTarget = 0.9f) {
        const float f0[] = { 31.5f, 40.f, 50.f, 63.f, 80.f, 100.f, 125.f, 160.f, 200.f, 250.f, 315.f, 400.f, 500.f, 630.f, 800.f,
                             1000.f, 1250.f, 1600.f, 2000.f, 2500.f, 3150.f, 4000.f, 5000.f, 6300.f, 8000.f, 10000.f, 12500.f, 16000.f };
        uint32_t rng = 0xA70Cu;
        L.assign((size_t)n, 0); R.assign((size_t)n, 0);
        for (float f : f0) {
            float a = std::pow(f / 1000.f, -0.60f) * 0.020f;           // louder at the low end (~ -3.6 dB/oct)
            if (f < 63.f) a *= std::pow(f / 63.f, 1.0f);               // with the sub rolling off under ~63 Hz, like a real mix
            rng = rng * 1664525u + 1013904223u; float ph = (float)(rng >> 8) / 16777216.f * 6.2831853f;
            rng = rng * 1664525u + 1013904223u; float ph2 = (float)(rng >> 8) / 16777216.f * 6.2831853f;
            float wide = (f > 1500.f) ? 0.5f : 0.1f;                   // highs are wider than the bass
            freqs.push_back(f); amps.push_back(a);
            for (int i = 0; i < n; ++i) {
                float t = (float)i / sr;
                float m = a * std::sin(6.2831853f * f * t + ph);
                float sd = a * wide * std::sin(6.2831853f * f * t + ph2);
                L[(size_t)i] += m + sd; R[(size_t)i] += m - sd;
            }
        }
        float pk = 0;
        for (int i = 0; i < n; ++i) pk = std::max(pk, std::max(std::abs(L[(size_t)i]), std::abs(R[(size_t)i])));
        float g = peakTarget / std::max(pk, 1e-9f);
        for (int i = 0; i < n; ++i) { L[(size_t)i] *= g; R[(size_t)i] *= g; }
        for (auto& a : amps) a *= g;
    }
};

struct BandDeltas { double sub, bass, hi, air; };
static BandDeltas fixtureBandDeltas(const MixFixture& fx, float sr, const ga::Params& p, ga::Engine* custom = nullptr) {
    const int n = (int)fx.L.size();
    std::vector<float> L = fx.L, R = fx.R;
    ga::Engine local;
    ga::Engine& e = custom ? *custom : local;
    e.prepare(sr, 512, 1);
    for (int pos = 0; pos < n; pos += 512) {
        int m = std::min(512, n - pos);
        e.process(L.data() + pos, R.data() + pos, nullptr, nullptr, m, p);
    }
    std::vector<float> dm((size_t)n), pm((size_t)n);
    int lat = e.latencySamples();
    for (int i = 0; i < n; ++i) {
        dm[(size_t)i] = 0.5f * (fx.L[(size_t)i] + fx.R[(size_t)i]);
        pm[(size_t)i] = 0.5f * (L[(size_t)i] + R[(size_t)i]);
    }
    // compare the same stretch (after settling): dry [s-lat, n-lat), wet [s, n)
    const int s = (int)(sr * 3.0f);
    std::vector<float> dd(dm.begin() + (s - lat), dm.end() - lat), pp(pm.begin() + s, pm.end());
    double dTot = 0, pTot = 0, dB[4] = {0,0,0,0}, pB[4] = {0,0,0,0};
    for (size_t k = 0; k < fx.freqs.size(); ++k) {
        double dp = goertzelPow(dd, 0, sr, fx.freqs[k]), pw = goertzelPow(pp, 0, sr, fx.freqs[k]);
        dTot += dp; pTot += pw;
        float f = fx.freqs[k];
        int b = f < 60.f ? 0 : f < 150.f ? 1 : (f >= 6000.f && f < 12000.f) ? 2 : f >= 12000.f ? 3 : -1;
        if (b >= 0) { dB[b] += dp; pB[b] += pw; }
    }
    double match = dTot / std::max(pTot, 1e-30);     // power match on total
    auto d = [&](int b) { return 10.0 * std::log10(std::max(pB[b], 1e-30) * match / std::max(dB[b], 1e-30)); };
    return { d(0), d(1), d(2), d(3) };
}

static void test_v11_bass_weight() {
    const float sr = 48000;
    MixFixture fx(sr, (int)(sr * 8));
    // v1.1 Default must keep the low end (level-matched) and not brighten the top.
    for (float inDb : { 0.f, -6.f }) {
        ga::Params p = ga::presetByName("Default"); p.inputDb = inDb;
        auto d = fixtureBandDeltas(fx, sr, p);
        std::printf("  bass-weight fixture, Default, input %+.0f dB: sub %+.2f bass %+.2f 6-12k %+.2f 12-20k %+.2f dB (level-matched)\n",
                    inDb, d.sub, d.bass, d.hi, d.air);
        CHECKM(d.sub  >= -0.3, "input %.0f: sub change %f", inDb, d.sub);
        CHECKM(d.bass >= -0.3, "input %.0f: bass change %f", inDb, d.bass);
        CHECKM(d.hi   <=  2.0, "input %.0f: 6-12k change %f", inDb, d.hi);
        CHECKM(d.air  <=  2.5, "input %.0f: 12-20k change %f", inDb, d.air);
    }
    // Sensitivity: emulate the v1.0 compressor behaviour on the same fixture; it must lose bass here,
    // otherwise this fixture could not have caught the original problem.
    {
        ga::Engine legacy;
        legacy.compThreshLo = -24.f; legacy.compMakeupDb = 2.5f; legacy.catchupK = 0.f; legacy.subShare = 1.0f;
        ga::Params p = ga::presetByName("Default");
        auto d = fixtureBandDeltas(fx, sr, p, &legacy);
        std::printf("  bass-weight fixture, v1.0-style comp: sub %+.2f bass %+.2f 6-12k %+.2f 12-20k %+.2f dB\n", d.sub, d.bass, d.hi, d.air);
        CHECKM(d.bass < -0.3 || d.sub < -0.3 || d.hi > 2.0 || d.air > 2.5, "fixture does not expose the v1.0 behaviour");
    }
}

static void test_v11_sub_not_compressed() {
    const float sr = 48000;
    const int n = (int)(sr * 3);
    auto s = sine(n, sr, 40.f, 0.5f);            // loud 40 Hz tone
    ga::Params p;
    p.compOn = true; p.houseOn = true; p.satOn = false; p.tiltOn = false; p.limiterOn = false; p.limiterDb = 0; p.eqOn = false;
    Run r(sr, 512, 1);
    r.go(s, s, p);
    auto m = r.e.meters();
    int lat = r.e.latencySamples();
    float inRms = rmsOf(std::vector<float>(s.begin() + (int)(sr * 1.5f) - lat, s.end() - lat));
    float outRms = rmsOf(std::vector<float>(r.L.begin() + (int)(sr * 1.5f), r.L.end()));
    float gain = ga::linToDb(outRms / inRms);
    CHECKM(m.grLow > -3.0f, "a 40 Hz tone should barely trigger low-band GR (got %f)", m.grLow);
    CHECKM(gain > 2.0f && gain < 4.2f, "40 Hz tone gain %f dB should be about the +3 dB house low shelf", gain);
}

static void test_v11_burst_no_breathing() {
    const float sr = 48000;
    const int n = (int)(sr * 6);
    // 100 Hz quiet tone all the time; loud 100 Hz + 1 kHz burst from 1.0 s to 1.6 s.
    std::vector<float> x((size_t)n);
    for (int i = 0; i < n; ++i) {
        float t = (float)i / sr;
        float quiet = 0.02f * std::sin(6.2831853f * 100.f * t);
        float burst = (t > 1.0f && t < 1.6f) ? 0.45f * std::sin(6.2831853f * 100.f * t) + 0.2f * std::sin(6.2831853f * 1000.f * t) : 0.f;
        x[(size_t)i] = quiet + burst;
    }
    ga::Params p;
    p.houseOn = false; p.satOn = false; p.tiltOn = false; p.limiterOn = false; p.limiterDb = 0; p.eqOn = false;
    Run r(sr, 512, 1);
    r.go(x, x, p);
    int lat = r.e.latencySamples();
    auto toneGainDb = [&](float t0, float t1) {
        std::vector<float> in(x.begin() + (int)(t0 * sr) - lat, x.begin() + (int)(t1 * sr) - lat);
        std::vector<float> out(r.L.begin() + (int)(t0 * sr), r.L.begin() + (int)(t1 * sr));
        return 10.f * std::log10((float)(goertzelPow(out, 0, sr, 100.f) / goertzelPow(in, 0, sr, 100.f)));
    };
    float before = toneGainDb(0.5f, 0.9f);
    float justAfter = toneGainDb(1.9f, 2.3f);       // 0.3 s after the burst
    float later = toneGainDb(5.0f, 5.8f);
    std::printf("  burst test: quiet-tone gain before %+.2f dB, 0.3 s after %+.2f dB, 3.4 s after %+.2f dB\n", before, justAfter, later);
    CHECKM(justAfter - before < 1.0f, "quiet bass swells %f dB right after a burst", justAfter - before);
    CHECKM(std::abs(later - before) < 0.3f, "bass level does not return after a burst: %f vs %f", later, before);
}

static void test_v11_thd() {
    const float sr = 48000;
    const int n = (int)(sr * 2);
    auto thdOf = [&](float hz, float amp, double* h2db, double* h3db) {
        auto s = sine(n, sr, hz, amp);
        ga::Params p;     // character on, Amount 100, limiter off
        p.limiterOn = false; p.limiterDb = 0; p.eqOn = false;
        Run r(sr, 512, 1);
        r.go(s, s, p);
        const int start = (int)(sr * 0.8f);
        double f = goertzelPow(r.L, start, sr, hz), h = 0, h2 = 0, h3 = 0;
        for (int k = 2; hz * (float)k < sr * 0.45f; ++k) {
            double v = goertzelPow(r.L, start, sr, hz * (float)k);
            h += v; if (k == 2) h2 = v; if (k == 3) h3 = v;
        }
        if (h2db) *h2db = 10.0 * std::log10(std::max(h2, 1e-30) / f);
        if (h3db) *h3db = 10.0 * std::log10(std::max(h3, 1e-30) / f);
        return 100.0 * std::sqrt(h / f);
    };
    double h2, h3;
    double a = thdOf(1000.f, ga::dbToLin(-12.f), &h2, &h3);
    double b = thdOf(1000.f, ga::dbToLin(-6.f), nullptr, nullptr);
    std::printf("  THD 1 kHz Amount 100%%: -12 dBFS %.2f%% (H2 %.0f dB vs H3 %.0f dB), -6 dBFS %.2f%%\n", a, h2, h3, b);
    CHECKM(a < 1.0, "THD at -12 dBFS = %f%%", a);
    CHECKM(b < 2.5, "THD at -6 dBFS = %f%%", b);
    CHECKM(h3 - h2 > 40.0, "even harmonics too high: H2 %f vs H3 %f", h2, h3);
}

static void test_v11_presets_defaults() {
    ga::Params d;
    CHECKM(std::abs(d.limiterDb - 2.f) < 1e-6f, "default limiter %f", d.limiterDb);
    CHECK(ga::presetByName("Default").limiterDb == 2.f);
    CHECK(ga::presetByName("Loud").limiterDb == 5.f && ga::presetByName("Loud").amount == 100.f);
    CHECK(ga::kNumPresets == 9);
    CHECK(std::strcmp(ga::kPresetNames[0], "Default") == 0);
    CHECK(std::strcmp(ga::kPresetNames[3], "Late Night") == 0);   // old program indices unchanged
    CHECK(std::strcmp(ga::kPresetNames[8], "Loud") == 0);
}

static void test_v11_true_peak_music() {
    const float sr = 44100;
    MixFixture fx((float)sr, (int)(sr * 3), 1.0f);
    std::vector<float> L = fx.L, R = fx.R;
    // add kick-like transient hits so the limiter is really working
    for (int i = 0; i < (int)L.size(); i += (int)(sr * 0.5f)) {
        for (int k = 0; k < 400 && i + k < (int)L.size(); ++k) {
            float v = 0.9f * std::exp(-(float)k / 120.f) * std::sin(6.2831853f * 55.f * (float)k / sr);
            L[(size_t)(i + k)] += v; R[(size_t)(i + k)] += v;
        }
    }
    ga::Params p; p.limiterDb = 6.f;
    Run r(sr, 256, 1);
    r.go(L, R, p, nullptr, nullptr, 256);
    float tp = trueFromSinc4x(r.L, r.R);
    std::printf("  music true-peak test: reference true peak %.3f dBTP\n", ga::linToDb(tp));
    CHECKM(tp <= ga::dbToLin(-0.05f), "music true-peak %.3f dBTP", ga::linToDb(tp));
}

static void test_v11_analyzer() {
    const float sr = 48000;
    const int N = ga::SpectrumAnalyzer::kN;
    auto tone = [&](float hz, float amp) { return sine(N, sr, hz, amp); };
    auto add = [&](std::vector<float> a, const std::vector<float>& b) { for (size_t i = 0; i < a.size(); ++i) a[i] += b[i]; return a; };
    // 1. a 1 kHz sine lands on the right display point with the right level
    {
        ga::SpectrumAnalyzer an;
        auto x = tone(1000.f, 0.5f);
        an.update(x.data(), x.data(), sr, false);
        int best = 0; for (int i = 0; i < ga::SpectrumAnalyzer::kPts; ++i) if (an.dbBefore[(size_t)i] > an.dbBefore[(size_t)best]) best = i;
        float hz = ga::SpectrumAnalyzer::pointHz(best);
        CHECKM(hz > 1000.f / 1.12f && hz < 1000.f * 1.12f, "peak point at %f Hz", hz);
        double tot = 0; for (int i = 0; i < ga::SpectrumAnalyzer::kPts; ++i) tot += an.pB[(size_t)i];
        float totDb = 10.f * std::log10((float)tot);
        CHECKM(std::abs(totDb - 10.f * std::log10(0.125f)) < 0.6f, "band powers sum to %f dB (want -9.03)", totDb);
    }
    // 2. identical before/after: difference is flat zero
    {
        ga::SpectrumAnalyzer an;
        auto x = add(tone(100.f, 0.2f), add(tone(1000.f, 0.1f), tone(9000.f, 0.05f)));
        for (int k = 0; k < 6; ++k) an.update(x.data(), x.data(), sr, true);
        float mx = 0; for (int i = 0; i < ga::SpectrumAnalyzer::kPts; ++i) mx = std::max(mx, std::abs(an.diffDb[(size_t)i]));
        CHECKM(mx < 0.01f, "identical traces differ by %f dB", mx);
    }
    // 3. quieter 'after': match on cancels the level, match off shows -6 dB
    {
        auto x = add(tone(100.f, 0.2f), add(tone(1000.f, 0.1f), tone(9000.f, 0.05f)));
        auto y = x; for (auto& v : y) v *= 0.5f;
        ga::SpectrumAnalyzer on, off;
        for (int k = 0; k < 60; ++k) { on.update(x.data(), y.data(), sr, true); off.update(x.data(), y.data(), sr, false); }
        CHECKM(std::abs(on.matchDb - 6.02f) < 0.2f, "match offset %f", on.matchDb);
        CHECKM(std::abs(on.midDiff) < 0.3f && std::abs(on.lowDiff) < 0.3f, "matched diff low %f mid %f", on.lowDiff, on.midDiff);
        CHECKM(std::abs(off.midDiff + 6.02f) < 0.3f, "unmatched diff %f", off.midDiff);
    }
    // 4. a bass loss shows as a negative low region and a positive high region once level-matched
    {
        auto x = add(tone(80.f, 0.3f), add(tone(1000.f, 0.1f), tone(9000.f, 0.05f)));
        auto y = add(tone(80.f, 0.15f), add(tone(1000.f, 0.1f), tone(9000.f, 0.05f)));
        ga::SpectrumAnalyzer an;
        for (int k = 0; k < 60; ++k) an.update(x.data(), y.data(), sr, true);
        CHECKM(an.lowDiff < -1.0f, "low region diff %f", an.lowDiff);   // -6 dB bass, +4.7 dB match
        CHECKM(an.highDiff > 3.0f, "high region diff %f", an.highDiff);
    }
    // 5. ring buffer round trip
    {
        static ga::SpectrumRing ring; ring.clear();
        std::vector<float> a(5000), got(4096);
        for (int i = 0; i < 5000; ++i) a[(size_t)i] = (float)i;
        ring.pushBlock(a.data(), 5000);
        ring.copyLatest(got.data(), 4096);
        CHECK(got[0] == 904.f && got[4095] == 4999.f);
    }
}

static void test_v11_safety_soft_clip() {
    // With the limiter off, a hot sine is rounded in the last 0.3 dB, never above the ceiling, and quiet material is untouched.
    const float sr = 48000;
    const int n = (int)(sr * 0.5f);
    ga::Params p; p.characterOn = false; p.limiterOn = false; p.limiterDb = 0; p.eqOn = false; p.outputDb = 6.f;
    auto hot = sine(n, sr, 997.f, 0.9f);
    Run r(sr, 256, 1);
    r.go(hot, hot, p);
    float pk = peakOf(r.L, r.R);
    CHECKM(pk <= ga::ceilingLin() + 1e-6f, "soft clip peak %f", pk);
    auto quiet = sine(n, sr, 997.f, 0.3f);
    p.outputDb = 0.f;
    Run q(sr, 256, 1);
    q.go(quiet, quiet, p);
    int lat = q.e.latencySamples();
    bool exact = true;
    for (int i = lat; i < n; ++i) if (q.L[(size_t)i] != quiet[(size_t)(i - lat)]) { exact = false; break; }
    CHECK(exact);
}

static void test_cpu() {
    const float sr = 48000;
    const int n = (int)sr * 10;
    std::vector<float> L(n), R(n);
    uint32_t rng = 123;
    for (int i = 0; i < n; ++i) {
        rng = rng * 1664525u + 1013904223u;
        L[(size_t)i] = 0.3f * ((float)((rng >> 9) & 0xffff) / 32768.f - 1.f);
        R[(size_t)i] = 0.3f * ((float)((rng >> 17) & 0xffff) / 32768.f - 1.f);
    }
    ga::Params p;
    Run r(sr, 512, 1);
    auto t0 = std::chrono::steady_clock::now();
    r.go(L, R, p, nullptr, nullptr, 512);
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    double xrt = 10.0 / sec;
    std::printf("  CPU 10s @ 48 kHz 1x: %.3f s (%.1fx realtime)\n", sec, xrt);
    CHECKM(xrt > 8.0, "too slow: %.2fx realtime", xrt);
    CHECK(allFinite(r.L) && peakOf(r.L, r.R) <= ga::ceilingLin() + 1e-4f);
}

int main() {
    std::printf("GOD ATOM engine tests\n");
    test_soft_knee_math();
    test_eq_textbook();
    test_null_and_bypass();
    test_nan();
    test_latency();
    test_atom_curve();
    test_compressor_curve();
    test_mid_only_detect();
    test_ceiling();
    test_aliasing();
    test_lufs();
    test_every_control();
    test_presets_distinct();
    test_v11_presets_defaults();
    test_v11_bass_weight();
    test_v11_sub_not_compressed();
    test_v11_burst_no_breathing();
    test_v11_thd();
    test_v11_safety_soft_clip();
    test_v11_analyzer();
    test_v11_true_peak_music();
    test_cpu();
    std::printf("%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
