#include "MotionFlow.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#endif

namespace motion {

// ---------------------------------------------------------------------------
// Shared pool

namespace {

struct Job {
    std::function<void(int, int)> fn;
    int n = 0, grain = 1, chunks = 0;
    std::atomic<int> next{ 0 }, done{ 0 };
    std::mutex m;
    std::condition_variable cv;

    bool runOne()
    {
        const int c = next.fetch_add(1);
        if (c >= chunks) return false;
        const int b = c * grain, e = std::min(n, b + grain);
        fn(b, e);
        if (done.fetch_add(1) + 1 == chunks) {
            std::lock_guard l(m);
            cv.notify_all();
        }
        return true;
    }
};

class Pool {
public:
    static Pool& get()
    {
        static Pool* p = new Pool();   // never destroyed: workers may still sleep in it at exit
        return *p;
    }
    int threads() const { return (int)m_threads.size(); }
    void submit(const std::shared_ptr<Job>& j)
    {
        {
            std::lock_guard l(m_m);
            m_jobs.push_back(j);
        }
        m_cv.notify_all();
    }
    void retire(const std::shared_ptr<Job>& j)
    {
        std::lock_guard l(m_m);
        m_jobs.erase(std::remove(m_jobs.begin(), m_jobs.end(), j), m_jobs.end());
    }

private:
    Pool()
    {
        const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
        const unsigned n = std::max(1u, hw - 1);
        for (unsigned i = 0; i < n; ++i)
            m_threads.emplace_back([this] {
#ifdef _WIN32
                SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
                loop();
            });
        for (auto& t : m_threads) t.detach();
    }
    void loop()
    {
        for (;;) {
            std::shared_ptr<Job> j;
            {
                std::unique_lock l(m_m);
                m_cv.wait(l, [&] { return !m_jobs.empty(); });
                j = m_jobs.front();
                if (j->next.load() >= j->chunks) {   // exhausted: let the owner find it gone
                    m_jobs.pop_front();
                    continue;
                }
            }
            while (j->runOne()) {}
        }
    }
    std::mutex m_m;
    std::condition_variable m_cv;
    std::deque<std::shared_ptr<Job>> m_jobs;
    std::vector<std::thread> m_threads;
};

}  // namespace

int PoolThreads() { return Pool::get().threads() + 1; }

void ParallelFor(int n, int grain, const std::function<void(int, int)>& fn)
{
    if (n <= 0) return;
    grain = std::max(1, grain);
    const int chunks = (n + grain - 1) / grain;
    if (chunks <= 1) {
        fn(0, n);
        return;
    }
    auto job = std::make_shared<Job>();
    job->fn = fn;
    job->n = n;
    job->grain = grain;
    job->chunks = chunks;
    Pool& pool = Pool::get();
    pool.submit(job);
    while (job->runOne()) {}
    {
        std::unique_lock l(job->m);
        job->cv.wait(l, [&] { return job->done.load() >= job->chunks; });
    }
    pool.retire(job);
}

// ---------------------------------------------------------------------------
// Analysis image

int AnalysisMaxSide(Quality q) { return q == Quality::Fast ? 640 : q == Quality::High ? 1920 : 1024; }

int AnalysisFactor(int w, int h, Quality q)
{
    const int side = std::max(w, h), target = AnalysisMaxSide(q);
    return std::max(1, (side + target - 1) / target);
}

float AnalysisCurve(float y)
{
    // log2 with a toe at 1/256: one stop = 1/12; black 0, 1.0 about 0.67, 16.0 about 1.0.
    if (!(y > 0.0f)) y = 0.0f;
    return (std::log2(y + 1.0f / 256.0f) + 8.0f) / 12.0f;
}

Plane AnalysisPlane(const float* rgba, int w, int h, Quality q)
{
    Plane p;
    if (!rgba || w <= 0 || h <= 0) return p;
    const int k = AnalysisFactor(w, h, q);
    p.w = (w + k - 1) / k;
    p.h = (h + k - 1) / k;
    p.v.assign(size_t(p.w) * p.h, 0.0f);
    ParallelFor(p.h, 8, [&](int b, int e) {
        for (int y = b; y < e; ++y)
            for (int x = 0; x < p.w; ++x) {
                double sum = 0;
                int count = 0;
                for (int yy = y * k; yy < std::min(h, y * k + k); ++yy)
                    for (int xx = x * k; xx < std::min(w, x * k + k); ++xx) {
                        const float* px = rgba + (size_t(yy) * w + xx) * 4;
                        const float l = 0.2126f * px[0] + 0.7152f * px[1] + 0.0722f * px[2];
                        sum += std::isfinite(l) && l > 0 ? l : 0.0f;
                        ++count;
                    }
                p.v[size_t(y) * p.w + x] = AnalysisCurve(float(sum / std::max(1, count)));
            }
    });
    return p;
}

// ---------------------------------------------------------------------------
// Estimation: coarse-to-fine dense Lucas-Kanade with a brightness offset per window (light changes
// between frames), iterated with warping at each level, median-filtered between levels.

namespace {

struct Params {
    int radius, iterations;
};
Params ParamsFor(Quality q)
{
    switch (q) {
    case Quality::Fast: return { 2, 3 };
    case Quality::High: return { 4, 5 };
    default: return { 3, 4 };
    }
}

inline float At(const Plane& p, int x, int y)
{
    x = std::clamp(x, 0, p.w - 1);
    y = std::clamp(y, 0, p.h - 1);
    return p.v[size_t(y) * p.w + x];
}

inline float Bilinear(const float* v, int w, int h, int stride, int c, float x, float y)
{
    x = std::clamp(x, 0.0f, float(w - 1));
    y = std::clamp(y, 0.0f, float(h - 1));
    const int x0 = std::min(int(x), w - 1), y0 = std::min(int(y), h - 1);
    const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
    const float fx = x - x0, fy = y - y0;
    const float a = v[(size_t(y0) * w + x0) * stride + c], b = v[(size_t(y0) * w + x1) * stride + c];
    const float d = v[(size_t(y1) * w + x0) * stride + c], e = v[(size_t(y1) * w + x1) * stride + c];
    return (a * (1 - fx) + b * fx) * (1 - fy) + (d * (1 - fx) + e * fx) * fy;
}

// Catmull-Rom: sub-pixel warps keep fine texture better than bilinear.
float Bicubic(const Plane& p, float x, float y)
{
    x = std::clamp(x, 0.0f, float(p.w - 1));
    y = std::clamp(y, 0.0f, float(p.h - 1));
    const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    const float fx = x - x0, fy = y - y0;
    auto weights = [](float t, float w[4]) {
        const float t2 = t * t, t3 = t2 * t;
        w[0] = -0.5f * t3 + t2 - 0.5f * t;
        w[1] = 1.5f * t3 - 2.5f * t2 + 1.0f;
        w[2] = -1.5f * t3 + 2.0f * t2 + 0.5f * t;
        w[3] = 0.5f * t3 - 0.5f * t2;
    };
    float wx[4], wy[4];
    weights(fx, wx);
    weights(fy, wy);
    float s = 0;
    for (int j = 0; j < 4; ++j) {
        float r = 0;
        for (int i = 0; i < 4; ++i) r += wx[i] * At(p, x0 - 1 + i, y0 - 1 + j);
        s += wy[j] * r;
    }
    return s;
}

// Gaussian [1 4 6 4 1] / 16, then every other sample: pixel x of the result sits at 2x.
Plane Reduce(const Plane& p)
{
    Plane t, o;
    t.w = o.w = (p.w + 1) / 2;
    t.h = p.h;
    o.h = (p.h + 1) / 2;
    t.v.resize(size_t(t.w) * t.h);
    o.v.resize(size_t(o.w) * o.h);
    static const float k[5] = { 1 / 16.f, 4 / 16.f, 6 / 16.f, 4 / 16.f, 1 / 16.f };
    ParallelFor(t.h, 16, [&](int b, int e) {
        for (int y = b; y < e; ++y)
            for (int x = 0; x < t.w; ++x) {
                float s = 0;
                for (int i = -2; i <= 2; ++i) s += k[i + 2] * At(p, 2 * x + i, y);
                t.v[size_t(y) * t.w + x] = s;
            }
    });
    ParallelFor(o.h, 16, [&](int b, int e) {
        for (int y = b; y < e; ++y)
            for (int x = 0; x < o.w; ++x) {
                float s = 0;
                for (int i = -2; i <= 2; ++i) s += k[i + 2] * At(t, x, 2 * y + i);
                o.v[size_t(y) * o.w + x] = s;
            }
    });
    return o;
}

Flow Upsample(const Flow& f, int w, int h)
{
    Flow o;
    o.w = w;
    o.h = h;
    o.uv.resize(size_t(w) * h * 2);
    const float sx = float(w) / f.w, sy = float(h) / f.h;
    ParallelFor(h, 16, [&](int b, int e) {
        for (int y = b; y < e; ++y)
            for (int x = 0; x < w; ++x) {
                const float gx = x * 0.5f, gy = y * 0.5f;
                o.uv[(size_t(y) * w + x) * 2] = Bilinear(f.uv.data(), f.w, f.h, 2, 0, gx, gy) * sx;
                o.uv[(size_t(y) * w + x) * 2 + 1] = Bilinear(f.uv.data(), f.w, f.h, 2, 1, gx, gy) * sy;
            }
    });
    return o;
}

inline float Median9(float* v)
{
    std::nth_element(v, v + 4, v + 9);
    return v[4];
}

void MedianFilter(Flow& f)
{
    std::vector<float> out(f.uv.size());
    ParallelFor(f.h, 16, [&](int b, int e) {
        float u[9], v[9];
        for (int y = b; y < e; ++y)
            for (int x = 0; x < f.w; ++x) {
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int xx = std::clamp(x + dx, 0, f.w - 1), yy = std::clamp(y + dy, 0, f.h - 1);
                        u[n] = f.uv[(size_t(yy) * f.w + xx) * 2];
                        v[n] = f.uv[(size_t(yy) * f.w + xx) * 2 + 1];
                        ++n;
                    }
                out[(size_t(y) * f.w + x) * 2] = Median9(u);
                out[(size_t(y) * f.w + x) * 2 + 1] = Median9(v);
            }
    });
    f.uv.swap(out);
}

constexpr int kTerms = 9;   // Sxx Sxy Syy Sx Sy Sn Sxt Syt St

void Refine(const Plane& I0, const Plane& I1, Flow& f, int radius)
{
    const int w = I0.w, h = I0.h;
    const size_t n = size_t(w) * h;
    Plane warped;
    warped.w = w;
    warped.h = h;
    warped.v.resize(n);
    std::vector<uint8_t> valid(n);
    ParallelFor(h, 16, [&](int b, int e) {
        for (int y = b; y < e; ++y)
            for (int x = 0; x < w; ++x) {
                const size_t i = size_t(y) * w + x;
                const float sx = x + f.uv[i * 2], sy = y + f.uv[i * 2 + 1];
                valid[i] = sx >= -0.01f && sy >= -0.01f && sx <= w - 0.99f && sy <= h - 0.99f;
                warped.v[i] = Bicubic(I1, sx, sy);
            }
    });
    // Products, summed along rows over the window.
    std::vector<float> rows(n * kTerms);
    ParallelFor(h, 8, [&](int b, int e) {
        std::vector<float> prod(size_t(w) * kTerms);
        for (int y = b; y < e; ++y) {
            for (int x = 0; x < w; ++x) {
                float* p = &prod[size_t(x) * kTerms];
                const size_t i = size_t(y) * w + x;
                if (!valid[i]) {
                    std::fill(p, p + kTerms, 0.0f);
                    continue;
                }
                const float ix = 0.25f * (At(I0, x + 1, y) - At(I0, x - 1, y) + At(warped, x + 1, y) - At(warped, x - 1, y));
                const float iy = 0.25f * (At(I0, x, y + 1) - At(I0, x, y - 1) + At(warped, x, y + 1) - At(warped, x, y - 1));
                const float it = warped.v[i] - I0.v[i];
                p[0] = ix * ix; p[1] = ix * iy; p[2] = iy * iy; p[3] = ix; p[4] = iy; p[5] = 1.0f;
                p[6] = ix * it; p[7] = iy * it; p[8] = it;
            }
            float* out = &rows[size_t(y) * w * kTerms];
            // Plain sums over the window (radius <= 4): the same in any order of rows.
            for (int x = 0; x < w; ++x)
                for (int t = 0; t < kTerms; ++t) {
                    float acc = 0;
                    for (int d = std::max(-radius, -x); d <= std::min(radius, w - 1 - x); ++d) acc += prod[size_t(x + d) * kTerms + t];
                    out[size_t(x) * kTerms + t] = acc;
                }
        }
    });
    // Column sums and the 3x3 solve per pixel: [du dv b] with a small damping towards no update.
    std::vector<float> next(f.uv.size());
    ParallelFor(h, 8, [&](int b, int e) {
        float S[kTerms];
        for (int y = b; y < e; ++y)
            for (int x = 0; x < w; ++x) {
                std::fill(S, S + kTerms, 0.0f);
                for (int d = -radius; d <= radius; ++d) {
                    const int yy = y + d;
                    if (yy < 0 || yy >= h) continue;
                    const float* r = &rows[(size_t(yy) * w + x) * kTerms];
                    for (int t = 0; t < kTerms; ++t) S[t] += r[t];
                }
                const size_t i = size_t(y) * w + x;
                float du = 0, dv = 0;
                if (S[5] >= 3.0f) {
                    const double lam = S[5] * 2e-7 + 1e-12;
                    const double a = S[0] + lam, bb = S[1], c = S[2] + lam, d = S[3], ee = S[4], ff = S[5];
                    const double r0 = -S[6], r1 = -S[7], r2 = -S[8];
                    // Cramer on the symmetric system [[a b d][b c e][d e f]].
                    const double c00 = c * ff - ee * ee, c01 = d * ee - bb * ff, c02 = bb * ee - c * d;
                    const double det = a * c00 + bb * c01 + d * c02;
                    if (std::abs(det) > 1e-30) {
                        const double c11 = a * ff - d * d, c12 = bb * d - a * ee;
                        du = float((c00 * r0 + c01 * r1 + c02 * r2) / det);
                        dv = float((c01 * r0 + c11 * r1 + c12 * r2) / det);
                    }
                    if (!std::isfinite(du) || !std::isfinite(dv)) du = dv = 0;
                    du = std::clamp(du, -2.0f, 2.0f);
                    dv = std::clamp(dv, -2.0f, 2.0f);
                }
                next[i * 2] = f.uv[i * 2] + du;
                next[i * 2 + 1] = f.uv[i * 2 + 1] + dv;
            }
    });
    f.uv.swap(next);
}

// Zero-mean absolute difference of 3x3 samples two pixels apart (a 5x5 footprint): insensitive to a
// change of light between the frames. A small cost per pixel of motion prefers the stiller match.
float PatchCost(const Plane& I0, const Plane& I1, int x, int y, float u, float v)
{
    float a[9], b[9], ma = 0, mb = 0;
    int n = 0;
    for (int dy = -2; dy <= 2; dy += 2)
        for (int dx = -2; dx <= 2; dx += 2) {
            a[n] = At(I0, x + dx, y + dy);
            b[n] = Bilinear(I1.v.data(), I1.w, I1.h, 1, 0, x + dx + u, y + dy + v);
            ma += a[n];
            mb += b[n];
            ++n;
        }
    ma /= 9;
    mb /= 9;
    float c = 0;
    for (int i = 0; i < 9; ++i) c += std::abs((a[i] - ma) - (b[i] - mb));
    return c + 0.002f * (std::abs(u) + std::abs(v));
}

// Coarsest level: every whole-pixel displacement within +-r.
Flow Search(const Plane& I0, const Plane& I1, int r)
{
    Flow f;
    f.w = I0.w;
    f.h = I0.h;
    f.uv.assign(size_t(f.w) * f.h * 2, 0.0f);
    ParallelFor(f.h, 4, [&](int b, int e) {
        for (int y = b; y < e; ++y)
            for (int x = 0; x < f.w; ++x) {
                float best = PatchCost(I0, I1, x, y, 0, 0), bu = 0, bv = 0;
                for (int v = -r; v <= r; ++v)
                    for (int u = -r; u <= r; ++u) {
                        const float c = PatchCost(I0, I1, x, y, float(u), float(v));
                        if (c < best) { best = c; bu = float(u); bv = float(v); }
                    }
                f.uv[(size_t(y) * f.w + x) * 2] = bu;
                f.uv[(size_t(y) * f.w + x) * 2 + 1] = bv;
            }
    });
    MedianFilter(f);
    return f;
}

// After upsampling, near motion edges a pixel may carry the motion of the other side: it takes the
// motion of a nearby pixel instead when that one matches its patch better.
void Propagate(const Plane& I0, const Plane& I1, Flow& f)
{
    std::vector<float> out(f.uv.size());
    static const int offs[][2] = { { 2, 0 }, { -2, 0 }, { 0, 2 }, { 0, -2 }, { 4, 0 }, { -4, 0 }, { 0, 4 }, { 0, -4 },
                                   { 8, 0 }, { -8, 0 }, { 0, 8 }, { 0, -8 }, { 6, 6 }, { -6, 6 }, { 6, -6 }, { -6, -6 } };
    ParallelFor(f.h, 4, [&](int b, int e) {
        for (int y = b; y < e; ++y)
            for (int x = 0; x < f.w; ++x) {
                const size_t i = size_t(y) * f.w + x;
                float bu = f.uv[i * 2], bv = f.uv[i * 2 + 1];
                float best = PatchCost(I0, I1, x, y, bu, bv);
                for (const auto& o : offs) {
                    const int xx = std::clamp(x + o[0], 0, f.w - 1), yy = std::clamp(y + o[1], 0, f.h - 1);
                    const size_t j = size_t(yy) * f.w + xx;
                    const float u = f.uv[j * 2], v = f.uv[j * 2 + 1];
                    if (std::abs(u - bu) + std::abs(v - bv) < 0.5f) continue;
                    const float c = PatchCost(I0, I1, x, y, u, v);
                    if (c < best) { best = c; bu = u; bv = v; }
                }
                out[i * 2] = bu;
                out[i * 2 + 1] = bv;
            }
    });
    f.uv.swap(out);
}

}  // namespace

