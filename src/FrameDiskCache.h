#pragma once
// Which decoded layers of a frame the disk cache keeps, and under which key.
#include "FrameCache.h"

#include <string>

// Algorithm versions: bump one when that step starts producing different pixels, so its old
// entries are no longer used.
constexpr int kDiskDecodeVersion = 1;      // file decoding and the proxy reduction
constexpr int kDiskDefireflyVersion = 1;
constexpr int kDiskDenoiseVersion = 1;
constexpr int kDiskBloomVersion = 1;
constexpr int kDiskMotionBlurVersion = 1;   // with motion::kEngineVersion in the key

// Key of layer `k` of frame `index` in the disk cache; "" = not cached: cheap to decode again
// (a full-resolution EXR reads as fast as the cache), or not reproducible from the files alone
// (temporal denoise, Cryptomatte selections, demo frames of the Bloom&Glare plugin, filter masks).
// `recent`: a source was written seconds ago and may still be growing, so the result is not stored.
std::string LayerDiskKey(const Sequence& seq, int index, const LoadPlan& plan, size_t k, bool* recent);
