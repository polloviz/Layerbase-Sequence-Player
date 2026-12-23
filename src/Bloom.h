#pragma once
// Layerbase Bloom&Glare: bloom and star glare from the bright parts of the image. The effect is a
// separate plugin (LayerbaseBloom.dll next to the program, third_party/layerbase_bloom for its
// interface): nothing of it is loaded until the filter is switched on, so startup costs nothing.
#include "ExrLayers.h"
#include "Image.h"

#include <LayerbaseBloomApi.h>

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Where the light may bloom and / or make rays.
enum class BloomMaskSource : uint8_t { None = 0, Layer = 1, Sequence = 2, Crypto = 3 };
enum class BloomMaskChannel : uint8_t { Luminance = 0, Alpha = 1, Red = 2, Green = 3, Blue = 4 };

struct BloomMask {
    BloomMaskSource source = BloomMaskSource::None;
    LoadOptionsPtr layer;      // Layer, single view: an EXR layer of the same file. Crypto, when the view
                               // shows no matte: the Cryptomatte and selection to decode on its own
    std::string stackKey;      // Layer, stack: LayerLoad::key of another layer of the plan
    std::shared_ptr<const std::vector<std::wstring>> files;   // Sequence: its file per frame ("" = none)
    BloomMaskChannel channel = BloomMaskChannel::Luminance;   // Crypto: always the alpha (the coverage)
    bool invert = false;
};

struct BloomSpec {
    LbgParams params{};
    BloomMask mask;
    std::string key;   // identity of these settings, appended to LayerLoad::key
};
using BloomSpecPtr = std::shared_ptr<const BloomSpec>;

extern const wchar_t* const kBloomStoreUrl;

std::wstring BloomPluginPath();        // <exe dir>\LayerbaseBloom.dll
bool BloomPluginPresent();             // file check only, nothing is loaded
bool BloomPluginLoaded();
// Loads the plugin if it is not yet; false with the reason (missing, other interface version).
bool LoadBloomPlugin(std::string& err);

// Bloom of the RGB (alpha is kept). Blocking: called from the decode threads. Without the plugin,
// or when it fails, the image comes back as it is and the reason goes to the status. With a mask
// source, `mask` is its image for this frame (any size); null = none for this frame, which lets
// no light through where the mask applies.
ImagePtr BloomImage(const ImagePtr& img, const BloomSpec& spec, const ImagePtr& mask = nullptr);

void BloomSetBackend(int backend);     // LBG_BACKEND_*
// What the disk cache keys a bloomed frame by besides the pixels: plugin build and backend.
// "" while the plugin is not loaded or not licensed: demo frames are never stored or read back.
std::string BloomCacheIdentity();
// Prepares the GPU and the kernel in the background, so the first frame is not slower. The size of the
// frames decides an automatic grid (0 = not known yet).
void BloomWarmup(const BloomSpec& spec, int width, int height);
// Settings of LBG_MODEL_WEIGHTS as the ones of LBG_MODEL_INDEPENDENT with the same look (some
// milliseconds). False without the plugin.
bool BloomToIndependent(LbgParams& p);
// Frees the GPU memory when the filter is switched off.
void ReleaseBloom();

// License of the plugin (kept by the plugin itself).
// Without one, every frame it processes carries a watermark and the player does not export.
struct BloomLicense {
    int state = LBG_LICENSE_NONE;   // LBG_LICENSE_*
    std::string email, licenseId, machineId, storeUrl;
    long long expiresAt = 0;
    int seats = 0;
    bool licensed() const { return state == LBG_LICENSE_ACTIVE || state == LBG_LICENSE_GRACE; }
};
BloomLicense GetBloomLicense();         // the plugin must be loaded; otherwise "none"
bool BloomLicensed();

// Activation and release run on a thread of their own (network, up to ~15 s): poll `done`.
struct BloomLicenseJob {
    std::atomic<bool> done{ false };
    int result = LBG_RESULT_OK;           // LBG_RESULT_*, valid once done
    std::string detail;                   // server code for LBG_RESULT_OTHER
};
std::shared_ptr<BloomLicenseJob> StartBloomActivation(const std::string& key, std::function<void()> wake);
std::shared_ptr<BloomLicenseJob> StartBloomDeactivation(std::function<void()> wake);

// What the filter panel shows.
struct BloomStatus {
    std::string device;    // "NVIDIA GeForce RTX 4090 (Direct3D 11)"
    std::string gpuError;  // why the GPU is not used
    std::string error;     // last failure, cleared by the next success
    double lastMs = 0;
    int frames = 0;
};
BloomStatus GetBloomStatus();
