// Unit tests of the motion estimation and of the motion blur (src/MotionFlow.*), plus the masked blend
// of the blur result. `MotionTests --bench` prints timings at 1080p and 4K instead.
#include "FilterMask.h"
#include "MotionFlow.h"

#include <windows.h>
#include <psapi.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace motion;

namespace {

int g_failed = 0;
void Check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_failed;
}

// Smooth multi-octave value noise, defined everywhere: shifted copies are exact sub-pixel translations.
struct Texture {
    std::vector<float> lattice[4];
    int n = 64;
    float scale[4] = { 3.0f, 7.0f, 15.0f, 31.0f };
    explicit Texture(unsigned seed)
    {
        std::mt19937 r(seed);
        std::uniform_real_distribution<float> u(0, 1);
        for (auto& l : lattice) {
            l.resize(n * n);
            for (float& v : l) v = u(r);
        }
    }
    static float Smooth(float t) { return t * t * (3 - 2 * t); }
    float operator()(float x, float y) const
    {
        float v = 0, amp = 0.5f;
        for (int o = 0; o < 4; ++o) {
            const float gx = x / scale[o] + 17.3f * o, gy = y / scale[o] + 5.1f * o;
            const int x0 = (int)std::floor(gx), y0 = (int)std::floor(gy);
            const float fx = Smooth(gx - x0), fy = Smooth(gy - y0);
            auto at = [&](int i, int j) { return lattice[o][((j % n + n) % n) * n + ((i % n + n) % n)]; };
            const float a = at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx, b = at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx;
            v += amp * (a * (1 - fy) + b * fy);
            amp *= 0.6f;
        }
        return v;   // about 0..1.2, linear light
    }
};

Plane Make(int w, int h, const std::function<float(int, int)>& linear)
{
    Plane p;
    p.w = w;
    p.h = h;
    p.v.resize(size_t(w) * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) p.v[size_t(y) * w + x] = AnalysisCurve(linear(x, y));
    return p;
}

// Mean endpoint error inside [m, w-m) x [m, h-m), against `truth(x, y)`.
double Epe(const Flow& f, int m, const std::function<void(int, int, float&, float&)>& truth, const std::function<bool(int, int)>& use = nullptr)
{
    double sum = 0;
    int n = 0;
    for (int y = m; y < f.h - m; ++y)
        for (int x = m; x < f.w - m; ++x) {
            if (use && !use(x, y)) continue;
            float tx, ty;
            truth(x, y, tx, ty);
            const float ex = f.uv[(size_t(y) * f.w + x) * 2] - tx, ey = f.uv[(size_t(y) * f.w + x) * 2 + 1] - ty;
            sum += std::sqrt(ex * ex + ey * ey);
            ++n;
        }
    return n ? sum / n : 1e9;
}

std::string Fmt(const char* f, double a, double b = 0, double c = 0)
{
    char s[256];
    std::snprintf(s, sizeof(s), f, a, b, c);
    return s;
}

