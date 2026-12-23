// Layerbase Bloom&Glare filter: loads the plugin on first use and runs it on decoded frames.
#include "Bloom.h"
#include "Denoise.h"
#include "DiskCache.h"
#include "Platform.h"

#include <windows.h>
#include <half.h>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <thread>

// Before the plugin is installed (afterwards its own store address is used).
const wchar_t* const kBloomStoreUrl = L"https://paologiuliani.gumroad.com/l/bloomglare";

namespace {

// The plugin's entry points, resolved once. The DLL is never unloaded: a frame may still be in it.
struct Plugin {
    decltype(&lbgApiVersion) apiVersion = nullptr;
    decltype(&lbgProcess) process = nullptr;
    decltype(&lbgProcessMasked) processMasked = nullptr;
    decltype(&lbgSetBackend) setBackend = nullptr;
    decltype(&lbgGetStatus) getStatus = nullptr;
    decltype(&lbgWarmupFor) warmup = nullptr;
    decltype(&lbgToIndependent) toIndependent = nullptr;
    decltype(&lbgRelease) release = nullptr;
    decltype(&lbgGetLicense) getLicense = nullptr;
    decltype(&lbgActivate) activate = nullptr;
    decltype(&lbgDeactivate) deactivate = nullptr;
};

std::mutex g_mutex;          // loading and g_error
Plugin g_plugin;
bool g_loaded = false;
std::string g_error;

template <class F>
bool Resolve(HMODULE lib, F& fn, const char* name)
{
    fn = reinterpret_cast<F>(GetProcAddress(lib, name));
    return fn != nullptr;
}

const Plugin* Loaded()
{
    std::lock_guard lock(g_mutex);
    return g_loaded ? &g_plugin : nullptr;
}

// One channel of a mask image as floats 0..1 (integer formats as stored: a matte is not color).
std::vector<float> MaskPlane(const Image& m, BloomMaskChannel channel, bool invert)
{
    const size_t n = size_t(m.width) * m.height;
    std::vector<float> out(n);
    auto value = [&](size_t i, const float px[4]) {
        float v;
        switch (channel) {
        case BloomMaskChannel::Alpha: v = m.hasAlpha ? px[3] : 1.0f; break;
        case BloomMaskChannel::Red: v = px[0]; break;
        case BloomMaskChannel::Green: v = px[1]; break;
        case BloomMaskChannel::Blue: v = px[2]; break;
        default: v = 0.2126f * px[0] + 0.7152f * px[1] + 0.0722f * px[2]; break;
        }
        v = std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
        out[i] = invert ? 1.0f - v : v;
    };
    float px[4];
    switch (m.type) {
    case PixelType::F32: {
        const float* p=reinterpret_cast<const float*>(m.data.data());
        for(size_t i=0;i<n;++i)value(i,p+i*4);
        break;
    }
    case PixelType::F16: {
        const half* p = reinterpret_cast<const half*>(m.data.data());
        for (size_t i = 0; i < n; ++i) {
            for (int c = 0; c < 4; ++c) px[c] = float(p[i * 4 + c]);
            value(i, px);
        }
        break;
    }
    case PixelType::U8: {
        const uint8_t* p = m.data.data();
        for (size_t i = 0; i < n; ++i) {
            for (int c = 0; c < 4; ++c) px[c] = p[i * 4 + c] / 255.0f;
            value(i, px);
        }
        break;
    }
    case PixelType::U16: {
        const uint16_t* p = reinterpret_cast<const uint16_t*>(m.data.data());
        for (size_t i = 0; i < n; ++i) {
            for (int c = 0; c < 4; ++c) px[c] = p[i * 4 + c] / 65535.0f;
            value(i, px);
        }
        break;
    }
    }
    return out;
}

}  // namespace

std::wstring BloomPluginPath() { return GetParentDir(GetExePath()) + L"\\LayerbaseBloom.dll"; }

bool BloomPluginPresent() { return GetFileAttributesW(BloomPluginPath().c_str()) != INVALID_FILE_ATTRIBUTES; }

bool BloomPluginLoaded() { return Loaded() != nullptr; }

