// Render a WAV through the GOD ATOM engine with several settings (offline measurement tool).
// usage: measure_render <in.wav> <outdir> [config names...]
#include "Engine.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

struct Wav { int sr = 0, n = 0; std::vector<float> L, R; };
static uint32_t rd32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd16(const unsigned char* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static void wr32(std::ostream& o, uint32_t v) { unsigned char b[4] = {(unsigned char)v,(unsigned char)(v>>8),(unsigned char)(v>>16),(unsigned char)(v>>24)}; o.write((char*)b,4); }
static void wr16(std::ostream& o, uint16_t v) { unsigned char b[2] = {(unsigned char)v,(unsigned char)(v>>8)}; o.write((char*)b,2); }

static bool loadWav(const char* path, Wav& w) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::vector<unsigned char> buf((std::istreambuf_iterator<char>(f)), {});
    if (buf.size() < 44 || std::memcmp(buf.data(), "RIFF", 4) || std::memcmp(buf.data() + 8, "WAVE", 4)) return false;
    size_t i = 12; int fmt = 0, bits = 0, sr = 0, ch = 0; const unsigned char* data = nullptr; size_t bytes = 0;
    while (i + 8 <= buf.size()) {
        uint32_t sz = rd32(&buf[i + 4]); size_t st = i + 8;
        if (st + sz > buf.size()) { sz = (uint32_t)(buf.size() - st); }
        if (!std::memcmp(&buf[i], "fmt ", 4)) { fmt = rd16(&buf[st]); ch = rd16(&buf[st + 2]); sr = (int)rd32(&buf[st + 4]); bits = rd16(&buf[st + 14]); }
        else if (!std::memcmp(&buf[i], "data", 4)) { data = &buf[st]; bytes = sz; }
        i = st + sz + (sz & 1);
    }
    if (!data || ch < 1) return false;
    int frames = 0;
    if (fmt == 3 && bits == 32) {
        frames = (int)(bytes / (4 * ch)); w.L.resize(frames); w.R.resize(frames);
        const float* p = (const float*)data;
        for (int n = 0; n < frames; ++n) { w.L[n] = p[n * ch]; w.R[n] = ch > 1 ? p[n * ch + 1] : p[n * ch]; }
    } else if (fmt == 1 && bits == 16) {
        frames = (int)(bytes / (2 * ch)); w.L.resize(frames); w.R.resize(frames);
        const int16_t* p = (const int16_t*)data;
        for (int n = 0; n < frames; ++n) { w.L[n] = p[n * ch] / 32768.f; w.R[n] = ch > 1 ? p[n * ch + 1] / 32768.f : w.L[n]; }
    } else return false;
    w.sr = sr; w.n = frames; return true;
}
static void saveWav(const std::string& path, const Wav& w) {
    std::ofstream f(path, std::ios::binary);
    uint32_t db = (uint32_t)w.n * 8;
    f.write("RIFF", 4); wr32(f, 36 + db); f.write("WAVEfmt ", 8); wr32(f, 16); wr16(f, 3); wr16(f, 2);
    wr32(f, (uint32_t)w.sr); wr32(f, (uint32_t)w.sr * 8); wr16(f, 8); wr16(f, 32); f.write("data", 4); wr32(f, db);
    for (int i = 0; i < w.n; ++i) { float s[2] = {w.L[i], w.R[i]}; f.write((char*)s, 8); }
}

template <class F> static ga::Params mk(F fn) { ga::Params p; fn(p); return p; }

int main(int argc, char** argv) {
    if (argc < 3) { std::cerr << "usage: measure_render in.wav outdir [configs...]\n"; return 2; }
    Wav song;
    if (!loadWav(argv[1], song)) { std::cerr << "cannot load " << argv[1] << "\n"; return 1; }
    std::string outDir = argv[2];
    struct Cfg { const char* name; ga::Params p; };
    std::vector<Cfg> all = {
        {"dry_bypass", mk([](ga::Params& p) { p.bypass = true; })},
        {"default", ga::presetByName("Default")},
        {"indie", ga::presetByName("Indie")},
        {"loud", ga::presetByName("Loud")},
        {"late_night", ga::presetByName("Late Night")},
        {"default_in-6", mk([](ga::Params& p) { p.inputDb = -6; })},
        {"default_in-12", mk([](ga::Params& p) { p.inputDb = -12; })},
        {"char_only", mk([](ga::Params& p) { p.limiterOn = false; p.limiterDb = 0; })},
        {"house_only", mk([](ga::Params& p) { p.compOn = false; p.satOn = false; p.tiltOn = false; p.limiterOn = false; p.limiterDb = 0; })},
        {"comp_only", mk([](ga::Params& p) { p.houseOn = false; p.satOn = false; p.tiltOn = false; p.limiterOn = false; p.limiterDb = 0; })},
        {"sat_only", mk([](ga::Params& p) { p.houseOn = false; p.compOn = false; p.tiltOn = false; p.limiterOn = false; p.limiterDb = 0; })},
        {"lim_only", mk([](ga::Params& p) { p.characterOn = false; })},
    };
    std::vector<std::string> want;
    for (int i = 3; i < argc; ++i) want.push_back(argv[i]);
    std::ofstream csv(outDir + "/gr_meters.csv", std::ios::app);
    const int block = 512;
    for (auto& c : all) {
        if (!want.empty() && std::find(want.begin(), want.end(), c.name) == want.end()) continue;
        Wav io = song;
        ga::Engine e; e.prepare((float)io.sr, block, 1);
        // Optional tuning overrides (used only while tuning; not part of the plugin).
        if (const char* v = getenv("GA_K")) e.catchupK = (float)atof(v);
        if (const char* v = getenv("GA_MAX")) e.catchupMaxDb = (float)atof(v);
        if (const char* v = getenv("GA_GATE")) e.catchupGateDb = (float)atof(v);
        if (const char* v = getenv("GA_MAKEUP")) e.compMakeupDb = (float)atof(v);
        if (const char* v = getenv("GA_SUB")) e.subShare = (float)atof(v);
        if (const char* v = getenv("GA_THLO")) e.compThreshLo = (float)atof(v);
        std::vector<float> L(block), R(block);
        double sLo = 0, sMid = 0, sHi = 0, sLim = 0; int nb = 0;
        ga::Params cp = c.p;
        if (const char* v = getenv("GA_LIM")) { if (c.p.limiterOn && !c.p.bypass && std::string(c.name) == "default") cp.limiterDb = (float)atof(v); }
        for (int i = 0; i < io.n; i += block) {
            int n = std::min(block, io.n - i);
            for (int k = 0; k < n; ++k) { L[k] = io.L[i + k]; R[k] = io.R[i + k]; }
            e.process(L.data(), R.data(), nullptr, nullptr, n, cp);
            for (int k = 0; k < n; ++k) { io.L[i + k] = L[k]; io.R[i + k] = R[k]; }
            auto m = e.meters(); sLo += m.grLow; sMid += m.grMid; sHi += m.grHigh; sLim += 0.5 * (m.limGrL + m.limGrR); ++nb;
        }
        saveWav(outDir + "/" + c.name + ".wav", io);
        csv << c.name << "," << e.latencySamples() << "," << sLo / nb << "," << sMid / nb << "," << sHi / nb << "," << sLim / nb << "\n";
        std::cerr << c.name << " lat=" << e.latencySamples() << " meanGR lo/mid/hi " << sLo / nb << "/" << sMid / nb << "/" << sHi / nb << " lim " << sLim / nb << "\n";
    }
    return 0;
}
