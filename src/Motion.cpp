#include "Motion.h"
#include "DiskCache.h"
#include "ImageIO.h"
#include "MotionFlow.h"
#include "Platform.h"

#include <half.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <list>
#include <map>
#include <mutex>
#include <unordered_map>

namespace {

// ---------------------------------------------------------------------------
// Pixels: packed linear RGBA floats. Integer formats hold sRGB values; float data is scene-linear.

float SrgbToLinear(float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); }
float LinearToSrgb(float v)
{
    v = std::clamp(v, 0.0f, 1.0f);
    return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
}

std::vector<float> ToLinearRgba(const Image& img, bool premultiply)
{
    const size_t n = size_t(img.width) * img.height;
    std::vector<float> out(n * 4);
    switch (img.type) {
    case PixelType::F32: {
        const float* p = reinterpret_cast<const float*>(img.data.data());
        for (size_t i = 0; i < n * 4; ++i) out[i] = std::isfinite(p[i]) ? p[i] : 0.0f;
        break;
    }
    case PixelType::F16: {
        const half* p = reinterpret_cast<const half*>(img.data.data());
        for (size_t i = 0; i < n * 4; ++i) {
            const float v = float(p[i]);
            out[i] = std::isfinite(v) ? v : 0.0f;
        }
        break;
    }
    case PixelType::U8: {
        float lut[256];
        for (int v = 0; v < 256; ++v) lut[v] = SrgbToLinear(v / 255.0f);
        const uint8_t* p = img.data.data();
        for (size_t i = 0; i < n; ++i) {
            for (int c = 0; c < 3; ++c) out[i * 4 + c] = lut[p[i * 4 + c]];
            out[i * 4 + 3] = p[i * 4 + 3] / 255.0f;
        }
        break;
    }
    case PixelType::U16: {
        static const std::vector<float> lut = [] {
            std::vector<float> l(65536);
            for (int v = 0; v < 65536; ++v) l[v] = SrgbToLinear(v / 65535.0f);
            return l;
        }();
        const uint16_t* p = reinterpret_cast<const uint16_t*>(img.data.data());
        for (size_t i = 0; i < n; ++i) {
            for (int c = 0; c < 3; ++c) out[i * 4 + c] = lut[p[i * 4 + c]];
            out[i * 4 + 3] = p[i * 4 + 3] / 65535.0f;
        }
        break;
    }
    }
    if (!img.hasAlpha)
        for (size_t i = 0; i < n; ++i) out[i * 4 + 3] = 1.0f;
    else if (premultiply)
        for (size_t i = 0; i < n; ++i)
            for (int c = 0; c < 3; ++c) out[i * 4 + c] *= out[i * 4 + 3];
    return out;
}

ImagePtr FromLinearRgba(const Image& src, std::vector<float>& rgba, bool unpremultiply, const std::string& label)
{
    auto img = std::make_shared<Image>(src);
    img->description = src.description + "  \xC2\xB7  " + label;
    const size_t n = size_t(src.width) * src.height;
    if (unpremultiply)
        for (size_t i = 0; i < n; ++i) {
            const float a = rgba[i * 4 + 3];
            for (int c = 0; c < 3; ++c) rgba[i * 4 + c] = a > 1e-6f ? rgba[i * 4 + c] / a : 0.0f;
        }
    const int channels = src.hasAlpha ? 4 : 3;   // no alpha: the stored alpha stays as decoded
    switch (src.type) {
    case PixelType::F32: {
        float* p = reinterpret_cast<float*>(img->data.data());
        for (size_t i = 0; i < n; ++i)
            for (int c = 0; c < channels; ++c) p[i * 4 + c] = rgba[i * 4 + c];
        break;
    }
    case PixelType::F16: {
        half* p = reinterpret_cast<half*>(img->data.data());
        for (size_t i = 0; i < n; ++i)
            for (int c = 0; c < channels; ++c) p[i * 4 + c] = half(rgba[i * 4 + c]);
        break;
    }
    case PixelType::U8: {
        uint8_t* p = img->data.data();
        for (size_t i = 0; i < n; ++i) {
            for (int c = 0; c < 3; ++c) p[i * 4 + c] = uint8_t(LinearToSrgb(rgba[i * 4 + c]) * 255.0f + 0.5f);
            if (channels == 4) p[i * 4 + 3] = uint8_t(std::clamp(rgba[i * 4 + 3], 0.0f, 1.0f) * 255.0f + 0.5f);
        }
        break;
    }
    case PixelType::U16: {
        uint16_t* p = reinterpret_cast<uint16_t*>(img->data.data());
        for (size_t i = 0; i < n; ++i) {
            for (int c = 0; c < 3; ++c) p[i * 4 + c] = uint16_t(LinearToSrgb(rgba[i * 4 + c]) * 65535.0f + 0.5f);
            if (channels == 4) p[i * 4 + 3] = uint16_t(std::clamp(rgba[i * 4 + 3], 0.0f, 1.0f) * 65535.0f + 0.5f);
        }
        break;
    }
    }
    return img;
}