Flow Estimate(const Plane& from, const Plane& to, Quality q)
{
    Flow f;
    if (from.w <= 0 || from.h <= 0 || from.w != to.w || from.h != to.h) return f;
    const Params prm = ParamsFor(q);
    std::vector<Plane> a{ from }, b{ to };
    while (std::min(a.back().w, a.back().h) >= 32 && a.size() < 9) {
        a.push_back(Reduce(a.back()));
        b.push_back(Reduce(b.back()));
    }
    for (int level = (int)a.size() - 1; level >= 0; --level) {
        const Plane& p0 = a[level];
        if (f.empty()) {
            f = Search(p0, b[level], 4);
        } else {
            f = Upsample(f, p0.w, p0.h);
            Propagate(p0, b[level], f);
        }
        for (int it = 0; it < prm.iterations; ++it) Refine(p0, b[level], f, prm.radius);
        MedianFilter(f);
    }
    Quantize(f);
    return f;
}

std::vector<float> Confidence(const Flow& fwd, const Flow& bwd)
{
    std::vector<float> c;
    if (fwd.empty()) return c;
    const int w = fwd.w, h = fwd.h;
    std::vector<float> raw(size_t(w) * h, 1.0f);
    if (bwd.w == w && bwd.h == h)
        ParallelFor(h, 16, [&](int b, int e) {
            for (int y = b; y < e; ++y)
                for (int x = 0; x < w; ++x) {
                    const size_t i = size_t(y) * w + x;
                    const float fx = fwd.uv[i * 2], fy = fwd.uv[i * 2 + 1];
                    const float tx = x + fx, ty = y + fy;
                    // Leaving the frame: nothing to check against, the estimate is kept.
                    if (tx < 0 || ty < 0 || tx > w - 1 || ty > h - 1) continue;
                    const float bx = Bilinear(bwd.uv.data(), w, h, 2, 0, tx, ty), by = Bilinear(bwd.uv.data(), w, h, 2, 1, tx, ty);
                    const float ex = fx + bx, ey = fy + by;
                    const float err = ex * ex + ey * ey;
                    const float tol = 0.01f * (fx * fx + fy * fy + bx * bx + by * by) + 0.5f;
                    raw[i] = std::clamp(2.0f - err / tol, 0.0f, 1.0f);
                }
        });
    // A pixel is as trusted as its least trusted neighbour: doubtful areas grow by one pixel.
    c.resize(raw.size());
    ParallelFor(h, 16, [&](int b, int e) {
        for (int y = b; y < e; ++y)
            for (int x = 0; x < w; ++x) {
                float m = 1.0f;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int xx = std::clamp(x + dx, 0, w - 1), yy = std::clamp(y + dy, 0, h - 1);
                        m = std::min(m, raw[size_t(yy) * w + xx]);
                    }
                c[size_t(y) * w + x] = m;
            }
    });
    return c;
}

