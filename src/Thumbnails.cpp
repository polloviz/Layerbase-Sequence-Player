#include <GL/glew.h>
#include "Thumbnails.h"
#include "ImageIO.h"
#include "Platform.h"

#include <windows.h>

#include <algorithm>
#include <chrono>

using thumb::Thumb;
using thumb::ThumbPtr;

namespace {
constexpr size_t kMaxTextures = 400;   // each is about 20-60 KB of video memory

ThumbPtr Placeholder(Thumb::State state)
{
    auto t = std::make_shared<Thumb>();
    t->state = state;
    return t;
}
}  // namespace

Thumbnails::~Thumbnails()
{
    if (m_thread.joinable()) {
        { std::lock_guard lk(m_mutex); m_quit = true; }
        m_cv.notify_all();
        m_thread.join();
    }
}

void Thumbnails::setState(bool allowed, bool exporting, bool playing)
{
    {
        std::lock_guard lk(m_mutex);
        if (allowed == m_allowed && exporting == m_exporting && playing == m_playing) return;
        m_allowed = allowed; m_exporting = exporting; m_playing = playing;
    }
    m_cv.notify_all();
}

void Thumbnails::setSequence(const std::shared_ptr<const Sequence>& seq)
{
    {
        std::lock_guard lk(m_mutex);
        if (seq == m_seq) return;
        m_seq = seq;
        ++m_gen;
        m_lru.clear();
        m_queue.clear();
    }
    clearTextures();
}

void Thumbnails::remap(const std::shared_ptr<const Sequence>& seq, const std::vector<int>& from)
{
    std::lock_guard lk(m_mutex);
    m_seq = seq;
    ++m_gen;   // pictures being made belong to the old numbering
    m_lru.remap(from);
    m_queue.clear();
}

void Thumbnails::setHeight(int px)
{
    {
        std::lock_guard lk(m_mutex);
        if (px == m_height) return;
        m_height = px;
        ++m_gen;
        m_lru.clear();
        m_queue.clear();
    }
    clearTextures();
}

void Thumbnails::setColor(const std::string& key, const std::function<std::shared_ptr<ColorManager>()>& snapshot)
{
    {
        std::lock_guard lk(m_mutex);
        if (key == m_colorKey) return;
    }
    auto color = snapshot();
    {
        std::lock_guard lk(m_mutex);
        m_colorKey = key;
        m_color = std::move(color);
        ++m_colorGen;
        ++m_gen;
        m_lru.clear();
        m_queue.clear();
    }
    clearTextures();
}

void Thumbnails::want(const std::vector<int>& frames)
{
    m_started = true;
    bool work = false, start = false;
    {
        std::lock_guard lk(m_mutex);
        std::vector<int> todo;
        for (int f : frames)
            if (!m_lru.has(f) && std::find(m_inflight.begin(), m_inflight.end(), f) == m_inflight.end()) todo.push_back(f);
        m_queue.set(todo);
        work = !m_queue.empty();
        start = work && m_allowed && !m_thread.joinable();
    }
    if (start) ensureThread();
    if (work) m_cv.notify_all();
}

void Thumbnails::ensureThread()
{
    std::lock_guard lk(m_mutex);
    if (m_thread.joinable()) return;
    m_quit = false;
    m_thread = std::thread([this] { run(); });
}

Thumbnails::Item Thumbnails::item(int frame)
{
    Item it;
    ThumbPtr t;
    {
        std::lock_guard lk(m_mutex);
        t = m_lru.get(frame);
    }
    if (!t) return it;
    it.state = t->state;
    if (t->state != Thumb::State::Ready) { it.pending = false; return it; }
    auto f = m_tex.find(t.get());
    if (f == m_tex.end()) {
        if (std::find(m_fresh.begin(), m_fresh.end(), t) == m_fresh.end()) m_fresh.push_back(t);
        return it;   // being uploaded: still the neutral placeholder
    }
    f->second.used = m_tick;
    it.tex = f->second.id; it.w = t->w; it.h = t->h; it.pending = false;
    return it;
}