std::string LayerId(const LoadOptions* o)
{
    if (!o || o->isDefault()) return "rgba";
    std::string s = "p" + std::to_string(o->part);
    for (const auto& c : o->channels) s += "," + c;
    return s;
}

std::string Num(float v)
{
    char b[32];
    std::snprintf(b, sizeof(b), "%g", v);
    return b;
}

// ---------------------------------------------------------------------------
// Service: caches of analysis images and flows, shared by the decode threads.

template <class V>
struct Lru {
    size_t limit = 0, used = 0;
    std::list<std::pair<std::string, std::shared_ptr<const V>>> items;   // most recent first
    std::unordered_map<std::string, typename decltype(items)::iterator> index;
    static size_t Bytes(const V& v);

    std::shared_ptr<const V> get(const std::string& k)
    {
        auto it = index.find(k);
        if (it == index.end()) return nullptr;
        items.splice(items.begin(), items, it->second);
        return it->second->second;
    }
    void put(const std::string& k, std::shared_ptr<const V> v)
    {
        if (index.count(k)) return;
        used += Bytes(*v);
        items.emplace_front(k, std::move(v));
        index[k] = items.begin();
        while (used > limit && items.size() > 1) {
            used -= Bytes(*items.back().second);
            index.erase(items.back().first);
            items.pop_back();
        }
    }
    void clear()
    {
        items.clear();
        index.clear();
        used = 0;
    }
};
template <> size_t Lru<motion::Plane>::Bytes(const motion::Plane& p) { return p.v.size() * sizeof(float) + 64; }
template <> size_t Lru<motion::Flow>::Bytes(const motion::Flow& f) { return f.uv.size() * sizeof(float) + 64; }

struct Service {
    std::mutex m;
    std::condition_variable cv;
    Lru<motion::Plane> planes{ size_t(64) << 20 };
    Lru<motion::Flow> flows{ size_t(192) << 20 };
    std::map<std::string, bool> inflight;   // key -> still running
    MotionStatus status;
    std::map<std::wstring, std::map<int, MotionFrameInfo>> info;
};
Service& Svc()
{
    static Service* s = new Service();   // decode threads may still use it at exit
    return *s;
}

// The value of `key` from `lru`, computed once even when several threads ask at the same time.
template <class V, class F>
std::shared_ptr<const V> Obtain(Lru<V>& lru, const std::string& key, bool& hit, F compute)
{
    Service& s = Svc();
    hit = false;
    std::unique_lock l(s.m);
    bool waited = false;
    for (;;) {
        if (auto v = lru.get(key)) {
            hit = true;
            return v;
        }
        auto it = s.inflight.find(key);
        if (it == s.inflight.end() || waited) break;
        s.cv.wait(l, [&] { return !s.inflight.count(key); });
        waited = true;
    }
    s.inflight[key] = true;
    l.unlock();
    std::shared_ptr<const V> v;
    try {
        v = compute();
    } catch (const std::bad_alloc&) {
        v = nullptr;
    }
    l.lock();
    if (v) lru.put(key, v);
    s.inflight.erase(key);
    s.cv.notify_all();
    return v;
}

using motion::Flow;
using motion::Plane;
using motion::Quality;

std::shared_ptr<const Plane> GetPlane(const std::wstring& path, const std::string& id, const LoadOptions* opts, Quality q)
{
    bool hit = false;
    return Obtain(Svc().planes, "plane|" + std::to_string((int)q) + "|" + LayerId(opts) + "|" + id, hit,
                  [&]() -> std::shared_ptr<const Plane> {
                      const ImagePtr img = LoadImageFile(path, opts);
                      if (!img || !img->valid()) return nullptr;
                      const std::vector<float> rgba = ToLinearRgba(*img, false);
                      return std::make_shared<const Plane>(motion::AnalysisPlane(rgba.data(), img->width, img->height, q));
                  });
}