void Quantize(Flow& f)
{
    for (float& v : f.uv) {
        if (!std::isfinite(v)) v = 0;
        v = std::clamp(std::round(v / kFlowStep), -32767.0f, 32767.0f) * kFlowStep;
    }
}

std::vector<uint8_t> PackFlow(const Flow& f)
{
    std::vector<uint8_t> out(f.uv.size() * 2);
    for (size_t i = 0; i < f.uv.size(); ++i) {
        const float v = std::isfinite(f.uv[i]) ? f.uv[i] : 0.0f;
        const int16_t q = (int16_t)std::clamp(std::lround(v / kFlowStep), -32767L, 32767L);
        std::memcpy(&out[i * 2], &q, 2);
    }
    return out;
}

bool UnpackFlow(int w, int h, const std::vector<uint8_t>& data, Flow& out)
{
    if (w <= 0 || h <= 0 || data.size() != size_t(w) * h * 4) return false;
    out.w = w;
    out.h = h;
    out.uv.resize(size_t(w) * h * 2);
    for (size_t i = 0; i < out.uv.size(); ++i) {
        int16_t q;
        std::memcpy(&q, &data[i * 2], 2);
        out.uv[i] = q * kFlowStep;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Blur

namespace {

constexpr float kStatic = 0.05f;   // paths shorter than this (image px) do not move

struct Path {
    float px = 0, py = 0;   // velocity towards the next frame, image px per frame (after confidence and limit)
    float nx = 0, ny = 0;   // towards the previous frame
    float len = 0;          // length covered while the shutter is open
};

struct Mapper {
    const BlurMotion& m;
    const BlurParams& p;
    int W, H;
    float gsx, gsy, vsx, vsy;   // image px -> grid coordinates; grid vectors -> image px
    float posTime, negTime;     // time spent after / before the frame time

    Mapper(const BlurMotion& m_, const BlurParams& p_, int w, int h) : m(m_), p(p_), W(w), H(h)
    {
        gsx = float(m.w) / W;
        gsy = float(m.h) / H;
        vsx = float(W) / m.w;
        vsy = float(H) / m.h;
        posTime = std::max(0.0f, p.close - std::max(p.open, 0.0f));
        negTime = std::max(0.0f, std::min(p.close, 0.0f) - p.open);
    }
    static float Trust(float c) { return std::clamp((c - 0.25f) * 2.0f, 0.0f, 1.0f); }

    Path at(int x, int y) const
    {
        const float gx = (x + 0.5f) * gsx - 0.5f, gy = (y + 0.5f) * gsy - 0.5f;
        float fx = 0, fy = 0, bx = 0, by = 0, cf = 1, cb = 1;
        const bool hf = m.fwd != nullptr, hb = m.bwd != nullptr;
        if (hf) {
            fx = Bilinear(m.fwd, m.w, m.h, 2, 0, gx, gy) * vsx;
            fy = Bilinear(m.fwd, m.w, m.h, 2, 1, gx, gy) * vsy;
            if (m.confFwd) cf = Trust(Bilinear(m.confFwd, m.w, m.h, 1, 0, gx, gy));
        }
        if (hb) {
            bx = Bilinear(m.bwd, m.w, m.h, 2, 0, gx, gy) * vsx;
            by = Bilinear(m.bwd, m.w, m.h, 2, 1, gx, gy) * vsy;
            if (m.confBwd) cb = Trust(Bilinear(m.confBwd, m.w, m.h, 1, 0, gx, gy));
        }
        if (!hf) { fx = -bx; fy = -by; cf = cb; }
        if (!hb) { bx = -fx; by = -fy; cb = cf; }
        Path r;
        r.px = fx * cf; r.py = fy * cf;
        r.nx = bx * cb; r.ny = by * cb;
        auto limit = [&](float& vx, float& vy, float time) {
            const float d = std::sqrt(vx * vx + vy * vy) * time;
            if (d > p.maxRadius && d > 0) {
                const float s = p.maxRadius / d;
                vx *= s;
                vy *= s;
            }
        };
        limit(r.px, r.py, posTime);
        limit(r.nx, r.ny, negTime);
        r.len = std::sqrt(r.px * r.px + r.py * r.py) * posTime + std::sqrt(r.nx * r.nx + r.ny * r.ny) * negTime;
        return r;
    }
    void offset(const Path& r, float t, float& dx, float& dy) const
    {
        if (t >= 0) { dx = r.px * t; dy = r.py * t; }
        else { dx = -r.nx * t; dy = -r.ny * t; }
    }
};

inline float FrontMargin(float ownLen) { return 0.5f + 0.25f * ownLen; }

}  // namespace

void BlurRgba(const float* src, int W, int H, const BlurMotion& m, const BlurParams& p, float* dst)
{
    const size_t n = size_t(W) * H;
    const float T = p.close - p.open;
    if (W <= 0 || H <= 0) return;
    if (!(p.intensity > 0) || !(T > 0) || m.w <= 0 || m.h <= 0 || (!m.fwd && !m.bwd)) {
        std::memcpy(dst, src, n * 4 * sizeof(float));
        return;
    }
    const Mapper map(m, p, W, H);
    const float density = std::clamp(p.density, 0.1f, 8.0f);

    // Farthest any pixel travels: the margin of source rows each band must look at.
    std::vector<float> rowReach(H, 0.0f);
    ParallelFor(H, 16, [&](int b, int e) {
        for (int y = b; y < e; ++y) {
            float r = 0;
            for (int x = 0; x < W; ++x) {
                const Path q = map.at(x, y);
                r = std::max({ r, std::abs(q.py) * map.posTime, std::abs(q.ny) * map.negTime });
            }
            rowReach[y] = r;
        }
    });
    float reach = 0;
    for (float r : rowReach) reach = std::max(reach, r);
    const int margin = (int)std::ceil(reach) + 2;
    const int bandH = std::max(32, std::min(H, 2 * margin));
    const int bands = (H + bandH - 1) / bandH;

    ParallelFor(bands, 1, [&](int bb, int be) {
        for (int band = bb; band < be; ++band) {
            const int y0 = band * bandH, y1 = std::min(H, y0 + bandH), bh = y1 - y0;
            const size_t bn = size_t(bh) * W;
            std::vector<float> ownLen(bn), front(bn * 5, 0.0f), back(bn * 5, 0.0f);   // RGBA + weight
            for (int y = y0; y < y1; ++y)
                for (int x = 0; x < W; ++x) ownLen[size_t(y - y0) * W + x] = map.at(x, y).len;
            const int sy0 = std::max(0, y0 - margin), sy1 = std::min(H, y1 + margin);
            for (int sy = sy0; sy < sy1; ++sy) {
                if (sy < y0 - (int)std::ceil(rowReach[sy]) - 2 || sy >= y1 + (int)std::ceil(rowReach[sy]) + 2) continue;
                for (int sx = 0; sx < W; ++sx) {
                    const float* c = src + (size_t(sy) * W + sx) * 4;
                    const Path q = map.at(sx, sy);
                    if (q.len < kStatic) {
                        if (sy >= y0 && sy < y1) {
                            float* a = &back[(size_t(sy - y0) * W + sx) * 5];
                            a[0] += c[0]; a[1] += c[1]; a[2] += c[2]; a[3] += c[3]; a[4] += 1.0f;
                        }
                        continue;
                    }
                    // Vertical extent of the path: skip it when it misses the band.
                    float dyA, dyB, dxA, dxB;
                    map.offset(q, p.open, dxA, dyA);
                    map.offset(q, p.close, dxB, dyB);
                    const float lo = sy + std::min({ dyA, dyB, 0.0f }) - 1, hi = sy + std::max({ dyA, dyB, 0.0f }) + 1;
                    if (hi < y0 || lo >= y1) continue;
                    const float speed = std::max(std::sqrt(q.px * q.px + q.py * q.py), std::sqrt(q.nx * q.nx + q.ny * q.ny));
                    const int samples = std::clamp((int)std::ceil(density * T * speed) + 1, 2, 1024);
                    const float w = 1.0f / samples;
                    for (int i = 0; i < samples; ++i) {
                        const float t = p.open + (i + 0.5f) * T / samples;
                        float dx, dy;
                        map.offset(q, t, dx, dy);
                        const float fx = sx + dx, fy = sy + dy;
                        const int x0 = (int)std::floor(fx), yy0 = (int)std::floor(fy);
                        const float ax = fx - x0, ay = fy - yy0;
                        const float wt[4] = { (1 - ax) * (1 - ay) * w, ax * (1 - ay) * w, (1 - ax) * ay * w, ax * ay * w };
                        for (int k = 0; k < 4; ++k) {
                            const int tx = x0 + (k & 1), ty = yy0 + (k >> 1);
                            if (tx < 0 || tx >= W || ty < y0 || ty >= y1 || wt[k] <= 0) continue;
                            const size_t j = size_t(ty - y0) * W + tx;
                            float* a = q.len > ownLen[j] + FrontMargin(ownLen[j]) ? &front[j * 5] : &back[j * 5];
                            a[0] += c[0] * wt[k]; a[1] += c[1] * wt[k]; a[2] += c[2] * wt[k]; a[3] += c[3] * wt[k]; a[4] += wt[k];
                        }
                    }
                }
            }
            // Compose: faster surfaces over the pixel's own layer; uncovered time shows what is behind.
            for (int y = y0; y < y1; ++y)
                for (int x = 0; x < W; ++x) {
                    const size_t j = size_t(y - y0) * W + x, i = size_t(y) * W + x;
                    const float* s = src + i * 4;
                    const float* f = &front[j * 5];
                    const float* b = &back[j * 5];
                    float out[4];
                    if (ownLen[j] < kStatic && f[4] <= 0) {
                        std::memcpy(out, s, sizeof(out));   // still and not crossed by anything faster
                    } else {
                        float fill[4] = { s[0], s[1], s[2], s[3] };
                        if (b[4] < 1.0f - 1e-4f && ownLen[j] >= kStatic) {
                            // What lies behind: the nearest slower pixels along the pixel's own motion.
                            const Path q = map.at(x, y);
                            float vx = q.px - q.nx, vy = q.py - q.ny;
                            const float vl = std::sqrt(vx * vx + vy * vy);
                            if (vl > 0) {
                                vx /= vl;
                                vy /= vl;
                                const int steps = std::min(64, (int)std::ceil(ownLen[j]) + 2);
                                const float slower = ownLen[j] - FrontMargin(ownLen[j]);
                                float sum[4] = { 0, 0, 0, 0 };
                                int found = 0;
                                for (int dir = -1; dir <= 1; dir += 2)
                                    for (int k = 1; k <= steps; ++k) {
                                        const int cx = (int)std::lround(x + dir * k * vx), cy = (int)std::lround(y + dir * k * vy);
                                        if (cx < 0 || cy < 0 || cx >= W || cy >= H) break;
                                        if (map.at(cx, cy).len < slower) {
                                            const float* cs = src + (size_t(cy) * W + cx) * 4;
                                            for (int c = 0; c < 4; ++c) sum[c] += cs[c];
                                            ++found;
                                            break;
                                        }
                                    }
                                if (found)
                                    for (int c = 0; c < 4; ++c) fill[c] = sum[c] / found;
                            }
                        }
                        const float bw = b[4], fw = f[4];
                        const float bn1 = 1.0f / std::max(1.0f, bw), fn1 = 1.0f / std::max(1.0f, fw);
                        const float gap = std::max(0.0f, 1.0f - bw), under = 1.0f - std::min(1.0f, fw);
                        for (int c = 0; c < 4; ++c) {
                            const float behind = b[c] * bn1 + gap * fill[c];
                            out[c] = f[c] * fn1 + under * behind;
                        }
                    }
                    float* d = dst + i * 4;
                    if (p.intensity >= 1.0f) std::memcpy(d, out, sizeof(out));
                    else
                        for (int c = 0; c < 4; ++c) d[c] = s[c] + (out[c] - s[c]) * p.intensity;
                }
        }
    });
}

}  // namespace motion
