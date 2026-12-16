#include "SceneCuts.h"

#include "ThumbCore.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cuts {

namespace {

// Encoding of the analysis: stored values for integer images; a fixed log-like curve for scene values
// (0 -> 0, 1 -> 0.8, 4 -> 1), so highlights above 1 still count and shadows are not crushed.
inline float Encode(float v, bool isFloat)
{
    if (!std::isfinite(v) || v < 0.0f) v = 0.0f;
    if (!isFloat) return std::min(v, 1.0f);
    return std::min(1.0f, std::log2(1.0f + 255.0f * v) * 0.1f);
}

inline uint8_t ToByte(float v) { return uint8_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

// Difference of two grids after removing the mean and the contrast of each (a change of exposure or
// a fade does not count; a flat dark scene is not turned into noise by the eps), minimized over
// small shifts of one grid against the other (a pan or a fast camera move is not a different picture).
// About 0 for the same picture, around 1 for unrelated ones.
template <int W, int H>
float ShiftTolerantDifference(const uint8_t* a, const uint8_t* b, int maxShiftX, int maxShiftY, float eps)
{
    float best = 1.5f;
    const float e = eps * 255.0f;
    for (int sy = -maxShiftY; sy <= maxShiftY; ++sy)
        for (int sx = -maxShiftX; sx <= maxShiftX; ++sx) {
            const int x0 = std::max(0, -sx), x1 = std::min(W, W - sx), y0 = std::max(0, -sy), y1 = std::min(H, H - sy);
            const int cw = x1 - x0, ch = y1 - y0;
            if (cw * 2 < W || ch * 2 < H) continue;
            float sa = 0, sb = 0;
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x) { sa += a[y * W + x]; sb += b[(y + sy) * W + x + sx]; }
            const float n = float(cw * ch), ma = sa / n, mb = sb / n;
            float da = 0, db = 0;
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x) {
                    da += std::fabs(a[y * W + x] - ma);
                    db += std::fabs(b[(y + sy) * W + x + sx] - mb);
                }
            const float ka = 1.0f / (da / n + e), kb = 1.0f / (db / n + e);
            float diff = 0;
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x) diff += std::fabs((a[y * W + x] - ma) * ka - (b[(y + sy) * W + x + sx] - mb) * kb);
            best = std::min(best, 0.7f * diff / n);
        }
    return best;
}

float L1Half(const float* a, const float* b, int n)
{
    float s = 0;
    for (int i = 0; i < n; ++i) s += std::fabs(a[i] - b[i]);
    return 0.5f * s;
}

// Tuning of the decision. The acceptance tests only get looser with the sensitivity, so a higher
// sensitivity finds a superset of the boundaries.
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float CutFloor(float s) { return Lerp(0.34f, 0.12f, s); }          // distance of a cut
inline float CutRatio(float s) { return Lerp(5.0f, 2.2f, s); }            // distance / the neighbourhood's usual one
inline float GradualFloor(float s) { return Lerp(0.36f, 0.16f, s); }      // distance across a fade
constexpr int kNeighbourhood = 6;      // frames each side that define "usual"
constexpr float kQuantile = 0.35f;     // of the neighbouring distances (low: rapid editing still stands out)
constexpr float kFlashRatio = 0.45f;   // frame before the flash vs the frame after it, relative to the jump
constexpr int kFlashMaxLen = 3;        // frames that count as a flash / cutaway
constexpr float kGradualStructure = 0.2f;    // a fade changes the picture, a light change does not
constexpr float kGradualStepRatio = 0.45f;   // no single step of a fade may carry more than this share of it

}  // namespace