struct Source {
    std::wstring path;
    std::string id;       // DiskCache::FileIdentity
    bool recent = false;
};

std::shared_ptr<const Flow> GetFlow(const Source& a, const Source& b, const LoadOptions* opts, Quality q, double& computeMs)
{
    const std::string key = "mflow|v" + std::to_string(motion::kEngineVersion) + "|q" + std::to_string((int)q) + "|" + LayerId(opts) + "|" + a.id + "|" + b.id;
    bool hit = false, fromDisk = false;
    auto f = Obtain(Svc().flows, key, hit, [&]() -> std::shared_ptr<const Flow> {
        std::vector<uint8_t> meta, data;
        if (DiskCache::Active() && DiskCache::LoadBlob(key, &meta, data) && meta.size() == 8) {
            int32_t wh[2];
            std::memcpy(wh, meta.data(), 8);
            auto flow = std::make_shared<Flow>();
            if (motion::UnpackFlow(wh[0], wh[1], data, *flow)) {
                fromDisk = true;
                return flow;
            }
        }
        const auto pa = GetPlane(a.path, a.id, opts, q), pb = GetPlane(b.path, b.id, opts, q);
        if (!pa || !pb) return nullptr;
        const auto t = std::chrono::steady_clock::now();
        auto flow = std::make_shared<Flow>(motion::Estimate(*pa, *pb, q));
        if (flow->empty()) return nullptr;
        computeMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
        if (DiskCache::Active() && !a.recent && !b.recent) {
            std::vector<uint8_t> m(8);
            const int32_t wh[2] = { flow->w, flow->h };
            std::memcpy(m.data(), wh, 8);
            DiskCache::StoreBlob(key, std::move(m), motion::PackFlow(*flow), 2);
        }
        return flow;
    });
    std::lock_guard l(Svc().m);
    MotionStatus& st = Svc().status;
    if (!f) return f;
    if (hit) ++st.flowsRam;
    else if (fromDisk) { ++st.flowsDisk; Log("motion: flow read from the disk cache"); }
    else { ++st.flowsComputed; Log("motion: flow estimated (%dx%d)", f->w, f->h); }
    return f;
}

std::wstring LayerPath(const MotionBlurInput& in, int index)
{
    if (index < 0 || index >= in.seq->count()) return std::wstring();
    if (!in.files) return in.seq->frames[index].path;
    return index < (int)in.files->size() ? (*in.files)[index] : std::wstring();
}

// The neighbour at `d` (-1 / +1) when motion may be estimated towards it; else why not.
std::wstring Neighbour(const MotionBlurInput& in, const MotionBlurSpec& spec, int d, MotionWhy& why)
{
    const int j = in.index + d;
    if (j < 0 || j >= in.seq->count()) { why = d < 0 ? MotionWhy::FirstFrame : MotionWhy::LastFrame; return std::wstring(); }
    const int a = in.seq->frames[in.index].number, b = in.seq->frames[j].number;
    if (b != a + d) { why = MotionWhy::Gap; return std::wstring(); }
    if (cuts::Differs(spec.boundaries, a, b)) { why = MotionWhy::Boundary; return std::wstring(); }
    const std::wstring p = LayerPath(in, j);
    if (p.empty()) { why = MotionWhy::NoFile; return std::wstring(); }
    return p;
}

std::wstring SeqId(const Sequence& s) { return s.directory + L"\\" + s.displayName(); }

void Record(const MotionBlurInput& in, const MotionFrameInfo& fi)
{
    std::lock_guard l(Svc().m);
    auto& m = Svc().info[SeqId(*in.seq)];
    m[in.index] = fi;
    if (Svc().info.size() > 8) Svc().info.clear();
    if (m.size() > 4096) m.clear();
}

struct Busy {
    explicit Busy(int MotionStatus::*f) : field(f) { std::lock_guard l(Svc().m); ++(Svc().status.*field); }
    ~Busy() { std::lock_guard l(Svc().m); --(Svc().status.*field); }
    int MotionStatus::*field;
};

}  // namespace

const char* MotionWhyName(MotionWhy w)
{
    static const char* const names[] = { "ok", "first frame", "last frame", "gap in the numbering", "shot boundary", "no file",
                                         "unreadable or of another size", "motion source off", "no motion vector file",
                                         "motion vector layer missing or unreadable", "motion vectors in an integer image" };
    return names[std::min<size_t>(size_t(w), std::size(names) - 1)];
}