void TestFlow()
{
    const int W = 256, H = 192;
    const Texture tex(7);
    // Static image: no motion.
    {
        const Plane a = Make(W, H, [&](int x, int y) { return tex(float(x), float(y)); });
        const Flow f = Estimate(a, a, Quality::Balanced);
        float worst = 0;
        for (float v : f.uv) worst = std::max(worst, std::abs(v));
        Check(f.w == W && f.h == H && worst < 0.04f, Fmt("static image gives zero flow (max %.3f px)", worst));
    }
    // Pure translation, sub-pixel to large.
    const float shifts[][2] = { { 0.3f, 0.0f }, { 0.0f, -0.45f }, { 1.7f, -0.6f }, { 5.0f, 3.0f }, { -12.5f, 7.25f }, { 24.0f, -10.0f } };
    for (const auto& s : shifts) {
        const Plane a = Make(W, H, [&](int x, int y) { return tex(float(x), float(y)); });
        const Plane b = Make(W, H, [&](int x, int y) { return tex(x - s[0], y - s[1]); });
        const Flow f = Estimate(a, b, Quality::Balanced);
        const int m = 8 + (int)std::ceil(std::max(std::abs(s[0]), std::abs(s[1])));
        const double e = Epe(f, m, [&](int, int, float& tx, float& ty) { tx = s[0]; ty = s[1]; });
        const double limit = std::hypot(s[0], s[1]) < 2 ? 0.08 : 0.2;
        Check(e < limit, Fmt("translation (%.2f, %.2f): mean endpoint error %.3f px", s[0], s[1], e));
    }
    // Brightness change between the frames (the light gets 30% stronger) with a translation.
    {
        const float s[2] = { 3.5f, -2.0f };
        const Plane a = Make(W, H, [&](int x, int y) { return tex(float(x), float(y)); });
        const Plane b = Make(W, H, [&](int x, int y) { return 1.3f * tex(x - s[0], y - s[1]); });
        const Flow f = Estimate(a, b, Quality::Balanced);
        const double e = Epe(f, 12, [&](int, int, float& tx, float& ty) { tx = s[0]; ty = s[1]; });
        Check(e < 0.25, Fmt("translation with a 30%% brightness change: mean endpoint error %.3f px", e));
    }
    // Two layers: the background moves right, a square in front moves left and down, covering
    // background on its left side and uncovering it on its right side.
    {
        const Texture fg(99);
        const float bg[2] = { 3.0f, 0.0f }, sq[2] = { -5.0f, 2.0f };
        const float x0 = 100, y0 = 60, size = 70;
        auto inside = [&](float x, float y, float ox, float oy) { return x >= x0 + ox && x < x0 + ox + size && y >= y0 + oy && y < y0 + oy + size; };
        auto frame = [&](float ox, float oy, float bx, float by) {
            return Make(W, H, [&, ox, oy, bx, by](int x, int y) {
                return inside(float(x), float(y), ox, oy) ? 0.4f + 1.5f * fg(x - ox, y - oy) : tex(x - bx, y - by);
            });
        };
        const Plane a = frame(0, 0, 0, 0), b = frame(sq[0], sq[1], bg[0], bg[1]);
        const Flow f = Estimate(a, b, Quality::Balanced), r = Estimate(b, a, Quality::Balanced);
        const std::vector<float> conf = Confidence(f, r);
        auto truth = [&](int x, int y, float& tx, float& ty) {
            const bool in = inside(float(x), float(y), 0, 0);
            tx = in ? sq[0] : bg[0];
            ty = in ? sq[1] : bg[1];
        };
        auto away = [&](int x, int y) {   // at least 8 px from the square's edges in both frames
            auto d = [&](float ox, float oy) {
                const float dx = std::max({ x0 + ox - x, x - (x0 + ox + size), 0.0f }), dy = std::max({ y0 + oy - y, y - (y0 + oy + size), 0.0f });
                const bool in = inside(float(x), float(y), ox, oy);
                const float out = std::hypot(dx, dy);
                const float edge = in ? std::min({ x - (x0 + ox), x0 + ox + size - x, y - (y0 + oy), y0 + oy + size - y }) : out;
                return edge;
            };
            return d(0, 0) > 8 && d(sq[0], sq[1]) > 8;
        };
        const double eIn = Epe(f, 12, truth, [&](int x, int y) { return away(x, y) && inside(float(x), float(y), 0, 0); });
        const double eOut = Epe(f, 12, truth, [&](int x, int y) { return away(x, y) && !inside(float(x), float(y), 0, 0); });
        Check(eIn < 0.25 && eOut < 0.25, Fmt("two layers: mean endpoint error %.3f px on the square, %.3f px on the background", eIn, eOut));
        // Occluded: background just left of the square, covered in the next frame (the square moves
        // left by 5 while the background moves right by 3).
        double occ = 0, open = 0;
        int no = 0, nf = 0;
        for (int y = (int)y0 + 10; y < (int)(y0 + size) - 10; ++y) {
            for (int x = (int)x0 - 6; x < (int)x0 - 2; ++x) { occ += conf[size_t(y) * W + x]; ++no; }
            for (int x = 20; x < 60; ++x) { open += conf[size_t(y) * W + x]; ++nf; }
        }
        occ /= no;
        open /= nf;
        Check(occ < 0.35 && open > 0.9, Fmt("confidence %.2f where the background gets covered, %.2f on open background", occ, open));
    }
    // Quantization and packing round trip.
    {
        Flow f;
        f.w = 3;
        f.h = 2;
        f.uv = { 0.01f, -0.02f, 1.2345f, -7.77f, 1023.0f, -2000.0f, 0, 0, 5.5f, 0.03125f, -0.015625f, 3 };
        Flow q = f;
        Quantize(q);
        Flow back;
        const bool ok = UnpackFlow(3, 2, PackFlow(f), back);
        Check(ok && back.uv == q.uv, "packed flows read back exactly as the quantized flow");
        float worst = 0;
        for (size_t i = 0; i < f.uv.size(); ++i)
            if (std::abs(f.uv[i]) < 1000) worst = std::max(worst, std::abs(q.uv[i] - f.uv[i]));
        Check(worst <= kFlowStep * 0.5f + 1e-6f, Fmt("quantization error at most half a step (%.4f px)", worst));
    }
}