void Thumbnails::uploadPending(int max)
{
    ++m_tick;
    for (int n = 0; n < max && !m_fresh.empty(); ++n) {
        ThumbPtr t = m_fresh.front();
        m_fresh.erase(m_fresh.begin());
        if (m_tex.count(t.get()) || t->rgba.empty()) continue;
        Tex e;
        glGenTextures(1, &e.id);
        glBindTexture(GL_TEXTURE_2D, e.id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, t->w, t->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, t->rgba.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        e.thumb = t; e.used = m_tick;
        m_tex[t.get()] = std::move(e);
    }
    // Keep the textures bounded: drop the ones not drawn for the longest time.
    if (m_tex.size() > kMaxTextures) {
        std::vector<std::pair<uint64_t, const Thumb*>> order;
        for (auto& [k, v] : m_tex) order.push_back({ v.used, k });
        std::sort(order.begin(), order.end());
        for (size_t i = 0; i < order.size() && m_tex.size() > kMaxTextures * 3 / 4; ++i) {
            glDeleteTextures(1, &m_tex[order[i].second].id);
            m_tex.erase(order[i].second);
        }
    }
    if (!m_fresh.empty()) m_wake ? m_wake() : void();   // more to upload on the next frame
}

void Thumbnails::clearTextures()
{
    for (auto& [k, v] : m_tex) glDeleteTextures(1, &v.id);
    m_tex.clear();
    m_fresh.clear();
}

void Thumbnails::release()
{
    if (!m_started) return;
    m_started = false;
    {
        std::lock_guard lk(m_mutex);
        ++m_gen;
        m_lru.clear();
        m_queue.clear();
    }
    clearTextures();
}

void Thumbnails::shutdown()
{
    if (m_thread.joinable()) {
        { std::lock_guard lk(m_mutex); m_quit = true; }
        m_cv.notify_all();
        m_thread.join();
    }
    clearTextures();
}

// The image of frame `idx` that the cache already holds, when it is the plain source of the opened
// sequence (no EXR layer, Cryptomatte, denoise, bloom or other filter baked into the pixels).
ImagePtr Thumbnails::cachedSource(int idx)
{
    if (!m_cache) return nullptr;
    const FrameSetPtr fs = m_cache->get(idx);
    if (!fs || !fs->plan) return nullptr;
    for (size_t k = 0; k < fs->plan->layers.size() && k < fs->images.size(); ++k) {
        const LayerLoad& l = fs->plan->layers[k];
        if (!l.files && (!l.opts || l.opts->isDefault()) && !l.denoise && !l.bloom && !l.defirefly && !l.mask) return fs->images[k];
    }
    return nullptr;
}

ThumbPtr Thumbnails::make(int idx, const std::shared_ptr<const Sequence>& seq, ImagePtr img, int height,
                          const std::shared_ptr<ColorManager>& color, uint64_t colorGen)
{
    if (!img) {
        if (idx < 0 || idx >= seq->count()) return Placeholder(Thumb::State::Missing);
        const std::wstring& path = seq->frames[idx].path;
        if (!FileExists(path)) return Placeholder(Thumb::State::Missing);
        img = LoadImageFile(path);
    }
    if (!img || !img->valid()) return Placeholder(img && img->error == "Missing frame" ? Thumb::State::Missing : Thumb::State::Error);

    auto t = std::make_shared<Thumb>();
    thumb::FitSize(img->width, img->height, height, height * 3, t->w, t->h);
    std::vector<float> px;
    thumb::BoxToFloat(*img, t->w, t->h, px);
    if (color) {
        if (m_cpuGen != colorGen) {
            m_cpu = color->buildCpuProcessor();
            m_cpuGen = colorGen;
            if (!m_cpu) Log("thumbnails: cannot build the color transform");
        }
        if (!m_cpu) return Placeholder(Thumb::State::Error);   // said in the log; never shown as if it were right
        try {
            OCIO::PackedImageDesc desc(px.data(), t->w, t->h, OCIO::CHANNEL_ORDERING_RGBA);
            m_cpu->apply(desc);
        } catch (const std::exception&) {
            return Placeholder(Thumb::State::Error);
        }
    }
    thumb::FloatToRgba8(px.data(), size_t(t->w) * t->h, t->rgba);
    return t;
}

void Thumbnails::run()
{
    // Background mode lowers the CPU, I/O and memory priority: the main frame always wins.
    if (!SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN)) SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    using namespace std::chrono_literals;
    std::unique_lock lk(m_mutex);
    while (!m_quit) {
        int idx = -1;
        ImagePtr cached;
        bool got = false;
        if (m_allowed && !m_exporting) {
            // While playing only frames the cache holds are used: no disk reads next to playback.
            got = m_queue.take(idx, [&](int i) {
                cached = cachedSource(i);
                return cached || !m_playing;
            });
        }
        if (!got) {
            if (m_queue.empty() || !m_allowed || m_exporting) m_cv.wait(lk);
            else m_cv.wait_for(lk, 150ms);
            continue;
        }
        m_inflight.push_back(idx);
        const auto seq = m_seq;
        const uint64_t gen = m_gen, colorGen = m_colorGen;
        const int height = m_height;
        const auto color = m_color;
        lk.unlock();
        ThumbPtr t = seq ? make(idx, seq, std::move(cached), height, color, colorGen) : nullptr;
        lk.lock();
        m_inflight.erase(std::find(m_inflight.begin(), m_inflight.end(), idx));
        if (t && gen == m_gen) {
            const Thumb::State st = t->state;
            m_lru.put(idx, std::move(t));
            ++m_produced;
            Log("thumbnails: frame %d %s (%d made)", idx, st == Thumb::State::Ready ? "ready" : st == Thumb::State::Missing ? "missing" : "unreadable", m_produced);
            if (m_wake) { lk.unlock(); m_wake(); lk.lock(); }
        }
    }
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_END);
}