Signature ComputeSignature(const float* rgba, int w, int h, bool isFloat)
{
    Signature s;
    if (!rgba || w <= 0 || h <= 0) return s;
    std::vector<float> Y(size_t(w) * h), Cb(Y.size()), Cr(Y.size());
    std::array<double, kLumaBins> lh{};
    std::array<double, kChromaBins * kChromaBins> ch{};
    for (size_t i = 0; i < Y.size(); ++i) {
        const float r = Encode(rgba[i * 4], isFloat), g = Encode(rgba[i * 4 + 1], isFloat), b = Encode(rgba[i * 4 + 2], isFloat);
        const float y = 0.2126f * r + 0.7152f * g + 0.0722f * b;
        Y[i] = y;
        Cb[i] = (b - y) * 0.5389f;
        Cr[i] = (r - y) * 0.6350f;
        lh[std::min(kLumaBins - 1, int(y * kLumaBins))] += 1.0;
        const int cbb = std::clamp(int((Cb[i] + 0.5f) * kChromaBins), 0, kChromaBins - 1);
        const int crb = std::clamp(int((Cr[i] + 0.5f) * kChromaBins), 0, kChromaBins - 1);
        ch[crb * kChromaBins + cbb] += 1.0;
    }
    const double inv = 1.0 / double(Y.size());
    for (int i = 0; i < kLumaBins; ++i) s.lumaHist[i] = float(lh[i] * inv);
    for (int i = 0; i < kChromaBins * kChromaBins; ++i) s.chromaHist[i] = float(ch[i] * inv);

    auto area = [&](const std::vector<float>& src, int gx, int gy, int GW, int GH) {
        const int x0 = int(int64_t(gx) * w / GW), x1 = std::min(w, std::max(x0 + 1, int(int64_t(gx + 1) * w / GW)));
        const int y0 = int(int64_t(gy) * h / GH), y1 = std::min(h, std::max(y0 + 1, int(int64_t(gy + 1) * h / GH)));
        double acc = 0;
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) acc += src[size_t(y) * w + x];
        return float(acc / (double(y1 - y0) * (x1 - x0)));
    };
    for (int gy = 0; gy < kGridH; ++gy)
        for (int gx = 0; gx < kGridW; ++gx) s.luma[gy * kGridW + gx] = ToByte(area(Y, gx, gy, kGridW, kGridH));
    for (int gy = 0; gy < kChromaH; ++gy)
        for (int gx = 0; gx < kChromaW; ++gx) {
            s.chroma[gy * kChromaW + gx] = ToByte(area(Cb, gx, gy, kChromaW, kChromaH) + 0.5f);
            s.chroma[kChromaW * kChromaH + gy * kChromaW + gx] = ToByte(area(Cr, gx, gy, kChromaW, kChromaH) + 0.5f);
        }
    s.valid = true;
    return s;
}

Signature ComputeSignature(const Image& img)
{
    if (!img.valid()) return Signature();
    std::vector<float> px;
    thumb::BoxToFloat(img, 64, 36, px);
    return ComputeSignature(px.data(), 64, 36, img.type == PixelType::F16 || img.type == PixelType::F32);
}

Distance Compare(const Signature& a, const Signature& b)
{
    Distance d;
    if (!a.valid || !b.valid) return d;
    const float dy = L1Half(a.lumaHist.data(), b.lumaHist.data(), kLumaBins);
    const float dc = L1Half(a.chromaHist.data(), b.chromaHist.data(), kChromaBins * kChromaBins);
    d.hist = 0.7f * dy + 0.3f * dc;
    const float sl = ShiftTolerantDifference<kGridW, kGridH>(a.luma.data(), b.luma.data(), 3, 2, 0.02f);
    const float sc = std::max(ShiftTolerantDifference<kChromaW, kChromaH>(a.chroma.data(), b.chroma.data(), 1, 1, 0.01f),
                              ShiftTolerantDifference<kChromaW, kChromaH>(a.chroma.data() + kChromaW * kChromaH,
                                                                          b.chroma.data() + kChromaW * kChromaH, 1, 1, 0.01f));
    d.structure = std::max(sl, 0.8f * sc);
    d.combined = std::sqrt(d.hist * (std::min(1.0f, d.structure) * 0.97f + 0.03f));
    return d;
}

// ---------------------------------------------------------------------------

