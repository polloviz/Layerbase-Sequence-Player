#include "FrameDiskCache.h"
#include "DiskCache.h"
#include "ImageIO.h"
#include "Platform.h"
#include "Version.h"

#include <cstring>

namespace {

std::wstring LayerPath(const Sequence& seq, int index, const LayerLoad& l)
{
    if (!l.files) return index >= 0 && index < (int)seq.frames.size() ? seq.frames[index].path : std::wstring();
    return index >= 0 && index < (int)l.files->size() ? (*l.files)[index] : std::wstring();
}

const LayerLoad* FindLayer(const LoadPlan& plan, const std::string& key)
{
    for (const LayerLoad& l : plan.layers)
        if (l.key == key) return &l;
    return nullptr;
}

// Exact bytes of a parameter block (the plan keys print floats with 6 digits).
std::string Hex(const void* p, size_t n)
{
    static const char digits[] = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t b = static_cast<const uint8_t*>(p)[i];
        s += digits[b >> 4];
        s += digits[b & 15];
    }
    return s;
}

}  // namespace

std::string LayerDiskKey(const Sequence& seq, int index, const LoadPlan& plan, size_t k, bool* recent)
{
    if (recent) *recent = false;
    const LayerLoad& l = plan.layers[k];
    // Filter masks are cheap and depend on the raw channels; Cryptomatte views on a selection.
    if (l.mask || l.key.rfind("view#", 0) == 0 || (l.opts && l.opts->cryptoActive())) return std::string();
    const std::wstring path = LayerPath(seq, index, l);
    if (path.empty()) return std::string();
    const bool fire = l.defirefly != nullptr;
    const bool preview = fire && l.defirefly->preview;   // the diagnostic view skips the filters after it
    const bool denoise = l.denoise && !preview;
    const bool bloom = l.bloom && !preview;
    const bool blur = l.motionBlur && !preview;
    // Plain decodes are kept only where reading them back is clearly faster (tools/bench_disk_cache.cpp,
    // 4K frames on an SSD): proxies (the box reduction costs more than the decode) and PNG / TIFF.
    // A full-resolution EXR reads from its own file about as fast as from the cache.
    const std::wstring ext = GetFileExtension(path);
    const bool slowDecode = plan.proxy > 1 || ext == L".png" || ext == L".tif" || ext == L".tiff";
    if (!fire && !denoise && !bloom && !blur && !slowDecode) return std::string();

    std::string key = "img|v" + std::to_string(DiskCache::kFormatVersion) + "|" APP_VERSION "|dec" + std::to_string(kDiskDecodeVersion) +
                      "|proxy" + std::to_string(plan.proxy) + "|" + l.key;
    bool anyRecent = false;
    auto source = [&](const std::wstring& file) {
        bool r = false;
        const std::string id = DiskCache::FileIdentity(file, &r);
        anyRecent = anyRecent || r;
        key += "|src:" + (!id.empty() ? id : file.empty() ? std::string("none") : "missing:" + ToUtf8(ToLower(file)));
    };
    auto fileAt = [&](const std::shared_ptr<const std::vector<std::wstring>>& files) {
        return files && index >= 0 && index < (int)files->size() ? (*files)[index] : std::wstring();
    };
    source(path);
    if (fire) {
        const DefireflySettings& f = *l.defirefly;
        key += "|fire" + std::to_string(kDiskDefireflyVersion) + ":" + Hex(&f.threshold, 4) + Hex(&f.strength, 4) +
               std::to_string(f.radius) + (preview ? "p" : "");
    }
    if (denoise) {
        const std::string id = DenoiseCacheIdentity(*l.denoise);
        if (id.empty()) return std::string();
        key += "|dn" + std::to_string(kDiskDenoiseVersion) + ":" + id;
    }
    if (blur) {   // before the bloom, as applied; the neighbours' files are part of the result
        MotionBlurInput in;
        in.seq = &seq;
        in.index = index;
        in.files = l.files;
        in.opts = l.opts;
        const std::string id = MotionBlurCacheIdentity(in, *l.motionBlur);
        if (id.empty()) return std::string();
        key += "|mb" + std::to_string(kDiskMotionBlurVersion) + ":" + l.motionBlur->key + ":" + id;
    }
    if (bloom) {
        const std::string id = BloomCacheIdentity();
        if (id.empty()) return std::string();
        key += "|bl" + std::to_string(kDiskBloomVersion) + ":" + id + ":" + Hex(&l.bloom->params, sizeof(LbgParams));
        const BloomMask& m = l.bloom->mask;
        if (m.source == BloomMaskSource::Sequence) source(fileAt(m.files));
        if (m.source == BloomMaskSource::Layer && !m.stackKey.empty()) {
            const LayerLoad* other = FindLayer(plan, m.stackKey);
            source(other ? LayerPath(seq, index, *other) : std::wstring());
        }
        if (m.source == BloomMaskSource::Crypto && m.layer && m.layer->cryptoFiles) source(fileAt(m.layer->cryptoFiles));
    }
    // Filter masks read coverage from their own files.
    auto mask = [&](MaskTarget target, bool used) {
        const std::string& maskKey = plan.maskKeys[int(target)];
        if (!used || maskKey.empty()) return;
        const LayerLoad* m = FindLayer(plan, maskKey);
        source(m ? LayerPath(seq, index, *m) : std::wstring());
    };
    mask(MaskTarget::Defirefly, fire);
    mask(MaskTarget::Denoise, denoise);
    mask(MaskTarget::Bloom, bloom);
    mask(MaskTarget::MotionBlur, blur);
    if (recent) *recent = anyRecent;
    return key;
}
