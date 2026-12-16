#pragma once
// Pure parts of the timeline thumbnails (no OS, GL or OCIO): size fitting, box downscale of a
// decoded image, the RAM cache and the request queue. Unit-tested in tools/test_thumbnails.cpp.
#include "Image.h"

#include <half.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <list>
#include <memory>
#include <unordered_map>
#include <vector>

namespace thumb {

// The one place that maps frames to timeline x positions and back. The track, the filmstrip, the
// hover line and (later) scene-cut markers all use it, so they always agree.
struct TimelineMap {
    float x0 = 0, width = 1;
    int n = 0;
    float cell() const { return n > 0 ? width / float(n) : width; }
    float xOf(int i) const { return x0 + float(i) * cell(); }            // left edge of frame i
    float centerOf(int i) const { return xOf(i) + cell() * 0.5f; }
    int indexAt(float x) const { return n <= 0 ? 0 : std::clamp(int(std::floor((x - x0) / cell())), 0, n - 1); }
    // Frame shown by cell j of a filmstrip with k cells, so the picture sits under its own frame.
    int frameOfCell(int j, int k) const {
        return n <= 0 ? 0 : std::clamp(int(std::floor((float(j) + 0.5f) / float(std::max(1, k)) * float(n))), 0, n - 1);
    }
};

// Picture size for a source: height targetH when the width fits, else limited to maxW.
inline void FitSize(int srcW, int srcH, int targetH, int maxW, int& w, int& h)
{
    if (srcW <= 0 || srcH <= 0) { w = std::max(1, targetH); h = w; return; }
    h = std::max(1, targetH);
    w = std::max(1, int(std::lround(double(srcW) * h / srcH)));
    if (w > maxW) {
        w = std::max(1, maxW);
        h = std::max(1, int(std::lround(double(srcH) * w / srcW)));
    }
}

namespace detail {
template <class T, class ToFloat>
void BoxAccumulate(const Image& s, int dw, int dh, bool premultiply, ToFloat toFloat, std::vector<float>& out)
{
    const T* in = reinterpret_cast<const T*>(s.data.data());
    out.assign(size_t(dw) * dh * 4, 0.0f);
    for (int oy = 0; oy < dh; ++oy) {
        const int y0 = int(int64_t(oy) * s.height / dh), y1 = std::min(s.height, std::max(y0 + 1, int(int64_t(oy + 1) * s.height / dh)));
        for (int ox = 0; ox < dw; ++ox) {
            const int x0 = int(int64_t(ox) * s.width / dw), x1 = std::min(s.width, std::max(x0 + 1, int(int64_t(ox + 1) * s.width / dw)));
            double acc[4] = { 0, 0, 0, 0 };
            for (int y = y0; y < y1; ++y) {
                const T* p = in + (size_t(y) * s.width + x0) * 4;
                for (int x = x0; x < x1; ++x, p += 4) {
                    float v[4] = { toFloat(p[0]), toFloat(p[1]), toFloat(p[2]), toFloat(p[3]) };
                    for (float& c : v) if (!std::isfinite(c)) c = 0.0f;
                    if (premultiply) { v[0] *= v[3]; v[1] *= v[3]; v[2] *= v[3]; }
                    for (int c = 0; c < 4; ++c) acc[c] += v[c];
                }
            }
            const double inv = 1.0 / (double(y1 - y0) * (x1 - x0));
            float* q = &out[(size_t(oy) * dw + ox) * 4];
            for (int c = 0; c < 4; ++c) q[c] = float(acc[c] * inv);
        }
    }
}
}  // namespace detail

// Area average of `s` down to dw x dh, as float RGBA (integer types normalized to 0..1, non-finite
// values 0). Straight alpha is premultiplied first, so transparent areas read as black.
inline void BoxToFloat(const Image& s, int dw, int dh, std::vector<float>& out)
{
    const bool pre = s.hasAlpha && s.straightAlpha;
    switch (s.type) {
    case PixelType::U8:  detail::BoxAccumulate<uint8_t>(s, dw, dh, pre, [](uint8_t v) { return v / 255.0f; }, out); break;
    case PixelType::U16: detail::BoxAccumulate<uint16_t>(s, dw, dh, pre, [](uint16_t v) { return v / 65535.0f; }, out); break;
    case PixelType::F16: detail::BoxAccumulate<half>(s, dw, dh, pre, [](half v) { return float(v); }, out); break;
    case PixelType::F32: detail::BoxAccumulate<float>(s, dw, dh, pre, [](float v) { return v; }, out); break;
    }
}

// Display-referred float RGBA -> 8-bit, alpha opaque.
inline void FloatToRgba8(const float* rgba, size_t pixels, std::vector<uint8_t>& out)
{
    out.resize(pixels * 4);
    for (size_t i = 0; i < pixels; ++i) {
        for (int c = 0; c < 3; ++c) {
            const float v = rgba[i * 4 + c];
            out[i * 4 + c] = uint8_t(std::clamp(std::isfinite(v) ? v : 0.0f, 0.0f, 1.0f) * 255.0f + 0.5f);
        }
        out[i * 4 + 3] = 255;
    }
}

// One finished thumbnail. Missing / Error carry no pixels and are drawn as placeholders.
struct Thumb {
    enum class State : uint8_t { Ready, Missing, Error };
    State state = State::Ready;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    size_t bytes() const { return sizeof(Thumb) + rgba.size(); }
};
using ThumbPtr = std::shared_ptr<const Thumb>;

// Least-recently-used cache by frame index, bounded by a byte budget.
class Lru {
public:
    explicit Lru(size_t budget = size_t(32) << 20) : m_budget(budget) {}
    void setBudget(size_t b) { m_budget = b; trim(false); }
    size_t bytes() const { return m_bytes; }
    size_t size() const { return m_map.size(); }
    bool has(int key) const { return m_map.count(key) != 0; }

