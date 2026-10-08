#include "BloomPreview.h"
#include "ImageIO.h"

#include <windows.h>

#include <algorithm>

namespace {

constexpr int kMaxPreviewSide = 2048;

// The view layer as decoded before the bloom: its key without the bloom part, and a temporal
// denoise made spatial (a single frame out of order must not join the temporal chain).
LayerLoad SourceLayer(const LayerLoad& layer)
{
    LayerLoad l = layer;
    if (l.bloom) {
        const size_t at = l.key.rfind("|" + l.bloom->key);
        if (at != std::string::npos) l.key.erase(at);
        l.bloom = nullptr;
    }
    if (l.denoise && l.denoise->temporal) {
        auto d = std::make_shared<DenoiseSpec>(*l.denoise);
        d->temporal = false;
        d->flow = nullptr;
        d->flowFiles = nullptr;
        d->estimateFlow = false;
        d->key += "|preview";
        l.denoise = d;
    }
    return l;
}

}  // namespace

BloomPreview::BloomPreview(std::function<void()> ready) : m_ready(std::move(ready))
{
    m_thread = std::thread([this] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        loop();
    });
}

BloomPreview::~BloomPreview()
{
    {
        std::lock_guard lock(m_mutex);
        m_quit = true;
    }
    m_cv.notify_all();
    m_thread.join();
}

void BloomPreview::request(std::shared_ptr<const Sequence> seq, int index, const LayerLoad& layer, int proxy, BloomSpecPtr spec)
{
    if (!seq || !spec) return;
    {
        std::lock_guard lock(m_mutex);
        m_request = { std::move(seq), index, SourceLayer(layer), std::max(1, proxy), std::move(spec) };
        m_pending = true;
    }
    m_cv.notify_one();
}

BloomPreview::Result BloomPreview::result() const
{
    std::lock_guard lock(m_mutex);
    return m_result;
}

void BloomPreview::clear()
{
    std::lock_guard lock(m_mutex);
    m_result = {};
}

void BloomPreview::loop()
{
    for (;;) {
        Request req;
        {
            std::unique_lock lock(m_mutex);
            m_cv.wait(lock, [&] { return m_quit || m_pending; });
            if (m_quit) return;
            req = std::move(m_request);
            m_pending = false;
        }
        const std::string sourceKey = std::to_string((uintptr_t)req.seq.get()) + "|" + std::to_string(req.index) + "|" +
                                      std::to_string(req.proxy) + "|" + req.layer.key;
        if (sourceKey != m_sourceKey || !m_source) {
            LoadPlan plan;
            plan.proxy = req.proxy;
            plan.layers.push_back(req.layer);
            std::vector<ImagePtr> images(1);
            DecodeLayers(*req.seq, req.index, plan, images);
            ImagePtr src = images[0];
            if (src && src->valid()) {
                int factor = 1;
                while (std::max(src->width, src->height) / factor > kMaxPreviewSide) factor *= 2;
                src = Downscale(src, factor);
            }
            m_source = src;
            m_sourceKey = sourceKey;
        }
        if (!m_source || !m_source->valid()) continue;
        // The mask image depends on the frame and on where it comes from, not on the sliders.
        const BloomMask& bm = req.spec->mask;
        const std::string maskKey = bm.source == BloomMaskSource::None
                                        ? std::string()
                                        : sourceKey + "|" + std::to_string((int)bm.source) + "|" +
                                              std::to_string((uintptr_t)bm.layer.get()) + "|" +
                                              std::to_string((uintptr_t)bm.files.get()) + "|" + bm.stackKey;
        if (maskKey != m_maskKey) {
            m_mask = nullptr;
            if (!maskKey.empty()) {
                const std::wstring path = req.layer.files ? (req.index < (int)req.layer.files->size() ? (*req.layer.files)[req.index] : std::wstring())
                                                          : req.seq->frames[req.index].path;
                LoadPlan plan;
                plan.layers.push_back(req.layer);
                m_mask = LoadBloomMask(bm, req.index, path, req.layer, m_source, plan, { m_source });
            }
            m_maskKey = maskKey;
        }
        {
            std::lock_guard lock(m_mutex);
            if (m_pending) continue;   // already stale: go straight to the newer settings
        }
        ImagePtr img = BloomImage(m_source, *req.spec, m_mask);
        {
            std::lock_guard lock(m_mutex);
            m_result = { std::move(img), req.index };
        }
        if (m_ready) m_ready();
    }
}
