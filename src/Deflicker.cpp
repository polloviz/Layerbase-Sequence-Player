#include "Deflicker.h"

#include <half.h>

#include <algorithm>
#include <cstring>

namespace flicker {

uint32_t FrameStamp(uint64_t size, uint64_t time)
{
    uint64_t h = 1469598103934665603ull;
    for (uint64_t v : { size, time })
        for (int i = 0; i < 8; ++i) { h ^= (v >> (i * 8)) & 0xff; h *= 1099511628211ull; }
    return uint32_t(h ^ (h >> 32));
}

void Quantize(Sample& s)
{
    auto q = [](float v) { return float(std::clamp(std::lround(v * 1024.0f), -32768l, 32767l)) / 1024.0f; };
    s.y = q(s.y); s.r = q(s.r); s.g = q(s.g); s.b = q(s.b);
    s.coverage = float(std::lround(std::clamp(s.coverage, 0.0f, 1.0f) * 255.0f)) / 255.0f;
}

// ---------------------------------------------------------------------------
// Measurement

namespace {

float SrgbToLinear(float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); }

const float* LinearLut8()
{
    static const std::vector<float> lut = [] { std::vector<float> l(256); for (int i = 0; i < 256; ++i) l[i] = SrgbToLinear(i / 255.0f); return l; }();
    return lut.data();
}
const float* LinearLut16()
{
    static const std::vector<float> lut = [] { std::vector<float> l(65536); for (int i = 0; i < 65536; ++i) l[i] = SrgbToLinear(i / 65535.0f); return l; }();
    return lut.data();
}

struct Cell { double acc[3]; int n, bad; };

// toLinear(value, channel) -> scene-linear float; isClip(code) tells a clipped integer code.
template <class T, class ToLinear, class ToAlpha, class Clipped>
void Reduce(const Image& s, int dw, int dh, bool alpha, ToLinear toLinear, ToAlpha toAlpha, Clipped clipped, Grid& out)
{
    const T* in = reinterpret_cast<const T*>(s.data.data());
    out.w = dw; out.h = dh;
    out.rgb.assign(size_t(dw) * dh * 3, 0.0f);
    out.skip.assign(size_t(dw) * dh, 0);
    for (int oy = 0; oy < dh; ++oy) {
        const int y0 = int(int64_t(oy) * s.height / dh), y1 = std::min(s.height, std::max(y0 + 1, int(int64_t(oy + 1) * s.height / dh)));
        const int sy = std::max(1, (y1 - y0 + 5) / 6);
        for (int ox = 0; ox < dw; ++ox) {
            const int x0 = int(int64_t(ox) * s.width / dw), x1 = std::min(s.width, std::max(x0 + 1, int(int64_t(ox + 1) * s.width / dw)));
            const int sx = std::max(1, (x1 - x0 + 5) / 6);
            Cell c{ { 0, 0, 0 }, 0, 0 };
            for (int y = y0; y < y1; y += sy) {
                const T* p = in + (size_t(y) * s.width + x0) * 4;
                for (int x = x0; x < x1; x += sx, p += 4 * sx) {
                    const float v[3] = { toLinear(p[0]), toLinear(p[1]), toLinear(p[2]) };
                    if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]) || clipped(p) || (alpha && toAlpha(p[3]) < 0.5f)) { ++c.bad; continue; }
                    for (int k = 0; k < 3; ++k) c.acc[k] += std::max(v[k], 0.0f);
                    ++c.n;
                }
            }
            const size_t cell = size_t(oy) * dw + ox;
            if (c.bad > 0 || c.n == 0) { out.skip[cell] = 1; continue; }
            for (int k = 0; k < 3; ++k) out.rgb[cell * 3 + k] = float(c.acc[k] / c.n);
        }
    }
}

float Luma(const float* c) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }

}  // namespace

void ReduceToGrid(const Image& img, int gridW, int gridH, Grid& out)
{
    out = Grid();
    if (img.width <= 0 || img.height <= 0 || img.data.empty()) return;
    gridW = std::clamp(gridW, 1, img.width);
    gridH = std::clamp(gridH, 1, img.height);
    const bool alpha = img.hasAlpha;
    switch (img.type) {
    case PixelType::U8: {
        const float* lut = LinearLut8();
        Reduce<uint8_t>(img, gridW, gridH, alpha, [lut](uint8_t v) { return lut[v]; }, [](uint8_t v) { return v / 255.0f; },
                        [](const uint8_t* p) { return p[0] == 255 || p[1] == 255 || p[2] == 255; }, out);
        break;
    }
    case PixelType::U16: {
        const float* lut = LinearLut16();
        Reduce<uint16_t>(img, gridW, gridH, alpha, [lut](uint16_t v) { return lut[v]; }, [](uint16_t v) { return v / 65535.0f; },
                         [](const uint16_t* p) { return p[0] == 65535 || p[1] == 65535 || p[2] == 65535; }, out);
        break;
    }
    case PixelType::F16:
        Reduce<half>(img, gridW, gridH, alpha, [](half v) { return float(v); }, [](half v) { return float(v); }, [](const half*) { return false; }, out);
        break;
    case PixelType::F32:
        Reduce<float>(img, gridW, gridH, alpha, [](float v) { return v; }, [](float v) { return v; }, [](const float*) { return false; }, out);
        break;
    }
}

