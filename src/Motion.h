#pragma once
// Motion blur filter and the motion service it relies on. Two separate stages:
//  1. Motion of a frame: from the renderer's motion vector AOV (an EXR layer of the frame or a
//     sequence of its own, read as data: never color-transformed) or estimated on the CPU from the
//     previous and next frames (MotionFlow.h), with a confidence from the forward-backward check.
//  2. The blur integrates the HDR scene-linear frame along that motion over the shutter interval.
// Estimated flows are the expensive part: kept in a small RAM cache and in the disk cache, keyed by
// the two source files, the layer and the engine, never by grade or blur settings.
//
// Boundaries: motion is never estimated across a confirmed shot boundary, a gap in the numbering,
// the ends of the sequence or a missing / unreadable neighbour. One usable neighbour gives one-sided
// motion (constant velocity); none leaves the frame without blur and says so.
//
// Nothing here runs, allocates or starts a thread until a frame is filtered.
#include "ExrLayers.h"
#include "Image.h"
#include "SceneCuts.h"
#include "Sequence.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

enum class MotionSource : uint8_t { Aov = 0, Estimate = 1, None = 2 };

struct MotionBlurSpec {
    MotionSource source = MotionSource::Estimate;
    // Aov: the vector layer of the frame's file, or of `aovFiles` (per frame of the sequence).
    LoadOptionsPtr aov;
    std::shared_ptr<const std::vector<std::wstring>> aovFiles;
    bool aovInvert = false;   // the vectors point to the previous frame
    bool aovFlipY = false;    // the renderer's Y axis points up
    float aovScale = 1.0f;    // stored value x aovScale = file pixels per frame (scale and shutter of the pass)
    int flowQuality = 1;      // estimation: motion::Quality
    float shutter = 180.0f;   // degrees of the source frame interval
    int phase = 0;            // 0 centered on the frame, 1 opens at the frame, 2 closes at the frame
    float intensity = 1.0f;   // 0 = the original frame
    int samples = 1;          // 0 draft, 1 normal, 2 high: samples per pixel of streak
    float maxRadius = 64.0f;  // farthest a pixel moves within the shutter, full-resolution pixels
    cuts::SnapshotPtr boundaries;   // confirmed shot boundaries (null = none)
    std::string sourceId;     // the AOV sequence (folder and name), part of the key
    std::string key;          // identity of these settings, appended to LayerLoad::key
};
using MotionBlurSpecPtr = std::shared_ptr<const MotionBlurSpec>;
std::string MotionBlurKey(const MotionBlurSpec& spec);

// One layer of one frame.
struct MotionBlurInput {
    const Sequence* seq = nullptr;
    int index = 0;
    std::shared_ptr<const std::vector<std::wstring>> files;   // the layer's file per frame; null = the sequence's
    LoadOptionsPtr opts;      // its channels: the motion is estimated on the same layer
    ImagePtr image;           // the frame as filtered so far, at the decoded size
    int proxy = 1;
};

// Blocking, on the decode threads. `keep` false: the result depends on something transient (an
// unreadable neighbour) and must not be stored on disk.
ImagePtr MotionBlurImage(const MotionBlurInput& in, const MotionBlurSpec& spec, bool& keep);
// What a stored result depends on besides the frame and the settings: the files of the usable
// neighbours (estimation) or of the vectors (AOV). "" = not storable.
std::string MotionBlurCacheIdentity(const MotionBlurInput& in, const MotionBlurSpec& spec);

enum class MotionUsed : uint8_t { None = 0, Aov = 1, Estimated = 2 };
// Why motion was missing: for a neighbour (estimation) or for the frame (AOV, source off).
enum class MotionWhy : uint8_t { Ok = 0, FirstFrame, LastFrame, Gap, Boundary, NoFile, Unreadable, SourceOff, NoVectorFile, VectorLayer, IntegerVectors };
const char* MotionWhyName(MotionWhy w);   // English, for the log
struct MotionFrameInfo {
    MotionUsed used = MotionUsed::None;
    MotionWhy previous = MotionWhy::Ok, next = MotionWhy::Ok;   // estimation: Ok = that neighbour was used
    MotionWhy frame = MotionWhy::Ok;                             // AOV / source off
};
// What the filter did on frame `index` of the sequence `seqId` (folder + name); false = not known
// (not filtered in this session, or read from a cache).
bool GetMotionFrameInfo(const std::wstring& seqId, int index, MotionFrameInfo& out);

struct MotionStatus {
    int threads = 0;          // CPU engine threads (0 = not started)
    double lastMs = 0;        // whole filter on the last frame
    double lastFlowMs = 0;    // motion estimation on the last frame that needed it
    int frames = 0, flowsComputed = 0, flowsRam = 0, flowsDisk = 0, unblurred = 0;
    int busy = 0;             // frames being filtered now
    int estimating = 0;       // of which estimating motion
    std::string error;
};
MotionStatus GetMotionStatus();
// Drops the caches (the filter was switched off).
void ReleaseMotion();