std::string MotionBlurKey(const MotionBlurSpec& s)
{
    std::string k = "mb:" + Num(s.shutter) + "," + std::to_string(s.phase) + "," + Num(s.intensity) + "," + std::to_string(s.samples) + "," + Num(s.maxRadius);
    if (s.source == MotionSource::Aov) {
        k += "|aov:" + LayerId(s.aov.get()) + (s.aovInvert ? "i" : "") + (s.aovFlipY ? "y" : "") + "x" + Num(s.aovScale);
        if (!s.sourceId.empty()) k += "|" + s.sourceId;
    } else if (s.source == MotionSource::Estimate) {
        k += "|est" + std::to_string(motion::kEngineVersion) + "q" + std::to_string(s.flowQuality);
        if (s.boundaries && !s.boundaries->empty()) k += "|" + s.boundaries->key();
    } else {
        k += "|none";
    }
    return k;
}

std::string MotionBlurCacheIdentity(const MotionBlurInput& in, const MotionBlurSpec& spec)
{
    if (!in.seq || in.index < 0 || in.index >= in.seq->count()) return std::string();
    if (spec.source == MotionSource::None) return "none";
    if (spec.source == MotionSource::Aov) {
        const std::wstring file = spec.aovFiles ? (in.index < (int)spec.aovFiles->size() ? (*spec.aovFiles)[in.index] : std::wstring()) : LayerPath(in, in.index);
        return "v:" + (file.empty() ? std::string("none") : DiskCache::FileIdentity(file));
    }
    std::string id;
    for (int d : { -1, 1 }) {
        MotionWhy why = MotionWhy::Ok;
        const std::wstring p = Neighbour(in, spec, d, why);
        const std::string fid = p.empty() ? std::string() : DiskCache::FileIdentity(p);
        if (!p.empty() && fid.empty()) return std::string();   // listed but gone: not reproducible now
        id += (d < 0 ? "p:" : "|n:") + (p.empty() ? "none" : fid);
    }
    return id;
}