bool LoadBloomPlugin(std::string& err)
{
    std::lock_guard lock(g_mutex);
    if (g_loaded) return true;
    if (!BloomPluginPresent()) {
        err = "LayerbaseBloom.dll not found";
        return false;
    }
    // Full path and only its own folder plus the system ones: no DLL is picked up from the
    // current directory.
    HMODULE lib = LoadLibraryExW(BloomPluginPath().c_str(), nullptr,
                                 LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!lib) {
        err = "LayerbaseBloom.dll cannot be loaded (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    Plugin p;
    if (!Resolve(lib, p.apiVersion, "lbgApiVersion") || p.apiVersion() != LBG_API_VERSION) {
        FreeLibrary(lib);
        err = "LayerbaseBloom.dll is for another version of the player";
        return false;
    }
    // Version 1.0 of the plugin lacks these, and would misread the settings.
    if (!Resolve(lib, p.warmup, "lbgWarmupFor") || !Resolve(lib, p.toIndependent, "lbgToIndependent")) {
        FreeLibrary(lib);
        err = "LayerbaseBloom.dll is too old for this version of the player: update the plugin";
        return false;
    }
    if (!Resolve(lib, p.process, "lbgProcess") || !Resolve(lib, p.processMasked, "lbgProcessMasked") ||
        !Resolve(lib, p.setBackend, "lbgSetBackend") ||
        !Resolve(lib, p.getStatus, "lbgGetStatus") || 
        !Resolve(lib, p.release, "lbgRelease") || !Resolve(lib, p.getLicense, "lbgGetLicense") ||
        !Resolve(lib, p.activate, "lbgActivate") || !Resolve(lib, p.deactivate, "lbgDeactivate")) {
        FreeLibrary(lib);
        err = "LayerbaseBloom.dll is incomplete";
        return false;
    }
    g_plugin = p;
    g_loaded = true;
    Log("bloom: plugin loaded");
    return true;
}

ImagePtr BloomImage(const ImagePtr& img, const BloomSpec& spec, const ImagePtr& mask)
{
    if (!img || !img->valid()) return img;
    const Plugin* p = Loaded();
    if (!p) return img;
    const std::vector<float> rgb = ImageToLinearRgb(*img);
    std::vector<float> out(rgb.size());
    char err[256] = {};
    bool ok;
    if (spec.mask.source != BloomMaskSource::None) {
        // No mask for this frame: a black one, so nothing shows where the mask applies.
        int mw = 1, mh = 1;
        std::vector<float> plane(1, 0.0f);
        if (mask && mask->valid()) {
            plane = MaskPlane(*mask, spec.mask.channel, spec.mask.invert);
            mw = mask->width;
            mh = mask->height;
        }
        ok = p->processMasked(rgb.data(), out.data(), img->width, img->height, 3, plane.data(), mw, mh, &spec.params, err,
                              (int32_t)sizeof(err));
    } else {
        ok = p->process(rgb.data(), out.data(), img->width, img->height, 3, &spec.params, err, (int32_t)sizeof(err));
    }
    if (!ok) {
        std::lock_guard lock(g_mutex);
        g_error = err;
        return img;
    }
    {
        std::lock_guard lock(g_mutex);
        g_error.clear();
    }
    return ImageFromLinearRgb(*img, out, "Bloom&Glare");
}

static std::atomic<int> g_backend{ -1 };

void BloomSetBackend(int backend)
{
    g_backend = backend;
    if (const Plugin* p = Loaded()) p->setBackend(backend);
}

std::string BloomCacheIdentity()
{
    const Plugin* p = Loaded();
    if (!p || !BloomLicensed()) return std::string();
    static const std::string dll = DiskCache::FileIdentity(BloomPluginPath());
    return "lbg" + std::to_string(p->apiVersion()) + "|" + dll + "|b" + std::to_string(g_backend.load());
}

void BloomWarmup(const BloomSpec& spec, int width, int height)
{
    if (const Plugin* p = Loaded()) p->warmup(&spec.params, width, height);
}

bool BloomToIndependent(LbgParams& params)
{
    const Plugin* p = Loaded();
    if (!p) return false;
    p->toIndependent(&params, &params);
    return true;
}

void ReleaseBloom()
{
    if (const Plugin* p = Loaded()) p->release();
}

BloomLicense GetBloomLicense()
{
    BloomLicense l;
    if (const Plugin* p = Loaded()) {
        LbgLicense info{};
        p->getLicense(&info);
        l.state = info.state;
        l.email = info.email;
        l.licenseId = info.licenseId;
        l.machineId = info.machineId;
        l.storeUrl = info.storeUrl;
        l.expiresAt = info.expiresAt;
        l.seats = info.seats;
    }
    return l;
}

bool BloomLicensed() { return GetBloomLicense().licensed(); }

namespace {

std::shared_ptr<BloomLicenseJob> RunLicenseJob(std::function<int(std::string&)> call, std::function<void()> wake)
{
    auto job = std::make_shared<BloomLicenseJob>();
    std::thread([job, call = std::move(call), wake = std::move(wake)] {
        job->result = call(job->detail);
        job->done = true;
        if (wake) wake();
    }).detach();
    return job;
}

}  // namespace

std::shared_ptr<BloomLicenseJob> StartBloomActivation(const std::string& key, std::function<void()> wake)
{
    const Plugin* p = Loaded();
    if (!p) return nullptr;
    auto activate = p->activate;
    return RunLicenseJob(
        [activate, key](std::string& detail) {
            char buf[128] = {};
            const int r = activate(key.c_str(), buf, (int32_t)sizeof(buf));
            detail = buf;
            return r;
        },
        std::move(wake));
}

std::shared_ptr<BloomLicenseJob> StartBloomDeactivation(std::function<void()> wake)
{
    const Plugin* p = Loaded();
    if (!p) return nullptr;
    auto deactivate = p->deactivate;
    return RunLicenseJob(
        [deactivate](std::string& detail) {
            char buf[128] = {};
            const int r = deactivate(buf, (int32_t)sizeof(buf));
            detail = buf;
            return r;
        },
        std::move(wake));
}

BloomStatus GetBloomStatus()
{
    BloomStatus s;
    if (const Plugin* p = Loaded()) {
        LbgStatus st{};
        p->getStatus(&st);
        s.device = st.device;
        s.gpuError = st.gpuError;
        s.lastMs = st.lastMs;
        s.frames = st.frames;
    }
    std::lock_guard lock(g_mutex);
    s.error = g_error;
    return s;
}