Sample MeasureGrid(const Grid& g)
{
    Sample s;
    const size_t total = size_t(g.w) * g.h;
    if (total == 0 || g.rgb.size() != total * 3) return s;
    struct Item { float luma; uint32_t cell; };
    std::vector<Item> items;
    items.reserve(total);
    for (size_t i = 0; i < total; ++i) {
        if (g.skip[i]) continue;
        const float l = Luma(&g.rgb[i * 3]);
        if (l >= kBlackFloor) items.push_back({ l, uint32_t(i) });
    }
    s.coverage = float(items.size()) / float(total);
    if (items.empty()) return s;
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.luma < b.luma; });
    // The darkest and the brightest fifth are left out: the value follows the middle of the picture.
    size_t lo = items.size() / 5, hi = items.size() - items.size() / 5;
    if (hi <= lo) { lo = 0; hi = items.size(); }
    double sumY = 0, sumC[3] = { 0, 0, 0 };
    size_t nC[3] = { 0, 0, 0 };
    for (size_t i = lo; i < hi; ++i) {
        sumY += std::log2(items[i].luma);
        const float* c = &g.rgb[size_t(items[i].cell) * 3];
        for (int k = 0; k < 3; ++k)
            if (c[k] >= kBlackFloor) { sumC[k] += std::log2(c[k]); ++nC[k]; }
    }
    const double n = double(hi - lo);
    s.y = float(sumY / n);
    // A channel that is (nearly) absent from the picture cannot be measured: it follows the luminance.
    float* out[3] = { &s.r, &s.g, &s.b };
    for (int k = 0; k < 3; ++k) *out[k] = nC[k] * 4 >= size_t(n) ? float(sumC[k] / nC[k]) : s.y;
    return s;
}

Sample MeasureImage(const Image& img)
{
    Grid grid;
    ReduceToGrid(img, kGridW, kGridH, grid);
    return MeasureGrid(grid);
}

// ---------------------------------------------------------------------------
// Measurements

void Measurements::merge(const std::vector<Sample>& found, int first, int last)
{
    samples.erase(std::remove_if(samples.begin(), samples.end(), [&](const Sample& s) { return s.number >= first && s.number <= last; }), samples.end());
    samples.insert(samples.end(), found.begin(), found.end());
    std::sort(samples.begin(), samples.end(), [](const Sample& a, const Sample& b) { return a.number < b.number; });
}

const Sample* Measurements::find(int number) const
{
    const auto it = std::lower_bound(samples.begin(), samples.end(), number, [](const Sample& s, int n) { return s.number < n; });
    return it != samples.end() && it->number == number ? &*it : nullptr;
}

// ---------------------------------------------------------------------------
// Solving

namespace {

uint64_t Mix(uint64_t h, uint64_t v)
{
    for (int i = 0; i < 8; ++i) { h ^= (v >> (i * 8)) & 0xff; h *= 1099511628211ull; }
    return h;
}

// Robust local linear fit of v around each usable position of one shot. A position with fewer than three
// usable neighbours (itself included) is not smoothed (smoothed = 0) and keeps its own value.
void Reference(const std::vector<double>& v, const std::vector<char>& ok, int radius, std::vector<double>& ref, std::vector<char>& smoothed)
{
    const int n = int(v.size());
    ref = v;
    smoothed.assign(n, 0);
    std::vector<int> idx;
    std::vector<double> x, y, w, res, tmp;
    for (int i = 0; i < n; ++i) {
        if (!ok[i]) continue;
        idx.clear();
        for (int j = std::max(0, i - radius); j <= std::min(n - 1, i + radius); ++j)
            if (ok[j]) idx.push_back(j);
        const int m = int(idx.size());
        if (m < 3) continue;
        x.resize(m); y.resize(m); w.assign(m, 1.0);
        for (int k = 0; k < m; ++k) { x[k] = idx[k] - i; y[k] = v[idx[k]]; }
        double a = 0, b = 0;
        for (int iter = 0; iter < 4; ++iter) {
            double s0 = 0, s1 = 0, s2 = 0, t0 = 0, t1 = 0;
            for (int k = 0; k < m; ++k) { s0 += w[k]; s1 += w[k] * x[k]; s2 += w[k] * x[k] * x[k]; t0 += w[k] * y[k]; t1 += w[k] * x[k] * y[k]; }
            if (s0 < 1e-9) break;
            const double det = s0 * s2 - s1 * s1;
            if (m >= 5 && det > 1e-9 * s0 * s0) { b = (s0 * t1 - s1 * t0) / det; a = (t0 - b * s1) / s0; }
            else { b = 0; a = t0 / s0; }
            res.resize(m); tmp.resize(m);
            for (int k = 0; k < m; ++k) { res[k] = y[k] - (a + b * x[k]); tmp[k] = std::abs(res[k]); }
            std::nth_element(tmp.begin(), tmp.begin() + m / 2, tmp.end());
            const double scale = std::max(1.4826 * tmp[m / 2], 0.01);
            for (int k = 0; k < m; ++k) {
                const double u = res[k] / (4.685 * scale);
                w[k] = std::abs(u) < 1 ? (1 - u * u) * (1 - u * u) : 0.0;
            }
        }
        ref[i] = a;
        smoothed[i] = 1;
    }
}

}  // namespace