namespace {

// The usual step between neighbouring numbers (a jump bigger than that is a gap).
int NumberStep(const std::vector<int>& numbers)
{
    std::vector<int> diffs;
    for (size_t i = 1; i < numbers.size(); ++i)
        if (numbers[i] > numbers[i - 1]) diffs.push_back(numbers[i] - numbers[i - 1]);
    if (diffs.empty()) return 1;
    std::nth_element(diffs.begin(), diffs.begin() + diffs.size() / 2, diffs.end());
    return std::max(1, diffs[diffs.size() / 2]);
}

struct Context {
    const std::vector<Signature>& sigs;
    const std::vector<int>& numbers;
    int step;
    int n() const { return (int)sigs.size(); }
    bool ok(int i) const { return i >= 0 && i < n() && sigs[i].valid; }
    // Frames a..b (a < b) are consecutive files.
    bool contiguous(int a, int b) const { return a >= 0 && b < n() && numbers[b] - numbers[a] == (b - a) * step; }
    bool pair(int a, int b) const { return ok(a) && ok(b) && contiguous(std::min(a, b), std::max(a, b)); }
};

}  // namespace

std::vector<float> NeighbourDistances(const std::vector<Signature>& sigs, const std::vector<int>& numbers)
{
    std::vector<float> d(sigs.size(), -1.0f);
    if (sigs.size() != numbers.size()) return d;
    const Context c{ sigs, numbers, NumberStep(numbers) };
    for (int i = 1; i < c.n(); ++i)
        if (c.pair(i - 1, i)) d[i] = Compare(sigs[i - 1], sigs[i]).combined;
    return d;
}