struct Rgba {
    int w, h;
    std::vector<float> p;
    Rgba(int w_, int h_) : w(w_), h(h_), p(size_t(w_) * h_ * 4, 0.0f) {}
    float* at(int x, int y) { return &p[(size_t(y) * w + x) * 4]; }
    double sum(int c) const
    {
        double s = 0;
        for (size_t i = c; i < p.size(); i += 4) s += p[i];
        return s;
    }
};

void TestBlur()
{
    const int W = 64, H = 48;
    // A bright dot moving 16 px per frame to the right over a still black background.
    Rgba src(W, H);
    float* d = src.at(20, 24);
    d[0] = 100; d[1] = 50; d[2] = 25; d[3] = 1;
    std::vector<float> fwd(size_t(W) * H * 2, 0.0f);
    fwd[(size_t(24) * W + 20) * 2] = 16.0f;
    BlurMotion m;
    m.w = W;
    m.h = H;
    m.fwd = fwd.data();
    BlurParams p;   // 180 degrees, centered: from -1/4 to +1/4 of a frame
    Rgba out(W, H);
    BlurRgba(src.p.data(), W, H, m, p, out.p.data());
    int minX = W, maxX = -1, rows = 0;
    for (int y = 0; y < H; ++y) {
        bool any = false;
        for (int x = 0; x < W; ++x)
            if (out.at(x, y)[0] > 1e-4f) { minX = std::min(minX, x); maxX = std::max(maxX, x); any = true; }
        rows += any;
    }
    Check(minX >= 15 && minX <= 16 && maxX >= 24 && maxX <= 25 && rows == 1, Fmt("dot streak from x=%.0f to x=%.0f on %.0f row (expected 16..24, one row)", minX, maxX, rows));
    Check(std::abs(out.sum(0) - 100) < 0.01 && std::abs(out.sum(1) - 50) < 0.01 && std::abs(out.sum(3) - 1) < 1e-4,
          Fmt("energy kept in linear light: R %.4f of 100, alpha %.5f of 1", out.sum(0), out.sum(3)));
    float peak = 0;
    for (int x = 0; x < W; ++x) peak = std::max(peak, out.at(x, 24)[0]);
    Check(peak < 20, Fmt("the dot is spread, not kept in place (peak %.1f)", peak));
    // Premultiplied: color follows alpha everywhere.
    {
        Rgba a(W, H);
        for (int y = 20; y < 28; ++y)
            for (int x = 20; x < 28; ++x) { float* q = a.at(x, y); q[0] = q[1] = q[2] = 0.8f; q[3] = 1; }
        std::vector<float> v(size_t(W) * H * 2, 0.0f);
        for (int y = 20; y < 28; ++y)
            for (int x = 20; x < 28; ++x) { v[(size_t(y) * W + x) * 2] = 10; v[(size_t(y) * W + x) * 2 + 1] = -6; }
        BlurMotion mm = m;
        mm.fwd = v.data();
        Rgba o(W, H);
        BlurRgba(a.p.data(), W, H, mm, p, o.p.data());
        float worst = 0, partial = 0;
        for (int i = 0; i < W * H; ++i) {
            worst = std::max(worst, std::abs(o.p[i * 4] - 0.8f * o.p[i * 4 + 3]));
            if (o.p[i * 4 + 3] > 0.05f && o.p[i * 4 + 3] < 0.95f) ++partial;
        }
        Check(worst < 1e-5f && partial > 10 && std::abs(o.sum(3) - 64) < 1e-3,
              Fmt("premultiplied color stays proportional to alpha (worst %.2g), %.0f partly covered pixels, alpha sum %.4f of 64", worst, partial, o.sum(3)));
    }
    // Identity cases, bit-exact.
    {
        Rgba o(W, H);
        BlurParams q = p;
        q.open = q.close = 0;
        BlurRgba(src.p.data(), W, H, m, q, o.p.data());
        Check(std::memcmp(o.p.data(), src.p.data(), src.p.size() * 4) == 0, "shutter 0 gives the frame back unchanged");
        q = p;
        q.intensity = 0;
        BlurRgba(src.p.data(), W, H, m, q, o.p.data());
        Check(std::memcmp(o.p.data(), src.p.data(), src.p.size() * 4) == 0, "intensity 0 gives the frame back unchanged");
        Rgba noisy(W, H);
        std::mt19937 r(3);
        std::uniform_real_distribution<float> u(0, 5);
        for (float& v : noisy.p) v = u(r);
        std::vector<float> still(size_t(W) * H * 2, 0.0f);
        BlurMotion sm = m;
        sm.fwd = still.data();
        BlurRgba(noisy.p.data(), W, H, sm, p, o.p.data());
        Check(std::memcmp(o.p.data(), noisy.p.data(), noisy.p.size() * 4) == 0, "no motion gives the frame back unchanged");
        BlurMotion none = m;
        none.fwd = nullptr;
        BlurRgba(noisy.p.data(), W, H, none, p, o.p.data());
        Check(std::memcmp(o.p.data(), noisy.p.data(), noisy.p.size() * 4) == 0, "unknown motion gives the frame back unchanged");
        std::vector<float> zero(size_t(W) * H, 0.0f);
        BlurMotion distrust = m;
        distrust.confFwd = zero.data();
        BlurRgba(src.p.data(), W, H, distrust, p, o.p.data());
        Check(std::memcmp(o.p.data(), src.p.data(), src.p.size() * 4) == 0, "motion without confidence is not used");
    }
    // Maximum radius.
    {
        std::vector<float> v(size_t(W) * H * 2, 0.0f);
        v[(size_t(24) * W + 32) * 2] = 200.0f;   // 50 px each way at 180 degrees
        Rgba s(W, H);
        s.at(32, 24)[0] = 10;
        s.at(32, 24)[3] = 1;
        BlurMotion mm = m;
        mm.fwd = v.data();
        BlurParams q = p;
        q.maxRadius = 6;
        Rgba o(W, H);
        BlurRgba(s.p.data(), W, H, mm, q, o.p.data());
        int lo = W, hi = -1;
        for (int x = 0; x < W; ++x)
            if (o.at(x, 24)[0] > 1e-5f) { lo = std::min(lo, x); hi = std::max(hi, x); }
        Check(lo >= 25 && hi <= 39 && std::abs(o.sum(0) - 10) < 1e-3, Fmt("maximum radius 6 px honoured: streak %.0f..%.0f", lo, hi));
    }
    // Shutter phase: opening at the frame streaks forward only; one side known is mirrored.
    {
        BlurParams q = p;
        q.open = 0;
        q.close = 0.5f;
        Rgba o(W, H);
        BlurRgba(src.p.data(), W, H, m, q, o.p.data());
        int lo = W, hi = -1;
        for (int x = 0; x < W; ++x)
            if (o.at(x, 24)[0] > 1e-4f) { lo = std::min(lo, x); hi = std::max(hi, x); }
        Check(lo >= 19 && lo <= 20 && hi >= 27 && hi <= 29, Fmt("shutter opening at the frame streaks ahead: %.0f..%.0f", lo, hi));
        std::vector<float> back(fwd.size());
        for (size_t i = 0; i < fwd.size(); ++i) back[i] = -fwd[i];
        BlurMotion bm;
        bm.w = W;
        bm.h = H;
        bm.bwd = back.data();
        Rgba o2(W, H);
        BlurRgba(src.p.data(), W, H, bm, p, o2.p.data());
        BlurRgba(src.p.data(), W, H, m, p, o.p.data());
        Check(std::memcmp(o.p.data(), o2.p.data(), o.p.size() * 4) == 0, "backward vectors alone give the same streak, mirrored");
    }
    // An object moving over a textured still background: it covers the background along its
    // streak (no additive glow) and the background shows again where it left.
    {
        Rgba s(W, H);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) { float* q = s.at(x, y); q[0] = q[1] = q[2] = (x / 4 + y / 4) % 2 ? 0.2f : 0.1f; q[3] = 1; }
        std::vector<float> v(size_t(W) * H * 2, 0.0f);
        for (int y = 16; y < 32; ++y)
            for (int x = 24; x < 40; ++x) { float* q = s.at(x, y); q[0] = q[1] = q[2] = 4.0f; v[(size_t(y) * W + x) * 2] = 24; }
        BlurMotion mm = m;
        mm.fwd = v.data();
        Rgba o(W, H);
        BlurRgba(s.p.data(), W, H, mm, p, o.p.data());
        float maxOut = 0, minIn = 10;
        for (int y = 16; y < 32; ++y) {
            for (int x = 0; x < W; ++x) maxOut = std::max(maxOut, o.at(x, y)[0]);
            minIn = std::min(minIn, o.at(31, y)[0]);
        }
        const float edge = o.at(22, 24)[0];   // 2 px outside the leading... trailing edge: partly covered
        Check(maxOut <= 4.0f + 1e-4f && minIn > 3.99f && edge > 0.1f && edge < 4.0f,
              Fmt("opaque object over a background: max %.3f (no glow above 4), centre %.3f, trailing edge %.3f", maxOut, minIn, edge));
        float alphaWorst = 0;
        for (int i = 0; i < W * H; ++i) alphaWorst = std::max(alphaWorst, std::abs(o.p[i * 4 + 3] - 1.0f));
        Check(alphaWorst < 1e-4f, Fmt("an opaque frame stays opaque (alpha error %.2g)", alphaWorst));
    }
}