uint64_t HashSettings(const DeflickerSettings& s)
{
    uint64_t h = 1469598103934665603ull;
    uint32_t limit;
    std::memcpy(&limit, &s.maxStops, 4);
    h = Mix(h, uint64_t(s.window));
    h = Mix(h, uint64_t(s.strength));
    h = Mix(h, limit);
    h = Mix(h, s.perChannel ? 1 : 0);
    return h;
}

const Entry* GainTable::find(int number) const
{
    const auto it = std::lower_bound(entries.begin(), entries.end(), number, [](const Entry& e, int n) { return e.number < n; });
    return it != entries.end() && it->number == number ? &*it : nullptr;
}

uint64_t GainTable::hash() const
{
    uint64_t h = 1469598103934665603ull;
    for (const Entry& e : entries) {
        h = Mix(h, uint64_t(uint32_t(e.number)));
        for (float g : e.gain) { uint32_t b; std::memcpy(&b, &g, 4); h = Mix(h, b); }
    }
    return h;
}

GainTablePtr Solve(const std::vector<Sample>& samples, const DeflickerSettings& s, const cuts::SnapshotPtr& cutSnap)
{
    auto table = std::make_shared<GainTable>();
    const int n = int(samples.size());
    table->entries.resize(n);
    for (int i = 0; i < n; ++i) {
        Entry& e = table->entries[i];
        e.number = samples[i].number;
        e.measured = e.corrected = std::isfinite(samples[i].y) ? samples[i].y : 0.0f;
    }
    if (n == 0) return table;

    // The usual step of the numbering: a bigger jump is a gap.
    std::vector<int> diffs;
    for (int i = 1; i < n; ++i) if (samples[i].number > samples[i - 1].number) diffs.push_back(samples[i].number - samples[i - 1].number);
    int step = 1;
    if (!diffs.empty()) { std::nth_element(diffs.begin(), diffs.begin() + diffs.size() / 2, diffs.end()); step = std::max(1, diffs[diffs.size() / 2]); }

    const int radius = std::max(1, std::clamp(s.window, 3, 101) / 2);
    const double strength = std::clamp(s.strength, 0, 100) / 100.0;
    const double limit = std::max(0.0f, s.maxStops);
    const int channels = s.perChannel ? 3 : 1;

    auto breaks = [&](int i) { return samples[i].number - samples[i - 1].number != step || cuts::Differs(cutSnap, samples[i - 1].number, samples[i].number); };
    std::vector<double> v[3], ref[3];
    std::vector<char> ok, smoothed[3];
    int begin = 0;
    for (int i = 1; i <= n; ++i) {
        if (i < n && !breaks(i)) continue;
        const int len = i - begin;
        ok.assign(len, 0);
        for (int c = 0; c < channels; ++c) v[c].assign(len, 0.0);
        for (int k = 0; k < len; ++k) {
            const Sample& m = samples[begin + k];
            ok[k] = m.reliable();
            const float values[3] = { s.perChannel ? m.r : m.y, m.g, m.b };
            for (int c = 0; c < channels; ++c) v[c][k] = ok[k] ? values[c] : 0.0;
        }
        for (int c = 0; c < channels; ++c) Reference(v[c], ok, radius, ref[c], smoothed[c]);
        for (int k = 0; k < len; ++k) {
            Entry& e = table->entries[begin + k];
            if (!ok[k]) { e.state = Entry::State::Unreliable; ++table->unreliable; continue; }
            if (!smoothed[0][k]) { e.state = Entry::State::Alone; ++table->alone; continue; }
            double stops[3];
            for (int c = 0; c < 3; ++c) {
                const int src = channels == 1 ? 0 : c;
                stops[c] = std::clamp(strength * (ref[src][k] - v[src][k]), -limit, limit);
                e.gain[c] = float(std::exp2(stops[c]));
            }
            const double l = 0.2126 * e.gain[0] + 0.7152 * e.gain[1] + 0.0722 * e.gain[2];
            e.corrected = e.measured + float(std::log2(std::max(l, 1e-6)));
        }
        begin = i;
    }
    return table;
}

}  // namespace flicker