std::vector<Boundary> Detect(const std::vector<Signature>& sigs, const std::vector<int>& numbers, float sensitivity)
{
    std::vector<Boundary> out;
    if (sigs.size() != numbers.size() || sigs.size() < 2) return out;
    const float s = std::clamp(sensitivity, 0.0f, 1.0f);
    const Context c{ sigs, numbers, NumberStep(numbers) };
    const int n = c.n();

    // Numbering gaps: reported as they are, never analysed across.
    for (int i = 1; i < n; ++i)
        if (numbers[i] - numbers[i - 1] > c.step) {
            Boundary b;
            b.frame = numbers[i];
            b.kind = Kind::Gap;
            b.confidence = 1.0f;
            out.push_back(b);
        }

    const std::vector<float> d = NeighbourDistances(sigs, numbers);
    std::vector<float> all;
    for (float v : d) if (v >= 0) all.push_back(v);
    if (all.empty()) return out;
    auto quantile = [](std::vector<float>& v, float q) {
        const size_t k = std::min(v.size() - 1, size_t(q * float(v.size())));
        std::nth_element(v.begin(), v.begin() + k, v.end());
        return v[k];
    };
    const float globalRef = quantile(all, kQuantile);

    // Hard cuts: one big step that stands out from its neighbourhood and is not a flash.
    for (int i = 1; i < n; ++i) {
        if (d[i] < 0) continue;
        if (d[i] < CutFloor(s)) continue;
        if (i > 1 && d[i - 1] > d[i]) continue;                  // a bigger step right next to it is the one
        if (i + 1 < n && d[i + 1] >= 0 && d[i + 1] >= d[i] * 1.0001f) continue;
        std::vector<float> near;
        for (int j = std::max(1, i - kNeighbourhood); j <= std::min(n - 1, i + kNeighbourhood); ++j)
            if (j != i && d[j] >= 0) near.push_back(d[j]);
        float ref = near.size() >= 2 ? quantile(near, kQuantile) : globalRef;
        // The end of a fade or dissolve has raised steps on one side: not a cut among them.
        for (int side : { -1, 1 }) {
            std::vector<float> s3;
            for (int k = 1; k <= 3; ++k) {
                const int j = i + side * k;
                if (j >= 1 && j < n && d[j] >= 0) s3.push_back(d[j]);
            }
            if (s3.size() >= 2) ref = std::max(ref, quantile(s3, 0.5f));
        }
        const float ratio = d[i] / std::max(ref, 0.02f);
        if (ratio < CutRatio(s)) continue;
        // Flash or cutaway: the picture before it comes back within a few frames (in or out).
        bool flash = false;
        for (int k = 1; k <= kFlashMaxLen && !flash; ++k) {
            if (c.pair(i - 1, i + k) && Compare(sigs[i - 1], sigs[i + k]).combined < kFlashRatio * d[i]) flash = true;
            if (c.pair(i - 1 - k, i) && Compare(sigs[i - 1 - k], sigs[i]).combined < kFlashRatio * d[i]) flash = true;
        }
        if (flash) continue;
        Boundary b;
        b.frame = numbers[i];
        b.kind = Kind::Cut;
        const float a = std::clamp(d[i] / 0.6f, 0.0f, 1.0f), r = std::clamp((ratio - 1.0f) / 11.0f, 0.0f, 1.0f);
        b.confidence = std::clamp(std::sqrt(a * r), 0.0f, 1.0f);
        out.push_back(b);
    }

    // Fades and dissolves: far apart across a few frames, with no single big step inside. Low confidence.
    struct Peak { int i; float dist; };
    std::vector<Peak> peaks;
    for (int w : { 3, 8 }) {
        std::vector<float> D(n, -1.0f);
        for (int i = w; i + w < n; ++i) {
            if (!c.pair(i - w, i + w)) continue;
            float stepMax = 0;
            bool all2 = true;
            for (int j = i - w + 1; j <= i + w; ++j) {
                if (d[j] < 0) { all2 = false; break; }
                stepMax = std::max(stepMax, d[j]);
            }
            if (!all2) continue;
            const Distance wide = Compare(sigs[i - w], sigs[i + w]);
            if (wide.structure >= kGradualStructure && stepMax <= kGradualStepRatio * wide.combined) D[i] = wide.combined;
        }
        for (int i = w; i + w < n; ++i) {
            if (D[i] < GradualFloor(1.0f)) continue;
            bool peak = true;
            for (int j = std::max(0, i - w); j < std::min(n, i + w + 1) && peak; ++j)
                if (j != i && D[j] >= 0 && (j < i ? D[j] >= D[i] : D[j] > D[i])) peak = false;
            if (!peak) continue;
            // Where the steps are: the weighted middle of the raised steps around the peak.
            float base = 1e9f;
            for (int j = i - w + 1; j <= i + w; ++j) base = std::min(base, d[j]);
            double sum = 0, at = 0;
            for (int j = i - w + 1; j <= i + w; ++j) {
                const double wt = std::max(0.0f, d[j] - base - 0.01f);
                sum += wt;
                at += wt * j;
            }
            peaks.push_back({ sum > 0 ? int(std::lround(at / sum)) : i, D[i] });
        }
    }
    std::sort(peaks.begin(), peaks.end(), [](const Peak& a, const Peak& b) { return a.dist > b.dist || (a.dist == b.dist && a.i < b.i); });
    std::vector<Peak> kept;
    for (const Peak& p : peaks) {
        bool near = false;
        for (const Peak& q : kept) near = near || std::abs(q.i - p.i) <= 8;
        if (!near) kept.push_back(p);
    }
    for (const Peak& p : kept) {
        if (p.dist < GradualFloor(s)) continue;
        Boundary b;
        b.frame = numbers[p.i];
        b.kind = Kind::Gradual;
        b.confidence = std::clamp(p.dist / 0.8f, 0.0f, 1.0f) * 0.5f;
        out.push_back(b);
    }

    std::sort(out.begin(), out.end(), [](const Boundary& a, const Boundary& b) { return a.frame < b.frame || (a.frame == b.frame && a.kind > b.kind); });
    out.erase(std::unique(out.begin(), out.end(), [](const Boundary& a, const Boundary& b) { return a.frame == b.frame; }), out.end());
    return out;
}

// ---------------------------------------------------------------------------

Snapshot::Snapshot(std::vector<int> confirmedFrames) : m_frames(std::move(confirmedFrames))
{
    std::sort(m_frames.begin(), m_frames.end());
    m_frames.erase(std::unique(m_frames.begin(), m_frames.end()), m_frames.end());
    if (m_frames.empty()) return;
    uint64_t h = 1469598103934665603ull;
    for (int f : m_frames)
        for (int i = 0; i < 4; ++i) { h ^= (uint32_t(f) >> (i * 8)) & 0xff; h *= 1099511628211ull; }
    m_hash = h ? h : 1;
}