    void put(int key, ThumbPtr t)
    {
        erase(key);
        m_bytes += t->bytes();
        m_order.push_front(key);
        m_map[key] = { std::move(t), m_order.begin() };
        trim(true);
    }
    ThumbPtr get(int key)
    {
        auto it = m_map.find(key);
        if (it == m_map.end()) return nullptr;
        m_order.splice(m_order.begin(), m_order, it->second.second);
        return it->second.first;
    }
    void erase(int key)
    {
        auto it = m_map.find(key);
        if (it == m_map.end()) return;
        m_bytes -= it->second.first->bytes();
        m_order.erase(it->second.second);
        m_map.erase(it);
    }
    void clear() { m_map.clear(); m_order.clear(); m_bytes = 0; }
    // The sequence changed on disk: old frame i is now frame from[i] (-1 = gone or rewritten).
    // Pictures that were not ready (missing / unreadable) are dropped so they are tried again.
    void remap(const std::vector<int>& from)
    {
        std::unordered_map<int, std::pair<ThumbPtr, std::list<int>::iterator>> next;
        std::list<int> order;
        size_t bytes = 0;
        for (int key : m_order) {
            const auto& e = m_map.at(key);
            if (key < 0 || key >= (int)from.size() || from[key] < 0 || e.first->state != Thumb::State::Ready) continue;
            order.push_back(from[key]);
            next[from[key]] = { e.first, std::prev(order.end()) };
            bytes += e.first->bytes();
        }
        m_map = std::move(next);
        m_order = std::move(order);
        m_bytes = bytes;
    }

private:
    void trim(bool keepNewest)
    {
        while (m_bytes > m_budget && m_order.size() > (keepNewest ? 1u : 0u)) erase(m_order.back());
    }
    size_t m_budget, m_bytes = 0;
    std::list<int> m_order;   // most recent first
    std::unordered_map<int, std::pair<ThumbPtr, std::list<int>::iterator>> m_map;
};

// What is wanted, most urgent first. Setting a new list drops everything that is no longer in it
// (frames scrolled or hovered out of view); take() hands out the first entry that can be served now.
class Queue {
public:
    void set(const std::vector<int>& wanted)
    {
        std::vector<int> next;
        next.reserve(wanted.size());
        for (int i : wanted) if (std::find(next.begin(), next.end(), i) == next.end()) next.push_back(i);
        m_dropped += (int)std::count_if(m_list.begin(), m_list.end(), [&](int i) { return std::find(next.begin(), next.end(), i) == next.end(); });
        m_list = std::move(next);
    }
    template <class Pred>
    bool take(int& out, Pred servable)
    {
        for (auto it = m_list.begin(); it != m_list.end(); ++it)
            if (servable(*it)) { out = *it; m_list.erase(it); return true; }
        return false;
    }
    bool take(int& out) { return take(out, [](int) { return true; }); }
    bool empty() const { return m_list.empty(); }
    size_t size() const { return m_list.size(); }
    bool has(int i) const { return std::find(m_list.begin(), m_list.end(), i) != m_list.end(); }
    void clear() { m_list.clear(); }
    int dropped() const { return m_dropped; }   // entries removed by set() before they were served

private:
    std::vector<int> m_list;
    int m_dropped = 0;
};

}  // namespace thumb