// The common filter mask: outside the mask the frame is untouched, inside the blurred alpha is used.
void TestMask()
{
    auto img = [](float rgb, float a) {
        auto i = std::make_shared<Image>();
        i->width = 4;
        i->height = 1;
        i->type = PixelType::F32;
        i->hasAlpha = true;
        i->data.resize(4 * 16);
        float* p = reinterpret_cast<float*>(i->data.data());
        for (int k = 0; k < 4; ++k) { p[k * 4] = p[k * 4 + 1] = p[k * 4 + 2] = rgb; p[k * 4 + 3] = a; }
        return i;
    };
    const ImagePtr in = img(1.0f, 1.0f), blurred = img(0.25f, 0.5f);
    auto cov = img(0, 1);
    float* c = reinterpret_cast<float*>(cov->data.data());
    for (int k = 0; k < 3; ++k) c[8 + k] = c[12 + k] = 1;   // right half selected
    const ImagePtr out = BlendFilterMask(in, blurred, cov, 4);
    const float* o = reinterpret_cast<const float*>(out->data.data());
    Check(std::memcmp(o, in->data.data(), 16) == 0 && o[15] == 0.5f && o[12] == 0.25f, "masked-out pixels are untouched; selected ones take the blurred color and alpha");
}

double Ms(std::chrono::steady_clock::time_point t) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }

