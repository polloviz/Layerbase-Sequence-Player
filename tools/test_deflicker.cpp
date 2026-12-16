// Unit tests of the Deflicker maths and its project data (src/Deflicker.*, src/DeflickerIO.*): measurements of generated
// pictures (exposure shifts exactly, outliers, clipped, non-finite and black areas ignored), the gains from synthetic
// series (random flicker removed, slow ramp and fade preserved, no smoothing across a confirmed boundary or a gap, strength
// and limit honoured, unreliable frames untouched) and the compact project section.
#include "Deflicker.h"
#include "DeflickerIO.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <numeric>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
#define CHECKM(c, ...) do { if (!(c)) { std::printf("FAIL line %d: %s  ", __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); ++g_fail; } } while (0)

using namespace flicker;

namespace {

uint32_t Hash(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
// About normal, mean 0, standard deviation 1 (sum of twelve uniforms).
double Noise(uint32_t seed, int k)
{
    double s = 0;
    for (int i = 0; i < 12; ++i) s += (Hash(seed * 7919u + uint32_t(k) * 104729u + uint32_t(i) * 31u) & 0xffff) / 65535.0;
    return s - 6.0;
}

Sample Make(int number, double stops)
{
    Sample s;
    s.number = number;
    s.y = s.r = s.g = s.b = float(stops);
    s.coverage = 0.9f;
    s.stamp = 1;
    return s;
}

using Fn = std::function<double(int i)>;
std::vector<Sample> Series(int n, const Fn& fn, int first = 1001)
{
    std::vector<Sample> v;
    for (int i = 0; i < n; ++i) v.push_back(Make(first + i, fn(i)));
    return v;
}

DeflickerSettings Settings(int window = 15, int strength = 100, float limit = 4.0f, bool channels = false)
{
    DeflickerSettings s;
    s.enabled = true; s.window = window; s.strength = strength; s.maxStops = limit; s.perChannel = channels;
    return s;
}

double StopsOf(const Entry& e) { return std::log2(double(e.gain[1])); }
double Std(const std::vector<double>& v)
{
    double m = std::accumulate(v.begin(), v.end(), 0.0) / v.size(), s = 0;
    for (double x : v) s += (x - m) * (x - m);
    return std::sqrt(s / v.size());
}

// ---- pictures ----
Image Picture(PixelType type, int w, int h, const std::function<void(int x, int y, float* rgba)>& fn)
{
    Image img;
    img.width = w; img.height = h; img.type = type;
    img.data.assign(size_t(w) * h * 4 * BytesPerChannel(type), 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float c[4] = { 0, 0, 0, 1 };
            fn(x, y, c);
            const size_t i = (size_t(y) * w + x) * 4;
            for (int k = 0; k < 4; ++k) {
                if (type == PixelType::F32) reinterpret_cast<float*>(img.data.data())[i + k] = c[k];
                else if (type == PixelType::U8) img.data[i + k] = uint8_t(std::clamp(c[k], 0.0f, 1.0f) * 255.0f + 0.5f);
                else if (type == PixelType::U16) reinterpret_cast<uint16_t*>(img.data.data())[i + k] = uint16_t(std::clamp(c[k], 0.0f, 1.0f) * 65535.0f + 0.5f);
            }
        }
    return img;
}

// A scene-linear picture with a gradient (so the mid-tones are not all the same), times 2^stops.
void Scene(int x, int y, float* c, double stops)
{
    const float u = x / 191.0f, v = y / 107.0f;
    const float g = float(std::exp2(stops));
    c[0] = (0.05f + 0.5f * u) * g; c[1] = (0.04f + 0.4f * v) * g; c[2] = (0.03f + 0.3f * (u + v) * 0.5f) * g;
}

}  // namespace

int main()
{
    // ---------------- measurement ----------------
    {
        auto at = [](double stops) { return Picture(PixelType::F32, 192, 108, [&](int x, int y, float* c) { Scene(x, y, c, stops); }); };
        const Sample a = MeasureImage(at(0)), b = MeasureImage(at(1.5)), c = MeasureImage(at(-2.25));
        CHECK(a.reliable() && a.coverage > 0.9f);
        CHECKM(std::abs((b.y - a.y) - 1.5f) < 0.01f, "luminance moved by %f", b.y - a.y);
        CHECKM(std::abs((c.y - a.y) + 2.25f) < 0.01f, "luminance moved by %f", c.y - a.y);
        CHECK(std::abs((b.r - a.r) - 1.5f) < 0.01f && std::abs((b.g - a.g) - 1.5f) < 0.01f && std::abs((b.b - a.b) - 1.5f) < 0.01f);
        // Half float and 16 bit take the same path as float: an exposure change of one stop shows as one stop.
        // Integer pictures are sRGB: a flat 8-bit mid grey reads as its linear value.
        const Image grey = Picture(PixelType::U8, 64, 36, [](int, int, float* c) { c[0] = c[1] = c[2] = 128.0f / 255.0f; });
        const Sample gs = MeasureImage(grey);
        CHECKM(std::abs(gs.y - std::log2(0.2158f)) < 0.01f, "8-bit grey measured %f", gs.y);

        // Outliers: fireflies (5% of the picture at 1000 times) and a clipped / dead area do not move the value.
        const Image dirty = Picture(PixelType::F32, 192, 108, [&](int x, int y, float* c) {
            Scene(x, y, c, 0);
            if (((x / 6) * 7 + (y / 6) * 13) % 20 == 0) { c[0] *= 1000; c[1] *= 1000; c[2] *= 1000; }   // fireflies (cells of 6 pixels)
        });
        const Sample d = MeasureImage(dirty);
        CHECKM(std::abs(d.y - a.y) < 0.15f, "outliers moved the value by %f", d.y - a.y);
        const Image holes = Picture(PixelType::F32, 192, 108, [&](int x, int y, float* c) {
            Scene(x, y, c, 0);
            if (x < 40) { c[0] = c[1] = c[2] = 0; }                                   // black
            else if (x > 150) { c[0] = NAN; c[1] = INFINITY; c[2] = 1; }              // non-finite
        });
        const Sample h = MeasureImage(holes);
        CHECK(h.reliable() && h.coverage < 0.8f && h.coverage > 0.5f);
        CHECKM(std::abs(h.y - a.y) < 0.35f, "black and non-finite areas moved the value by %f", h.y - a.y);
        const Image burnt = Picture(PixelType::U8, 64, 36, [](int x, int, float* c) { c[0] = c[1] = c[2] = x < 32 ? 1.0f : 0.5f; });
        const Sample bs = MeasureImage(burnt);
        CHECK(bs.coverage < 0.55f && std::abs(bs.y - std::log2(0.2140f)) < 0.05f);   // the clipped half is left out
        const Image black = Picture(PixelType::F32, 64, 36, [](int, int, float* c) { c[0] = c[1] = c[2] = 0; });
        CHECK(!MeasureImage(black).reliable());
        const Image allNan = Picture(PixelType::F32, 64, 36, [](int, int, float* c) { c[0] = NAN; c[1] = NAN; c[2] = NAN; });
        CHECK(!MeasureImage(allNan).reliable());
        const Image clear = Picture(PixelType::F32, 64, 36, [](int, int, float* c) { c[0] = c[1] = c[2] = 0.3f; c[3] = 0; });
        Image transparent = clear;
        transparent.hasAlpha = true;
        CHECK(!MeasureImage(transparent).reliable());
        // A smaller picture than the grid still measures.
        const Image tiny = Picture(PixelType::F32, 8, 4, [&](int x, int y, float* c) { Scene(x * 24, y * 27, c, 0); });
        CHECK(MeasureImage(tiny).reliable());
        // A colour that is absent follows the luminance instead of -infinity.
        const Image noBlue = Picture(PixelType::F32, 96, 54, [](int, int, float* c) { c[0] = 0.4f; c[1] = 0.3f; c[2] = 0; });
        const Sample nb = MeasureImage(noBlue);
        CHECK(std::isfinite(nb.b) && std::abs(nb.b - nb.y) < 1e-4f);
        CHECK(std::abs(nb.r - std::log2(0.4f)) < 0.01f);
    }

    // ---------------- gains ----------------
    {   // random flicker is removed
        const auto s = Series(120, [](int i) { return 0.25 * Noise(1, i); });
        const auto t = Solve(s, Settings(15), nullptr);
        CHECK(t && t->entries.size() == 120 && t->unreliable == 0 && t->alone == 0);
        std::vector<double> before, after;
        for (int i = 10; i < 110; ++i) { before.push_back(s[i].y); after.push_back(t->entries[i].corrected); }
        CHECKM(Std(after) < Std(before) * 0.35, "std %f -> %f", Std(before), Std(after));
        double mb = 0, ma = 0;
        for (double x : before) mb += x;
        for (double x : after) ma += x;
        CHECKM(std::abs((ma - mb) / before.size()) < 0.03, "the mean level moved by %f", (ma - mb) / before.size());
        CHECK(t->find(1050) && !t->find(999) && t->find(1050)->number == 1050);
        // A longer window removes more.
        const auto wide = Solve(s, Settings(41), nullptr);
        std::vector<double> after41;
        for (int i = 25; i < 95; ++i) after41.push_back(wide->entries[i].corrected);
        CHECK(Std(after41) < Std(after));
    }
    {   // a slow ramp and a fade are kept, with and without flicker on top
        const auto ramp = Series(80, [](int i) { return -0.04 * i; });
        const auto tr = Solve(ramp, Settings(15), nullptr);
        double worst = 0;
        for (const Entry& e : tr->entries) worst = std::max(worst, std::abs(StopsOf(e)));
        CHECKM(worst < 0.005, "a clean ramp was changed by %f stops", worst);
        const auto fade = Series(80, [](int i) { const double t = i / 79.0; return -3.0 * (0.5 - 0.5 * std::cos(t * 3.14159265)); });
        const auto tf = Solve(fade, Settings(9), nullptr);
        worst = 0;
        for (int i = 6; i < 74; ++i) worst = std::max(worst, std::abs(StopsOf(tf->entries[i])));
        CHECKM(worst < 0.05, "a clean fade was changed by %f stops", worst);
        const auto noisy = Series(100, [](int i) { return -0.04 * i + 0.2 * Noise(2, i); });
        const auto tn = Solve(noisy, Settings(15), nullptr);
        worst = 0;
        for (int i = 8; i < 92; ++i) worst = std::max(worst, std::abs(tn->entries[i].corrected - (-0.04 * i)));
        CHECKM(worst < 0.2, "the corrected ramp strays from the ramp by %f stops", worst);
    }
    {   // a step at a confirmed boundary is not smoothed; without the boundary it is
        const auto step = Series(60, [](int i) { return (i < 30 ? 0.0 : 1.5) + 0.03 * Noise(3, i); });
        const auto snap = std::make_shared<const cuts::Snapshot>(std::vector<int>{ 1031 });
        const auto cut = Solve(step, Settings(15), snap);
        double worstCut = 0, worstNone = 0;
        const auto none = Solve(step, Settings(15), nullptr);
        for (int i = 26; i < 34; ++i) { worstCut = std::max(worstCut, std::abs(StopsOf(cut->entries[i]))); worstNone = std::max(worstNone, std::abs(StopsOf(none->entries[i]))); }
        CHECKM(worstCut < 0.12, "a confirmed boundary was smoothed across: %f", worstCut);
        CHECKM(worstNone > 0.3, "without the boundary the step should be smoothed: %f", worstNone);
        // A boundary that is only proposed is not in a snapshot: the query is the one of the scene cuts.
        CHECK(!cuts::Differs(snap, 1031, 1040) && cuts::Differs(snap, 1030, 1031));
    }
    {   // a gap in the numbering is not crossed either
        std::vector<Sample> s;
        for (int i = 0; i < 60; ++i) s.push_back(Make(i < 30 ? 1001 + i : 1011 + i, (i < 30 ? 0.0 : 1.5) + 0.03 * Noise(4, i)));
        const auto t = Solve(s, Settings(15), nullptr);
        double worst = 0;
        for (int i = 26; i < 34; ++i) worst = std::max(worst, std::abs(StopsOf(t->entries[i])));
        CHECKM(worst < 0.12, "a numbering gap was smoothed across: %f", worst);
        // Numbers two apart are a sequence, not gaps.
        std::vector<Sample> every2;
        for (int i = 0; i < 60; ++i) every2.push_back(Make(1000 + 2 * i, 0.25 * Noise(5, i)));
        const auto t2 = Solve(every2, Settings(15), nullptr);
        std::vector<double> a, b;
        for (int i = 10; i < 50; ++i) { a.push_back(every2[i].y); b.push_back(t2->entries[i].corrected); }
        CHECK(Std(b) < Std(a) * 0.4);
    }
    {   // the limit and the strength
        auto spike = Series(41, [](int i) { return i == 20 ? 2.0 : 0.0; });
        const auto full = Solve(spike, Settings(15, 100, 4.0f), nullptr);
        CHECKM(std::abs(StopsOf(full->entries[20]) + 2.0) < 0.05, "the spike should be taken out: %f", StopsOf(full->entries[20]));
        const auto limited = Solve(spike, Settings(15, 100, 0.5f), nullptr);
        CHECKM(std::abs(StopsOf(limited->entries[20]) + 0.5) < 1e-5, "limited gain %f", StopsOf(limited->entries[20]));
        CHECK(std::abs(limited->entries[20].corrected - 1.5f) < 1e-4f);
        const auto half = Solve(spike, Settings(15, 50, 4.0f), nullptr);
        CHECKM(std::abs(StopsOf(half->entries[20]) - 0.5 * StopsOf(full->entries[20])) < 1e-4, "half strength %f", StopsOf(half->entries[20]));
        const auto off = Solve(spike, Settings(15, 0, 4.0f), nullptr);
        for (const Entry& e : off->entries) CHECK(e.gain[0] == 1.0f && e.gain[1] == 1.0f && e.gain[2] == 1.0f);
        const auto zero = Solve(spike, Settings(15, 100, 0.0f), nullptr);
        for (const Entry& e : zero->entries) CHECK(e.gain[1] == 1.0f);
        // The limit holds for every frame of noisy data.
        const auto noisy = Series(100, [](int i) { return 0.6 * Noise(6, i); });
        const auto tl = Solve(noisy, Settings(9, 100, 0.2f), nullptr);
        double biggest = 0;
        for (const Entry& e : tl->entries) biggest = std::max(biggest, std::abs(StopsOf(e)));
        CHECKM(biggest <= 0.2 + 1e-5, "limit exceeded: %f", biggest);
    }
    {   // frames that cannot be measured get no gain and do not move their neighbours
        auto s = Series(60, [](int i) { return 0.2 * Noise(7, i); });
        auto with = s;
        with[30].coverage = 0.01f;
        with[30].y = 9.0f;   // would pull the neighbours up if it were used
        const auto b = Solve(with, Settings(15), nullptr);
        CHECK(b->unreliable == 1 && b->entries[30].state == Entry::State::Unreliable);
        CHECK(b->entries[30].gain[0] == 1.0f && b->entries[30].gain[1] == 1.0f && b->entries[30].gain[2] == 1.0f);
        // The same neighbours with the frame simply unusable: the gains of the others equal those of a series where that frame was bad too.
        auto bad = s;
        bad[30].coverage = 0.0f;
        const auto c = Solve(bad, Settings(15), nullptr);
        for (int i = 0; i < 60; ++i) CHECK(b->entries[i].gain[1] == c->entries[i].gain[1]);
        // A shot of two frames, or an isolated one, cannot be smoothed: counted, not corrected.
        auto tiny = Series(2, [](int i) { return i ? 1.0 : 0.0; });
        const auto t = Solve(tiny, Settings(15), nullptr);
        CHECK(t->alone == 2 && t->entries[0].gain[1] == 1.0f && t->entries[1].gain[1] == 1.0f);
        CHECK(Solve({}, Settings(), nullptr)->empty());
    }
    {   // luminance only, or each channel
        std::vector<Sample> s;
        for (int i = 0; i < 80; ++i) {
            Sample m = Make(1001 + i, 0);
            const float wobble = float(0.3 * Noise(8, i));
            m.r = wobble; m.y = 0; m.g = 0; m.b = 0;   // only red flickers
            s.push_back(m);
        }
        const auto lum = Solve(s, Settings(15, 100, 4.0f, false), nullptr);
        const auto rgb = Solve(s, Settings(15, 100, 4.0f, true), nullptr);
        double lumMax = 0, redMax = 0, greenMax = 0;
        for (int i = 10; i < 70; ++i) { lumMax = std::max(lumMax, std::abs(StopsOf(lum->entries[i]))); redMax = std::max(redMax, std::abs(std::log2(double(rgb->entries[i].gain[0])))); greenMax = std::max(greenMax, std::abs(std::log2(double(rgb->entries[i].gain[1])))); }
        CHECK(lumMax < 1e-6);                   // luminance is steady: nothing to correct
        CHECK(redMax > 0.1 && greenMax < 1e-6); // the red gain moves, the green one stays
        CHECK(lum->entries[20].gain[0] == lum->entries[20].gain[2]);
    }
    {   // the same input gives the same table, and the hash follows the content
        const auto s = Series(50, [](int i) { return 0.2 * Noise(9, i); });
        const auto a = Solve(s, Settings(15), nullptr), b = Solve(s, Settings(15), nullptr), c = Solve(s, Settings(21), nullptr);
        CHECK(a->hash() == b->hash() && a->hash() != c->hash());
        CHECK(HashSettings(Settings(15)) != HashSettings(Settings(16)) && HashSettings(Settings(15, 100)) != HashSettings(Settings(15, 90)));
        DeflickerSettings bypassed = Settings(15);
        bypassed.bypass = true;
        CHECK(HashSettings(bypassed) == HashSettings(Settings(15)));   // before / after does not change the gains
    }
    {   // measurements: a new analysis replaces its own range only
        Measurements m;
        for (int i = 0; i < 10; ++i) m.samples.push_back(Make(1001 + i, 0));
        std::vector<Sample> again;
        for (int i = 3; i < 6; ++i) again.push_back(Make(1001 + i, 2));
        m.merge(again, 1004, 1006);
        CHECK(m.samples.size() == 10 && m.find(1005)->y == 2.0f && m.find(1003)->y == 0.0f && m.find(1007)->y == 0.0f && !m.find(1020));
        m.merge({ Make(2000, 1) }, 2000, 2000);
        CHECK(m.samples.size() == 11 && m.samples.back().number == 2000);
    }

    // ---------------- project data ----------------
    {
        Measurements m;
        m.layer = "beauty";
        for (int i = 0; i < 300; ++i) {
            Sample s = Make(i < 150 ? 1001 + i : 2001 + i, 0.4 * Noise(10, i) - 3.0);
            s.r = s.y + 0.1f; s.b = s.y - 0.2f; s.coverage = i % 40 == 0 ? 0.02f : 0.7f; s.stamp = Hash(uint32_t(i));
            Quantize(s);
            m.samples.push_back(s);
        }
        const YAML::Node n = ToYaml(m);
        const Measurements back = FromYaml(n);
        CHECK(back.layer == "beauty" && back.samples == m.samples);
        const auto a = Solve(m.samples, Settings(15), nullptr), b = Solve(back.samples, Settings(15), nullptr);
        CHECKM(a->hash() == b->hash(), "a reopened project must give the same gains");
        YAML::Emitter out;
        out << n;
        std::printf("deflicker section: %zu bytes for %zu frames\n", std::string(out.c_str()).size(), m.samples.size());
        // Compact: ranges for the numbers, a fixed record per frame.
        Measurements big;
        for (int i = 0; i < 10000; ++i) { Sample s = Make(1001 + i, 0.1 * i); s.stamp = Hash(uint32_t(i)); big.samples.push_back(s); }
        YAML::Emitter bigOut;
        bigOut << ToYaml(big);
        CHECKM(std::string(bigOut.c_str()).size() < 300 * 1000, "10000 frames take %zu bytes", std::string(bigOut.c_str()).size());
        // Invalid data is refused.
        auto bad = [&](const std::function<void(YAML::Node&)>& change) {
            YAML::Node x = ToYaml(m);
            change(x);
            try { FromYaml(x); return false; } catch (const std::exception&) { return true; }
        };
        CHECK(bad([](YAML::Node& x) { x["data"] = std::string("00"); }));
        CHECK(bad([](YAML::Node& x) { x["count"] = 301; }));
        CHECK(bad([](YAML::Node& x) { x["frames"] = std::string("1001-1100,2151-2300"); }));
        CHECK(bad([](YAML::Node& x) { x["frames"] = std::string("abc"); }));
        CHECK(bad([](YAML::Node& x) { x["version"] = 2; }));
        CHECK(bad([](YAML::Node& x) { std::string d = x["data"].as<std::string>(); d[5] = 'z'; x["data"] = d; }));
        CHECK(bad([](YAML::Node& x) { x["count"] = -4; }));
        CHECK(FromYaml(YAML::Node(YAML::NodeType::Map)).samples.empty());
    }

    std::printf(g_fail ? "FAILED: %d\n" : "all deflicker tests passed\n", g_fail);
    return g_fail ? 1 : 0;
}