bool Snapshot::differs(int a, int b) const
{
    if (m_frames.empty() || a == b) return false;
    const int lo = std::min(a, b), hi = std::max(a, b);
    const auto it = std::upper_bound(m_frames.begin(), m_frames.end(), lo);
    return it != m_frames.end() && *it <= hi;
}

std::string Snapshot::key() const
{
    if (m_frames.empty()) return {};
    char buf[32];
    std::snprintf(buf, sizeof(buf), "cuts%016llx", (unsigned long long)m_hash);
    return buf;
}

// ---------------------------------------------------------------------------

namespace {
auto Lower(std::vector<Boundary>& v, int frame)
{
    return std::lower_bound(v.begin(), v.end(), frame, [](const Boundary& b, int f) { return b.frame < f; });
}
}  // namespace

const Boundary* Set::find(int frame) const
{
    const auto it = std::lower_bound(list.begin(), list.end(), frame, [](const Boundary& b, int f) { return b.frame < f; });
    return it != list.end() && it->frame == frame ? &*it : nullptr;
}

void Set::add(int frame)
{
    auto it = Lower(list, frame);
    if (it != list.end() && it->frame == frame) {
        it->state = State::Confirmed;
        if (it->origin == Origin::Manual) it->confidence = 1.0f;
        return;
    }
    Boundary b;
    b.frame = frame;
    b.origin = Origin::Manual;
    b.state = State::Confirmed;
    b.confidence = 1.0f;
    list.insert(it, b);
}

bool Set::remove(int frame)
{
    auto it = Lower(list, frame);
    if (it == list.end() || it->frame != frame) return false;
    list.erase(it);
    return true;
}

bool Set::setState(int frame, State s)
{
    auto it = Lower(list, frame);
    if (it == list.end() || it->frame != frame || it->state == s) return false;
    it->state = s;
    return true;
}

int Set::confirmAll()
{
    int n = 0;
    for (Boundary& b : list)
        if (b.state == State::Proposed && b.kind != Kind::Gradual) { b.state = State::Confirmed; ++n; }
    return n;
}

void Set::merge(const std::vector<Boundary>& found, int first, int last)
{
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Boundary& b) {
        return b.origin == Origin::Auto && b.state == State::Proposed && b.frame >= first && b.frame <= last;
    }), list.end());
    for (const Boundary& f : found) {
        auto it = Lower(list, f.frame);
        if (it != list.end() && it->frame == f.frame) continue;   // the user's decision there stays
        list.insert(it, f);
    }
}

SnapshotPtr Set::snapshot() const
{
    std::vector<int> frames;
    for (const Boundary& b : list)
        if (b.state == State::Confirmed) frames.push_back(b.frame);
    return std::make_shared<const Snapshot>(std::move(frames));
}

bool Set::step(int number, int direction, int& out) const
{
    if (direction > 0) {
        for (const Boundary& b : list)
            if (b.frame > number && b.state != State::Rejected) { out = b.frame; return true; }
    } else {
        for (auto it = list.rbegin(); it != list.rend(); ++it)
            if (it->frame < number && it->state != State::Rejected) { out = it->frame; return true; }
    }
    return false;
}

void Set::shotOf(int number, int fallbackFirst, int& first, int& nextStart) const
{
    first = fallbackFirst;
    nextStart = 0;
    for (const Boundary& b : list) {
        if (b.state == State::Rejected) continue;
        if (b.frame <= number) first = b.frame;
        else { nextStart = b.frame; break; }
    }
}

int Set::count(State s) const
{
    return (int)std::count_if(list.begin(), list.end(), [s](const Boundary& b) { return b.state == s; });
}

const char* KindName(Kind k) { return k == Kind::Cut ? "cut" : k == Kind::Gradual ? "gradual" : "gap"; }
const char* OriginName(Origin o) { return o == Origin::Auto ? "auto" : "manual"; }
const char* StateName(State s) { return s == State::Proposed ? "proposed" : s == State::Confirmed ? "confirmed" : "rejected"; }

}  // namespace cuts