void Bench()
{
    const Texture tex(11);
    std::printf("threads: %d\n", PoolThreads());
    for (int res = 0; res < 2; ++res) {
        const int W = res ? 3840 : 1920, H = res ? 2160 : 1080;
        Rgba a(W, H), b(W, H);
        const float s = res ? 12.0f : 6.0f;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const float v = tex(x * 0.5f, y * 0.5f), w = tex(x * 0.5f - s * 0.5f, y * 0.5f);
                float* p = a.at(x, y);
                p[0] = p[1] = p[2] = v; p[3] = 1;
                p = b.at(x, y);
                p[0] = p[1] = p[2] = w; p[3] = 1;
            }
        for (int q = 0; q < 3; ++q) {
            auto t = std::chrono::steady_clock::now();
            const Plane pa = AnalysisPlane(a.p.data(), W, H, (Quality)q), pb = AnalysisPlane(b.p.data(), W, H, (Quality)q);
            const double tPlane = Ms(t);
            t = std::chrono::steady_clock::now();
            const Flow f = Estimate(pa, pb, (Quality)q);
            const double tFlow = Ms(t);
            PROCESS_MEMORY_COUNTERS pmc{};
            GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc));
            std::printf("%dx%d quality %d: analysis %dx%d, two analysis images %.0f ms, one flow %.0f ms, peak working set %.0f MB\n", W, H, q,
                        pa.w, pa.h, tPlane, tFlow, pmc.PeakWorkingSetSize / 1048576.0);
            if (q == 1) {
                const Flow r = Estimate(pb, pa, (Quality)q);
                t = std::chrono::steady_clock::now();
                const std::vector<float> conf = Confidence(f, r);
                const double tConf = Ms(t);
                BlurMotion m;
                m.w = f.w;
                m.h = f.h;
                m.fwd = f.uv.data();
                m.confFwd = conf.data();
                std::vector<float> out(a.p.size());
                for (float shutter : { 180.0f, 360.0f }) {
                    BlurParams p;
                    p.open = -shutter / 720.0f;
                    p.close = shutter / 720.0f;
                    t = std::chrono::steady_clock::now();
                    BlurRgba(a.p.data(), W, H, m, p, out.data());
                    std::printf("  blur %.0f deg (motion %.0f px/frame): %.0f ms; confidence %.0f ms\n", shutter, s, Ms(t), tConf);
                }
            }
        }
    }
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc > 1 && std::strcmp(argv[1], "--bench") == 0) {
        Bench();
        return 0;
    }
    TestFlow();
    TestBlur();
    TestMask();
    std::printf(g_failed ? "FAILED %d\n" : "ALL PASSED\n", g_failed);
    return g_failed ? 1 : 0;
}