ImagePtr MotionBlurImage(const MotionBlurInput& in, const MotionBlurSpec& spec, bool& keep)
{
    keep = true;
    if (!in.image || !in.image->valid() || !in.seq) return in.image;
    if (!(spec.intensity > 0) || !(spec.shutter > 0)) return in.image;
    const auto t0 = std::chrono::steady_clock::now();
    Busy busy(&MotionStatus::busy);
    const int W = in.image->width, H = in.image->height;
    MotionFrameInfo fi;
    Flow fwd, bwd;
    std::shared_ptr<const Flow> ef, eb;   // estimated
    std::vector<float> confF, confB;
    double flowMs = 0;
    motion::BlurMotion bm;

    if (spec.source == MotionSource::None) {
        fi.frame = MotionWhy::SourceOff;
    } else if (spec.source == MotionSource::Aov) {
        const std::wstring file = spec.aovFiles ? (in.index < (int)spec.aovFiles->size() ? (*spec.aovFiles)[in.index] : std::wstring()) : LayerPath(in, in.index);
        const ImagePtr v = file.empty() || !spec.aov ? nullptr : LoadExrLayers(file, { spec.aov.get() })[0];
        if (file.empty()) fi.frame = MotionWhy::NoVectorFile;
        else if (!v || !v->valid()) { fi.frame = MotionWhy::VectorLayer; keep = FileExists(file); }
        else {
            // Vectors are data: read as stored, never color-transformed.
            const std::vector<float> raw = ToLinearRgba(*v, false);
            Flow& f = spec.aovInvert ? bwd : fwd;
            f.w = v->width;
            f.h = v->height;
            f.uv.resize(size_t(f.w) * f.h * 2);
            const bool integer = v->type == PixelType::U8 || v->type == PixelType::U16;
            for (size_t i = 0; i < size_t(f.w) * f.h; ++i) {
                f.uv[i * 2] = integer ? 0 : raw[i * 4] * spec.aovScale;
                f.uv[i * 2 + 1] = integer ? 0 : raw[i * 4 + 1] * spec.aovScale * (spec.aovFlipY ? -1.0f : 1.0f);
            }
            if (integer) fi.frame = MotionWhy::IntegerVectors;
            else {
                bm.w = f.w;
                bm.h = f.h;
                bm.fwd = fwd.empty() ? nullptr : fwd.uv.data();
                bm.bwd = bwd.empty() ? nullptr : bwd.uv.data();
                fi.used = MotionUsed::Aov;
            }
        }
    } else {
        Busy est(&MotionStatus::estimating);
        {
            std::lock_guard l(Svc().m);
            if (!Svc().status.threads) Svc().status.threads = motion::PoolThreads();
        }
        const Quality q = (Quality)std::clamp(spec.flowQuality, 0, 2);
        Source cur{ LayerPath(in, in.index) };
        cur.id = DiskCache::FileIdentity(cur.path, &cur.recent);
        MotionWhy* notes[2] = { &fi.previous, &fi.next };
        for (int side = 0; side < 2; ++side) {
            const int d = side ? 1 : -1;
            Source other{ Neighbour(in, spec, d, *notes[side]) };
            if (other.path.empty()) continue;
            other.id = DiskCache::FileIdentity(other.path, &other.recent);
            if (cur.id.empty() || other.id.empty()) { *notes[side] = MotionWhy::Unreadable; keep = false; continue; }
            const auto there = GetFlow(cur, other, in.opts.get(), q, flowMs);
            const auto back = there ? GetFlow(other, cur, in.opts.get(), q, flowMs) : nullptr;
            if (!there || !back || there->w != back->w || there->h != back->h) { *notes[side] = MotionWhy::Unreadable; keep = false; continue; }
            (side ? ef : eb) = there;
            (side ? confF : confB) = motion::Confidence(*there, *back);
        }
        if (ef || eb) {
            const Flow& g = ef ? *ef : *eb;
            bm.w = g.w;
            bm.h = g.h;
            bm.fwd = ef ? ef->uv.data() : nullptr;
            bm.bwd = eb ? eb->uv.data() : nullptr;
            bm.confFwd = ef ? confF.data() : nullptr;
            bm.confBwd = eb ? confB.data() : nullptr;
            fi.used = MotionUsed::Estimated;
        }
    }

    ImagePtr result = in.image;
    if (fi.used != MotionUsed::None) {
        const bool straight = in.image->hasAlpha && in.image->straightAlpha;
        std::vector<float> src = ToLinearRgba(*in.image, straight), dst(src.size());
        motion::BlurParams p;
        const float s = spec.shutter / 360.0f;
        p.open = spec.phase == 1 ? 0.0f : spec.phase == 2 ? -s : -s * 0.5f;
        p.close = spec.phase == 1 ? s : spec.phase == 2 ? 0.0f : s * 0.5f;
        p.intensity = std::clamp(spec.intensity, 0.0f, 1.0f);
        p.density = spec.samples <= 0 ? 0.5f : spec.samples >= 2 ? 2.0f : 1.0f;
        p.maxRadius = spec.maxRadius / float(std::max(1, in.proxy));
        motion::BlurRgba(src.data(), W, H, bm, p, dst.data());
        result = FromLinearRgba(*in.image, dst, straight, fi.used == MotionUsed::Aov ? "Motion blur (vectors)" : "Motion blur (estimated)");
    } else {
        if (spec.source == MotionSource::Estimate)
            Log("motion blur: frame %d left without blur: previous %s, next %s", in.seq->frames[in.index].number, MotionWhyName(fi.previous), MotionWhyName(fi.next));
        else
            Log("motion blur: frame %d left without blur: %s", in.seq->frames[in.index].number, MotionWhyName(fi.frame));
    }
    Record(in, fi);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::lock_guard l(Svc().m);
    MotionStatus& st = Svc().status;
    st.lastMs = ms;
    if (flowMs > 0) st.lastFlowMs = flowMs;
    ++st.frames;
    if (fi.used == MotionUsed::None) ++st.unblurred;
    return result;
}

bool GetMotionFrameInfo(const std::wstring& seqId, int index, MotionFrameInfo& out)
{
    std::lock_guard l(Svc().m);
    auto s = Svc().info.find(seqId);
    if (s == Svc().info.end()) return false;
    auto f = s->second.find(index);
    if (f == s->second.end()) return false;
    out = f->second;
    return true;
}

MotionStatus GetMotionStatus()
{
    std::lock_guard l(Svc().m);
    return Svc().status;
}

void ReleaseMotion()
{
    std::lock_guard l(Svc().m);
    Svc().planes.clear();
    Svc().flows.clear();
    Svc().info.clear();
}
